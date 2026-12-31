#include <os/lock.h>

// Snippets. Every key passes through a tap on its own thread. Blood remembers the last few characters and says when
// they end in a trigger. Flame then holds that last key, gets the text onto the clipboard, and only when everything is
// ready deletes the trigger and pastes. If anything is off, the held keys go through as typed. It never reads the app you
// type in.

typedef struct { uint64_t len, erase, open, shut, shown; uint8_t text[64]; } Typing; // Matches Typing in typing.blood.
extern uint64_t flame_typed(Typing *line, uint64_t key, uint64_t flags, SLICE(chars), SLICE(triggers));

static const int64_t ownEvent = 0x466C616D, settleEvent = 0x476F;
static CFMachPortRef tap; // Only the keyboard thread changes this once it runs.
static CFRunLoopRef tapLoop;
static os_unfair_lock typingLock = OS_UNFAIR_LOCK_INIT; // Guards the rest, which both threads use.
static Typing typingLine;
static NSData *triggers;
static NSArray<NSString *> *replacements;
static BOOL typingInFlame;
static NSMutableArray *held; // The trigger's last key and every key event after it, while the text gets ready.
static NSMutableIndexSet *swallowed; // Keys whose press Flame kept, so their release stays here too.
static double heldSince;
static pid_t typingApp; // Where the characters above were typed.
static uint64_t heldErase;
static NSString *heldEmoji; // Counted as used once it is pasted.
static BOOL heldPick; // The first held key chose from the menu, so no app should ever see it.
static NSString *openName; // The unfinished :name, as the main thread last heard it.
static CGRect pickerArea;
static uint64_t expansion, lentFor; // The latest expansion, and the one whose text is on the clipboard.
static uint64_t keysSeen, snippetsPasted, snippetsSkipped;

static void forgetLine(void) { typingLine.len = typingLine.open = 0; }

static void nameChanged(NSString *name, pid_t app);
static void tellName(void) {
    uint64_t size = typingLine.open;
    if (!size && !openName.length) return;
    NSString *name = size ? [[NSString alloc] initWithBytes:typingLine.text+typingLine.len-size length:size encoding:NSASCIIStringEncoding] : @"";
    if ([name isEqual:openName]) return;
    openName = name;
    pid_t app = typingApp;
    dispatch_async(dispatch_get_main_queue(),^{ nameChanged(name,app); });
}

static pid_t frontApp(void) { // NSWorkspace only keeps up on the main thread.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    ProcessSerialNumber serial;
    pid_t pid = 0;
    if (!GetFrontProcess(&serial)) GetProcessPID(&serial,&pid);
    return pid;
#pragma clang diagnostic pop
}

static void deliver(CGEventTapProxy proxy, CGEventRef event) {
    if (proxy) CGEventTapPostEvent(proxy,event);
    else CGEventPost(kCGSessionEventTap,event);
}

static void pressKey(CGEventTapProxy proxy, CGKeyCode code, CGEventFlags flags) {
    for (int down=1; down>=0; down--) {
        CGEventRef event = CGEventCreateKeyboardEvent(NULL,code,down);
        CGEventSetFlags(event,flags);
        CGEventSetIntegerValueField(event,kCGEventSourceUserData,ownEvent);
        deliver(proxy,event);
        CFRelease(event);
    }
}

static void hold(CGEventRef event) {
    CGEventRef copy = CGEventCreateCopy(event);
    CGEventSetIntegerValueField(copy,kCGEventSourceUserData,ownEvent);
    [held addObject:CFBridgingRelease(copy)];
}

static BOOL passes(CGEventRef event) {
    NSUInteger code = CGEventGetIntegerValueField(event,kCGKeyboardEventKeycode);
    CGEventType type = CGEventGetType(event);
    BOOL kept = type != kCGEventFlagsChanged && [swallowed containsIndex:code];
    if (kept && type == kCGEventKeyDown) kept = CGEventGetIntegerValueField(event,kCGKeyboardEventAutorepeat) != 0;
    if (type == kCGEventKeyUp || (type == kCGEventKeyDown && !kept)) [swallowed removeIndex:code];
    return !kept;
}

static void swallow(CGEventRef event) {
    if (!swallowed) swallowed = [NSMutableIndexSet new];
    [swallowed addIndex:CGEventGetIntegerValueField(event,kCGKeyboardEventKeycode)];
}

// Keys typed for one app never go to another. Their releases do, so that Shift can't get stuck.
static void releaseHeld(CGEventTapProxy proxy, BOOL moved) {
    NSArray *events = held;
    held = nil;
    for (id item in events) {
        CGEventRef event = (__bridge CGEventRef)item;
        if (moved && CGEventGetType(event) == kCGEventKeyDown) swallow(event);
        else if (passes(event)) deliver(proxy,event);
    }
}

static void returnLoan(uint64_t ticket);

static void cancelHeld(CGEventTapProxy proxy) {
    forgetLine();
    if (!held) return;
    uint64_t ticket = expansion;
    snippetsSkipped++;
    if (heldPick) {
        swallow((__bridge CGEventRef)held.firstObject);
        [held removeObjectAtIndex:0];
    }
    releaseHeld(proxy,frontApp() != typingApp);
    dispatch_async(dispatch_get_main_queue(),^{ returnLoan(ticket); });
}

// Asks the tap to finish an expansion. Sending from inside the tap keeps the order: a key you press can't slip ahead.
static void settle(uint64_t ticket) {
    CGEventRef event = CGEventCreateKeyboardEvent(NULL,0xFF,false);
    CGEventSetIntegerValueField(event,kCGEventSourceUserData,(int64_t)(ticket<<32)|settleEvent);
    CGEventPost(kCGSessionEventTap,event);
    CFRelease(event);
}

static void expand(NSString *text, uint64_t ticket);

static void countUse(NSString *emoji) { // Your most used emoji come first in the list.
    counts[emoji] = @([counts[emoji] integerValue]+1);
    [NSUserDefaults.standardUserDefaults setObject:counts forKey:@"launches"];
}

static uint64_t startHold(CGEventRef event, uint64_t erase, BOOL pick) {
    held = [NSMutableArray new];
    heldSince = CACurrentMediaTime();
    heldErase = erase;
    heldPick = pick;
    heldEmoji = nil;
    hold(event);
    uint64_t ticket = ++expansion;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,NSEC_PER_SEC),dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE,0),^{ settle(ticket); });
    return ticket;
}

// picker.blood says what to insert, and closes the menu itself.
static uint64_t holdPick(CGEventRef event) {
    uint64_t ticket = startHold(event,typingLine.open,YES);
    forgetLine();
    openName = @"";
    return ticket;
}

static uint64_t pickTicket;
static BOOL steer(CGEventRef event, uint64_t slot) { // The numbers are in typing.blood.
    if (slot == 0xFFFFFFF3) {
        uint64_t ticket = holdPick(event);
        dispatch_async(dispatch_get_main_queue(),^{ pickTicket = ticket; emit(84); });
        return NO;
    }
    swallow(event);
    if (slot != 0xFFFFFFF4) dispatch_async(dispatch_get_main_queue(),^{ emit(slot == 0xFFFFFFF1 ? 85 : 86); });
    return NO;
}

// A key on its way to the app. Returns NO if it stays here, because it completes a trigger or waits behind one.
static BOOL take(CGEventRef event) {
    if (held) { hold(event); return NO; }
    BOOL down = CGEventGetType(event) == kCGEventKeyDown;
    if (!passes(event) && !(down && typingLine.shown && typingLine.open)) return NO; // Holding an arrow moves through the menu.
    if (!down) return YES;
    if (typingInFlame) { forgetLine(); return YES; }
    keysSeen++;
    UniChar buffer[32]; // Blood starts over after more than 16 bytes at once, so a longer text can be cut here.
    UniCharCount count = 0;
    CGEventKeyboardGetUnicodeString(event,32,&count,buffer);
    NSData *chars = [[NSString stringWithCharacters:buffer length:MIN(count,32)] dataUsingEncoding:NSUTF8StringEncoding];
    uint64_t slot = flame_typed(&typingLine,CGEventGetIntegerValueField(event,kCGKeyboardEventKeycode),
        CGEventGetFlags(event),chars.bytes,chars.length,triggers.bytes,triggers.length);
    if (slot >= 0xFFFFFFF1 && slot <= 0xFFFFFFF4) return steer(event,slot);
    BOOL emoji = slot == 0xFFFFFFFF; // EMOJI_SLOT in typing.blood.
    if (!slot || (!emoji && slot > replacements.count)) return YES;
    NSString *text = emoji ? [[NSString alloc] initWithBytes:typingLine.text length:typingLine.len encoding:NSUTF8StringEncoding] : replacements[slot-1];
    forgetLine();
    uint64_t ticket = startHold(event,typingLine.erase,NO);
    heldEmoji = emoji ? text : nil;
    dispatch_async(dispatch_get_main_queue(),^{ expand(text,ticket); });
    return NO;
}

static void finishHeld(CGEventTapProxy proxy, uint64_t ticket) {
    if (!held || ticket != expansion) return;
    BOOL late = CACurrentMediaTime()-heldSince > 1;
    if (late || lentFor != ticket || frontApp() != typingApp) { cancelHeld(proxy); return; }
    for (uint64_t i=0; i<heldErase; i++) pressKey(proxy,kVK_Delete,0);
    pressKey(proxy,kVK_ANSI_V,kCGEventFlagMaskCommand);
    snippetsPasted++;
    NSString *used = heldEmoji;
    if (used) dispatch_async(dispatch_get_main_queue(),^{ countUse(used); });
    NSArray *waited = held;
    held = nil;
    swallow((__bridge CGEventRef)waited.firstObject);
    for (NSUInteger i=1; i<waited.count; i++) { // These can hold the next trigger.
        CGEventRef event = (__bridge CGEventRef)waited[i];
        if (take(event)) deliver(proxy,event);
    }
}

static CGEventRef keyPressed(CGEventTapProxy proxy, CGEventType type, CGEventRef event, void *info) {
    if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {
        os_unfair_lock_lock(&typingLock);
        cancelHeld(NULL);
        tellName();
        os_unfair_lock_unlock(&typingLock);
        if (AXIsProcessTrusted()) CGEventTapEnable(tap,true);
        return event;
    }
    int64_t source = CGEventGetIntegerValueField(event,kCGEventSourceUserData);
    if (source == ownEvent) return event;
    if ((uint32_t)source == settleEvent) {
        os_unfair_lock_lock(&typingLock);
        @autoreleasepool { finishHeld(proxy,(uint64_t)source>>32); tellName(); }
        os_unfair_lock_unlock(&typingLock);
        return NULL;
    }
    BOOL click = type != kCGEventKeyDown && type != kCGEventKeyUp && type != kCGEventFlagsChanged;
    CGEventRef passed = event;
    os_unfair_lock_lock(&typingLock);
    @autoreleasepool {
        // A click moves the caret, and a second is long enough to wait for a busy Flame.
        pid_t app = frontApp();
        BOOL picking = click && typingLine.shown && CGRectContainsPoint(pickerArea,CGEventGetLocation(event));
        if ((click && !picking) || app != typingApp || (held && CACurrentMediaTime()-heldSince > 1)) cancelHeld(proxy);
        typingApp = app;
        if (!click && !take(event)) passed = NULL;
        tellName();
    }
    os_unfair_lock_unlock(&typingLock);
    return passed;
}

// The clipboard is lent to the snippet, then given back once an app has asked for the text.
@interface Loan : NSObject <NSPasteboardItemDataProvider>
@property NSString *text;
@property NSArray *original;
@property NSInteger version;
@property uint64_t ticket;
@property double since;
@property BOOL read;
@end
@implementation Loan
- (void)pasteboard:(NSPasteboard *)pb item:(NSPasteboardItem *)item provideDataForType:(NSPasteboardType)type {
    [item setString:self.text forType:type];
    self.read = YES;
}
@end
static Loan *loan;

static NSArray *pasteboardItems(NSArray *items) {
    NSMutableArray *output = [NSMutableArray new];
    for (NSDictionary *parts in items) {
        NSPasteboardItem *item = [NSPasteboardItem new];
        for (NSString *type in parts) [item setData:parts[type] forType:type];
        [output addObject:item];
    }
    return output;
}

static void returnClipboard(NSPasteboard *pb) {
    Loan *lent = loan;
    for (int turn=0; lent && turn<3; turn++) {
        if (pb.changeCount != lent.version) { loan = nil; return; } // Someone copied something newer.
        lent.version = boardVersion = [pb clearContents];
        if (!lent.original.count || [pb writeObjects:pasteboardItems(lent.original)]) { loan = nil; return; }
    }
    if (lent) dispatch_after(dispatch_time(DISPATCH_TIME_NOW,600*NSEC_PER_MSEC),dispatch_get_main_queue(),^{ if (loan == lent) returnClipboard(pb); });
}

static void returnLoan(uint64_t ticket) {
    if (loan.ticket == ticket) returnClipboard(board());
}

// A busy app can take seconds to paste. Giving the clipboard back early would paste what you copied before instead.
static void returnWhenRead(NSPasteboard *pb, Loan *lent, int turn) {
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,600*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        if (loan != lent) return;
        if (lent.read || turn >= 16) returnClipboard(pb);
        else returnWhenRead(pb,lent,turn+1);
    });
}

static BOOL lendClipboard(NSPasteboard *pb, NSString *text) {
    NSInteger version = pb.changeCount;
    NSArray *original = loan.version == version ? loan.original : nil;
    if (!original) {
        NSArray *copied = pb.pasteboardItems;
        if (!copied) return NO;
        NSMutableArray *items = [NSMutableArray new];
        for (NSPasteboardItem *item in copied) {
            NSMutableDictionary *parts = [NSMutableDictionary new];
            for (NSString *type in item.types) parts[type] = [item dataForType:type];
            if (!parts.count) return NO;
            [items addObject:parts];
        }
        original = items;
    }
    if (pb.changeCount != version) return NO;
    Loan *next = [Loan new];
    next.text = text;
    next.original = original;
    NSPasteboardItem *item = [NSPasteboardItem new];
    [item setData:NSData.data forType:@"org.nspasteboard.TransientType"];
    [item setDataProvider:next forTypes:@[NSPasteboardTypeString]];
    next.since = CACurrentMediaTime();
    next.version = boardVersion = [pb clearContents];
    BOOL written = [pb writeObjects:@[item]] && pb.changeCount == next.version;
    loan = next;
    if (written) returnWhenRead(pb,next,0);
    else returnClipboard(pb);
    return written;
}

static BOOL waiting(uint64_t ticket) {
    os_unfair_lock_lock(&typingLock);
    BOOL current = held && ticket == expansion;
    os_unfair_lock_unlock(&typingLock);
    return current;
}

static NSString *nextText;
static uint64_t nextTicket;

static void expand(NSString *text, uint64_t ticket) {
    if (!waiting(ticket)) return;
    if (loan.version != board().changeCount) loan = nil; // Someone copied something newer.
    // The app may not have pasted the last snippet yet. A clipboard tool can read it first, so being read isn't enough.
    if (loan && (!loan.read || CACurrentMediaTime()-loan.since < .6)) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,20*NSEC_PER_MSEC),dispatch_get_main_queue(),^{ expand(text,ticket); });
        return;
    }
    nextText = text;
    nextTicket = ticket;
    emit(87); // Blood saves what you copied last, then comes back here.
}

void mac_insert_now(void) {
    NSString *text = nextText;
    uint64_t ticket = nextTicket;
    nextText = nil;
    if (!text || !waiting(ticket)) return;
    if (AXIsProcessTrusted() && lendClipboard(board(),text)) {
        loan.ticket = ticket;
        os_unfair_lock_lock(&typingLock);
        lentFor = ticket;
        os_unfair_lock_unlock(&typingLock);
    }
    settle(ticket);
}

static void stopTap(void) {
    if (!tapLoop) return;
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    CFRunLoopPerformBlock(tapLoop,kCFRunLoopCommonModes,^{
        os_unfair_lock_lock(&typingLock);
        cancelHeld(NULL);
        tellName();
        os_unfair_lock_unlock(&typingLock);
        CFMachPortInvalidate(tap);
        CFRelease(tap);
        tap = NULL;
        CFRunLoopStop(CFRunLoopGetCurrent());
        dispatch_semaphore_signal(done);
    });
    CFRunLoopWakeUp(tapLoop);
    dispatch_semaphore_wait(done,DISPATCH_TIME_FOREVER);
    CFRelease(tapLoop);
    tapLoop = NULL;
}

static void startTap(void) {
    CGEventMask mask = CGEventMaskBit(kCGEventKeyDown)|CGEventMaskBit(kCGEventKeyUp)|CGEventMaskBit(kCGEventFlagsChanged)|
        CGEventMaskBit(kCGEventLeftMouseDown)|CGEventMaskBit(kCGEventRightMouseDown)|CGEventMaskBit(kCGEventOtherMouseDown);
    tap = CGEventTapCreate(kCGSessionEventTap,kCGHeadInsertEventTap,kCGEventTapOptionDefault,mask,keyPressed,NULL);
    if (!tap) return;
    CFRunLoopSourceRef source = CFMachPortCreateRunLoopSource(NULL,tap,0);
    dispatch_semaphore_t ready = dispatch_semaphore_create(0);
    NSThread *thread = [[NSThread alloc] initWithBlock:^{
        tapLoop = (CFRunLoopRef)CFRetain(CFRunLoopGetCurrent());
        CFRunLoopAddSource(tapLoop,source,kCFRunLoopCommonModes);
        CFRelease(source);
        dispatch_semaphore_signal(ready);
        CFRunLoopRun();
    }];
    thread.name = @"Flame.keyboard";
    thread.qualityOfService = NSQualityOfServiceUserInteractive;
    [thread start];
    dispatch_semaphore_wait(ready,DISPATCH_TIME_FOREVER);
}

static void setSnippets(NSString *json) {
    static NSString *previous;
    if ([json isEqual:previous]) return;
    previous = json;
    NSArray *items = [NSJSONSerialization JSONObjectWithData:[json dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
    NSMutableArray *keys = [NSMutableArray new], *texts = [NSMutableArray new];
    for (NSDictionary *item in items) {
        [keys addObject:[item[@"key"] stringByReplacingOccurrencesOfString:@"\n" withString:@" "]];
        [texts addObject:item[@"text"]];
    }
    os_unfair_lock_lock(&typingLock);
    triggers = [[keys componentsJoinedByString:@"\n"] dataUsingEncoding:NSUTF8StringEncoding];
    replacements = texts;
    os_unfair_lock_unlock(&typingLock);
}

// Blood calls this every two seconds, so a new permission or an edited snippet takes effect without a restart.
void mac_watch(SLICE(snippets)) {
    static BOOL lastTrusted;
    BOOL trusted = AXIsProcessTrusted();
    if (trusted != lastTrusted && prefs.visible && (prefs.accessPage || prefs.list)) emit(53);
    lastTrusted = trusted;
    setSnippets(STR(snippets));
    if (!trusted) stopTap();
    else if (!tapLoop) startTap();
    else if (!CGEventTapIsEnabled(tap)) CGEventTapEnable(tap,true);
}

// Flame can leave through Blood or because macOS asks it to. Either way the clipboard goes back first.
void mac_unwatch(void) {
    stopTap();
    returnClipboard(board());
}

static void watchFocus(void) {
    void (^changed)(NSNotification *) = ^(NSNotification *note) {
        dispatch_async(dispatch_get_main_queue(),^{
            os_unfair_lock_lock(&typingLock);
            typingInFlame = NSApp.keyWindow != nil;
            forgetLine();
            BOOL waiting = held != nil;
            tellName();
            typingApp = 0; // Keys meant for the last app must not land in this one.
            uint64_t ticket = expansion;
            os_unfair_lock_unlock(&typingLock);
            if (waiting) settle(ticket);
        });
    };
    NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
    [center addObserverForName:NSWindowDidBecomeKeyNotification object:nil queue:nil usingBlock:changed];
    [center addObserverForName:NSWindowDidResignKeyNotification object:nil queue:nil usingBlock:changed];
    [NSWorkspace.sharedWorkspace.notificationCenter addObserverForName:NSWorkspaceDidActivateApplicationNotification object:nil queue:nil usingBlock:changed];
    [center addObserverForName:NSApplicationWillTerminateNotification object:nil queue:nil usingBlock:^(NSNotification *note) { mac_unwatch(); }];
}

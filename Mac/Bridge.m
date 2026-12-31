#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>
#import <QuartzCore/QuartzCore.h>
#import <Quartz/Quartz.h>

#define SLICE(n) const uint8_t *n, size_t n##Len
#define STR(n) [[NSString alloc] initWithBytes:n length:n##Len encoding:NSUTF8StringEncoding]
#define IS(a,b) [(a) isEqualToString:@b]

static NSString *requestedQuery;
static NSPanel *panel;
static NSTextField *input;
static NSView *surface;
static NSRunningApplication *target;
static NSStatusItem *status;
static NSColor *accent;
static NSCache *icons;
static NSInteger boardVersion;
extern void flame_deliver(uint64_t event, uint64_t value); // events.blood
static void emit(int code) { flame_deliver(code,0); }

// For windows.blood, until the launcher's own window and menu are in Blood too.
void *mac_launcher(void) { return (__bridge void *)panel; }
void *mac_menu(void) { return (__bridge void *)status.menu; }
void *mac_target(void) { return (__bridge void *)target; }
void mac_forget_target(void) { target = nil; }
int64_t mac_board_seen(void) { return boardVersion; }
void mac_saw_board(int64_t version) { boardVersion = version; }

@interface Canvas : NSView
@end
@implementation Canvas
- (BOOL)isFlipped { return YES; }
@end

extern NSImage *flame_mark(void); // mark.blood
// Only true while macOS reports that the app has finished launching.
static BOOL openedAtLogin(void) {
    NSAppleEventDescriptor *event = NSAppleEventManager.sharedAppleEventManager.currentAppleEvent;
    return event.eventID == kAEOpenApplication && [event paramDescriptorForKeyword:keyAEPropData].enumCodeValue == keyAELaunchedAsLogInItem;
}

static BOOL protectedLocation(NSString *path) {
    for (NSString *name in @[@"/Desktop/",@"/Documents/",@"/Downloads/"]) if ([path hasPrefix:[NSHomeDirectory() stringByAppendingString:name]]) return YES;
    return NO;
}
#import "Drawing.h"

static BOOL commandHeld, commandShown;
static NSUInteger commandPress;
static void trackCommand(NSEventModifierFlags flags) {
    BOOL held = (flags & NSEventModifierFlagCommand) != 0;
    if (held == commandHeld) return;
    commandHeld = held;
    NSUInteger current = ++commandPress;
    if (!held) {
        if (commandShown) emit(64);
        commandShown = NO;
        return;
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,180000000),dispatch_get_main_queue(),^{
        if (current != commandPress || !panel.visible) return;
        commandShown = YES;
        emit(63);
    });
}

static void forgetCommand(void) {
    commandHeld = commandShown = NO;
    commandPress++;
}

static BOOL scrollList(NSEvent *e) {
    static CGFloat travel;
    NSView *hit = [panel.contentView hitTest:e.locationInWindow];
    if ((previewView && [hit isDescendantOf:previewView]) || (inspector && [hit isDescendantOf:inspector])) return NO;
    if (e.phase == NSEventPhaseBegan) travel = 0;
    travel += e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 1 : 48);
    while (fabs(travel) >= 48) {
        emit(travel > 0 ? 65 : 66);
        travel -= copysign(48,travel);
    }
    return YES;
}

#import "Actions.h"

@interface Window : NSPanel <NSTextFieldDelegate>
@end
@implementation Window
- (BOOL)canBecomeKeyWindow { return YES; }
- (void)controlTextDidChange:(NSNotification *)note { emit(note.object == actionsFilter ? 117 : 5); }
- (void)resignKeyWindow { [super resignKeyWindow]; if (self.visible) emit(4); }
- (void)sendEvent:(NSEvent *)e {
    if (e.type == NSEventTypeFlagsChanged) trackCommand(e.modifierFlags);
    if (actionsOpen()) { if (!actionsTook(e)) [super sendEvent:e]; return; }
    if (e.type == NSEventTypeScrollWheel && scrollList(e)) return;
    if (e.type == NSEventTypeKeyDown && ![(NSTextView *)input.currentEditor hasMarkedText]) {
        BOOL cmd = (e.modifierFlags & NSEventModifierFlagCommand) != 0;
        if (cmd) commandPress++;
        if (cmd && e.charactersIgnoringModifiers.integerValue >= 1 && e.charactersIgnoringModifiers.integerValue <= 8) {
            emit(99 + (int)e.charactersIgnoringModifiers.integerValue);
            return;
        }
        if (!(e.modifierFlags & (NSEventModifierFlagCommand|NSEventModifierFlagControl|NSEventModifierFlagOption|NSEventModifierFlagShift))) {
            NSTextView *editor = (NSTextView *)input.currentEditor;
            NSRange range = editor.selectedRange;
            NSString *text = editor.string ?: input.stringValue;
            BOOL end = !range.length && range.location == text.length;
            BOOL path = [text hasPrefix:@"/"] || [text hasPrefix:@"~/"] || IS(text,"~");
            if (end && e.keyCode == kVK_RightArrow) { emit(32); return; }
            if (path && !range.length && ((end && ([text hasSuffix:@"/"] || IS(text,"~"))) || range.location == 0)) {
                if (e.keyCode == kVK_LeftArrow || (end && e.keyCode == kVK_Delete)) { emit(33); return; }
            }
        }
        switch (e.keyCode) {
            case kVK_Escape: emit(28); return;
            case kVK_UpArrow: emit(6); return;
            case kVK_DownArrow: emit(7); return;
            case kVK_Return: case kVK_ANSI_KeypadEnter:
                if (cmd) emit(18);
                else if (e.modifierFlags & NSEventModifierFlagOption) emit(9);
                else if (e.modifierFlags & NSEventModifierFlagShift) emit(26);
                else emit(8);
                return;
            case kVK_Tab: emit((e.modifierFlags & NSEventModifierFlagShift) ? 22 : 10); return;
        }
        if (cmd) {
            NSText *editor = input.currentEditor;
            switch (e.keyCode) {
                case kVK_ANSI_Comma: emit(35); return;
                case kVK_ANSI_F: if (e.modifierFlags & NSEventModifierFlagShift) { emit(29); return; } break;
                case kVK_ANSI_K: emit(27); return;
                case kVK_ANSI_U: emit(76); return;
                case kVK_ANSI_N: emit(75); return;
                case kVK_ANSI_E: emit(80); return;
                case kVK_Delete: if ([surface viewWithTag:81]) { emit(81); return; } break; // Elsewhere it clears the search.
                case kVK_ANSI_Y: emit(24); return;
                case kVK_ANSI_R: emit(18); return;
                case kVK_ANSI_A: [editor selectAll:nil]; return;
                case kVK_ANSI_C:
                    if (e.modifierFlags & NSEventModifierFlagShift) emit(25);
                    else if (editor.selectedRange.length) [editor copy:nil];
                    else emit(74);
                    return;
                case kVK_ANSI_X: [editor cut:nil]; return;
                case kVK_ANSI_V: [editor paste:nil]; return;
            }
        }
    }
    [super sendEvent:e];
}
- (void)action:(NSControl *)sender { flame_deliver(sender.tag,1); }
@end

static void setup(void) {
    controls = [NSMutableDictionary new];
    unused = [NSMutableSet new];
    logo = flame_mark();
    NSRect frame = NSMakeRect(0,0,720,508);
    panel = [[Window alloc] initWithContentRect:frame styleMask:NSWindowStyleMaskBorderless|NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO];
    panel.title = @"Flame";
    panel.opaque = NO; panel.backgroundColor = NSColor.clearColor; panel.hasShadow = YES;
    panel.animationBehavior = NSWindowAnimationBehaviorNone;
    panel.hidesOnDeactivate = NO;
    panel.level = NSFloatingWindowLevel;
    panel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenAuxiliary;
    panel.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    Canvas *body = [[Canvas alloc] initWithFrame:frame];
    body.wantsLayer = YES;
    body.layer.backgroundColor = coal().CGColor;
    body.layer.cornerRadius = 20;
    body.layer.cornerCurve = kCACornerCurveContinuous;
    body.layer.masksToBounds = YES;
    body.layer.borderWidth = 1;
    body.layer.borderColor = [cream() colorWithAlphaComponent:.16].CGColor;
    panel.contentView = body;
    surface = [[Canvas alloc] initWithFrame:frame];
    surface.wantsLayer = YES;
    [body addSubview:surface];
    input = [[NSTextField alloc] initWithFrame:NSMakeRect(68,24,466,32)];
    input.drawsBackground = NO; input.bordered = NO; input.focusRingType = NSFocusRingTypeNone;
    input.textColor = cream(); input.usesSingleLineMode = YES; input.cell.wraps = NO; input.cell.scrollable = YES;
    input.delegate = (Window *)panel;
    [body addSubview:input];
}

void mac_show(void) {
    if (!panel.visible) {
        target = NSWorkspace.sharedWorkspace.frontmostApplication;
        NSScreen *screen = NSScreen.mainScreen;
        for (NSScreen *s in NSScreen.screens) if (NSPointInRect(NSEvent.mouseLocation,s.frame)) screen = s;
        NSRect f = screen.visibleFrame;
        NSSize size = panel.frame.size;
        [panel setFrameOrigin:NSMakePoint(round(NSMidX(f)-size.width/2),round(NSMinY(f)+(f.size.height-size.height)*.64))];
        highContrast = NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast;
        forgetCommand();
    }
    if (requestedQuery || !panel.visible) input.stringValue = requestedQuery ?: @"";
    requestedQuery = nil;
    [panel makeKeyAndOrderFront:nil];
    [panel makeFirstResponder:input];
    NSTextView *editor = (NSTextView *)input.currentEditor;
    editor.insertionPointColor = caretRed();
    editor.selectedRange = NSMakeRange(input.stringValue.length,0);
}

static NSString *fold(NSString *s);

void mac_hide(void) {
    [panel orderOut:nil];
    input.stringValue = @"";
    forgetFrame();
    forgetCommand();
    if (NSApp.active && target && !target.terminated) [target activateWithOptions:0];
}

void mac_start(bool background) {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    boardVersion = NSPasteboard.generalPasteboard.changeCount;
    BOOL paused = [NSUserDefaults.standardUserDefaults boolForKey:@"clipboardPaused"];
    accent = blood();
    icons = [NSCache new]; icons.countLimit = 256;
    setup();
    NSMenu *menu = [NSMenu new];
    for (NSArray *entry in @[
        @[@"Search",@1,@"magnifyingglass",@""], @[@"Clipboard",@2,@"doc.on.clipboard",@""], @[@"Snippets",@3,@"text.quote",@""], @[@"Emoji",@82,@"face.smiling",@""], @[],
        @[@"Clipboard history",@69,@"exclamationmark.triangle",@""],
        @[paused ? @"Resume Clipboard History" : @"Pause Clipboard History",@16,paused ? @"play" : @"pause",@""], @[@"Clear Clipboard History",@15,@"trash",@""], @[],
        @[@"Search folders",@30,@"exclamationmark.triangle",@""], @[@"Add Search Folder…",@29,@"folder.badge.plus",@""], @[@"Refresh Index",@31,@"arrow.clockwise",@""], @[],
        @[@"Settings…",@35,@"gearshape",@","], @[@"Quit Flame",@0,@"power",@"q"]]) {
        if (!entry.count) { [menu addItem:NSMenuItem.separatorItem]; continue; }
        NSMenuItem *item = [menu addItemWithTitle:entry[0] action:@selector(action:) keyEquivalent:entry[3]];
        item.target = panel;
        item.tag = [entry[1] integerValue];
        item.image = [NSImage imageWithSystemSymbolName:entry[2] accessibilityDescription:nil];
        item.hidden = item.tag == 30 || item.tag == 69;
        if (item.tag == 69) item.action = NULL;
    }
    status = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
    NSImage *symbol = flame_mark(); symbol.size = NSMakeSize(20,20); symbol.template = NO;
    status.button.image = symbol;
    status.button.accessibilityLabel = @"Flame";
    status.button.toolTip = @"Flame";
    status.menu = menu;
    [NSDistributedNotificationCenter.defaultCenter addObserverForName:@"local.chirag.Flame.Show" object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) {
        if (![n.object isKindOfClass:NSString.class]) return;
        requestedQuery = n.object;
        emit(23);
    }];
    if (!background) [NSNotificationCenter.defaultCenter addObserverForName:NSApplicationDidFinishLaunchingNotification object:nil queue:nil usingBlock:^(NSNotification *n) {
        if (!openedAtLogin()) emit(59);
    }];
    [NSApp finishLaunching];
    [NSTimer scheduledTimerWithTimeInterval:0.35 repeats:YES block:^(NSTimer *timer){ emit(47); }];
    [NSTimer scheduledTimerWithTimeInterval:2 repeats:YES block:^(NSTimer *timer){ emit(13); }];
    [NSTimer scheduledTimerWithTimeInterval:300 repeats:YES block:^(NSTimer *timer){ emit(171); }];
    emit(13);
}

uint64_t mac_count(SLICE(f)) { return [input.stringValue lengthOfBytesUsingEncoding:NSUTF8StringEncoding]; }

static NSString *fold(NSString *s) {
    return [s stringByFoldingWithOptions:NSCaseInsensitiveSearch|NSDiacriticInsensitiveSearch|NSWidthInsensitiveSearch locale:NSLocale.currentLocale];
}

uint64_t mac_read(SLICE(f),uint64_t index,uint8_t *out,size_t cap) {
    NSString *key = STR(f), *s = @"";
    if (IS(key,"pressed")) s = pressedKeys;
    else if (IS(key,"filter")) s = fold(actionsFilter.stringValue);
    else if (IS(key,"query") || IS(key,"raw")) {
        s = [input.stringValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        if (IS(key,"query")) s = fold(s);
    }
    NSData *d = [s dataUsingEncoding:NSUTF8StringEncoding];
    if (d.length > cap || !d.length) return 0;
    memcpy(out,d.bytes,d.length);
    return d.length;
}

void mac_prepare(void) {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
    accent = blood();
    icons = [NSCache new];
    setup();
}

void mac_fill(SLICE(q)) {
    NSString *text = STR(q);
    input.stringValue = text;
    NSText *editor = input.currentEditor;
    if (editor) {
        editor.string = text;
        editor.selectedRange = NSMakeRange(text.length,0);
        [editor scrollRangeToVisible:editor.selectedRange];
    }
}

void mac_flush(void) {
    [panel.contentView layoutSubtreeIfNeeded];
    [panel.contentView displayIfNeeded];
    [CATransaction flush];
}

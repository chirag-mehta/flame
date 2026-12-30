#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>
#import <ServiceManagement/ServiceManagement.h>
#include <assert.h>

static int pasteEvents;
static pid_t pastePID;
static void captureInput(pid_t pid, CGEventRef event) {
    assert(pid == pastePID);
    assert(CGEventGetIntegerValueField(event, kCGKeyboardEventKeycode) == kVK_ANSI_V);
    assert(CGEventGetFlags(event) == kCGEventFlagMaskCommand);
    assert(CGEventGetType(event) == (pasteEvents ? kCGEventKeyUp : kCGEventKeyDown));
    pasteEvents++;
}

// What Flame sends to the app in front, as text: < is Delete, V is Command-V, ^ lets go of a letter, the rest are themselves.
static NSMutableString *sent;
static void record(CGEventRef event) {
    if (CGEventGetType(event) == kCGEventKeyUp && CGEventGetIntegerValueField(event,kCGKeyboardEventKeycode) == 0) { [sent appendString:@"^"]; return; }
    if (CGEventGetType(event) != kCGEventKeyDown) return;
    int64_t code = CGEventGetIntegerValueField(event,kCGKeyboardEventKeycode);
    if (code == kVK_Delete) { assert(!CGEventGetFlags(event)); [sent appendString:@"<"]; return; }
    if (code == kVK_ANSI_V && CGEventGetFlags(event) == kCGEventFlagMaskCommand) { [sent appendString:@"V"]; return; }
    UniChar chars[8];
    UniCharCount count = 0;
    CGEventKeyboardGetUnicodeString(event,8,&count,chars);
    [sent appendString:[NSString stringWithCharacters:chars length:count]];
}
static CGEventRef keyPressed(CGEventTapProxy proxy, CGEventType type, CGEventRef event, void *info);
static void capturePost(CGEventTapLocation place, CGEventRef event) {
    // Flame's message to its own tap comes back through it, as it does on a real Mac.
    if ((uint32_t)CGEventGetIntegerValueField(event,kCGEventSourceUserData) == 0x476F) assert(!keyPressed(NULL,kCGEventKeyUp,event,NULL));
    else record(event);
}
static pid_t testFront = 1;

// macOS's list of apps that open at login.
static SMAppServiceStatus testLogin = SMAppServiceStatusNotFound;
static BOOL loginBlocked;
@interface FakeService : NSObject
@property (class,readonly) FakeService *mainAppService;
@property (readonly) SMAppServiceStatus status;
@end
@implementation FakeService
+ (FakeService *)mainAppService { return [FakeService new]; }
- (SMAppServiceStatus)status { return testLogin; }
- (BOOL)registerAndReturnError:(NSError **)error { if (testLogin == SMAppServiceStatusEnabled) return NO; testLogin = loginBlocked ? SMAppServiceStatusRequiresApproval : SMAppServiceStatusEnabled; return !loginBlocked; }
- (BOOL)unregisterAndReturnError:(NSError **)error { testLogin = SMAppServiceStatusNotRegistered; return YES; }
+ (void)openSystemSettingsLoginItems {}
@end
static void captureTap(CGEventTapProxy proxy, CGEventRef event) { record(event); }

// A window that behaves like one on a real display. Its bottom edge can't leave the screen.
static CGRect fakeWindow;
static CGFloat fakeBottom, fakeStep;
static int fakeBusy, fakeSets; // While busy, changes land late and the app reports a timeout.
static BOOL faking;
static void changeFake(CFStringRef key, CGPoint point, CGSize size) {
    if (CFEqual(key,kAXPositionAttribute)) { fakeWindow.origin = point; return; }
    size.height = MIN(size.height,fakeBottom-fakeWindow.origin.y);
    if (fakeStep) size.height = floor(size.height/fakeStep)*fakeStep;
    fakeWindow.size = size;
}
static AXError fakeSet(AXUIElementRef el, CFStringRef key, CFTypeRef value) {
    if (!faking) return AXUIElementSetAttributeValue(el,key,value);
    fakeSets++;
    CGPoint point = CGPointZero;
    CGSize size = CGSizeZero;
    if (CFEqual(key,kAXPositionAttribute)) assert(AXValueGetValue(value,kAXValueCGPointType,&point));
    else assert(AXValueGetValue(value,kAXValueCGSizeType,&size));
    if (fakeBusy > 0) {
        fakeBusy--;
        if (CFEqual(key,kAXSizeAttribute)) changeFake(key,point,size);
        return kAXErrorCannotComplete;
    }
    changeFake(key,point,size);
    return kAXErrorSuccess;
}
static AXError fakeGet(AXUIElementRef el, CFStringRef key, CFTypeRef *value) {
    if (!faking) return AXUIElementCopyAttributeValue(el,key,value);
    if (CFEqual(key,kAXPositionAttribute)) *value = AXValueCreate(kAXValueCGPointType,&fakeWindow.origin);
    else *value = AXValueCreate(kAXValueCGSizeType,&fakeWindow.size);
    return kAXErrorSuccess;
}
static AXError fakeSettable(AXUIElementRef el, CFStringRef key, Boolean *yes) {
    if (!faking) return AXUIElementIsAttributeSettable(el,key,yes);
    *yes = true;
    return kAXErrorSuccess;
}

#import <Security/Security.h>
static SecKeyRef keychainKey; // Stands in for the one early builds left in the login Keychain.
static BOOL approves;
static int keychainLookups, keychainPrompts;
static OSStatus testLookup(CFDictionaryRef query, CFTypeRef *result) {
    keychainLookups++;
    if (!keychainKey) return errSecItemNotFound;
    BOOL wantsKey = [((__bridge NSDictionary *)query)[(__bridge id)kSecReturnRef] boolValue];
    *result = wantsKey ? CFRetain(keychainKey) : CFBridgingRetain(@{});
    return errSecSuccess;
}
static CFDataRef testExport(SecKeyRef key, CFErrorRef *error) {
    if (key == keychainKey) {
        keychainPrompts++;
        if (!approves) return NULL;
    }
    return SecKeyCopyExternalRepresentation(key,error);
}
#define SecItemCopyMatching testLookup
#define SecKeyCopyExternalRepresentation testExport
// Tests never touch the real clipboard.
@interface NSPasteboard (Flame)
@property (class,readonly) NSPasteboard *testPasteboard;
@end
@implementation NSPasteboard (Flame)
+ (NSPasteboard *)testPasteboard {
    static NSPasteboard *board;
    return board ?: (board = [NSPasteboard pasteboardWithUniqueName]);
}
@end
#define generalPasteboard testPasteboard
#define CGEventPostToPid captureInput
#define CGEventPost capturePost
#define AXIsProcessTrusted() true
#define SMAppService FakeService
#define GetProcessPID(serial,pid) (*(pid) = testFront)
#define CGEventTapPostEvent captureTap
#define AXUIElementSetAttributeValue fakeSet
#define AXUIElementCopyAttributeValue fakeGet
#define AXUIElementIsAttributeSettable fakeSettable
#import "../Mac/Bridge.m"
#undef CGEventPostToPid
#undef CGEventPost
#undef AXIsProcessTrusted
#undef SMAppService
#undef GetProcessPID
#undef CGEventTapPostEvent
#undef AXUIElementSetAttributeValue
#undef AXUIElementCopyAttributeValue
#undef AXUIElementIsAttributeSettable
#undef SecItemCopyMatching
#undef SecKeyCopyExternalRepresentation

// Stands in for typing.blood, which has its own tests: "!" completes the second trigger.
uint64_t flame_typed(Typing *line, uint64_t key, uint64_t flags, SLICE(chars), SLICE(triggers)) {
    line->erase = 4;
    return charsLen == 1 && chars[0] == '!' ? 2 : 0;
}

#import "history.m"

static void verifyCopy(void) {
    NSPasteboard *pb = [NSPasteboard pasteboardWithUniqueName];
    NSPasteboardItem *a = [NSPasteboardItem new], *b = [NSPasteboardItem new];
    [a setString:@"Flame" forType:NSPasteboardTypeString];
    [a setString:@"{\\rtf1\\ansi\\b Flame}" forType:NSPasteboardTypeRTF];
    [a setString:@"<strong>Flame</strong>" forType:NSPasteboardTypeHTML];
    NSData *png = [[[NSBitmapImageRep alloc] initWithData:flameMark().TIFFRepresentation] representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    [b setData:png forType:NSPasteboardTypePNG];
    assert(([pb writeObjects:@[a,b]]));
    NSDictionary *saved = snapshot(pb);
    verifyHistory(saved);
    assert(restore(pb,saved));
    assert([snapshot(pb)[@"items"] isEqual:saved[@"items"]]);
    assert([[pb.pasteboardItems.lastObject dataForType:NSPasteboardTypePNG] isEqual:png]);
    [pb clearContents];
    [pb setString:@"excluded" forType:@"org.nspasteboard.ConcealedType"];
    assert(!snapshot(pb));
    [pb releaseGlobally];
    puts("Private pasteboard: plain, HTML, RTF, PNG, multi-item and concealed checks passed");
}

static void verifyDrawing(void) {
    icons = [NSCache new];
    clips = [NSMutableDictionary new];
    clips[@1] = @{@"image":flameMark().TIFFRepresentation, @"kind":@"Image"};
    assert(!thumbnail(1));
    double start=CACurrentMediaTime();
    while (![icons objectForKey:thumbKey(1)] && CACurrentMediaTime()-start < 4) {
        [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.01]];
    }
    NSImage *icon = [icons objectForKey:thumbKey(1)];
    assert(icon && icon.size.width <= 32 && icon.size.height <= 32);
    mac_discard(1);
    assert(![icons objectForKey:thumbKey(1)]);
    assert(!clips[@1]);
    NSString *trail = @"Work  ›  /North/  ›  build";
    NSAttributedString *shown = inked(trail,@"trail quiet",13);
    assert([shown.string isEqual:@"Work  ›  North  ›  build"]);
    NSRange name = [shown.string rangeOfString:@"North"];
    assert(![[shown attributesAtIndex:0 effectiveRange:nil] isEqual:[shown attributesAtIndex:name.location effectiveRange:nil]]);
    puts("Drawing: duplicate path emphasis and thumbnail lifetime passed");
}

static void key(NSWindow *window, unsigned short code, NSEventModifierFlags flags) {
    [window sendEvent:[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:flags
        timestamp:0 windowNumber:window.windowNumber context:nil characters:@"\r" charactersIgnoringModifiers:@"\r"
        isARepeat:NO keyCode:code]];
}

// Answers the "Delete …?" question with one key. Settings stays off screen and invisible.
static bool confirmWith(unichar key, unsigned short code) {
    double started = CACurrentMediaTime();
    [NSRunLoop.currentRunLoop addTimer:[NSTimer timerWithTimeInterval:.2 repeats:YES block:^(NSTimer *timer) {
        assert(CACurrentMediaTime()-started < 5); // Fail instead of waiting forever for an answer.
        if (!prefs.attachedSheet) return;
        if (key != '\r' || prefs.attachedSheet.defaultButtonCell) [timer invalidate];
        NSString *text = [NSString stringWithCharacters:&key length:1];
        [prefs.attachedSheet sendEvent:[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:0 timestamp:0
            windowNumber:prefs.attachedSheet.windowNumber context:nil characters:text charactersIgnoringModifiers:text isARepeat:NO keyCode:code]];
    }] forMode:NSRunLoopCommonModes];
    prefs.alphaValue = 0;
    [prefs setFrameOrigin:NSMakePoint(-9000,-9000)];
    bool yes = mac_confirm((uint8_t *)"Delete?",7,(uint8_t *)"",0,(uint8_t *)"Delete",6);
    assert(!prefs.attachedSheet);
    [prefs orderOut:nil];
    prefs.alphaValue = 1;
    return yes;
}

static void verifyKeyboard(void) {
    for (NSNumber *code in @[@(kVK_Return), @(kVK_ANSI_KeypadEnter)]) {
        key(panel, code.intValue, 0);
        key(panel, code.intValue, NSEventModifierFlagCommand);
        key(panel, code.intValue, NSEventModifierFlagOption);
        key(panel, code.intValue, NSEventModifierFlagShift);
    }
    key(panel, kVK_ANSI_C, NSEventModifierFlagCommand);
    key(panel, kVK_Escape, 0);
    assert(([events isEqual:@[@8,@18,@9,@26,@8,@18,@9,@26,@74,@28]]));
    [events removeAllObjects];
    key(panel, kVK_Delete, NSEventModifierFlagCommand);
    key(panel, kVK_ANSI_E, NSEventModifierFlagCommand);
    assert([events isEqual:@[@80]]); // Command-Delete belongs to the search field unless a snippet is selected.
    mac_hint(81,(uint8_t *)"Delete",6,(uint8_t *)"",0,24,475,(uint8_t *)"left",4);
    key(panel, kVK_Delete, NSEventModifierFlagCommand);
    assert(([events isEqual:@[@80,@81]]));
    [events removeAllObjects];
    mac_preferences(37,false);
    listWidget(@"[{\"key\":\":one\",\"text\":\"First\"},{\"key\":\":two\",\"text\":\"Second\"}]",NSMakeRect(32,96,616,334));
    assert(prefs.matches.count == 2 && prefs.cursor == 0);
    [prefs selectMatch:-1];
    assert(prefs.cursor == 1);
    [prefs handle:prefs.matches[prefs.cursor]];
    assert([pickedSnippet isEqual:@":two"] && [events.lastObject intValue] == 52);
    key(prefs,kVK_Delete,NSEventModifierFlagCommand);
    assert([pickedSnippet isEqual:@":two"] && [events.lastObject intValue] == 51);
    NSButton *trash = nil;
    for (NSView *view in prefs.matches[0].superview.subviews) if ([view isKindOfClass:NSButton.class] && view.tag == 51 && IS(view.identifier,":one")) trash = (NSButton *)view;
    [prefs handle:trash];
    assert([pickedSnippet isEqual:@":one"] && [events.lastObject intValue] == 51);
    assert(confirmWith('\r',kVK_Return) && !confirmWith(27,kVK_Escape));
    prefs.filter.stringValue = @"First";
    [prefs filterList:nil];
    assert(prefs.matches.count == 1 && prefs.cursor == 0);
    [events removeAllObjects];
    key(prefs,kVK_ANSI_3,NSEventModifierFlagCommand);
    assert([events.lastObject intValue] == 38);
    [events removeAllObjects];
    puts("Keyboard: Return and keypad, Finder, web, plain text, copy, Escape and snippet navigation passed");
}

static void pump(double seconds) { [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:seconds]]; }

static BOOL sendKey(NSString *text, int64_t owner, BOOL down) {
    UniChar chars[8];
    [text getCharacters:chars range:NSMakeRange(0,text.length)];
    CGEventRef event = CGEventCreateKeyboardEvent(NULL,0,down);
    CGEventKeyboardSetUnicodeString(event,text.length,chars);
    CGEventSetIntegerValueField(event,kCGEventSourceUserData,owner);
    BOOL passed = keyPressed(NULL,down ? kCGEventKeyDown : kCGEventKeyUp,event,NULL) != NULL;
    CFRelease(event);
    return passed;
}
static BOOL typeKey(NSString *text) { return sendKey(text,0,YES); }

static void verifySnippets(void) {
    sent = [NSMutableString new];
    setSnippets(@"[{\"key\":\":one\",\"text\":\"First\"},{\"key\":\":sig!\",\"text\":\"Thanks,\\nSam\"}]");
    assert(typeKey(@"a") && !sent.length && keysSeen==1);
    assert(sendKey(@"!",ownEvent,YES) && !held && keysSeen==1);
    typingInFlame = YES;
    assert(typeKey(@"!") && !held);
    typingInFlame = NO;
    NSPasteboard *pb = board();
    boardVersion = pb.changeCount;
    // Nothing is deleted until the text is ready. Keys pressed meanwhile, and their releases, follow it in order.
    assert(!typeKey(@"!") && !sent.length);
    assert(!typeKey(@"o") && !sendKey(@"o",0,NO) && !typeKey(@"k") && !sent.length);
    pump(.05);
    assert([sent isEqual:@"<<<<Vo^k"] && !held && snippetsPasted==1 && boardVersion==pb.changeCount);
    assert(sendKey(@"k",0,NO));
    // A second snippet waits for the app to paste the first.
    [sent setString:@""];
    // A third trigger, typed while the second still waits, is noticed too.
    assert(!typeKey(@"!") && !typeKey(@"o") && !typeKey(@"!") && !typeKey(@"k"));
    pump(.05);
    assert(!sent.length && held);
    assert([[pb stringForType:NSPasteboardTypeString] isEqual:@"Thanks,\nSam"]);
    pump(.05);
    assert(!sent.length && held);
    pump(.6);
    assert([sent isEqual:@"<<<<Vo"] && held);
    [sent setString:@""];
    [pb stringForType:NSPasteboardTypeString];
    pump(.7);
    assert([sent isEqual:@"<<<<Vk"] && snippetsPasted==3);
    assert(!held);
    [pb stringForType:NSPasteboardTypeString];
    pump(.8);
    assert(!loan && !pb.pasteboardItems.count);
    // If Flame is stuck for a second, or you click elsewhere, the trigger stays as typed and nothing is pasted later.
    [sent setString:@""];
    assert(!typeKey(@"!") && !typeKey(@"o"));
    heldSince -= 2;
    assert(typeKey(@"x") && [sent isEqual:@"!o"] && !held);
    CGEventRef click = CGEventCreateMouseEvent(NULL,kCGEventLeftMouseDown,CGPointZero,kCGMouseButtonLeft);
    assert(!typeKey(@"!") && keyPressed(NULL,kCGEventLeftMouseDown,click,NULL) && [sent isEqual:@"!o!"]);
    CFRelease(click);
    pump(.1);
    assert([sent isEqual:@"!o!"] && !loan && snippetsSkipped==2 && snippetsPasted==3);
    // The same happens with no further typing.
    [sent setString:@""];
    assert(!typeKey(@"!"));
    usleep(1200000);
    assert([sent isEqual:@"!"] && !held);
    pump(.1);
    assert([sent isEqual:@"!"] && !loan && snippetsSkipped==3);
    // If another app comes forward, neither the snippet nor later letters go to it. A release for a key it saw does.
    [sent setString:@""];
    assert(!typeKey(@"!") && !typeKey(@"o"));
    testFront = 2;
    pump(.1);
    assert(!sent.length && !held && !loan && snippetsSkipped==4);
    assert(!sendKey(@"o",0,NO) && typeKey(@"a") && sendKey(@"a",0,NO));
    // Letters typed in the new app go straight there, and never complete a trigger started in the last one.
    assert(!typeKey(@"!"));
    testFront = 1;
    typingLine.len = 3;
    assert(typeKey(@"b") && !held && !typingLine.len && !sent.length);
    pump(.1);
    assert(!sent.length && !loan && snippetsSkipped==5);
    // A slow clipboard can't bring back an expansion that has run out of time.
    assert(!typeKey(@"!"));
    heldSince -= 2;
    pump(.1);
    assert([sent isEqual:@"!"] && !loan && snippetsSkipped==6);
    // Quitting gives the clipboard back at once.
    [pb clearContents];
    [pb setString:@"Mine" forType:NSPasteboardTypeString];
    boardVersion = pb.changeCount;
    assert(!typeKey(@"!"));
    pump(.1);
    assert(loan && ![[pb stringForType:NSPasteboardTypeString] isEqual:@"Mine"]);
    mac_unwatch();
    assert(!loan && [[pb stringForType:NSPasteboardTypeString] isEqual:@"Mine"]);
    snippetsPasted = snippetsSkipped = 0;
    [pb clearContents];
    boardVersion = pb.changeCount;

    NSPasteboardItem *copied = [NSPasteboardItem new];
    [copied setString:@"Mine" forType:NSPasteboardTypeString];
    [copied setString:@"<b>Mine</b>" forType:NSPasteboardTypeHTML];
    [copied setString:@"" forType:@"org.nspasteboard.ConcealedType"];
    [pb clearContents];
    assert([pb writeObjects:@[copied]]);
    assert(lendClipboard(pb,@"One") && lendClipboard(pb,@"Thanks,\nSam"));
    assert(!snapshot(pb) && [pb.types containsObject:@"org.nspasteboard.TransientType"]);
    pump(.8);
    assert(loan && !loan.read);
    assert([[pb stringForType:NSPasteboardTypeString] isEqual:@"Thanks,\nSam"]);
    pump(.8);
    assert(!loan && [[pb stringForType:NSPasteboardTypeString] isEqual:@"Mine"]);
    assert([[pb stringForType:NSPasteboardTypeHTML] isEqual:@"<b>Mine</b>"] && [pb.types containsObject:@"org.nspasteboard.ConcealedType"]);
    lendClipboard(pb,@"One");
    [pb clearContents];
    [pb setString:@"Copied meanwhile" forType:NSPasteboardTypeString];
    loan.read = YES;
    pump(.8);
    assert(!loan && [[pb stringForType:NSPasteboardTypeString] isEqual:@"Copied meanwhile"]);
    // An unread snippet that was copied over doesn't hold up the next one.
    [sent setString:@""];
    assert(lendClipboard(pb,@"One"));
    [pb clearContents];
    [pb setString:@"Newer" forType:NSPasteboardTypeString];
    boardVersion = pb.changeCount;
    assert(!typeKey(@"!"));
    pump(.1);
    assert([sent isEqual:@"<<<<V"] && [[pb stringForType:NSPasteboardTypeString] isEqual:@"Thanks,\nSam"]);
    pump(.8);
    assert(!loan && [[pb stringForType:NSPasteboardTypeString] isEqual:@"Newer"]);
    snippetsPasted = 0;
    [pb clearContents];
    puts("Snippets: last key kept back, typing stays in order, clipboard returned only after the app reads the text");
}

static void verifyMaximize(void) {
    id window = CFBridgingRelease(AXUIElementCreateApplication(getpid()));
    faking = YES;
    CGRect area = CGRectMake(-1920,25,1920,1055);
    fakeBottom = CGRectGetMaxY(area);
    for (int busy=0; busy<=15; busy+=3) {
        fakeWindow = CGRectMake(-1500,600,700,400);
        fakeBusy = busy;
        fitting++;
        assert(fitWindow(window,area,area,CGRectNull,CACurrentMediaTime()));
        if (busy) assert(!CGRectEqualToRect(fakeWindow,area));
        pump(.5);
        assert(CGRectEqualToRect(fakeWindow,area));
    }
    // A terminal can only be a whole number of rows tall. It should stay at the top and stop trying.
    fakeStep = 17;
    fakeSets = 0;
    fitWindow(window,area,area,CGRectNull,CACurrentMediaTime());
    pump(.6);
    assert(CGPointEqualToPoint(fakeWindow.origin,area.origin) && fakeWindow.size.height==1054 && fakeSets<=30);
    CGRect lower = CGRectMake(-1920,552,1920,528);
    fitWindow(window,lower,area,CGRectNull,CACurrentMediaTime());
    pump(.6);
    assert(CGRectGetMaxY(fakeWindow)==CGRectGetMaxY(area));
    faking = NO;
    puts("Maximize: full height from a low window, from an app that answers late, and in whole rows for terminals");
}

static void verifyPaste(void) {
    NSPasteboard *pb = [NSPasteboard pasteboardWithUniqueName];
    [pb setString:@"Sample" forType:NSPasteboardTypeString];
    NSRunningApplication *destination = NSWorkspace.sharedWorkspace.frontmostApplication;
    pastePID = destination.processIdentifier;
    assert(destination.active);
    pasteWhenReady(destination,pb,pb.changeCount,1);
    [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.06]];
    assert(pasteEvents == 2);
    pasteWhenReady(destination,pb,pb.changeCount,1);
    [pb clearContents];
    pasteWhenReady(NSRunningApplication.currentApplication,pb,pb.changeCount,1);
    [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.06]];
    assert(pasteEvents == 2);
    [pb releaseGlobally];
    puts("Paste: captured Command-V for original app only, cancelled after focus or clipboard change");
}

static uint64_t countOf(const char *key) { return mac_count((uint8_t *)key,strlen(key)); }
static bool login(const char *value) { return mac_run((uint8_t *)"Open at Login",13,(uint8_t *)value,strlen(value),0); }
static void verifyLogin(void) {
    [NSUserDefaults.standardUserDefaults removeObjectForKey:loginDecided];
    assert(countOf("loginSettled") && !countOf("login")); // This test runs from a build folder.
    assert(login("on") && countOf("login")==1 && [NSUserDefaults.standardUserDefaults boolForKey:loginDecided]);
    [NSUserDefaults.standardUserDefaults removeObjectForKey:loginDecided]; // Already on, but not through this setting.
    assert(login("on") && [NSUserDefaults.standardUserDefaults boolForKey:loginDecided]);
    assert(login("off") && !countOf("login"));
    loginBlocked = YES;
    assert(!login("on") && countOf("login")==2);
    loginBlocked = NO;
    [NSUserDefaults.standardUserDefaults removeObjectForKey:loginDecided];
    assert(!openedAtLogin());
    puts("Login: on, off, blocked in System Settings, and never from a build folder");
}

static void verifySnapping(void) {
    CGRect area = CGRectMake(-1500,-400,1500,960);
    assert(edgeAction(CGPointMake(-1499,20),area)==0);
    assert(edgeAction(CGPointMake(-5,20),area)==1);
    assert(edgeAction(CGPointMake(-1200,-400),area)==8);
    assert(edgeAction(CGPointMake(-1499,-380),area)==4);
    assert(edgeAction(CGPointMake(-40,559),area)==7);
    assert(edgeAction(CGPointMake(-700,30),area)==-1);
    assert(CGRectEqualToRect(screenRect(screenRect(area)),area));
    puts("Snapping: edges, corners and displays with negative origins passed");
}

static void verifyPreferences(void) {
    assert([bindingName(defaultBinding(0)) isEqual:@"⌘Space"]);
    assert([bindingName(defaultBinding(1)) isEqual:@"⌥⌘C"]);
    assert([bindingName(temporaryBinding(0)) isEqual:@"⌃⌥Space"]);
    assert([bindingName(temporaryBinding(1)) isEqual:@"⌃⌥V"]);
    assert([NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:spotlightShortcutsURL()]);
    NSMutableDictionary *spotlight = [@{(__bridge id)kHISymbolicHotKeyCode:@(kVK_Space),
        (__bridge id)kHISymbolicHotKeyModifiers:@(cmdKey), (__bridge id)kHISymbolicHotKeyEnabled:@YES} mutableCopy];
    assert(systemUsesSpace(@[spotlight]));
    spotlight[(__bridge id)kHISymbolicHotKeyEnabled] = @NO;
    assert(!systemUsesSpace(@[spotlight]));
    spotlight[(__bridge id)kHISymbolicHotKeyEnabled] = @YES;
    spotlight[(__bridge id)kHISymbolicHotKeyModifiers] = @(optionKey|cmdKey);
    assert(!systemUsesSpace(@[spotlight]));
    for (int i=0;i<2;i++) assert([NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:privacyPane(i)]);
    NSEvent *comma = [NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:NSEventModifierFlagCommand timestamp:0 windowNumber:panel.windowNumber context:nil characters:@"," charactersIgnoringModifiers:@"," isARepeat:NO keyCode:kVK_ANSI_Comma];
    [panel sendEvent:comma];
    assert([events.lastObject intValue] == 35);
    [events removeAllObjects];
    verifyKeyboard();
    verifyPaste();
    mac_preferences(37,true);
    NSString *sample = [@"sample🌻" stringByPaddingToLength:16000 withString:@"x" startingAtIndex:0];
    mac_widget((uint8_t *)"text",4,0,(uint8_t *)sample.UTF8String,strlen(sample.UTF8String),0,0,460,130);
    size_t n = mac_count((uint8_t *)"replacement",11);
    assert(n == strlen(sample.UTF8String));
    NSMutableData *data = [NSMutableData dataWithLength:n];
    assert(mac_read((uint8_t *)"replacement",11,0,data.mutableBytes,n)==n);
    assert(!memcmp(data.bytes,sample.UTF8String,n));
    puts("Preferences: default shortcuts, Command-comma, privacy URL handlers and long Unicode text passed");
}

static void verifySearch(void) {
    NSDictionary *item = @{NSMetadataItemFSNameKey: @"Assets"};
    assert([filenameQuery(@[@"studio", @"assets"], YES) evaluateWithObject:item]);
    assert([filenameQuery(@[@"assets", @"studio"], YES) evaluateWithObject:item]);
    NSDictionary *compound = @{NSMetadataItemFSNameKey: @"studio-site-assets"};
    assert(![filenameQuery(@[@"assets"], YES) evaluateWithObject:compound]);
    assert([filenameQuery(@[@"assets"], NO) evaluateWithObject:compound]);
    assert(!included(@"/code/node_modules/pkg/assets"));
    assert(!included(@"/code/.cache/assets"));
    NSString *documents = [NSHomeDirectory() stringByAppendingString:@"/Documents/Studio"];
    assert(protectedLocation(documents));
    assert(protectedLocation([NSHomeDirectory() stringByAppendingString:@"/Downloads/Notes.txt"]));
    assert(protectedLocation([NSHomeDirectory() stringByAppendingString:@"/Desktop/Folder"]));
    assert(!protectedLocation([NSHomeDirectory() stringByAppendingString:@"/Documents-old/File.pdf"]));
    NSTask *background = [NSTask new], *refresh = [NSTask new];
    configureScan(background,NO,@[documents]);
    configureScan(refresh,YES,@[]);
    assert([background.arguments.firstObject isEqual:@"--background-index"]);
    assert([background.environment[@"FLAME_PICKED_ROOTS"] isEqual:documents]);
    assert([refresh.arguments.firstObject isEqual:@"index"]);
    warmKinds = @{documents:metadataKind(@"public.folder")};
    NSString *kind = [@"kind " stringByAppendingString:documents];
    assert(mac_count((const uint8_t *)kind.UTF8String,strlen(kind.UTF8String))==2);
    warmKinds = nil;
    puts("Background folders: protected paths, picker scope, explicit refresh and metadata-only directory lookup passed");
    catalog();
    double boot = CACurrentMediaTime();
    while (!apps && CACurrentMediaTime()-boot < 8) [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.005]];
    printf("Apps %lu loaded in %.1fms\n", apps.count,(CACurrentMediaTime()-boot)*1000);
    for (NSString *candidate in @[@"ChatGPT",@"Cursor",@"Safari"]) {
        NSString *path = [NSString stringWithFormat:@"/Applications/%@.app",candidate];
        if (![NSFileManager.defaultManager fileExistsAtPath:path]) continue;
        NSUInteger idx = [apps indexOfObject:path];
        uint8_t name[100] = {0};
        if (idx != NSNotFound) mac_read((const uint8_t *)"name",4,idx,name,99);
        printf("%s: %s, rank seed %lld\n", candidate.UTF8String, name, [baseline[path] longLongValue]);
    }
    double start = CACurrentMediaTime();
    warmIndex();
    while (!spotlightPaths && CACurrentMediaTime()-start < 30) [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.005]];
    printf("Warm index: %lu entries, %lu assets in %.2f seconds\n",warm.count,[warm filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"SELF ENDSWITH[cd] %@",@"/assets"]].count,CACurrentMediaTime()-start);
    assert(warm.count > 0);
    for (NSString *term in @[@"assets", @"saf", @"zzzz-flamenomatch-78787", @"assets", @"project assets", @"assets project", @"project public assets"]) {
        double t = CACurrentMediaTime();
        assert(mac_query((const uint8_t *)term.UTF8String,strlen(term.UTF8String)));
        while (lookup && CACurrentMediaTime()-t < 6) [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.005]];
        assert(!lookup);
        printf("%s: %.1f ms Spotlight + path sort, %lu results\n",term.UTF8String,(CACurrentMediaTime()-t)*1000,files.count);
    }
}

// With no name every part runs. test.sh runs them side by side, since most of the time goes on real waits.
int main(int argc, char **argv) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        events = [NSMutableArray new];
        accent = NSColor.redColor;
        NSString *only = argc > 1 ? @(argv[1]) : nil;
        BOOL (^wants)(NSString *) = ^(NSString *part) { return (BOOL)(!only || [only isEqual:part]); };
        if (wants(@"clipboard")) verifyCopy();
        setup();
        if (wants(@"settings")) { verifyPreferences(); verifyLogin(); }
        if (wants(@"snippets")) verifySnippets();
        if (wants(@"windows")) { verifyMaximize(); verifySnapping(); }
        if (wants(@"search")) { verifyDrawing(); verifySearch(); }
    }
}

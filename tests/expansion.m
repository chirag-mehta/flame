// Types made-up triggers into a real editor and expands them with Flame's own host code.
//   expansion native | web   opens its own window
// Never reads snippets or the clipboard, never presses plain Return, never prints editor text.
#import "../Mac/Bridge.m"
#import <WebKit/WebKit.h>

static NSString *visibleText(NSString *s) {
    for (NSString *hidden in @[@"\u200B",@"\uFEFF",@"\uFFFC"]) s = [s stringByReplacingOccurrencesOfString:hidden withString:@""];
    s = [s stringByReplacingOccurrencesOfString:@"\u00A0" withString:@" "];
    return [s stringByTrimmingCharactersInSet:NSCharacterSet.newlineCharacterSet];
}

static void spin(double seconds) {
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while (end.timeIntervalSinceNow > 0) @autoreleasepool {
        NSEvent *e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate dateWithTimeIntervalSinceNow:.004] inMode:NSDefaultRunLoopMode dequeue:YES];
        if (e) [NSApp sendEvent:e];
        if (events.count) return;
    }
}

// Runs as its own process so Flame's monitor treats these as somebody else's keys.
static int typist(pid_t pid, NSString *text, double gap) {
    for (NSUInteger i=0; i<text.length; i++) {
        [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.001]];
        if (NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier != pid || IsSecureEventInputEnabled()) return 3;
        unichar c = [text characterAtIndex:i];
        for (int down=1; down>=0; down--) {
            CGEventRef e = CGEventCreateKeyboardEvent(NULL,0,down);
            CGEventSetFlags(e,0);
            CGEventKeyboardSetUnicodeString(e,1,&c);
            CGEventPost(kCGHIDEventTap,e);
            CFRelease(e);
        }
        usleep(gap*1000000);
    }
    return 0;
}

static int window(BOOL web) {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,460,120) styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
    w.title = @"Flame • Expansion test";
    [w center];
    NSView *view;
    if (web) {
        WKWebView *page = [[WKWebView alloc] initWithFrame:w.contentView.bounds];
        [page loadHTMLString:@"<meta charset=utf-8><div id=t role=textbox aria-multiline=true contenteditable style='white-space:pre-wrap;padding:20px;font:16px system-ui'></div>" baseURL:nil];
        view = page;
    } else {
        NSTextView *text = [[NSTextView alloc] initWithFrame:w.contentView.bounds];
        text.richText = NO;
        view = text;
    }
    w.contentView = view;
    [NSApp finishLaunching];
    [NSApp activateIgnoringOtherApps:YES];
    [w makeKeyAndOrderFront:nil];
    [w makeFirstResponder:view];
    if (web) dispatch_after(dispatch_time(DISPATCH_TIME_NOW,900*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        [(WKWebView *)view evaluateJavaScript:@"t.focus()" completionHandler:nil];
    });
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,40*NSEC_PER_SEC),dispatch_get_main_queue(),^{ exit(0); });
    [NSApp run];
    return 0;
}

static NSTask *launch(NSArray *arguments) {
    NSTask *task = [NSTask new];
    task.executableURL = NSBundle.mainBundle.executableURL;
    task.arguments = arguments;
    return [task launchAndReturnError:nil] ? task : nil;
}

static NSString *content(id editor) {
    id value = attr((__bridge AXUIElementRef)editor,kAXValueAttribute);
    return [value isKindOfClass:NSString.class] ? visibleText(value) : nil;
}

static NSString *settled(id editor, NSString *expected) {
    NSString *now = nil;
    for (int i=0; i<40; i++) {
        spin(.05);
        now = content(editor);
        if ([now isEqual:expected]) break;
    }
    return now;
}

// Only deletes text this test put there.
static BOOL clear(pid_t pid, id editor, NSArray *known) {
    NSString *now = content(editor);
    if (!now.length) return now != nil;
    if (![known containsObject:now] || ![focusedEditor(pid) isEqual:editor]) return NO;
    CFRange position;
    if (!selectedRange((__bridge AXUIElementRef)editor,&position) || position.length || position.location < (CFIndex)now.length) return NO;
    typeReplacement(pid,[now lengthOfBytesUsingEncoding:NSUTF32LittleEndianStringEncoding]/4,@"",NO);
    return settled(editor,@"").length == 0;
}

static NSDictionary<NSString *,NSString *> *snippets;
static BOOL pass(pid_t pid, id editor, NSString *name, NSString *typed, NSString *expected, double gap) {
    __block double last = 0;
    id clock = [NSEvent addGlobalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^(NSEvent *e) { last = CACurrentMediaTime(); }];
    NSTask *keys = launch(@[@"type",[NSString stringWithFormat:@"%d",pid],typed,[NSString stringWithFormat:@"%f",gap]]);
    if (!keys) { [NSEvent removeMonitor:clock]; return NO; }
    double end = CACurrentMediaTime()+typed.length*(gap+.02)+2, matched = 0;
    int offers = 0, matches = 0;
    while (CACurrentMediaTime() < end) {
        spin(.02);
        if (!events.count) continue;
        int code = [events.firstObject intValue];
        [events removeObjectAtIndex:0];
        if (code != 14) continue;
        offers++;
        uint8_t out[512];
        size_t n = mac_read((const uint8_t *)"before",6,0,out,sizeof out);
        NSString *before = [[NSString alloc] initWithBytes:out length:n encoding:NSUTF8StringEncoding], *found = nil;
        for (NSString *key in snippets) if ([before hasSuffix:key]) found = key;
        if (found) { matches++; matched = CACurrentMediaTime(); }
        const char *key = (found ?: @"").UTF8String, *value = (found ? snippets[found] : @"").UTF8String;
        mac_replace((const uint8_t *)key,strlen(key),(const uint8_t *)value,strlen(value));
    }
    [NSEvent removeMonitor:clock];
    [events removeAllObjects];
    NSString *now = settled(editor,expected);
    BOOL ok = [now isEqual:expected];
    printf("%s: %s. typist=%d keys-seen=%d offers=%d matches=%d match-after=%.0fms length=%lu/%lu trigger-unchanged=%d\n",name.UTF8String,ok ? "PASS" : "FAIL",
        keys.running ? -1 : keys.terminationStatus,last > 0,offers,matches,matched > 0 ? (matched-last)*1000 : -1,now.length,expected.length,[now isEqual:typed]);
    return ok;
}

// Shows why selecting the trigger and reading it straight back is unreliable. Uses test text only.
static void describeSelection(id editor) {
    AXUIElementRef e = (__bridge AXUIElementRef)editor;
    CFRange original, now;
    if (!selectedRange(e,&original) || original.location < 2) return;
    CFRange want = {original.location-1,1};
    BOOL accepted = selectRange(e,want), immediate = selectedRange(e,&now) && now.location == want.location && now.length == 1;
    double start = CACurrentMediaTime(), seen = immediate ? 0 : -1;
    while (seen < 0 && CACurrentMediaTime()-start < 1) {
        usleep(2000);
        if (selectedRange(e,&now) && now.location == want.location && now.length == 1) seen = CACurrentMediaTime()-start;
    }
    printf("selection: accepted=%d visible-at-once=%d visible-after=%.0fms\n",accepted,immediate,seen < 0 ? -1 : seen*1000);
    selectRange(e,original);
    for (int i=0; i<100; i++) {
        if (selectedRange(e,&now) && now.location == original.location && !now.length) break;
        usleep(5000);
    }
}

static int finish(NSTask *owner, int code) {
    if (owner.running) [owner terminate];
    return code;
}

int main(int argc, char **argv) { @autoreleasepool {
    NSArray<NSString *> *args = NSProcessInfo.processInfo.arguments;
    if (argc == 5 && IS(args[1],"type")) {
        NSRunningApplication *app = [NSRunningApplication runningApplicationWithProcessIdentifier:args[2].intValue];
        if (![app.executableURL.path isEqual:NSBundle.mainBundle.executableURL.path]) return 2;
        return typist(args[2].intValue,args[3],args[4].doubleValue);
    }
    if (argc == 3 && IS(args[1],"window")) return window(IS(args[2],"web"));
    if (argc != 2 || ![@[@"native",@"web"] containsObject:args[1]]) { puts("expansion native | web"); return 2; }
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    [NSApp finishLaunching];
    events = [NSMutableArray new];
    printf("trusted=%d can-post=%d secure-input=%d\n",AXIsProcessTrusted(),CGPreflightPostEventAccess(),IsSecureEventInputEnabled());
    if (!AXIsProcessTrusted()) return 1;
    NSTask *owner = launch(@[@"window",args[1]]);
    if (!owner) return 1;
    pid_t pid = owner.processIdentifier;
    spin(2);
    if (NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier != pid) { puts("The editor is not in front. Nothing typed."); return finish(owner,1); }
    id editor = focusedEditor(pid);
    if (!editor) { wakeEditors(pid); spin(1); editor = focusedEditor(pid); }
    if (!editor) { puts("No focused editor reported. Nothing typed."); return finish(owner,1); }
    AXUIElementRef e = (__bridge AXUIElementRef)editor;
    pid_t elementPID = 0;
    CFRange position = {-1,-1};
    AXUIElementGetPid(e,&elementPID);
    BOOL hasRange = selectedRange(e,&position), area = [attr(e,kAXRoleAttribute) isEqual:(__bridge NSString *)kAXTextAreaRole];
    NSString *raw = attr(e,kAXValueAttribute);
    BOOL readable = [raw isKindOfClass:NSString.class];
    printf("text-area=%d element-in-app-process=%d has-range=%d caret=%ld direct-insert=%d raw-length=%ld\n",area,elementPID == pid,hasRange,position.location,insertsDirectly(e),readable ? (long)raw.length : -1);
    if (!area || !readable || raw.length > 1 || visibleText(raw).length) { puts("Not an empty text area. Nothing typed."); return finish(owner,1); }

    snippets = @{@":flamecheck":@"https://example.com/flame/check?one=1&two=2#three", @":flamebell":@"Café 👋 “ok”", @":flamerows":@"first\nsecond"};
    mac_watch((const uint8_t *)"kls",3);
    printf("monitor=%d\n",monitor != nil);
    NSMutableArray *cases = [@[
        @[@"Trigger alone",@":flamecheck",snippets[@":flamecheck"],@0.07],
        @[@"After text, typing on",@"hi :flamecheck and",[NSString stringWithFormat:@"hi %@ and",snippets[@":flamecheck"]],@0.03],
        @[@"Double letter, Unicode",@":flamebell",snippets[@":flamebell"],@0.05]
    ] mutableCopy];
    [cases addObject:@[@"Two rows",@":flamerows",snippets[@":flamerows"],@0.05]];
    int failures = 0;
    for (NSArray *item in cases) {
        if (!pass(pid,editor,item[0],item[1],item[2],[item[3] doubleValue])) failures++;
        if (item == cases.firstObject && [content(editor) isEqual:item[2]]) describeSelection(editor);
        if (!clear(pid,editor,@[item[1],item[2]])) {
            puts("Unexpected editor content, stopping.");
            return finish(owner,1);
        }
    }
    printf("%s, editor left empty=%d\n",failures ? "FAILED" : "ALL PASSED",content(editor).length == 0);
    return finish(owner,failures ? 1 : 0);
} }

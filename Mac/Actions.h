// The panel that Command K opens over the launcher. actions.blood fills it and decides what each key does.

@interface ActionsView : Canvas
@end
@implementation ActionsView
- (void)mouseMoved:(NSEvent *)event { // Only real movement counts, so a panel that opens under the pointer keeps its first row.
    NSView *hit = [panel.contentView hitTest:event.locationInWindow];
    if ([hit isKindOfClass:NSButton.class] && hit.tag >= 120 && hit.tag < 140) emit((int)hit.tag+20);
}
@end

static const CGFloat actionsWidth = 300;
static ActionsView *actionsView;
static NSView *actionsBox, *actionsSurface;
static NSMutableDictionary<NSString *,NSView *> *actionsControls;
static NSMutableSet<NSString *> *actionsUnused;
static NSTextField *actionsFilter;
static NSString *pressedKeys;
static NSRange searchSelection;

static BOOL actionsOpen(void) { return actionsView && !actionsView.hidden; }

static void typeInto(NSTextField *field, NSRange selection) {
    [panel makeFirstResponder:field];
    NSTextView *editor = (NSTextView *)field.currentEditor;
    editor.insertionPointColor = caretRed();
    editor.selectedRange = selection;
}

static void makeActions(void) {
    actionsControls = [NSMutableDictionary new];
    actionsUnused = [NSMutableSet new];
    actionsView = [[ActionsView alloc] initWithFrame:NSMakeRect(0,0,actionsWidth,100)];
    actionsView.wantsLayer = YES;
    actionsView.hidden = YES;
    actionsView.layer.shadowColor = NSColor.blackColor.CGColor;
    actionsView.layer.shadowOpacity = .7;
    actionsView.layer.shadowRadius = 26;
    actionsView.layer.shadowOffset = CGSizeZero;
    [actionsView addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect options:NSTrackingMouseMoved|NSTrackingActiveAlways|NSTrackingInVisibleRect owner:actionsView userInfo:nil]];
    actionsBox = [[Canvas alloc] initWithFrame:actionsView.bounds];
    actionsBox.wantsLayer = YES;
    actionsBox.layer.cornerRadius = popupRound;
    actionsBox.layer.masksToBounds = YES;
    actionsBox.autoresizingMask = NSViewWidthSizable|NSViewHeightSizable;
    [actionsView addSubview:actionsBox];
    Ground *ground = [Ground new];
    ground.top = rgb(47,39,36);
    ground.bottom = rgb(33,27,25);
    spread(ground,actionsBox);
    actionsSurface = [[Canvas alloc] initWithFrame:NSMakeRect(0,0,actionsWidth,508)];
    [actionsBox addSubview:actionsSurface];
    actionsFilter = [NSTextField new];
    actionsFilter.drawsBackground = NO; actionsFilter.bordered = NO; actionsFilter.focusRingType = NSFocusRingTypeNone;
    actionsFilter.textColor = cream(); actionsFilter.usesSingleLineMode = YES;
    actionsFilter.font = [NSFont systemFontOfSize:14];
    actionsFilter.placeholderAttributedString = [[NSAttributedString alloc] initWithString:@"Filter actions…" attributes:@{NSFontAttributeName:actionsFilter.font, NSForegroundColorAttributeName:ash()}];
    actionsFilter.accessibilityLabel = @"Filter actions";
    actionsFilter.delegate = (id<NSTextFieldDelegate>)panel;
    [actionsBox addSubview:actionsFilter];
    spread([Rim new],actionsBox);
    [panel.contentView addSubview:actionsView];
}

void mac_panel_begin(void) {
    if (!actionsView) makeActions();
    swapSurface(&actionsSurface,&actionsControls,&actionsUnused);
    [unused addObjectsFromArray:controls.allKeys];
}

// A height of zero closes the panel.
void mac_panel_end(uint64_t height) {
    if (!height) {
        if (!actionsOpen()) return;
        actionsView.hidden = YES;
        actionsFilter.stringValue = @"";
        typeInto(input,searchSelection);
        return;
    }
    dropUnused();
    swapSurface(&actionsSurface,&actionsControls,&actionsUnused);
    NSRect area = panel.contentView.bounds;
    actionsView.frame = NSMakeRect(NSWidth(area)-actionsWidth-10,NSHeight(area)-height-10,actionsWidth,height);
    CGPathRef edge = CGPathCreateWithRoundedRect(actionsView.bounds,popupRound,popupRound,NULL);
    actionsView.layer.shadowPath = edge;
    CGPathRelease(edge);
    actionsFilter.frame = NSMakeRect(16,height-30,actionsWidth-32,20);
    if (actionsOpen()) return;
    searchSelection = input.currentEditor ? input.currentEditor.selectedRange : NSMakeRange(input.stringValue.length,0);
    actionsFilter.stringValue = @"";
    actionsView.hidden = NO;
    typeInto(actionsFilter,NSMakeRange(0,0));
    unfold(actionsView.layer,actionsWidth-32,height,YES);
}

// Returns whether the panel used the event up. The caller hands the rest to AppKit, for typing in the filter.
static BOOL actionsTook(NSEvent *e) {
    if (e.type == NSEventTypeScrollWheel) return YES;
    if (e.type == NSEventTypeLeftMouseDown) {
        if (NSPointInRect([actionsView convertPoint:e.locationInWindow fromView:nil],actionsView.bounds)) return NO;
        emit(116);
        return YES;
    }
    NSText *editor = actionsFilter.currentEditor;
    if (e.type != NSEventTypeKeyDown || [(NSTextView *)editor hasMarkedText]) return NO;
    NSEventModifierFlags flags = e.modifierFlags;
    BOOL cmd = flags & NSEventModifierFlagCommand, shift = flags & NSEventModifierFlagShift, option = flags & NSEventModifierFlagOption;
    BOOL plain = !(flags & (NSEventModifierFlagCommand|NSEventModifierFlagControl|NSEventModifierFlagOption|NSEventModifierFlagShift));
    BOOL enter = e.keyCode == kVK_Return || e.keyCode == kVK_ANSI_KeypadEnter;
    if (plain && enter) { emit(119); return YES; }
    if (e.keyCode == kVK_Escape) { emit(28); return YES; }
    if (e.keyCode == kVK_Tab) { emit(shift ? 6 : 7); return YES; }
    if (plain && e.keyCode == kVK_UpArrow) { emit(6); return YES; }
    if (plain && e.keyCode == kVK_DownArrow) { emit(7); return YES; }
    if (cmd && !shift && !option) switch (e.keyCode) {
        case kVK_ANSI_K: emit(27); return YES;
        case kVK_ANSI_Comma: emit(35); return YES;
        case kVK_ANSI_A: [editor selectAll:nil]; return YES;
        case kVK_ANSI_V: [editor paste:nil]; return YES;
        case kVK_ANSI_X: [editor cut:nil]; return YES;
    }
    // With something typed, Command Delete clears it, as in any other field. It must not quit an app instead.
    if (e.keyCode == kVK_Delete && (actionsFilter.stringValue.length || e.isARepeat)) return NO;
    BOOL browse = plain && e.keyCode == kVK_RightArrow && !actionsFilter.stringValue.length;
    if (!cmd && !enter && !browse) return NO;
    NSMutableArray *keys = [NSMutableArray new];
    if (flags & NSEventModifierFlagControl) [keys addObject:@"⌃"];
    if (option) [keys addObject:@"⌥"];
    if (shift) [keys addObject:@"⇧"];
    if (cmd) [keys addObject:@"⌘"];
    [keys addObject:enter ? @"↵" : browse ? @"→" : e.keyCode == kVK_Delete ? @"⌫" : e.charactersIgnoringModifiers.uppercaseString ?: @""];
    pressedKeys = [keys componentsJoinedByString:@" "];
    emit(118);
    return YES;
}

static NSRunningApplication *runningApp(NSString *path) {
    NSString *real = path.stringByResolvingSymlinksInPath;
    for (NSRunningApplication *app in NSWorkspace.sharedWorkspace.runningApplications)
        if (app.processIdentifier != getpid() && [app.bundleURL.path.stringByResolvingSymlinksInPath isEqual:real]) return app;
    return nil;
}

// An app may stop to ask about unsaved work. Flame opens it again only once it is really gone, and forgets about it after a minute.
static void reopen(NSRunningApplication *app, NSURL *url, int attempts) {
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,200*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        if (!app.terminated) { if (attempts > 1) reopen(app,url,attempts-1); return; }
        [NSWorkspace.sharedWorkspace openApplicationAtURL:url configuration:[NSWorkspaceOpenConfiguration configuration] completionHandler:nil];
    });
}

static bool tellApp(NSString *action, NSString *path, uint64_t process) {
    NSRunningApplication *app = runningApp(path);
    if (!app || app.processIdentifier != (pid_t)process) return false;
    if (IS(action,"Hide")) { [app hide]; return true; } // It answers NO even when the app does hide.
    if (IS(action,"Force Quit")) return [app forceTerminate];
    if (![app terminate]) return false;
    if (IS(action,"Restart")) reopen(app,[NSURL fileURLWithPath:path],300);
    return true;
}

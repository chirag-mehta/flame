static NSString *pickedSnippet; // The trigger to edit or delete.
@interface PreferencesWindow : NSWindow <NSWindowDelegate>
@property NSTextField *trigger;
@property NSTextView *replacement;
@property NSTextField *message;
@property NSArray<NSDictionary *> *items;
@property NSScrollView *list;
@property NSSearchField *filter;
@property NSMutableArray<NSButton *> *matches;
@property NSInteger cursor;
@property NSString *savedTrigger;
@property NSString *savedReplacement;
@property BOOL accessPage;
@property BOOL intro;
@property BOOL refreshOnReturn;
@end

static PreferencesWindow *prefs;

static void dismissIntro(void) {
    if (prefs.intro && prefs.visible) [prefs close];
}

// The shortcuts themselves are in shortcuts.blood, which says here what each one is.
static NSString *shortcutKeys[2], *shortcutNote = @"", *recorded = @"";
static BOOL shortcutStandard[2], shortcutWorks[2];
static NSInteger recording = -1;
void mac_shortcut(uint64_t slot, SLICE(keys), bool standard, bool works) {
    shortcutKeys[slot] = STR(keys); shortcutStandard[slot] = standard; shortcutWorks[slot] = works;
}
void mac_shortcut_note(SLICE(text)) { shortcutNote = STR(text); }
uint64_t mac_recording(void) { return recording+1; }

static void tell(NSString *text, BOOL problem) {
    prefs.message.stringValue = text;
    prefs.message.textColor = problem ? ember() : ash();
    speak(prefs,text);
}

static NSString *heldModifiers(NSEventModifierFlags f) {
    return [NSString stringWithFormat:@"%@%@%@%@", f & NSEventModifierFlagControl ? @"⌃" : @"", f & NSEventModifierFlagOption ? @"⌥" : @"",
            f & NSEventModifierFlagShift ? @"⇧" : @"", f & NSEventModifierFlagCommand ? @"⌘" : @""];
}

@interface Keycaps : NSButton
@property(nonatomic,copy) NSString *keys;
@end
@implementation Keycaps
- (void)setKeys:(NSString *)keys {
    _keys = [keys copy];
    self.accessibilityLabel = [NSString stringWithFormat:@"%@, %@",self.tag == 39 ? @"Change Flame shortcut" : @"Change clipboard shortcut",keys];
    self.needsDisplay = YES;
}
- (BOOL)isFlipped { return YES; }
- (BOOL)wantsUpdateLayer { return NO; }
- (NSRect)focusRingMaskBounds { return self.bounds; }
- (void)drawFocusRingMask { [[NSBezierPath bezierPathWithRoundedRect:self.bounds xRadius:9 yRadius:9] fill]; }
- (void)drawRect:(NSRect)dirtyRect {
    NSInteger slot = self.tag-39;
    BOOL live = recording == slot, broken = !live && !shortcutWorks[slot];
    NSMutableArray<NSString *> *caps = [NSMutableArray new];
    NSString *rest = self.keys;
    while (rest.length && [@"⌃⌥⇧⌘" containsString:[rest substringToIndex:1]]) {
        [caps addObject:[rest substringToIndex:1]];
        rest = [rest substringFromIndex:1];
    }
    if (live) [caps addObject:caps.count ? @"…" : @"Press new keys"];
    else if (rest.length) [caps addObject:rest];
    NSMutableParagraphStyle *center = [NSMutableParagraphStyle new];
    center.alignment = NSTextAlignmentCenter;
    CGFloat right = NSMaxX(self.bounds)-1, height = NSHeight(self.bounds)-4;
    for (NSInteger i=caps.count-1; i>=0; i--) {
        BOOL waiting = live && i == (NSInteger)caps.count-1;
        NSDictionary *look = @{NSFontAttributeName:[NSFont systemFontOfSize:waiting ? 14 : 17 weight:NSFontWeightMedium],
            NSForegroundColorAttributeName:waiting || broken ? ember() : cream(), NSParagraphStyleAttributeName:center};
        NSSize size = [caps[i] sizeWithAttributes:look];
        CGFloat width = MAX(height,ceil(size.width)+28);
        NSRect face = NSMakeRect(right-width,1,width,height);
        if (waiting) {
            NSBezierPath *outline = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(face,.75,.75) xRadius:9 yRadius:9];
            outline.lineWidth = 1.5;
            [caretRed() setStroke];
            [outline stroke];
        } else {
            [soot() setFill];
            [[NSBezierPath bezierPathWithRoundedRect:NSOffsetRect(face,0,2.5) xRadius:9 yRadius:9] fill];
            NSColor *top = self.highlighted ? plate() : rgb(58,49,45);
            [top setFill];
            [[NSBezierPath bezierPathWithRoundedRect:face xRadius:9 yRadius:9] fill];
        }
        [caps[i] drawInRect:NSMakeRect(NSMinX(face),NSMinY(face)+floor((height-size.height)/2),width,size.height) withAttributes:look];
        right -= width+6;
    }
}
@end

static void finishRecording(NSString *message) {
    recording = -1;
    for (NSUInteger i=0; i<2; i++) {
        ((Keycaps *)[prefs.contentView viewWithTag:39+i]).keys = shortcutKeys[i];
        [[prefs.contentView viewWithTag:41+i] setHidden:shortcutStandard[i]];
    }
    tell(message.length ? message : shortcutNote,YES);
}
void mac_finish_recording(SLICE(problem)) { finishRecording(STR(problem)); }

static void rounded(NSView *view, NSColor *color, CGFloat radius) {
    view.wantsLayer = YES;
    view.layer.cornerRadius = radius;
    view.layer.backgroundColor = color.CGColor;
}

static NSTextField *prefLabel(NSView *parent, NSString *text, NSRect frame, CGFloat size, NSFontWeight weight, NSColor *color) {
    NSTextField *label = [NSTextField labelWithString:text];
    label.font = [NSFont systemFontOfSize:size weight:weight];
    label.textColor = color;
    label.frame = frame;
    label.lineBreakMode = NSLineBreakByTruncatingTail;
    [parent addSubview:label];
    return label;
}

static NSButton *prefButton(NSView *parent, NSString *title, NSRect frame, NSInteger tag) {
    NSButton *button = [NSButton buttonWithTitle:title target:prefs action:@selector(handle:)];
    button.tag = tag;
    button.frame = frame;
    [parent addSubview:button];
    return button;
}

static NSURL *privacyPane(BOOL disk) {
    NSString *pane = disk ? @"Privacy_AllFiles" : @"Privacy_Accessibility";
    return [NSURL URLWithString:[@"x-apple.systempreferences:com.apple.preference.security?" stringByAppendingString:pane]];
}

@implementation PreferencesWindow
- (BOOL)canDiscard {
    if (!self.trigger || ([self.trigger.stringValue isEqual:self.savedTrigger] && [self.replacement.string isEqual:self.savedReplacement])) return YES;
    NSAlert *alert = [NSAlert new];
    alert.messageText = @"Discard your changes?";
    [alert addButtonWithTitle:@"Keep Editing"];
    [alert addButtonWithTitle:@"Discard"].hasDestructiveAction = YES;
    return alert.runModal == NSAlertSecondButtonReturn;
}
- (BOOL)windowShouldClose:(NSWindow *)sender { return [self canDiscard]; }
- (void)windowWillClose:(NSNotification *)note {
    recording = -1;
    self.trigger = nil;
    self.savedTrigger = self.savedReplacement = nil;
    self.replacement = nil;
    self.items = nil;
    self.filter = nil;
    self.matches = nil;
    self.list = nil;
    self.contentView = [Canvas new];
    emit(54);
}
- (void)windowDidResignKey:(NSNotification *)note {
    if (recording >= 0) finishRecording(@"");
}
- (void)windowDidBecomeKey:(NSNotification *)note {
    if (self.refreshOnReturn) {
        self.refreshOnReturn = NO;
        emit(31);
    }
    if (self.intro || [self.contentView viewWithTag:39]) emit(58);
    if (self.accessPage || [self.contentView viewWithTag:79]) emit(53);
}
- (void)handle:(NSButton *)sender {
    NSInteger tag = sender.tag;
    if (recording >= 0) finishRecording(@"");
    if (tag == 39 || tag == 40) {
        recording = tag - 39;
        ((Keycaps *)sender).keys = @"";
        tell(@"",NO);
        return;
    }
    if (tag == 41 || tag == 42) { mac_deliver(57,tag-41); return; }
    if (tag == 73) { emit(1); return; }
    if (tag == 43) {
        if (![NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.Keyboard-Settings.extension?Spotlight"]])
            tell(@"Open Keyboard → Keyboard Shortcuts → Spotlight.",YES);
        return;
    }
    if (tag == 44 || tag == 45) {
        self.refreshOnReturn = tag == 44;
        if (tag == 45 && !AXIsProcessTrusted()) {
            NSDictionary *options = @{(__bridge NSString *)kAXTrustedCheckOptionPrompt: @YES};
            AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)options);
        }
        if (![NSWorkspace.sharedWorkspace openURL:privacyPane(tag == 44)]) {
            [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.settings.PrivacySecurity.extension"]];
        }
        return;
    }
    if (tag == 47) {
        [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[NSBundle.mainBundle.bundleURL]];
        return;
    }
    if (tag == 50 && ![self canDiscard]) return;
    if (tag == 51 || tag == 52) pickedSnippet = sender.identifier;
    emit((int)tag);
}
- (void)selectMatch:(NSInteger)index {
    if (!self.matches.count) return;
    self.matches[self.cursor].layer.backgroundColor = nil;
    self.cursor = (index + self.matches.count) % self.matches.count;
    NSButton *current = self.matches[self.cursor];
    current.layer.backgroundColor = [accent colorWithAlphaComponent:.23].CGColor;
    [current scrollRectToVisible:current.bounds];
}
- (void)sendEvent:(NSEvent *)event {
    if (event.type == NSEventTypeLeftMouseDown && recording >= 0) finishRecording(@"");
    if (event.type == NSEventTypeFlagsChanged && recording >= 0) {
        ((Keycaps *)[self.contentView viewWithTag:39+recording]).keys = heldModifiers(event.modifierFlags);
    }
    if (event.type == NSEventTypeKeyDown && !self.attachedSheet) {
        if (recording >= 0) {
            if (event.keyCode == kVK_Escape) { finishRecording(@""); return; }
            recorded = [event charactersByApplyingModifiers:0].uppercaseString ?: @"";
            NSInteger slot = recording;
            recording = -1; // One key press only. Blood calls mac_finish_recording with the outcome.
            mac_deliver(56,(uint64_t)slot << 48 | (uint64_t)event.keyCode << 32 | (event.modifierFlags & 0xffffffff));
            return;
        }
        if ([self.firstResponder isKindOfClass:NSTextView.class] && [(NSTextView *)self.firstResponder hasMarkedText]) { [super sendEvent:event]; return; }
        BOOL enter = event.keyCode == kVK_Return || event.keyCode == kVK_ANSI_KeypadEnter;
        BOOL plain = !(event.modifierFlags & (NSEventModifierFlagCommand|NSEventModifierFlagControl|NSEventModifierFlagOption|NSEventModifierFlagShift));
        if (plain && self.filter && self.firstResponder == self.filter.currentEditor) {
            if (event.keyCode == kVK_DownArrow || event.keyCode == kVK_UpArrow) {
                [self selectMatch:self.cursor + (event.keyCode == kVK_DownArrow ? 1 : -1)];
                return;
            }
            if (enter) {
                if (self.matches.count) [self handle:self.matches[self.cursor]];
                return;
            }
        }
        if (plain && enter && self.intro) {
            NSButton *action = [self.contentView viewWithTag:43] ?: [self.contentView viewWithTag:36] ?: [self.contentView viewWithTag:73];
            [action performClick:nil];
            return;
        }
        if (plain && enter && self.accessPage && !AXIsProcessTrusted() && ![self.firstResponder isKindOfClass:NSButton.class]) {
            [(NSButton *)[self.contentView viewWithTag:45] performClick:nil];
            return;
        }
        if (event.keyCode == kVK_Escape) {
            if (self.trigger) { if ([self canDiscard]) emit(50); } else [self performClose:nil];
            return;
        }
        if (event.modifierFlags & NSEventModifierFlagCommand) {
            switch (event.keyCode) {
                case kVK_ANSI_1: case kVK_ANSI_2: case kVK_ANSI_3:
                    if (!self.trigger && !self.intro) emit(event.keyCode == kVK_ANSI_1 ? 36 : event.keyCode == kVK_ANSI_2 ? 37 : 38);
                    return;
                case kVK_ANSI_W: [self performClose:nil]; return;
                case kVK_ANSI_N: if (!self.trigger) emit(48); return;
                case kVK_Delete:
                    if (!self.filter || !self.matches.count) break; // With nothing to delete, it clears the search.
                    pickedSnippet = self.matches[self.cursor].identifier;
                    emit(51);
                    return;
                case kVK_Return: case kVK_ANSI_S: if (self.trigger) emit(49); return;
                case kVK_ANSI_A: [NSApp sendAction:@selector(selectAll:) to:nil from:self]; return;
                case kVK_ANSI_X: [NSApp sendAction:@selector(cut:) to:nil from:self]; return;
                case kVK_ANSI_V: [NSApp sendAction:@selector(paste:) to:nil from:self]; return;
                case kVK_ANSI_C: [NSApp sendAction:@selector(copy:) to:nil from:self]; return;
                case kVK_ANSI_Z: if (event.modifierFlags & NSEventModifierFlagShift) [self.firstResponder.undoManager redo]; else [self.firstResponder.undoManager undo]; return;
            }
        }
    }
    [super sendEvent:event];
}
- (void)filterList:(id)sender {
    self.matches = [NSMutableArray new];
    self.cursor = 0;
    NSString *query = self.filter.stringValue;
    CGFloat width = self.list.contentSize.width, y = 0;
    Canvas *rows = [[Canvas alloc] initWithFrame:self.list.contentView.bounds];
    for (NSDictionary *item in self.items) {
        NSString *key = item[@"key"], *text = item[@"text"];
        if (query.length && ![key localizedStandardContainsString:query] && ![text localizedStandardContainsString:query]) continue;
        if (y) {
            NSView *line = [[NSView alloc] initWithFrame:NSMakeRect(16,y,width-32,1)];
            rounded(line,[cream() colorWithAlphaComponent:.09],0);
            [rows addSubview:line];
        }
        NSTextField *name = prefLabel(rows,key,NSMakeRect(16,y+14,160,22),14,NSFontWeightSemibold,cream());
        name.font = [NSFont monospacedSystemFontOfSize:14 weight:NSFontWeightSemibold];
        prefLabel(rows,[text stringByReplacingOccurrencesOfString:@"\n" withString:@" "],NSMakeRect(188,y+14,width-236,22),14,NSFontWeightRegular,ash());
        NSButton *button = prefButton(rows,@"",NSMakeRect(0,y,width,48),52);
        button.bordered = NO;
        button.identifier = key;
        button.wantsLayer = YES;
        [self.matches addObject:button];
        button.accessibilityLabel = [@"Edit " stringByAppendingString:key];
        button.toolTip = key;
        NSButton *trash = prefButton(rows,@"",NSMakeRect(width-42,y+8,32,32),51);
        trash.image = [NSImage imageWithSystemSymbolName:@"trash" accessibilityDescription:nil];
        trash.imagePosition = NSImageOnly;
        trash.bordered = NO;
        trash.contentTintColor = ash();
        trash.identifier = key;
        trash.accessibilityLabel = [@"Delete " stringByAppendingString:key];
        trash.toolTip = @"Delete  ⌘⌫";
        y += 48;
    }
    if (!y) prefLabel(rows,@"No snippets match",NSMakeRect(16,14,380,24),14,NSFontWeightRegular,ash());
    rows.frame = NSMakeRect(0,0,width,MAX(y,self.list.contentSize.height));
    self.list.documentView = rows;
    [self selectMatch:0];
}
@end

bool mac_confirm(SLICE(question),SLICE(detail),SLICE(action)) {
    NSAlert *alert = [NSAlert new];
    alert.messageText = STR(question);
    alert.informativeText = STR(detail);
    NSButton *go = [alert addButtonWithTitle:STR(action)];
    go.hasDestructiveAction = YES;
    [alert addButtonWithTitle:@"Cancel"];
    [alert beginSheetModalForWindow:prefs completionHandler:^(NSModalResponse response) {
        [NSApp stopModalWithCode:response];
        // The sheet can close outside an event, and the loop below only notices at the next one.
        [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:YES];
    }];
    go.keyEquivalent = @"\r"; // Opening the sheet leaves a destructive button without a key.
    return [NSApp runModalForWindow:alert.window] == NSAlertFirstButtonReturn;
}

void mac_preferences(uint64_t page, uint64_t height, bool editing) {
    NSRect frame = NSMakeRect(0,0,page == 72 ? 440 : 680,height);
    if (!prefs) {
        prefs = [[PreferencesWindow alloc] initWithContentRect:frame
            styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable|NSWindowStyleMaskFullSizeContentView
            backing:NSBackingStoreBuffered defer:NO];
        prefs.titleVisibility = NSWindowTitleHidden;
        prefs.titlebarAppearsTransparent = YES;
        prefs.releasedWhenClosed = NO;
        prefs.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        prefs.backgroundColor = coal();
        prefs.delegate = prefs;
        [prefs center];
    }
    prefs.intro = page == 72;
    if (!NSEqualSizes(prefs.frame.size,frame.size)) {
        NSRect previous = prefs.frame;
        NSRect next = NSMakeRect(NSMidX(previous)-NSWidth(frame)/2,NSMaxY(previous)-height,NSWidth(frame),height);
        [prefs setFrame:[prefs constrainFrameRect:next toScreen:prefs.screen] display:NO];
    }
    prefs.title = editing ? @"Flame Snippet" : @"Flame Settings";
    highContrast = NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast;
    recording = -1;
    prefs.trigger = nil;
    prefs.savedTrigger = prefs.savedReplacement = nil;
    prefs.replacement = nil;
    prefs.message = nil;
    prefs.items = nil;
    prefs.list = nil;
    prefs.filter = nil;
    prefs.matches = nil;
    prefs.accessPage = page == 38;
    prefs.contentView = [[Canvas alloc] initWithFrame:frame];
}

static void editorWidget(NSString *style, NSString *text, NSRect rect) {
    NSView *parent = prefs.contentView;
    if (IS(style,"trigger")) {
        Canvas *well = [[Canvas alloc] initWithFrame:rect];
        rounded(well,plate(),10);
        NSTextField *box = [NSTextField new];
        box.font = [NSFont monospacedSystemFontOfSize:16 weight:NSFontWeightMedium];
        box.bordered = NO;
        box.drawsBackground = NO;
        box.focusRingType = NSFocusRingTypeNone;
        box.usesSingleLineMode = YES;
        box.textColor = cream();
        box.placeholderString = @":email";
        box.stringValue = text;
        box.accessibilityLabel = @"Trigger";
        CGFloat line = ceil(box.cell.cellSize.height);
        box.frame = NSMakeRect(12,floor((NSHeight(rect)-line)/2),NSWidth(rect)-24,line);
        prefs.trigger = box;
        prefs.savedTrigger = text;
        [well addSubview:box];
        [parent addSubview:well];
        return;
    }
    NSScrollView *scroll = [NSTextView scrollableTextView];
    scroll.frame = rect;
    scroll.autohidesScrollers = YES;
    scroll.drawsBackground = YES;
    scroll.backgroundColor = plate();
    NSTextView *editor = (NSTextView *)scroll.documentView;
    editor.richText = NO;
    editor.allowsUndo = YES;
    editor.automaticQuoteSubstitutionEnabled = NO;
    editor.automaticDashSubstitutionEnabled = NO;
    editor.automaticTextReplacementEnabled = NO;
    editor.automaticSpellingCorrectionEnabled = NO;
    editor.textContainerInset = NSMakeSize(8,11);
    editor.drawsBackground = NO;
    editor.string = text;
    editor.font = [NSFont systemFontOfSize:15];
    editor.textColor = cream();
    editor.insertionPointColor = caretRed();
    editor.accessibilityLabel = @"Replacement";
    prefs.replacement = editor;
    prefs.savedReplacement = text;
    rounded(scroll,plate(),10);
    scroll.layer.masksToBounds = YES;
    [parent addSubview:scroll];
    prefs.trigger.nextKeyView = editor;
}

static void listWidget(NSString *json, NSRect rect) {
    prefs.items = [NSJSONSerialization JSONObjectWithData:[json dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
    prefs.filter = [[NSSearchField alloc] initWithFrame:NSMakeRect(NSMinX(rect),NSMinY(rect),NSWidth(rect),30)];
    prefs.filter.placeholderString = @"Find a snippet";
    prefs.filter.target = prefs;
    prefs.filter.action = @selector(filterList:);
    prefs.filter.sendsSearchStringImmediately = YES;
    [prefs.contentView addSubview:prefs.filter];
    prefs.list = [[NSScrollView alloc] initWithFrame:NSMakeRect(NSMinX(rect),NSMinY(rect)+42,NSWidth(rect),NSHeight(rect)-42)];
    prefs.list.hasVerticalScroller = YES;
    prefs.list.autohidesScrollers = YES;
    prefs.list.drawsBackground = YES;
    prefs.list.backgroundColor = plate();
    rounded(prefs.list,plate(),12);
    prefs.list.layer.masksToBounds = YES;
    [prefs.contentView addSubview:prefs.list];
    [prefs filterList:nil];
}

static void buttonWidget(NSString *style, NSInteger tag, NSString *text, NSRect rect) {
    NSView *parent = prefs.contentView;
    if (IS(style,"shortcut")) {
        Keycaps *caps = [[Keycaps alloc] initWithFrame:rect];
        caps.title = @"";
        caps.bordered = NO;
        caps.tag = tag;
        caps.keys = text;
        caps.target = prefs;
        caps.action = @selector(handle:);
        caps.toolTip = @"Click, then press new keys";
        [parent addSubview:caps];
        return;
    }
    NSButton *button = prefButton(parent,text,rect,tag);
    if ([style hasPrefix:@"tab"]) {
        BOOL selected = has(style,@"selected");
        button.bordered = NO;
        button.alignment = NSTextAlignmentLeft;
        button.font = [NSFont systemFontOfSize:22 weight:NSFontWeightSemibold];
        button.contentTintColor = selected ? cream() : cinder();
        button.accessibilitySelected = selected;
        return;
    }
    if (IS(style,"quiet")) {
        button.bordered = NO;
        button.contentTintColor = ash();
        button.font = [NSFont systemFontOfSize:13 weight:NSFontWeightMedium];
        return;
    }
    button.controlSize = NSControlSizeLarge;
    if (IS(style,"primary")) {
        button.bordered = NO;
        button.font = [NSFont systemFontOfSize:13 weight:NSFontWeightSemibold];
        button.contentTintColor = NSColor.whiteColor;
        rounded(button,accent,NSHeight(rect)/2);
    }
    if (IS(style,"delete")) button.contentTintColor = ember();
    if (IS(style,"reset")) {
        button.hidden = shortcutStandard[tag-41];
        button.accessibilityLabel = tag == 41 ? @"Reset Flame shortcut" : @"Reset clipboard shortcut";
    }
}

static void textWidget(NSString *style, NSString *text, NSRect rect) {
    BOOL heading = IS(style,"heading") || IS(style,"hero"), title = IS(style,"title") || IS(style,"center");
    BOOL strong = heading || title || IS(style,"caption");
    NSTextField *label = prefLabel(prefs.contentView,text,rect,heading ? 22 : title ? 16 : 13,strong ? NSFontWeightSemibold : NSFontWeightRegular,strong ? cream() : ash());
    if (IS(style,"hint") || IS(style,"center") || IS(style,"hero")) label.alignment = NSTextAlignmentCenter;
    if (IS(style,"body") || IS(style,"message")) {
        label.usesSingleLineMode = NO;
        label.cell.wraps = YES;
        label.lineBreakMode = NSLineBreakByWordWrapping;
        label.maximumNumberOfLines = 3;
    }
    if (IS(style,"aside")) {
        label.alignment = NSTextAlignmentRight;
        label.selectable = YES;
    }
    if (IS(style,"message")) {
        prefs.message = label;
        label.textColor = ember();
    }
}

void mac_widget(SLICE(role),uint64_t tag,SLICE(t),uint64_t x,uint64_t y,uint64_t width,uint64_t height) {
    NSView *parent = prefs.contentView;
    NSString *style = STR(role), *text = STR(t);
    NSRect rect = NSMakeRect(x,y,width,height);
    if (IS(style,"ready")) {
        if (!prefs.visible) {
            [NSApp activateIgnoringOtherApps:YES];
            [prefs makeKeyAndOrderFront:nil];
        }
        if (prefs.filter) [prefs makeFirstResponder:prefs.filter];
        if (prefs.trigger && prefs.savedTrigger.length) {
            [prefs makeFirstResponder:prefs.replacement];
            prefs.replacement.selectedRange = NSMakeRange(prefs.replacement.string.length,0);
        } else if (prefs.trigger) {
            [prefs makeFirstResponder:prefs.trigger];
            ((NSTextView *)prefs.trigger.currentEditor).insertionPointColor = caretRed();
        }
    } else if (IS(style,"mark") || IS(style,"icon")) {
        BOOL mark = IS(style,"mark");
        NSImageView *icon = [NSImageView imageViewWithImage:mark ? flame_mark() : [NSImage imageWithSystemSymbolName:text accessibilityDescription:nil]];
        icon.imageScaling = NSImageScaleProportionallyUpOrDown;
        if (!mark) icon.contentTintColor = manila();
        icon.accessibilityElement = NO;
        icon.frame = rect;
        [parent addSubview:icon];
    } else if (IS(style,"rule")) {
        NSView *line = [[NSView alloc] initWithFrame:rect];
        rounded(line,[cream() colorWithAlphaComponent:.1],0);
        [parent addSubview:line];
    } else if ([style hasPrefix:@"switch"]) {
        NSSwitch *toggle = [NSSwitch new];
        [toggle sizeToFit];
        toggle.frameOrigin = NSMakePoint(NSMaxX(rect)-NSWidth(toggle.frame),NSMidY(rect)-NSHeight(toggle.frame)/2);
        toggle.state = IS(style,"switch on") ? NSControlStateValueOn : NSControlStateValueOff;
        toggle.tag = tag;
        toggle.target = prefs;
        toggle.action = @selector(handle:);
        toggle.accessibilityLabel = text;
        [parent addSubview:toggle];
    } else if (IS(style,"key")) {
        Hint *key = [[Hint alloc] initWithFrame:NSMakeRect(x,y,capWidth(text),22)];
        key.title = @"";
        key.bordered = NO;
        key.tag = 0;
        key.refusesFirstResponder = YES;
        key.style = @"";
        key.cap = text;
        key.accessibilityLabel = text;
        [parent addSubview:key];
    } else if (IS(style,"trigger") || IS(style,"text")) editorWidget(style,text,rect);
    else if (IS(style,"list")) listWidget(text,rect);
    else if (tag) buttonWidget(style,tag,text,rect);
    else textWidget(style,text,rect);
}

@interface PreferencesWindow : NSWindow <NSWindowDelegate>
@property NSTextField *trigger;
@property NSTextView *replacement;
@property NSTextField *message;
@property NSString *selectedTrigger;
@property NSArray<NSDictionary *> *items;
@property NSScrollView *list;
@property NSSearchField *filter;
@property NSString *savedTrigger;
@property NSString *savedReplacement;
@property BOOL accessPage;
@property BOOL refreshOnReturn;
@end

static PreferencesWindow *prefs;
static NSColor *coral(void) { return [NSColor colorWithSRGBRed:1 green:.51 blue:.53 alpha:1]; }

static NSString *shortcutStatus(void) {
    return registrations[0] && registrations[1] ? @"" : @"A shortcut is unavailable. Click it to choose another.";
}

static void finishRecording(NSString *message) {
    recording = -1;
    for (NSUInteger i=0; i<2; i++) {
        NSButton *button = [prefs.contentView viewWithTag:39+i];
        button.title = bindingName(bindings[i]);
        button.contentTintColor = registrations[i] ? NSColor.labelColor : coral();
    }
    prefs.message.stringValue = message.length ? message : shortcutStatus();
}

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
    if (self.accessPage) emit(53);
}
- (void)handle:(NSButton *)sender {
    NSInteger tag = sender.tag;
    if (recording >= 0) finishRecording(@"");
    if (tag == 39 || tag == 40) {
        recording = tag - 39;
        sender.title = @"Press keys…";
        sender.contentTintColor = coral();
        self.message.stringValue = @"Include ⌘, ⌃ or ⌥. Press Esc to cancel.";
        return;
    }
    if (tag == 41 || tag == 42) { saveShortcut(tag-41,defaultBinding(tag-41)); return; }
    if (tag == 44 || tag == 45) {
        self.refreshOnReturn = tag == 44;
        if (![NSWorkspace.sharedWorkspace openURL:privacyPane(tag == 44)]) {
            [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.settings.PrivacySecurity.extension"]];
        }
        return;
    }
    if (tag == 47) {
        [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[NSBundle.mainBundle.bundleURL]];
        return;
    }
    if (tag == 51) {
        NSAlert *alert = [NSAlert new];
        alert.messageText = @"Delete this snippet?";
        alert.informativeText = @"The saved trigger and its replacement will be removed.";
        [alert addButtonWithTitle:@"Cancel"];
        [alert addButtonWithTitle:@"Delete"].hasDestructiveAction = YES;
        [alert beginSheetModalForWindow:self completionHandler:^(NSModalResponse response) {
            if (response == NSAlertSecondButtonReturn) emit(51);
        }];
        return;
    }
    if (tag == 50 && ![self canDiscard]) return;
    if (tag == 52) self.selectedTrigger = sender.identifier;
    emit((int)tag);
}
- (void)sendEvent:(NSEvent *)event {
    if (event.type == NSEventTypeLeftMouseDown && recording >= 0) finishRecording(@"");
    if (event.type == NSEventTypeKeyDown && !self.attachedSheet) {
        if (recording >= 0) { recordShortcut(event); return; }
        if (event.keyCode == kVK_Escape) {
            if (self.trigger) { if ([self canDiscard]) emit(50); } else [self performClose:nil];
            return;
        }
        if (event.modifierFlags & NSEventModifierFlagCommand) {
            switch (event.keyCode) {
                case kVK_ANSI_W: [self performClose:nil]; return;
                case kVK_ANSI_N: if (!self.trigger) emit(48); return;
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
    NSString *query = self.filter.stringValue;
    Canvas *rows = [[Canvas alloc] initWithFrame:self.list.contentView.bounds];
    CGFloat y = 0;
    for (NSDictionary *item in self.items) {
        NSString *key = item[@"key"], *text = item[@"text"];
        if (query.length && ![key localizedStandardContainsString:query] && ![text localizedStandardContainsString:query]) continue;
        prefLabel(rows,key,NSMakeRect(14,y+13,130,24),14,NSFontWeightSemibold,coral());
        prefLabel(rows,[text stringByReplacingOccurrencesOfString:@"\n" withString:@" "],NSMakeRect(152,y+14,258,22),13,NSFontWeightRegular,NSColor.secondaryLabelColor);
        prefLabel(rows,@"›",NSMakeRect(427,y+8,15,26),19,NSFontWeightMedium,NSColor.secondaryLabelColor);
        NSButton *button = prefButton(rows,@"",NSMakeRect(0,y,454,45),52);
        button.bordered = NO;
        button.identifier = key;
        button.accessibilityLabel = [@"Edit " stringByAppendingString:key];
        button.toolTip = key;
        y += 45;
        NSBox *line = [[NSBox alloc] initWithFrame:NSMakeRect(13,y-2,430,2)];
        line.boxType = NSBoxSeparator;
        [rows addSubview:line];
    }
    if (!y) prefLabel(rows,@"No matching snippets",NSMakeRect(16,16,380,24),14,NSFontWeightRegular,NSColor.secondaryLabelColor);
    rows.frame = NSMakeRect(0,0,440,MAX(y,self.list.contentSize.height));
    self.list.documentView = rows;
}
@end

void mac_preferences(uint64_t page, bool editing) {
    if (!prefs) {
        prefs = [[PreferencesWindow alloc] initWithContentRect:NSMakeRect(0,0,700,458)
            styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable|NSWindowStyleMaskFullSizeContentView
            backing:NSBackingStoreBuffered defer:NO];
        prefs.title = @"Flame Settings";
        prefs.titleVisibility = NSWindowTitleHidden;
        prefs.titlebarAppearsTransparent = YES;
        prefs.releasedWhenClosed = NO;
        prefs.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        prefs.backgroundColor = [NSColor colorWithWhite:.085 alpha:1];
        prefs.delegate = prefs;
        [prefs center];
    }
    recording = -1;
    prefs.trigger = nil;
    prefs.savedTrigger = prefs.savedReplacement = nil;
    prefs.replacement = nil;
    prefs.message = nil;
    prefs.items = nil;
    prefs.list = nil;
    prefs.filter = nil;
    prefs.accessPage = page == 38;
    Canvas *canvas = [[Canvas alloc] initWithFrame:NSMakeRect(0,0,700,458)];
    prefs.contentView = canvas;
    Canvas *rail = [[Canvas alloc] initWithFrame:NSMakeRect(0,0,174,458)];
    rounded(rail,[NSColor colorWithSRGBRed:.125 green:.105 blue:.116 alpha:1],0);
    [canvas addSubview:rail];
    NSImageView *mark = [NSImageView imageViewWithImage:flameMark()];
    mark.frame = NSMakeRect(20,55,30,32);
    [rail addSubview:mark];
    prefLabel(rail,@"Flame",NSMakeRect(58,57,100,28),21,NSFontWeightBold,NSColor.labelColor);
    NSArray *titles = @[@"Shortcuts",@"Snippets",@"Access"];
    NSArray *symbols = @[@"keyboard",@"text.quote",@"lock.shield"];
    for (NSInteger i=0; i<3; i++) {
        BOOL selected = page == i+36;
        NSRect frame = NSMakeRect(11,119+i*43,152,37);
        if (selected) {
            NSView *tile = [[NSView alloc] initWithFrame:frame];
            rounded(tile,[accent colorWithAlphaComponent:.17],9);
            [rail addSubview:tile];
        }
        NSButton *nav = prefButton(rail,[@"  " stringByAppendingString:titles[i]],NSMakeRect(21,119+i*43,137,37),36+i);
        nav.image = [NSImage imageWithSystemSymbolName:symbols[i] accessibilityDescription:nil];
        nav.imagePosition = NSImageLeading;
        nav.alignment = NSTextAlignmentLeft;
        nav.imageHugsTitle = YES;
        nav.bordered = NO;
        nav.font = [NSFont systemFontOfSize:14 weight:NSFontWeightMedium];
        nav.contentTintColor = selected ? coral() : NSColor.secondaryLabelColor;
        nav.accessibilityLabel = titles[i];
        nav.accessibilitySelected = selected;
        nav.enabled = !editing;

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
        if (prefs.trigger) [prefs makeFirstResponder:prefs.trigger];
        return;
    }
    if (IS(style,"card")) {
        NSView *card = [[NSView alloc] initWithFrame:rect];
        rounded(card,[NSColor colorWithWhite:1 alpha:.055],14);
        [parent addSubview:card];
    } else if (IS(style,"icon")) {
        NSImageView *icon = [NSImageView imageViewWithImage:[NSImage imageWithSystemSymbolName:text accessibilityDescription:nil]];
        icon.imageScaling = NSImageScaleProportionallyUpOrDown;
        icon.contentTintColor = coral();
        icon.frame = rect;
        [parent addSubview:icon];
    } else if (IS(style,"trigger")) {
        prefs.trigger = [[NSTextField alloc] initWithFrame:rect];
        prefs.trigger.placeholderString = @":email";
        prefs.savedTrigger = text;
        prefs.trigger.stringValue = text;
        prefs.trigger.usesSingleLineMode = YES;
        prefs.trigger.accessibilityLabel = @"Trigger";
        prefs.trigger.font = [NSFont monospacedSystemFontOfSize:15 weight:NSFontWeightMedium];
        prefs.trigger.bezelStyle = NSTextFieldRoundedBezel;
        [parent addSubview:prefs.trigger];
    } else if (IS(style,"text")) {
        NSScrollView *scroll = [NSTextView scrollableTextView];
        scroll.frame = rect;
        scroll.autohidesScrollers = YES;
        prefs.replacement = (NSTextView *)scroll.documentView;
        prefs.replacement.richText = NO;
        prefs.replacement.allowsUndo = YES;
        prefs.replacement.automaticQuoteSubstitutionEnabled = NO;
        prefs.replacement.automaticDashSubstitutionEnabled = NO;
        prefs.replacement.automaticTextReplacementEnabled = NO;
        prefs.replacement.automaticSpellingCorrectionEnabled = NO;
        prefs.replacement.textContainerInset = NSMakeSize(7,10);
        prefs.savedReplacement = text;
        prefs.replacement.string = text;
        prefs.replacement.font = [NSFont systemFontOfSize:15];
        prefs.replacement.accessibilityLabel = @"Replacement";
        rounded(scroll,NSColor.clearColor,9);
        scroll.layer.masksToBounds = YES;
        [parent addSubview:scroll];
        prefs.trigger.nextKeyView = prefs.replacement;
    } else if (IS(style,"list")) {
        prefs.items = [NSJSONSerialization JSONObjectWithData:[text dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
        prefs.filter = [[NSSearchField alloc] initWithFrame:NSMakeRect(x,y,width,30)];
        prefs.filter.placeholderString = @"Find a snippet";
        prefs.filter.target = prefs;
        prefs.filter.action = @selector(filterList:);
        prefs.filter.sendsSearchStringImmediately = YES;
        [parent addSubview:prefs.filter];
        prefs.list = [[NSScrollView alloc] initWithFrame:NSMakeRect(x,y+42,width,height-42)];
        prefs.list.hasVerticalScroller = YES;
        prefs.list.autohidesScrollers = YES;
        prefs.list.drawsBackground = NO;
        rounded(prefs.list,[NSColor colorWithWhite:1 alpha:.055],11);
        prefs.list.layer.masksToBounds = YES;
        [parent addSubview:prefs.list];
        [prefs filterList:nil];
    } else if (tag) {
        NSButton *button = prefButton(parent,text,rect,tag);
        button.controlSize = NSControlSizeLarge;
        if (IS(style,"primary")) {
            button.bordered = NO;
            button.font = [NSFont systemFontOfSize:13 weight:NSFontWeightSemibold];
            button.contentTintColor = NSColor.whiteColor;
            rounded(button,[NSColor colorWithSRGBRed:.785 green:.125 blue:.225 alpha:1],10);
        }
        if (IS(style,"delete")) button.contentTintColor = coral();
        if (IS(style,"shortcut")) {
            button.font = [NSFont systemFontOfSize:16 weight:NSFontWeightSemibold];
            button.accessibilityLabel = tag == 39 ? @"Change Flame shortcut" : @"Change clipboard shortcut";
            if (!registrations[tag-39]) button.contentTintColor = coral();
        }
        if (tag == 41 || tag == 42) button.accessibilityLabel = tag == 41 ? @"Reset Flame shortcut" : @"Reset clipboard shortcut";
    } else {
        BOOL heading = IS(style,"heading"), title = IS(style,"title") || IS(style,"center");
        BOOL strong = heading || title || IS(style,"caption");
        NSTextField *label = prefLabel(parent,text,rect,heading ? 26 : title ? 16 : 13, strong ? NSFontWeightSemibold : NSFontWeightRegular,
            strong ? NSColor.labelColor : [NSColor colorWithWhite:.74 alpha:1]);
        if (IS(style,"hint") || IS(style,"center")) label.alignment = NSTextAlignmentCenter;
        if (IS(style,"body") || IS(style,"message")) {
            label.lineBreakMode = NSLineBreakByWordWrapping;
            label.maximumNumberOfLines = 2;
        }
        if (IS(style,"message")) { prefs.message = label; label.textColor = coral(); }
    }
}

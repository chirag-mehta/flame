static EventHotKeyRef registrations[2];
static NSDictionary *bindings[2];
static NSInteger recording = -1;
static BOOL awaitingDefault[2];
static BOOL spotlightConflict;
static BOOL usedSearchShortcut;
static void shortcutStateChanged(void);
static void finishRecording(NSString *message);

static NSDictionary *defaultBinding(NSUInteger slot) {
    return @{@"key": @(slot ? kVK_ANSI_C : kVK_Space), @"flags": @(slot ? optionKey | cmdKey : cmdKey), @"name": slot ? @"C" : @"Space"};
}

static NSDictionary *temporaryBinding(NSUInteger slot) {
    return @{@"key": @(slot ? kVK_ANSI_V : kVK_Space), @"flags": @(controlKey | optionKey), @"name": slot ? @"V" : @"Space"};
}

static BOOL sameShortcut(NSDictionary *a, NSDictionary *b) {
    return [a[@"key"] isEqual:b[@"key"]] && [a[@"flags"] isEqual:b[@"flags"]];
}

static BOOL systemUsesSpace(NSArray *shortcuts) {
    for (NSDictionary *shortcut in shortcuts) {
        if ([shortcut[(__bridge id)kHISymbolicHotKeyEnabled] boolValue] &&
            [shortcut[(__bridge id)kHISymbolicHotKeyCode] intValue] == kVK_Space &&
            [shortcut[(__bridge id)kHISymbolicHotKeyModifiers] intValue] == cmdKey) return YES;
    }
    return NO;
}

static BOOL commandSpaceReserved(void) {
    CFArrayRef shortcuts = NULL;
    return CopySymbolicHotKeys(&shortcuts) == noErr && systemUsesSpace(CFBridgingRelease(shortcuts));
}

static NSString *bindingName(NSDictionary *binding) {
    UInt32 flags = [binding[@"flags"] unsignedIntValue];
    return [NSString stringWithFormat:@"%@%@%@%@%@", flags & controlKey ? @"⌃" : @"", flags & optionKey ? @"⌥" : @"",
            flags & shiftKey ? @"⇧" : @"", flags & cmdKey ? @"⌘" : @"", binding[@"name"]];
}

static NSString *bindingKey(NSUInteger slot) { return slot ? @"clipboardShortcut" : @"searchShortcut"; }

static BOOL usesDefault(NSUInteger slot) {
    return sameShortcut(bindings[slot],defaultBinding(slot));
}

static void updateShortcutMenu(NSUInteger slot) {
    NSMenuItem *item = [status.menu itemWithTag:slot+1];
    NSString *name = bindings[slot][@"name"];
    UInt32 flags = [bindings[slot][@"flags"] unsignedIntValue];
    item.keyEquivalent = !registrations[slot] ? @"" : IS(name,"Space") ? @" " : name.lowercaseString ?: @"";
    item.keyEquivalentModifierMask = (flags & controlKey ? NSEventModifierFlagControl : 0) | (flags & optionKey ? NSEventModifierFlagOption : 0)
        | (flags & shiftKey ? NSEventModifierFlagShift : 0) | (flags & cmdKey ? NSEventModifierFlagCommand : 0);
}

static BOOL registerShortcut(NSUInteger slot, NSDictionary *binding) {
    UInt32 key = [binding[@"key"] unsignedIntValue], flags = [binding[@"flags"] unsignedIntValue];
    if (registrations[slot] && sameShortcut(bindings[slot],binding)) return YES;
    if (key == kVK_Space && flags == cmdKey && commandSpaceReserved()) return NO;
    EventHotKeyRef next = NULL;
    if (RegisterEventHotKey(key,flags,(EventHotKeyID){'Flme',(UInt32)slot+1},GetApplicationEventTarget(),kEventHotKeyExclusive,&next)) return NO;
    if (registrations[slot]) UnregisterEventHotKey(registrations[slot]);
    registrations[slot] = next;
    bindings[slot] = binding;
    updateShortcutMenu(slot);
    return YES;
}

static NSURL *spotlightShortcutsURL(void) {
    return [NSURL URLWithString:@"x-apple.systempreferences:com.apple.Keyboard-Settings.extension?Spotlight"];
}

static void configureShortcut(NSUInteger slot, NSDictionary *saved) {
    NSDictionary *wanted = saved ?: defaultBinding(slot);
    bindings[slot] = wanted;
    if (registerShortcut(slot,wanted)) return;
    if (usesDefault(slot)) {
        awaitingDefault[slot] = YES;
        if (!slot) spotlightConflict = commandSpaceReserved();
        registerShortcut(slot,temporaryBinding(slot));
    }
}

static void startShortcuts(void) {
    usedSearchShortcut = [NSUserDefaults.standardUserDefaults boolForKey:@"usedSearchShortcut"];
    for (NSUInteger i=0; i<2; i++) {
        configureShortcut(i,[NSUserDefaults.standardUserDefaults dictionaryForKey:bindingKey(i)]);
    }
}

static void retryShortcuts(void) {
    if (recording >= 0) return;
    BOOL changed = NO;
    for (NSUInteger i=0; i<2; i++) {
        if (!awaitingDefault[i]) continue;
        if (registerShortcut(i,defaultBinding(i))) {
            awaitingDefault[i] = NO;
            if (!i) spotlightConflict = NO;
            [NSUserDefaults.standardUserDefaults removeObjectForKey:bindingKey(i)];
            changed = YES;
        } else if (!i && spotlightConflict && !commandSpaceReserved()) {
            spotlightConflict = NO;
            changed = YES;
        }
    }
    if (changed) shortcutStateChanged();
}

static void saveShortcut(NSUInteger slot, NSDictionary *binding) {
    BOOL standard = sameShortcut(binding,defaultBinding(slot));
    if (!registerShortcut(slot,binding)) {
        if (standard) {
            awaitingDefault[slot] = YES;
            if (!slot) spotlightConflict = commandSpaceReserved();
            finishRecording(@"");
            shortcutStateChanged();
        } else finishRecording(@"Shortcut in use. Try another.");
        return;
    }
    awaitingDefault[slot] = NO;
    if (!slot) spotlightConflict = NO;
    if (standard) [NSUserDefaults.standardUserDefaults removeObjectForKey:bindingKey(slot)];
    else [NSUserDefaults.standardUserDefaults setObject:binding forKey:bindingKey(slot)];
    finishRecording(@"");
    shortcutStateChanged();
}

static void recordShortcut(NSEvent *event) {
    if (event.keyCode == kVK_Escape) { finishRecording(@""); return; }
    NSEventModifierFlags f = event.modifierFlags;
    UInt32 flags = (f & NSEventModifierFlagControl ? controlKey : 0) | (f & NSEventModifierFlagOption ? optionKey : 0)
        | (f & NSEventModifierFlagCommand ? cmdKey : 0) | (f & NSEventModifierFlagShift ? shiftKey : 0);
    NSString *key = event.keyCode == kVK_Space ? @"Space" : [event charactersByApplyingModifiers:0].uppercaseString;
    if (flags == cmdKey && [@[@"A", @"C", @"X", @"V", @"Z", @"W", @"Q", @"S", @"N"] containsObject:key]) {
        finishRecording(@"That key is used for editing. Add ⌃, ⌥ or ⇧.");
        return;
    }
    if (!(flags & (cmdKey | controlKey | optionKey)) || (event.keyCode != kVK_Space &&
        (key.length != 1 || ![NSCharacterSet.alphanumericCharacterSet characterIsMember:[key characterAtIndex:0]]))) {
        finishRecording(@"Use ⌘, ⌃ or ⌥ with a letter, number or Space.");
        return;
    }
    saveShortcut(recording,@{@"key": @(event.keyCode), @"flags": @(flags), @"name":key});
}

static EventHotKeyRef registrations[2];
static NSDictionary *bindings[2];
static NSInteger recording = -1;
static void finishRecording(NSString *message);

static NSDictionary *defaultBinding(NSUInteger slot) {
    return @{@"key": @(slot ? kVK_ANSI_V : kVK_Space), @"flags": @(controlKey | optionKey), @"name": slot ? @"V" : @"Space"};
}

static NSString *bindingName(NSDictionary *binding) {
    UInt32 flags = [binding[@"flags"] unsignedIntValue];
    return [NSString stringWithFormat:@"%@%@%@%@%@", flags & controlKey ? @"⌃" : @"", flags & optionKey ? @"⌥" : @"",
            flags & shiftKey ? @"⇧" : @"", flags & cmdKey ? @"⌘" : @"", binding[@"name"]];
}

static NSString *bindingKey(NSUInteger slot) { return slot ? @"clipboardShortcut" : @"searchShortcut"; }

static BOOL usesDefault(NSUInteger slot) {
    NSDictionary *standard = defaultBinding(slot);
    return [bindings[slot][@"key"] isEqual:standard[@"key"]] && [bindings[slot][@"flags"] isEqual:standard[@"flags"]];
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
    if (registrations[slot] && [bindings[slot][@"key"] unsignedIntValue] == key && [bindings[slot][@"flags"] unsignedIntValue] == flags) return YES;
    EventHotKeyRef next = NULL;
    if (RegisterEventHotKey(key,flags,(EventHotKeyID){'Flme',(UInt32)slot+1},GetApplicationEventTarget(),kEventHotKeyExclusive,&next)) return NO;
    if (registrations[slot]) UnregisterEventHotKey(registrations[slot]);
    registrations[slot] = next;
    bindings[slot] = binding;
    updateShortcutMenu(slot);
    return YES;
}

static void startShortcuts(void) {
    for (NSUInteger i=0; i<2; i++) {
        bindings[i] = [NSUserDefaults.standardUserDefaults dictionaryForKey:bindingKey(i)] ?: defaultBinding(i);
        registerShortcut(i,bindings[i]);
    }
}

static void saveShortcut(NSUInteger slot, NSDictionary *binding) {
    if (!registerShortcut(slot,binding)) { finishRecording(@"That shortcut is in use. Try a different one."); return; }
    [NSUserDefaults.standardUserDefaults setObject:binding forKey:bindingKey(slot)];
    finishRecording(@"");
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

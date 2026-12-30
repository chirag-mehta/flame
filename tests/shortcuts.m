#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>
#include <assert.h>

static NSStatusItem *status;
static BOOL reserved;
static BOOL clipboardBusy;
static BOOL fallbackBusy;
static NSUInteger released;
static NSUInteger refreshes;

static OSStatus systemKeys(CFArrayRef *out) {
    *out = CFBridgingRetain(@[@{(__bridge id)kHISymbolicHotKeyEnabled:@(reserved),
        (__bridge id)kHISymbolicHotKeyCode:@(kVK_Space), (__bridge id)kHISymbolicHotKeyModifiers:@(cmdKey)}]);
    return noErr;
}

static OSStatus bindKey(UInt32 key, UInt32 flags, EventHotKeyID identity, EventTargetRef target, OptionBits mode, EventHotKeyRef *out) {
    if (clipboardBusy && key == kVK_ANSI_C && flags == (cmdKey | optionKey)) return eventHotKeyExistsErr;
    if (fallbackBusy && key == kVK_Space && flags == (controlKey | optionKey)) return eventHotKeyExistsErr;
    *out = (EventHotKeyRef)(uintptr_t)(identity.id + 10);
    return noErr;
}

static OSStatus unbindKey(EventHotKeyRef key) { released++; return noErr; }

#define IS(a,b) [(a) isEqualToString:@b]
#define RegisterEventHotKey bindKey
#define UnregisterEventHotKey unbindKey
#define CopySymbolicHotKeys systemKeys
#import "../Mac/Hotkeys.h"

static void finishRecording(NSString *message) { recording = -1; }
static void shortcutStateChanged(void) { refreshes++; }

int main(void) {
    @autoreleasepool {
        reserved = YES;
        clipboardBusy = YES;
        configureShortcut(0,nil);
        configureShortcut(1,nil);
        assert(spotlightConflict && awaitingDefault[0] && awaitingDefault[1]);
        assert(sameShortcut(bindings[0],temporaryBinding(0)));
        assert(sameShortcut(bindings[1],temporaryBinding(1)));
        retryShortcuts();
        assert(!released && !refreshes);
        reserved = NO;
        recording = 1;
        retryShortcuts();
        assert(!released);
        recording = -1;
        retryShortcuts();
        assert(!spotlightConflict && !awaitingDefault[0] && usesDefault(0));
        assert(released == 1 && refreshes == 1 && awaitingDefault[1]);
        clipboardBusy = NO;
        retryShortcuts();
        assert(released == 2 && refreshes == 2 && usesDefault(1));
        reserved = YES;
        saveShortcut(0, temporaryBinding(0));
        assert(!awaitingDefault[0] && !usesDefault(0));
        saveShortcut(0,defaultBinding(0));
        assert(spotlightConflict && !usesDefault(0) && registrations[0]);
        saveShortcut(0,temporaryBinding(0));
        reserved = NO;
        retryShortcuts();
        assert(!usesDefault(0) && !awaitingDefault[0]);
        saveShortcut(0,defaultBinding(0));
        assert(usesDefault(0) && !spotlightConflict);
        registrations[0] = NULL;
        reserved = fallbackBusy = YES;
        configureShortcut(0,nil);
        assert(!registrations[0] && awaitingDefault[0]);
        reserved = NO;
        retryShortcuts();
        assert(registrations[0] && usesDefault(0));
        puts("Shortcuts: first launch, collisions, handoff, recording, reset and custom overrides passed");
    }
}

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
static NSMutableArray<NSNumber *> *events;
static NSArray<NSString *> *apps, *files;
static NSMetadataQuery *lookup;
static NSOperationQueue *searchQueue;
static id queryToken;
static NSMutableDictionary *counts, *choices;
static NSDictionary *baseline;
static NSColor *accent;
static NSCache *icons;
static NSMutableDictionary *kinds;
static double kindsUntil;
static NSInteger boardVersion;
static BOOL paused;
static NSMutableDictionary *clips;
static uint64_t serial;
static BOOL waitingForEvent;
static void emit(int code) {
    [events addObject:@(code)];
    if (waitingForEvent && events.count == 1) {
        [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
    }
}

@interface Canvas : NSView
@end
@implementation Canvas
- (BOOL)isFlipped { return YES; }
@end

#import "Mark.h"
#import "Login.h"
#import "History.h"
static BOOL protectedLocation(NSString *path);
#import "Drawing.h"

static BOOL commandHeld, commandShown;
static BOOL fullScanRequested;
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

#import "Windows.h"

@interface Window : NSPanel <NSTextFieldDelegate>
@end
@implementation Window
- (BOOL)canBecomeKeyWindow { return YES; }
- (void)controlTextDidChange:(NSNotification *)note { emit(5); }
- (void)resignKeyWindow { [super resignKeyWindow]; if (self.visible) emit(4); }
- (void)sendEvent:(NSEvent *)e {
    if (e.type == NSEventTypeFlagsChanged) trackCommand(e.modifierFlags);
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
                case kVK_ANSI_U: if (historyLocked) { emit(76); return; } break;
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
- (void)action:(NSControl *)sender {
    if (sender.tag == 78) {
        [NSUserDefaults.standardUserDefaults setBool:snappingEnabled() forKey:@"disableSnapping"];
        syncWindowKeys();
        return;
    }
    if (sender.tag == 31) fullScanRequested = YES;
    if (sender.tag == 16) {
        paused = !paused;
        [NSUserDefaults.standardUserDefaults setBool:paused forKey:@"clipboardPaused"];
        NSMenuItem *item = (NSMenuItem *)sender;
        item.title = paused ? @"Resume Clipboard History" : @"Pause Clipboard History";
        item.image = [NSImage imageWithSystemSymbolName:paused ? @"play" : @"pause" accessibilityDescription:nil];
    }
    emit((int)sender.tag);
}
@end

#import "Hotkeys.h"

static OSStatus hot(EventHandlerCallRef ref, EventRef e, void *data) {
    EventHotKeyID key;
    if (!GetEventParameter(e, kEventParamDirectObject, typeEventHotKeyID, NULL, sizeof key, NULL, &key)) {
        if (recording < 0) {
            if (key.id == 1 && !usedSearchShortcut) {
                usedSearchShortcut = YES;
                [NSUserDefaults.standardUserDefaults setBool:YES forKey:@"usedSearchShortcut"];
            }
            emit(key.id);
        }
        else finishRecording(recording + 1 == key.id ? @"" : @"That shortcut already belongs to Flame.");
    }
    return noErr;
}

#import "Index.h"

static void catalog(void) {
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        NSMutableSet *found = [NSMutableSet setWithObject:@"/System/Library/CoreServices/Finder.app"];
        for (NSString *root in @[@"/Applications", @"/System/Applications", @"/System/Library/CoreServices/Applications", [@"~/Applications" stringByExpandingTildeInPath]]) {
            NSDirectoryEnumerator *it = [NSFileManager.defaultManager enumeratorAtURL:[NSURL fileURLWithPath:root] includingPropertiesForKeys:nil options:NSDirectoryEnumerationSkipsHiddenFiles|NSDirectoryEnumerationSkipsPackageDescendants errorHandler:nil];
            for (NSURL *url in it) {
                if (it.level >= 3) [it skipDescendants];
                if (IS(url.pathExtension,"app") && !IS(url.lastPathComponent,"Flame.app")) [found addObject:url.path];
            }
        }
        if ([NSFileManager.defaultManager fileExistsAtPath:@"/Applications/Safari.app"]) [found addObject:@"/Applications/Safari.app"];
        NSArray *sorted = [found.allObjects sortedArrayUsingComparator:^NSComparisonResult(NSString *a, NSString *b) {
            return [a.lastPathComponent localizedStandardCompare:b.lastPathComponent];
        }];
        NSMutableDictionary *history = [NSMutableDictionary new];
        for (NSString *path in sorted) {
            MDItemRef item = MDItemCreate(NULL,(__bridge CFStringRef)path);
            if (!item) continue;
            NSNumber *uses = CFBridgingRelease(MDItemCopyAttribute(item,CFSTR("kMDItemUseCount")));
            NSDate *last = CFBridgingRelease(MDItemCopyAttribute(item,kMDItemLastUsedDate));
            if (uses || last) {
                double days = last ? MAX(0,-last.timeIntervalSinceNow / 86400.0) : 90;
                history[path] = @(MIN(100,uses.integerValue) * 14 / (14 + days) + 12 / (1 + days));
            }
            CFRelease(item);
        }
        dispatch_async(dispatch_get_main_queue(), ^{ baseline = history; apps = sorted; emit(20); });
    });
}

@interface ActionMenu : NSObject
@property NSInteger selected;
@end
@implementation ActionMenu
- (void)pick:(NSMenuItem *)sender { self.selected = sender.tag; }
@end

uint64_t mac_menu(SLICE(items),uint64_t right,uint64_t y) {
    NSMenu *menu = [NSMenu new];
    ActionMenu *handler = [ActionMenu new];
    handler.selected = -1;
    NSDictionary *shortcuts = @{@"Preview":@"y", @"Reveal in Finder":@"\r", @"Copy Only":@"c", @"Copy Path":@"C", @"Use Plain Text":@"\r",
        @"Edit Snippet…":@"e", @"Delete Snippet…":[NSString stringWithFormat:@"%C",(unichar)NSBackspaceCharacter]};
    NSDictionary *symbols = @{@"Open":@"arrow.up.forward.app", @"Browse Folder":@"chevron.right", @"Preview":@"eye", @"Reveal in Finder":@"folder",
        @"Copy Path":@"link", @"Copy File":@"doc.on.doc", @"Copy Only":@"doc.on.doc", @"Use Plain Text":@"textformat",
        @"Use Clipboard Item":@"arrow.turn.down.left", @"Use Snippet":@"arrow.turn.down.left", @"Use Emoji":@"arrow.turn.down.left", @"Remove from History":@"trash",
        @"Edit Snippet…":@"pencil", @"Delete Snippet…":@"trash"};
    NSInteger index = 0;
    for (NSString *label in [STR(items) componentsSeparatedByString:@"\n"]) {
        NSInteger position = index++;
        if (!label.length) { [menu addItem:NSMenuItem.separatorItem]; continue; }
        NSMenuItem *item = [menu addItemWithTitle:label action:@selector(pick:) keyEquivalent:shortcuts[label] ?: @""];
        item.target = handler;
        item.tag = position;
        if (symbols[label]) item.image = [NSImage imageWithSystemSymbolName:symbols[label] accessibilityDescription:nil];
        if (IS(label,"Use Plain Text")) item.keyEquivalentModifierMask = NSEventModifierFlagShift;
    }
    [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(right-menu.size.width,y+4) inView:surface];
    trackCommand(NSEvent.modifierFlags);
    return handler.selected;
}

static void setup(void) {
    controls = [NSMutableDictionary new];
    unused = [NSMutableSet new];
    logo = flameMark();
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
    input.textColor = cream(); input.usesSingleLineMode = YES;
    input.delegate = (Window *)panel;
    [body addSubview:input];
}

static void dismissIntro(void);
void mac_show(void) {
    dismissIntro();
    if (!panel.visible) {
        kinds = nil;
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

static void cancelSearch(void);
static NSString *fold(NSString *s);
#import "Directory.h"

void mac_hide(void) {
    cancelSearch();
    [panel orderOut:nil];
    input.stringValue = @"";
    forgetFrame();
    forgetCommand();
    if (NSApp.active && target && !target.terminated) [target activateWithOptions:0];
}

static void clipboardTick(void);
static void watchFocus(void);
static void answerDoctor(void);
static void loadPreferences(void) {
    counts = [[NSUserDefaults.standardUserDefaults dictionaryForKey:@"launches"] mutableCopy] ?: [NSMutableDictionary new];
    choices = [[NSUserDefaults.standardUserDefaults dictionaryForKey:@"choices"] mutableCopy] ?: [NSMutableDictionary new];
}

void mac_start(bool background) {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    events = [NSMutableArray new];
    clips = [NSMutableDictionary new];
    boardVersion = NSPasteboard.generalPasteboard.changeCount;
    paused = [NSUserDefaults.standardUserDefaults boolForKey:@"clipboardPaused"];
    loadPreferences();
    [NSWorkspace.sharedWorkspace.notificationCenter addObserverForName:NSWorkspaceDidActivateApplicationNotification object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) {
        NSRunningApplication *active = n.userInfo[NSWorkspaceApplicationKey];
        NSString *path = active.bundleURL.path;
        if (!path || active.activationPolicy != NSApplicationActivationPolicyRegular || ![apps containsObject:path]) return;
        counts[path] = @([counts[path] integerValue]+1);
        [NSUserDefaults.standardUserDefaults setObject:counts forKey:@"launches"];
    }];
    accent = blood();
    icons = [NSCache new]; icons.countLimit = 256;
    setup();
    EventTypeSpec spec = {kEventClassKeyboard,kEventHotKeyPressed};
    InstallApplicationEventHandler(hot,1,&spec,NULL,NULL);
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
    NSImage *symbol = flameMark(); symbol.size = NSMakeSize(20,20); symbol.template = NO;
    status.button.image = symbol;
    status.button.accessibilityLabel = @"Flame";
    status.button.toolTip = @"Flame";
    status.menu = menu;
    startShortcuts();
    [NSDistributedNotificationCenter.defaultCenter addObserverForName:@"local.chirag.Flame.Show" object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) {
        if (![n.object isKindOfClass:NSString.class]) return;
        requestedQuery = n.object;
        emit(23);
    }];
    if (!background) [NSNotificationCenter.defaultCenter addObserverForName:NSApplicationDidFinishLaunchingNotification object:nil queue:nil usingBlock:^(NSNotification *n) {
        if (!openedAtLogin()) emit(spotlightConflict ? 72 : awaitingDefault[0] ? 36 : 1);
    }];
    [NSApp finishLaunching];
    watchFocus();
    answerDoctor();
    catalog();
    warmIndex();
    [NSTimer scheduledTimerWithTimeInterval:0.35 repeats:YES block:^(NSTimer *timer){ clipboardTick(); }];
    [NSTimer scheduledTimerWithTimeInterval:2 repeats:YES block:^(NSTimer *timer){ retryShortcuts(); syncWindowKeys(); emit(13); }];
    [NSTimer scheduledTimerWithTimeInterval:300 repeats:YES block:^(NSTimer *timer){ catalog(); warmIndex(); }];
    emit(13);
}

extern void *objc_autoreleasePoolPush(void);
extern void objc_autoreleasePoolPop(void *);
uint64_t mac_event(void) {
    static void *pool;
    if (pool) objc_autoreleasePoolPop(pool);
    pool = objc_autoreleasePoolPush();
    [NSApp updateWindows];
    while (!events.count) @autoreleasepool {
        waitingForEvent = YES;
        NSEvent *e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:NSDate.distantFuture inMode:NSDefaultRunLoopMode dequeue:YES];
        waitingForEvent = NO;
        if (e) [NSApp sendEvent:e];
    }
    NSNumber *first = events.firstObject;
    [events removeObjectAtIndex:0];
    if (!first.unsignedLongLongValue && folderTask.running) [folderTask terminate];
    return first.unsignedLongLongValue;
}

static void cancelSearch(void) {
    cancelDirectory();
    if (queryToken) [NSNotificationCenter.defaultCenter removeObserver:queryToken];
    queryToken = nil;
    NSMetadataQuery *old = lookup;
    lookup = nil;
    if (old) [searchQueue addOperationWithBlock:^{ [old stopQuery]; }];
    files = @[];
    searchKinds = nil;
}

static NSPredicate *filenameQuery(NSArray<NSString *> *terms, BOOL prefix) {
    NSMutableArray *predicates = [NSMutableArray new];
    BOOL hasLongTerm = NO;
    for (NSString *term in terms) if (term.length > 1) hasLongTerm = YES;
    for (NSString *term in terms) {
        if (term.length == 1 && hasLongTerm) continue;
        [predicates addObject:prefix ? [NSPredicate predicateWithFormat:@"%K BEGINSWITH[cd] %@",NSMetadataItemFSNameKey,term]
                                     : [NSPredicate predicateWithFormat:@"%K CONTAINS[cd] %@",NSMetadataItemFSNameKey,term]];
        if (predicates.count == 8) break;
    }
    NSPredicate *predicate = predicates.firstObject;
    for (NSUInteger i=1; i<predicates.count; i++) {
        predicate = [NSCompoundPredicate orPredicateWithSubpredicates:@[predicate,predicates[i]]];
    }
    return predicate;
}

static void scheduleSearch(NSArray<NSString *> *terms, BOOL prefix) {
    if (!searchQueue) {
        searchQueue = [NSOperationQueue new];
        searchQueue.maxConcurrentOperationCount = 1;
        searchQueue.qualityOfService = NSQualityOfServiceUserInitiated;
    }
    NSMetadataQuery *task = [NSMetadataQuery new];
    lookup = task;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, prefix ? 25000000 : 55000000),dispatch_get_main_queue(),^{
        if (lookup != task) return;
        task.operationQueue = searchQueue;
        task.notificationBatchingInterval = 0.02;
        task.searchScopes = @[NSMetadataQueryUserHomeScope];
        task.predicate = filenameQuery(terms,prefix);
        queryToken = [NSNotificationCenter.defaultCenter addObserverForName:NSMetadataQueryDidFinishGatheringNotification object:task queue:searchQueue usingBlock:^(NSNotification *n) {
            [task stopQuery];
            NSMutableArray *paths = [NSMutableArray new];
            NSMutableDictionary *metadata = [NSMutableDictionary new];
            NSUInteger available = MIN(terms.count > 1 ? 20000 : 5000, task.resultCount);
            for (NSUInteger i=0; i<available && paths.count<2000; i++) @autoreleasepool {
                NSString *p = [[task resultAtIndex:i] valueForAttribute:NSMetadataItemPathKey];
                if (!included(p)) continue;
                BOOL relevant = YES;
                if (terms.count > 1) {
                    for (NSString *term in terms) {
                        if (![p localizedStandardContainsString:term]) { relevant = NO; break; }
                    }
                }
                if (!relevant) continue;
                if (protectedLocation(p)) metadata[p] = metadataKind([[task resultAtIndex:i] valueForAttribute:NSMetadataItemContentTypeKey]);
                [paths addObject:p];
            }
            NSArray *sorted = [paths sortedArrayUsingComparator:^NSComparisonResult(NSString *a, NSString *b) {
                if (a.length != b.length) return a.length < b.length ? NSOrderedAscending : NSOrderedDescending;
                return [a compare:b];
            }];
            dispatch_async(dispatch_get_main_queue(), ^{
                if (lookup != task) return;
                [NSNotificationCenter.defaultCenter removeObserver:queryToken];
                queryToken = nil;
                NSMutableOrderedSet *combined = [NSMutableOrderedSet orderedSet];
                if (!prefix) [combined addObjectsFromArray:files];
                [combined addObjectsFromArray:sorted];
                files = combined.array;
                if (!prefix && searchKinds) [metadata addEntriesFromDictionary:searchKinds];
                searchKinds = metadata;
                lookup = nil;
                if (prefix && (sorted.count < 32 || terms.count > 1 || terms.firstObject.length >= 3)) scheduleSearch(terms, NO);
                if (!lookup || sorted.count) emit(11);
            });
        }];
        [searchQueue addOperationWithBlock:^{
            if (![task startQuery]) dispatch_async(dispatch_get_main_queue(), ^{
                if (lookup == task) { cancelSearch(); emit(11); }
            });
        }];
    });
}

bool mac_query(SLICE(q)) {
    cancelSearch();
    NSString *query = STR(q);
    if (!query.length) return false;
    scheduleSearch([query componentsSeparatedByString:@" "], YES);
    return true;
}

#import "Preferences.h"

uint64_t mac_app_points(uint64_t index) {
    return index < apps.count ? [counts[apps[index]] unsignedLongLongValue] : 0;
}

uint64_t mac_count(SLICE(f)) {
    NSString *key = STR(f);
    if (IS(key,"preferencesOpen")) return prefs.visible;
    if (IS(key,"spaceConflict")) return spotlightConflict;
    if (IS(key,"login")) return loginState();
    if (IS(key,"loginSettled")) return loginSettled();
    if (IS(key,"searchPending")) return !registrations[0] ? 2 : awaitingDefault[0];
    if (IS(key,"clipboardPending")) return !registrations[1] ? 2 : awaitingDefault[1];
    if (IS(key,"teachSearch")) return !usedSearchShortcut && registrations[0];
    if (IS(key,"replacement")) return [prefs.replacement.string lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
    if ([key hasPrefix:@"project "]) return inProject([key substringFromIndex:8]);
    if (IS(key,"listing")) return directoryData.length;
    if (IS(key,"listingPending")) return directoryPending;
    if ([key hasPrefix:@"kind "]) {
        BOOL folder = NO;
        NSString *path = [key substringFromIndex:5];
        double now = CACurrentMediaTime();
        if (!kinds || now > kindsUntil) {
            kinds = [NSMutableDictionary new];
            kindsUntil = now + 1;
        }
        NSNumber *known = searchKinds[path] ?: warmKinds[path] ?: kinds[path];
        if (known) return known.unsignedLongLongValue;
        if (![NSFileManager.defaultManager fileExistsAtPath:path isDirectory:&folder]) return 0;
        BOOL package = folder && path.pathExtension.length && [NSWorkspace.sharedWorkspace isFilePackageAtPath:path];
        kinds[path] = folder && !package ? @2 : @1;
        return [kinds[path] unsignedLongLongValue];
    }
    if (IS(key,"apps")) return apps.count;
    if (IS(key,"warm")) return warm.count;
    if (IS(key,"files")) return files.count;
    if (IS(key,"waiting")) return lookup != nil;
    if (IS(key,"time")) return NSDate.date.timeIntervalSince1970;
    if (IS(key,"screenW")) return snapArea.size.width;
    if (IS(key,"screenH")) return snapArea.size.height;
    if (IS(key,"windowW")) return snapFrame.size.width;
    if (IS(key,"windowH")) return snapFrame.size.height;
    if (IS(key,"historyLocked")) return historyLocked;
    if (IS(key,"canPaste")) return CGPreflightPostEventAccess();
    if (IS(key,"trusted")) return AXIsProcessTrusted();
    if (IS(key,"paused")) return paused;
    if (IS(key,"clip")) {
        if (!newIDs.count) return 0;
        uint64_t next = [newIDs.firstObject unsignedLongLongValue];
        [newIDs removeObjectAtIndex:0];
        return next;
    }
    return [counts[key] unsignedLongLongValue] + [baseline[key] unsignedLongLongValue];
}

static NSString *fold(NSString *s) {
    return [s stringByFoldingWithOptions:NSCaseInsensitiveSearch|NSDiacriticInsensitiveSearch|NSWidthInsensitiveSearch locale:NSLocale.currentLocale];
}

static NSString *pickerName(void);
uint64_t mac_read(SLICE(f),uint64_t index,uint8_t *out,size_t cap) {
    NSString *key = STR(f), *s = @"";
    if (IS(key,"listing")) {
        if (directoryData.length > cap) return 0;
        [directoryData getBytes:out length:directoryData.length];
        return directoryData.length;
    }
    if (IS(key,"binding")) s = bindingName(bindings[index]);
    else if (IS(key,"shortcutStatus")) s = shortcutStatus();
    else if (IS(key,"version")) {
        NSDictionary *about = NSBundle.mainBundle.infoDictionary;
        s = [NSString stringWithFormat:@"%@ (%@)",about[@"CFBundleShortVersionString"],about[@"CFBundleVersion"]];
    }
    else if (IS(key,"typing")) s = pickerName();
    else if (IS(key,"pickedSnippet")) s = pickedSnippet;
    else if (IS(key,"trigger")) s = prefs.trigger.stringValue;
    else if (IS(key,"replacement")) s = prefs.replacement.string;
    else if ([key hasPrefix:@"fold "]) s = fold([key substringFromIndex:5]);
    else if (IS(key,"folderError")) s = directoryError;
    else if (IS(key,"query") || IS(key,"raw")) {
        s = [input.stringValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        if (IS(key,"query")) s = fold(s);
    } else if (IS(key,"preferred")) s = choices[fold([input.stringValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet])];
    else if (IS(key,"notice")) s = indexNotice;
    else if (IS(key,"historyNotice")) s = historyNotice;
    else if (IS(key,"clip")) s = clips[@(index)][@"title"];
    else if (IS(key,"clipKind")) s = clips[@(index)][@"kind"];
    else if (IS(key,"warm")) s = warm[index];
    else if (IS(key,"warmName")) s = fold(warm[index].lastPathComponent);
    else {
        if (index >= apps.count + files.count) return 0;
        s = index < apps.count ? apps[index] : files[index-apps.count];
        if (!IS(key,"path")) {
            s = index < apps.count ? s.lastPathComponent.stringByDeletingPathExtension : s.lastPathComponent;
            if (IS(key,"name")) s = fold(s);
        }
    }
    NSData *d = [s dataUsingEncoding:NSUTF8StringEncoding];
    if (d.length > cap || !d.length) return 0;
    memcpy(out,d.bytes,d.length);
    return d.length;
}

#import "Services.h"

bool mac_run(SLICE(k),SLICE(v),uint64_t index) {
    NSString *type = STR(k), *value = STR(v);
    if (IS(type,"Unlock History")) { unlockHistory(); return true; }
    if (IS(type,"Access")) { emit(38); return true; }
    if (IS(type,"Settings")) { emit(35); return true; }
    if (IS(type,"Show Settings")) { [NSApp activateIgnoringOtherApps:YES]; [prefs deminiaturize:nil]; [prefs makeKeyAndOrderFront:nil]; return true; }
    if (IS(type,"Edit Snippet…") || IS(type,"Delete Snippet…")) {
        pickedSnippet = value;
        emit(IS(type,"Edit Snippet…") ? 52 : 51);
        return false; // Blood opens Settings next, and that puts the launcher away.
    }
    if (IS(type,"Editor Error")) { tell(value,YES); return true; }
    if (IS(type,"Open at Login")) return openAtLogin(IS(value,"on"));
    if (IS(type,"Login Settings")) { [SMAppService openSystemSettingsLoginItems]; return true; }
    if (IS(type,"Add Folder")) { addSearchFolder(); return true; }
    if (IS(type,"Refresh")) { catalog(); warmIndex(); return true; }
    if (IS(type,"Copy Path") || IS(type,"Copy File") || IS(type,"Copy Only")) {
        if (index) {
            if (!restore(board(),clipEntry(index,YES))) return false;
            boardVersion = board().changeCount;
            return true;
        }
        [board() clearContents];
        if (IS(type,"Copy File")) return [board() writeObjects:@[[NSURL fileURLWithPath:value]]];
        return [board() setString:value forType:NSPasteboardTypeString];
    }
    if (IS(type,"Reveal in Finder")) {
        target = nil;
        [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[[NSURL fileURLWithPath:value]]];
        return true;
    }
    if (IS(type,"Google")) {
        NSURLComponents *url = [NSURLComponents componentsWithString:@"https://www.google.com/search"];
        url.queryItems = @[[NSURLQueryItem queryItemWithName:@"q" value:value]];
        url.percentEncodedQuery = [url.percentEncodedQuery stringByReplacingOccurrencesOfString:@"+" withString:@"%2B"];
        target = nil;
        return [NSWorkspace.sharedWorkspace openURL:url.URL];
    }
    if (IS(type,"File") || IS(type,"Folder") || IS(type,"Application") || IS(type,"Setting")) {
        NSURL *url = IS(type,"Setting") ? [NSURL URLWithString:value] : [NSURL fileURLWithPath:value];
        if (![NSWorkspace.sharedWorkspace openURL:url]) { [kinds removeObjectForKey:value]; return false; }
        target = nil;
        NSString *query = fold([input.stringValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet]);
        if (query.length) {
            choices[query] = value;
            [NSUserDefaults.standardUserDefaults setObject:choices forKey:@"choices"];
        }
        counts[value] = @([counts[value] integerValue]+4);
        [NSUserDefaults.standardUserDefaults setObject:counts forKey:@"launches"];
        return true;
    }
    if (IS(type,"Emoji")) countUse(value);
    return paste(type,value,index);
}

void mac_more(void) {
    dispatch_async(dispatch_get_main_queue(), ^{ emit(21); });
}

void mac_summon(SLICE(query)) {
    @autoreleasepool {
        [NSDistributedNotificationCenter.defaultCenter postNotificationName:@"local.chirag.Flame.Show" object:STR(query) userInfo:nil deliverImmediately:YES];
    }
}

#import "Doctor.h"

static void *benchmarkPool;
bool mac_prepare(bool personal) {
    benchmarkPool = objc_autoreleasePoolPush();
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
    events = [NSMutableArray new];
    if (personal) loadPreferences();
    else {
        counts = [NSMutableDictionary new];
        choices = [NSMutableDictionary new];
    }
    accent = blood();
    icons = [NSCache new];
    setup();
    catalog();
    fullScanRequested = YES;
    warmIndex();
    double deadline = CACurrentMediaTime()+30;
    double foldersDeadline = CACurrentMediaTime()+5;
    while ((!spotlightPaths || !apps || (scanning && CACurrentMediaTime() < foldersDeadline)) && CACurrentMediaTime() < deadline) {
        [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.01]];
    }
    if (folderTask.running) [folderTask terminate];
    return spotlightPaths && apps;
}

bool mac_settle(void) {
    double deadline = CACurrentMediaTime()+8;
    while ((lookup || directoryPending) && CACurrentMediaTime() < deadline) {
        [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.005]];
    }
    return !lookup && !directoryPending;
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
    objc_autoreleasePoolPop(benchmarkPool);
    benchmarkPool = objc_autoreleasePoolPush();
}

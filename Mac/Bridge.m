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
static uint64_t latest, byteCount, serial;
static id monitor;
static NSString *suffix;
static AXUIElementRef field;
static CFRange caret;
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

@interface Window : NSPanel <NSTextFieldDelegate>
@end
@implementation Window
- (BOOL)canBecomeKeyWindow { return YES; }
- (void)controlTextDidChange:(NSNotification *)note { emit(5); }
- (void)resignKeyWindow { [super resignKeyWindow]; if (self.visible) emit(4); }
- (void)sendEvent:(NSEvent *)e {
    if (e.type == NSEventTypeKeyDown && ![(NSTextView *)input.currentEditor hasMarkedText]) {
        BOOL cmd = (e.modifierFlags & NSEventModifierFlagCommand) != 0;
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
            case kVK_Return: case kVK_ANSI_KeypadEnter: emit(cmd ? 9 : (e.modifierFlags & NSEventModifierFlagShift) ? 26 : 8); return;
            case kVK_Tab: emit((e.modifierFlags & NSEventModifierFlagShift) ? 22 : 10); return;
        }
        if (cmd) {
            NSText *editor = input.currentEditor;
            switch (e.keyCode) {
                case kVK_ANSI_Comma: emit(35); return;
                case kVK_ANSI_F: if (e.modifierFlags & NSEventModifierFlagShift) { emit(29); return; } break;
                case kVK_ANSI_K: emit(27); return;
                case kVK_ANSI_Y: emit(24); return;
                case kVK_ANSI_R: emit(18); return;
                case kVK_ANSI_A: [editor selectAll:nil]; return;
                case kVK_ANSI_C: if (e.modifierFlags & NSEventModifierFlagShift) emit(25); else [editor copy:nil]; return;
                case kVK_ANSI_X: [editor cut:nil]; return;
                case kVK_ANSI_V: [editor paste:nil]; return;
            }
        }
    }
    [super sendEvent:e];
}
- (void)action:(NSControl *)sender {
    if (sender.tag == 16) {
        paused = !paused;
        [(NSMenuItem *)sender setTitle:paused ? @"Resume History" : @"Pause History"];
    }
    emit((int)sender.tag);
}
@end

#import "Hotkeys.h"

static OSStatus hot(EventHandlerCallRef ref, EventRef e, void *data) {
    EventHotKeyID key;
    if (!GetEventParameter(e, kEventParamDirectObject, typeEventHotKeyID, NULL, sizeof key, NULL, &key)) {
        if (recording < 0) emit(key.id);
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

#import "Mark.h"

static NSMutableDictionary<NSString *,NSView *> *controls;
static NSMutableSet<NSString *> *unused;
static NSScrollView *previewScroll;
static NSImage *logo;
static QLPreviewView *inspector;
static BOOL inspecting;
static void closeInspector(void) {
    [inspector close];
    [inspector removeFromSuperview];
    inspector = nil;
}

void mac_inspect(SLICE(path)) {
    inspecting = YES;
    if (!inspector) {
        inspector = [[QLPreviewView alloc] initWithFrame:NSMakeRect(317,154,345,292) style:QLPreviewViewStyleCompact];
        [surface addSubview:inspector];
    }
    NSURL *url = [NSURL fileURLWithPath:STR(path)];
    if (![inspector.previewItem isEqual:url]) inspector.previewItem = url;
}

@interface ActionMenu : NSObject
@property NSInteger selected;
@end
@implementation ActionMenu
- (void)pick:(NSMenuItem *)sender { self.selected = sender.tag; }
@end

uint64_t mac_menu(SLICE(items)) {
    NSMenu *menu = [NSMenu new];
    ActionMenu *handler = [ActionMenu new];
    handler.selected = -1;
    NSDictionary *shortcuts = @{@"Preview":@"y", @"Reveal in Finder":@"r", @"Copy Path":@"C", @"Use Plain Text":@"\r"};
    for (NSString *label in [STR(items) componentsSeparatedByString:@"\n"]) {
        NSMenuItem *item = [menu addItemWithTitle:label action:@selector(pick:) keyEquivalent:shortcuts[label] ?: @""];
        item.target = handler;
        item.tag = menu.numberOfItems-1;
        if (IS(label,"Use Plain Text")) item.keyEquivalentModifierMask = NSEventModifierFlagShift;
    }
    [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(418,448) inView:surface];
    return handler.selected;
}

@interface Caption : NSView
@property(copy) NSString *text;
@property(copy) NSString *style;
@property CGFloat size;
@end

@implementation Caption
- (BOOL)isFlipped { return YES; }
- (BOOL)isAccessibilityElement { return YES; }
- (NSString *)accessibilityRole { return NSAccessibilityStaticTextRole; }
- (NSString *)accessibilityValue { return self.text; }
- (NSView *)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirtyRect {
    BOOL action = IS(self.style,"action");
    NSFont *font = [NSFont systemFontOfSize:self.size weight:IS(self.style,"selected") ? NSFontWeightSemibold : NSFontWeightMedium];
    NSColor *color = IS(self.style,"muted") ? [NSColor colorWithWhite:0.74 alpha:1] : action ? [NSColor colorWithSRGBRed:1 green:.49 blue:.51 alpha:1] : NSColor.whiteColor;
    NSMutableParagraphStyle *paragraph = [NSMutableParagraphStyle new];
    paragraph.alignment = action ? NSTextAlignmentRight : NSTextAlignmentLeft;
    paragraph.lineBreakMode = ([self.text hasPrefix:@"/"] || [self.text containsString:@"›"]) ? NSLineBreakByTruncatingMiddle : NSLineBreakByTruncatingTail;
    [self.text drawInRect:self.bounds withAttributes:@{NSFontAttributeName:font,NSForegroundColorAttributeName:color,NSParagraphStyleAttributeName:paragraph}];
}
@end

static id control(Class cls, NSRect rect) {
    NSString *key = [NSString stringWithFormat:@"%@:%d,%d",NSStringFromClass(cls),(int)rect.origin.x,(int)rect.origin.y];
    NSView *v = controls[key];
    if (!v) {
        v = [[cls alloc] initWithFrame:rect];
        controls[key] = v;
        [surface addSubview:v positioned:cls == NSView.class ? NSWindowBelow : NSWindowAbove relativeTo:nil];
    }
    [unused removeObject:key];
    if (!NSEqualRects(v.frame,rect)) v.frame = rect;
    return v;
}

static void imageAt(NSImage *image, NSRect rect) {
    NSImageView *v = control(NSImageView.class, rect);
    if (v.image != image) {
        v.image = image;
        v.imageScaling = NSImageScaleProportionallyUpOrDown;
    }
}

static void label(NSString *text, NSRect rect, CGFloat size, NSString *style) {
    Caption *v = control(Caption.class,rect);
    if ([v.text isEqual:text] && [v.style isEqual:style] && v.size == size) return;
    v.text = [text stringByReplacingOccurrencesOfString:@"\n" withString:@" "];
    v.style = style;
    v.size = size;
    v.needsDisplay = YES;
}

void mac_finish(void) {
    if (!inspecting && inspector) closeInspector();
    for (NSString *key in unused) [controls[key] removeFromSuperview];
    [controls removeObjectsForKeys:unused.allObjects];
    [unused removeAllObjects];
    surface.hidden = NO;
}

void mac_label(SLICE(t), uint64_t x,uint64_t y,uint64_t width,uint64_t size,SLICE(style)) {
    label(STR(t),NSMakeRect(x,y,width,size+7),size,STR(style));
}

static void box(NSRect rect, NSColor *color, CGFloat radius) {
    NSView *v = control(NSView.class,rect);
    v.wantsLayer = YES;
    v.layer.cornerRadius = radius;
    v.layer.backgroundColor = color.CGColor;

}

void mac_frame(SLICE(title),SLICE(prompt),bool split) {
    inspecting = NO;
    [unused addObjectsFromArray:controls.allKeys];
    [previewScroll removeFromSuperview];
    previewScroll = nil;
    if (![input.placeholderString isEqual:STR(prompt)]) input.placeholderAttributedString = [[NSAttributedString alloc] initWithString:STR(prompt) attributes:@{NSFontAttributeName:input.font, NSForegroundColorAttributeName:[NSColor colorWithWhite:0.68 alpha:1]}];
    imageAt(logo, NSMakeRect(24,21,35,35));
    CGFloat size = IS(STR(title),"Browse") ? 19 : 25;
    if (input.font.pointSize != size) input.font = [NSFont systemFontOfSize:size weight:NSFontWeightMedium];
    label(STR(title),NSMakeRect(550,29,104,23),14,@"action");
    NSColor *line = [NSColor colorWithWhite:1 alpha:0.13];
    box(NSMakeRect(21,74,638,1),line,0);
    box(NSMakeRect(21,466,638,1),line,0);
    if (split) box(NSMakeRect(301,90,1,360),line,0);
}

void mac_row(uint64_t index,uint64_t y,uint64_t width,bool selected,SLICE(kind),SLICE(path),uint64_t clip,SLICE(title)) {
    box(NSMakeRect(12,y,width,44),selected ? [accent colorWithAlphaComponent:0.21] : NSColor.clearColor,11);
    NSString *type = STR(kind);
    NSImage *icon;
    if (IS(type,"Application") || IS(type,"File")) {
        NSString *file = STR(path);
        icon = [icons objectForKey:file];
        if (!icon) {
            icon = [NSWorkspace.sharedWorkspace iconForFile:file];
            if (icon) [icons setObject:icon forKey:file];
        }
    }
    else if (IS(type,"Folder")) icon = [NSImage imageNamed:NSImageNameFolder];
    else if (IS(type,"Preferences")) icon = logo;
    else if (IS(type,"Setting")) icon = [NSWorkspace.sharedWorkspace iconForFile:@"/System/Applications/System Settings.app"];
    else icon = [NSImage imageWithSystemSymbolName:clip ? @"doc.on.clipboard" : IS(type,"Google") ? @"globe" : @"text.quote" accessibilityDescription:type];
    imageAt(icon, NSMakeRect(26,y+7,30,30));
    NSButton *button = control(NSButton.class, NSMakeRect(12,y,width,44));
    button.bordered = NO; button.transparent = YES;
    button.accessibilityLabel = STR(title);
    if (IS(type,"File") || IS(type,"Folder")) {
        button.toolTip = [STR(path) stringByAbbreviatingWithTildeInPath];
        button.accessibilityHelp = button.toolTip;
    } else if (button.toolTip) {
        button.toolTip = nil;
        button.accessibilityHelp = nil;
    }
    button.tag = 100 + index;
    button.target = panel;
    button.action = @selector(action:);

}

static void setup(void) {
    controls = [NSMutableDictionary new];
    unused = [NSMutableSet new];
    logo = flameMark();
    panel = [[Window alloc] initWithContentRect:NSMakeRect(0,0,680,514) styleMask:NSWindowStyleMaskBorderless|NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO];
    panel.opaque = NO; panel.backgroundColor = NSColor.clearColor; panel.hasShadow = YES;
    panel.animationBehavior = NSWindowAnimationBehaviorNone;
    panel.hidesOnDeactivate = NO;
    panel.level = NSFloatingWindowLevel;
    panel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenAuxiliary;
    panel.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    NSVisualEffectView *glass = [[NSVisualEffectView alloc] initWithFrame:panel.contentView.bounds];
    glass.material = NSVisualEffectMaterialHUDWindow;
    glass.state = NSVisualEffectStateActive;
    glass.wantsLayer = YES;
    glass.layer.cornerRadius = 24;
    glass.layer.masksToBounds = YES;
    glass.layer.borderWidth = 1;
    glass.layer.borderColor = [NSColor colorWithWhite:1 alpha:0.22].CGColor;
    panel.contentView = glass;
    surface = [[Canvas alloc] initWithFrame:glass.bounds];
    surface.wantsLayer = YES;
    CAGradientLayer *gradient = CAGradientLayer.layer;
    gradient.frame = surface.bounds;
    gradient.colors = @[(id)[NSColor colorWithSRGBRed:.14 green:.065 blue:.082 alpha:.88].CGColor,
        (id)[NSColor colorWithSRGBRed:.04 green:.04 blue:.04 alpha:.9].CGColor,
        (id)[NSColor colorWithSRGBRed:.065 green:.058 blue:.067 alpha:.9].CGColor];
    gradient.startPoint = CGPointMake(0,0); gradient.endPoint = CGPointMake(1,1);
    [surface.layer addSublayer:gradient];
    [glass addSubview:surface];
    input = [[NSTextField alloc] initWithFrame:NSMakeRect(73,454,472,39)];
    input.font = [NSFont systemFontOfSize:25 weight:NSFontWeightMedium];
    input.drawsBackground = NO; input.bordered = NO; input.focusRingType = NSFocusRingTypeNone;
    input.textColor = NSColor.whiteColor; input.usesSingleLineMode = YES;
    input.delegate = (Window *)panel;
    [glass addSubview:input];
}

void mac_show(void) {
    if (!panel.visible) {
        kinds = nil;
        target = NSWorkspace.sharedWorkspace.frontmostApplication;
        NSScreen *screen = NSScreen.mainScreen;
        for (NSScreen *s in NSScreen.screens) if (NSPointInRect(NSEvent.mouseLocation,s.frame)) screen = s;
        NSRect f = screen.visibleFrame;
        [panel setFrameOrigin:NSMakePoint(round(NSMidX(f)-340),round(NSMinY(f)+(f.size.height-514)*.64))];
    }
    if (requestedQuery || !panel.visible) input.stringValue = requestedQuery ?: @"";
    requestedQuery = nil;
    [panel makeKeyAndOrderFront:nil];
    [panel makeFirstResponder:input];
    input.currentEditor.selectedRange = NSMakeRange(input.stringValue.length,0);
}

static void cancelSearch(void);
static NSString *fold(NSString *s);
#import "Directory.h"

void mac_hide(void) {
    cancelSearch();
    closeInspector();
    [panel orderOut:nil];
    input.stringValue = @"";
    surface.hidden = YES;
    [previewScroll removeFromSuperview];
    previewScroll = nil;
    for (NSView *view in controls.allValues) {
        if ([view isKindOfClass:Caption.class]) ((Caption *)view).text = nil;
        if ([view isKindOfClass:NSButton.class]) {
            view.toolTip = nil;
            view.accessibilityHelp = nil;
            view.accessibilityLabel = nil;
        }
        if ([view isKindOfClass:NSImageView.class]) ((NSImageView *)view).image = nil;
    }
    if (NSApp.active && target && !target.terminated) [target activateWithOptions:0];
}

static void clipboardTick(void);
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
    loadPreferences();
    [NSWorkspace.sharedWorkspace.notificationCenter addObserverForName:NSWorkspaceDidActivateApplicationNotification object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) {
        NSRunningApplication *active = n.userInfo[NSWorkspaceApplicationKey];
        NSString *path = active.bundleURL.path;
        if (!path || active.activationPolicy != NSApplicationActivationPolicyRegular || ![apps containsObject:path]) return;
        counts[path] = @([counts[path] integerValue]+1);
        [NSUserDefaults.standardUserDefaults setObject:counts forKey:@"launches"];
    }];
    accent = [NSColor colorWithSRGBRed:1 green:0.259 blue:0.345 alpha:1];
    icons = [NSCache new]; icons.countLimit = 256;
    setup();
    EventTypeSpec spec = {kEventClassKeyboard,kEventHotKeyPressed};
    InstallApplicationEventHandler(hot,1,&spec,NULL,NULL);
    NSMenu *menu = [NSMenu new];
    NSArray *titles = @[@"Search", @"Clipboard", @"Snippets", @"Pause History", @"Clear History", @"Search folders", @"Add Search Folder…", @"Refresh Index", @"Settings…", @"Quit Flame"];
    int tags[] = {1,2,3,16,15,30,29,31,35,0};
    for(NSUInteger i=0;i<titles.count;i++) {
        NSString *title = titles[i];
        if (i==3 || i==5 || i==8) [menu addItem:NSMenuItem.separatorItem];
        NSMenuItem *item = [menu addItemWithTitle:title action:@selector(action:) keyEquivalent:@""];
        item.target = panel; item.tag = tags[i];
    }
    status = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
    NSImage *symbol = flameMark(); symbol.size = NSMakeSize(20,20); symbol.template = NO;
    status.button.image = symbol;
    status.button.toolTip = @"Flame";
    status.menu = menu;
    startShortcuts();
    [NSDistributedNotificationCenter.defaultCenter addObserverForName:@"local.chirag.Flame.Show" object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) {
        if (![n.object isKindOfClass:NSString.class]) return;
        requestedQuery = n.object;
        emit(23);
    }];
    [NSApp finishLaunching];
    catalog();
    warmIndex();
    [NSTimer scheduledTimerWithTimeInterval:0.35 repeats:YES block:^(NSTimer *timer){ clipboardTick(); }];
    [NSTimer scheduledTimerWithTimeInterval:2 repeats:YES block:^(NSTimer *timer){ emit(13); }];
    [NSTimer scheduledTimerWithTimeInterval:300 repeats:YES block:^(NSTimer *timer){ catalog(); warmIndex(); }];
    emit(13);
    if (!background) emit(1);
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
                if (relevant) [paths addObject:p];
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

uint64_t mac_count(SLICE(f)) {
    NSString *key = STR(f);
    if (IS(key,"preferencesOpen")) return prefs.visible;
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
        NSNumber *known = kinds[path];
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
    if (IS(key,"trusted")) return AXIsProcessTrusted();
    if (IS(key,"size")) return byteCount;
    if (IS(key,"clip")) { uint64_t idNumber = latest; latest = 0; return idNumber; }
    return [counts[key] unsignedLongLongValue] + [baseline[key] unsignedLongLongValue];
}

static NSString *fold(NSString *s) {
    return [s stringByFoldingWithOptions:NSCaseInsensitiveSearch|NSDiacriticInsensitiveSearch|NSWidthInsensitiveSearch locale:NSLocale.currentLocale];
}

uint64_t mac_read(SLICE(f),uint64_t index,uint8_t *out,size_t cap) {
    NSString *key = STR(f), *s = @"";
    if (IS(key,"listing")) {
        if (directoryData.length > cap) return 0;
        [directoryData getBytes:out length:directoryData.length];
        return directoryData.length;
    }
    if (IS(key,"binding")) s = bindingName(bindings[index]);
    else if (IS(key,"shortcutStatus")) s = shortcutStatus();
    else if (IS(key,"selectedTrigger")) s = prefs.selectedTrigger;
    else if (IS(key,"trigger")) s = prefs.trigger.stringValue;
    else if (IS(key,"replacement")) s = prefs.replacement.string;
    else if ([key hasPrefix:@"fold "]) s = fold([key substringFromIndex:5]);
    else if (IS(key,"folderError")) s = directoryError;
    else if (IS(key,"query") || IS(key,"raw")) {
        s = [input.stringValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        if (IS(key,"query")) s = fold(s);
    } else if (IS(key,"preferred")) s = choices[fold([input.stringValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet])];
    else if (IS(key,"notice")) s = indexNotice;
    else if (IS(key,"clip")) s = clips[@(index)][@"title"];
    else if (IS(key,"before")) { s = suffix; suffix = nil; }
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
    if (IS(type,"Settings")) { emit(35); return true; }
    if (IS(type,"Show Settings")) { [NSApp activateIgnoringOtherApps:YES]; [prefs makeKeyAndOrderFront:nil]; return true; }
    if (IS(type,"Editor Error")) { prefs.message.stringValue = value; return true; }
    if (IS(type,"Add Folder")) { addSearchFolder(); return true; }
    if (IS(type,"Refresh")) { catalog(); warmIndex(); return true; }
    if (IS(type,"Copy Path") || IS(type,"Copy File") || IS(type,"Copy Only")) {
        if (index) {
            if (!restore(board(),clips[@(index)])) return false;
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
    accent = NSColor.systemRedColor;
    icons = [NSCache new];
    setup();
    catalog();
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

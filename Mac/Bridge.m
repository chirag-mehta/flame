#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>
#import <QuartzCore/QuartzCore.h>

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
static id queryToken;
static NSMutableDictionary *counts, *choices;
static NSDictionary *baseline;
static NSColor *accent;
static NSCache *icons;
static NSInteger boardVersion;
static BOOL paused;
static NSMutableDictionary *clips;
static uint64_t latest, byteCount, serial;
static id monitor;
static NSString *suffix;
static AXUIElementRef field;
static CFRange caret;
static void emit(int code) { [events addObject:@(code)]; }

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
        switch (e.keyCode) {
            case kVK_Escape: emit(4); return;
            case kVK_UpArrow: emit(6); return;
            case kVK_DownArrow: emit(7); return;
            case kVK_Return: case kVK_ANSI_KeypadEnter: emit(cmd ? 9 : 8); return;
            case kVK_Tab: emit((e.modifierFlags & NSEventModifierFlagShift) ? 22 : 10); return;
        }
        if (cmd) {
            NSText *editor = input.currentEditor;
            switch (e.keyCode) {
                case kVK_ANSI_R: emit(18); return;
                case kVK_ANSI_A: [editor selectAll:nil]; return;
                case kVK_ANSI_C: [editor copy:nil]; return;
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
    if (sender.tag == 17) {
        AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)@{(__bridge NSString *)kAXTrustedCheckOptionPrompt:@YES});
        return;
    }
    emit((int)sender.tag);
}
@end

static OSStatus hot(EventHandlerCallRef ref, EventRef e, void *data) {
    EventHotKeyID key;
    if (!GetEventParameter(e, kEventParamDirectObject, typeEventHotKeyID, NULL, sizeof key, NULL, &key)) emit(key.id);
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

static void imageAt(NSImage *image, NSRect rect) {
    NSImageView *v = [[NSImageView alloc] initWithFrame:rect];
    v.image = image;
    v.imageScaling = NSImageScaleProportionallyUpOrDown;
    [surface addSubview:v];
}

static void label(NSString *text, NSRect rect, CGFloat size, NSString *style) {
    NSTextField *v = [NSTextField labelWithString:text];
    v.frame = rect;
    v.font = [NSFont systemFontOfSize:size weight:IS(style,"selected") ? NSFontWeightSemibold : NSFontWeightMedium];
    v.textColor = IS(style,"muted") ? [NSColor colorWithWhite:0.74 alpha:1] : IS(style,"action") ? [NSColor colorWithSRGBRed:1 green:.49 blue:.51 alpha:1] : NSColor.whiteColor;
    if (IS(style,"action")) v.alignment = NSTextAlignmentRight;
    v.lineBreakMode = ([text hasPrefix:@"/"] || [text containsString:@"›"]) ? NSLineBreakByTruncatingMiddle : NSLineBreakByTruncatingTail;
    v.maximumNumberOfLines = 1;
    [surface addSubview:v];
}

void mac_label(SLICE(t), uint64_t x,uint64_t y,uint64_t width,uint64_t size,SLICE(style)) {
    label(STR(t),NSMakeRect(x,y,width,size+7),size,STR(style));
}

static void box(NSRect rect, NSColor *color, CGFloat radius) {
    NSView *v = [[NSView alloc] initWithFrame:rect];
    v.wantsLayer = YES;
    v.layer.cornerRadius = radius;
    v.layer.backgroundColor = color.CGColor;
    [surface addSubview:v];
}

void mac_frame(SLICE(title),SLICE(prompt),bool split) {
    surface.subviews = @[];
    input.placeholderAttributedString = [[NSAttributedString alloc] initWithString:STR(prompt) attributes:@{NSFontAttributeName:input.font, NSForegroundColorAttributeName:[NSColor colorWithWhite:0.68 alpha:1]}];
    imageAt(flameMark(), NSMakeRect(24,21,35,35));
    label(STR(title),NSMakeRect(550,29,104,23),14,@"action");
    NSColor *line = [NSColor colorWithWhite:1 alpha:0.13];
    box(NSMakeRect(21,74,638,1),line,0);
    box(NSMakeRect(21,466,638,1),line,0);
    if (split) box(NSMakeRect(301,90,1,360),line,0);
}

void mac_row(uint64_t index,uint64_t y,uint64_t width,bool selected,SLICE(kind),SLICE(path),uint64_t clip,SLICE(title)) {
    if (selected) box(NSMakeRect(12,y,width,44),[accent colorWithAlphaComponent:0.21],11);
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
    else if (IS(type,"Setting")) icon = [NSWorkspace.sharedWorkspace iconForFile:@"/System/Applications/System Settings.app"];
    else icon = [NSImage imageWithSystemSymbolName:clip ? @"doc.on.clipboard" : IS(type,"Google") ? @"globe" : @"text.quote" accessibilityDescription:type];
    imageAt(icon, NSMakeRect(26,y+7,30,30));
    NSButton *button = [[NSButton alloc] initWithFrame:NSMakeRect(12,y,width,44)];
    button.bordered = NO; button.transparent = YES;
    button.accessibilityLabel = STR(title);
    if (IS(type,"File")) {
        button.toolTip = [STR(path) stringByAbbreviatingWithTildeInPath];
        button.accessibilityHelp = button.toolTip;
    }
    button.tag = 100 + index;
    button.target = panel;
    button.action = @selector(action:);
    [surface addSubview:button];
}

static void setup(void) {
    panel = [[Window alloc] initWithContentRect:NSMakeRect(0,0,680,514) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    panel.opaque = NO; panel.backgroundColor = NSColor.clearColor; panel.hasShadow = YES;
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
        target = NSWorkspace.sharedWorkspace.frontmostApplication;
        NSScreen *screen = NSScreen.mainScreen;
        for (NSScreen *s in NSScreen.screens) if (NSPointInRect(NSEvent.mouseLocation,s.frame)) screen = s;
        NSRect f = screen.visibleFrame;
        [panel setFrameOrigin:NSMakePoint(round(NSMidX(f)-340),round(NSMinY(f)+(f.size.height-514)*.64))];
    }
    if (requestedQuery || !panel.visible) input.stringValue = requestedQuery ?: @"";
    requestedQuery = nil;
    [NSApp activateIgnoringOtherApps:YES];
    [panel makeKeyAndOrderFront:nil];
    [panel makeFirstResponder:input];
}

void mac_hide(void) {
    [panel orderOut:nil];
    input.stringValue = @"";
    surface.subviews = @[];
    if (NSApp.active && target && !target.terminated) [target activateWithOptions:0];
}

static void clipboardTick(void);
void mac_start(void) {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    events = [NSMutableArray new];
    clips = [NSMutableDictionary new];
    boardVersion = NSPasteboard.generalPasteboard.changeCount;
    counts = [[NSUserDefaults.standardUserDefaults dictionaryForKey:@"launches"] mutableCopy] ?: [NSMutableDictionary new];
    choices = [[NSUserDefaults.standardUserDefaults dictionaryForKey:@"choices"] mutableCopy] ?: [NSMutableDictionary new];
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
    EventHotKeyRef ref;
    NSMenu *menu = [NSMenu new];
    NSArray *titles = @[@"Search", @"Clipboard", @"Snippets", @"Pause History", @"Clear History", @"Enable Accessibility…", @"Quit Flame"];
    int tags[] = {1,2,3,16,15,17,0};
    for(int i=0;i<7;i++) {
        NSString *title = titles[i];
        if (i<2 && !RegisterEventHotKey(i ? kVK_ANSI_V : kVK_Space,controlKey|optionKey,(EventHotKeyID){'Flme',i+1},GetApplicationEventTarget(),0,&ref))
            title = [title stringByAppendingString:i ? @"     ⌃⌥V" : @"     ⌃⌥Space"];
        if (i==3 || i==6) [menu addItem:NSMenuItem.separatorItem];
        NSMenuItem *item = [menu addItemWithTitle:title action:@selector(action:) keyEquivalent:@""];
        item.target = panel; item.tag = tags[i];
    }
    status = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
    NSImage *symbol = flameMark(); symbol.size = NSMakeSize(20,20); symbol.template = NO;
    status.button.image = symbol;
    status.button.toolTip = @"Flame";
    status.menu = menu;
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
    emit(13); emit(1);
}

extern void *objc_autoreleasePoolPush(void);
extern void objc_autoreleasePoolPop(void *);
uint64_t mac_event(void) {
    static void *pool;
    if (pool) objc_autoreleasePoolPop(pool);
    pool = objc_autoreleasePoolPush();
    [NSApp updateWindows];
    while (!events.count) @autoreleasepool {
        NSEvent *e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate dateWithTimeIntervalSinceNow:.05] inMode:NSDefaultRunLoopMode dequeue:YES];
        if (e) [NSApp sendEvent:e];
    }
    NSNumber *first = events.firstObject;
    [events removeObjectAtIndex:0];
    return first.unsignedLongLongValue;
}

bool mac_query(SLICE(q)) {
    if (queryToken) [NSNotificationCenter.defaultCenter removeObserver:queryToken];
    queryToken = nil;
    [lookup stopQuery]; lookup = nil; files = @[];
    NSString *query = STR(q);
    if (!query.length) return false;
    NSMetadataQuery *task = [NSMetadataQuery new];
    task.notificationBatchingInterval = 0.02;
    task.searchScopes = @[NSMetadataQueryUserHomeScope];
    task.predicate = [NSPredicate predicateWithFormat:@"%K CONTAINS[cd] %@",NSMetadataItemFSNameKey,query];
    lookup = task;

    NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
    queryToken = [center addObserverForName:NSMetadataQueryDidFinishGatheringNotification object:task queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) {
        if (task != lookup) return;
        [NSNotificationCenter.defaultCenter removeObserver:queryToken]; queryToken = nil;
        [task stopQuery];
        NSMutableArray *paths = [NSMutableArray new];
        for (NSUInteger i=0;i<MIN(2000,task.resultCount);i++) {
            NSString *p = [[task resultAtIndex:i] valueForAttribute:NSMetadataItemPathKey];
            if (included(p)) [paths addObject:p];
        }
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
        NSArray *sorted = [paths sortedArrayUsingComparator:^NSComparisonResult(NSString *a, NSString *b) {
            NSInteger left = a.pathComponents.count + 10 * ([a containsString:@"/dist/"] || [a containsString:@"/build/"]);
            NSInteger right = b.pathComponents.count + 10 * ([b containsString:@"/dist/"] || [b containsString:@"/build/"]);
            if (left != right) return left < right ? NSOrderedAscending : NSOrderedDescending;
            return [a localizedStandardCompare:b];
        }];
        dispatch_async(dispatch_get_main_queue(), ^{
            if (lookup == task) { files = sorted; lookup = nil; emit(11); }
        });
        });
    }];
    if (![task startQuery]) { [NSNotificationCenter.defaultCenter removeObserver:queryToken]; lookup = nil; return false; }
    return true;
}

uint64_t mac_count(SLICE(f)) {
    NSString *key = STR(f);
    if ([key hasPrefix:@"exists "]) return [NSFileManager.defaultManager fileExistsAtPath:[key substringFromIndex:7]];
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
    if (IS(key,"query") || IS(key,"raw")) {
        s = [input.stringValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        if (IS(key,"query")) s = fold(s);
    } else if (IS(key,"preferred")) s = choices[fold([input.stringValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet])];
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
    if (IS(type,"Reveal")) {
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
    if (IS(type,"File") || IS(type,"Application") || IS(type,"Setting")) {
        target = nil;
        NSURL *url = IS(type,"Setting") ? [NSURL URLWithString:value] : [NSURL fileURLWithPath:value];
        if (![NSWorkspace.sharedWorkspace openURL:url]) { NSBeep(); return false; }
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
    dispatch_async(dispatch_get_main_queue(), ^{
        emit(21);
        [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
    });
}


void mac_summon(SLICE(query)) {
    @autoreleasepool {
        [NSDistributedNotificationCenter.defaultCenter postNotificationName:@"local.chirag.Flame.Show" object:STR(query) userInfo:nil deliverImmediately:YES];
    }
}

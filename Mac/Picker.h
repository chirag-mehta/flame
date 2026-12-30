// The menu beside the caret. picker.blood fills it. This finds a place for it and shows it without taking the keyboard.

@interface PickerPanel : NSPanel
@end
@implementation PickerPanel
- (BOOL)canBecomeKeyWindow { return NO; }
- (BOOL)canBecomeMainWindow { return NO; }
- (void)sendEvent:(NSEvent *)event { // A window that never gets the keyboard would spend the first click on itself.
    NSView *view = event.type == NSEventTypeLeftMouseDown ? [self.contentView hitTest:event.locationInWindow] : nil;
    if ([view isKindOfClass:NSButton.class]) [(NSButton *)view sendAction:((NSButton *)view).action to:((NSButton *)view).target];
    else [super sendEvent:event];
}
- (void)mouseMoved:(NSEvent *)event { // Only real movement counts, so a menu that opens under the pointer keeps its first row.
    CGFloat down = [self.contentView convertPoint:event.locationInWindow fromView:nil].y-6;
    if (down >= 0 && down < 240) emit(110+(int)(down/40));
}
@end

typedef struct { CGRect line; int kind; } Spot; // Where the typing happens, measured from the top left of the first screen.
static NSString * const spotNames[] = {@"at the caret", @"at the text field", @"in the window", @"left to the app"};
static const CGFloat pickerWidth = 320, pickerTallest = 252;
static PickerPanel *pickerPanel;
static NSView *pickerSurface;
static NSMutableDictionary<NSString *,NSView *> *pickerControls;
static NSMutableSet<NSString *> *pickerUnused;
static NSString *typedName = @"";
static BOOL pickerPlaced, pickerAbove;
static NSPoint pickerCorner; // Bottom left if the menu grows up, else top left.
static NSUInteger pickerVisit, pickerShown;
static int pickerSpot;
static NSString *focusRole; // What the app called the place you type in, for the doctor.

static NSString *pickerName(void) { return pickerPlaced ? typedName : @""; }

// In a terminal, :wq is a command and Return runs it. The others open a menu of their own when you type a colon.
static BOOL leftToApp(pid_t app) {
    static NSSet *names;
    if (!names) names = [NSSet setWithArray:@[@"com.apple.Terminal",@"com.googlecode.iterm2",@"com.mitchellh.ghostty",@"net.kovidgoyal.kitty",
        @"com.github.wez.wezterm",@"org.alacritty",@"dev.warp.Warp-Stable",@"co.zeit.hyper",
        @"com.tinyspeck.slackmacgap",@"com.hnc.Discord",@"notion.id",@"com.linear"]];
    NSString *name = [NSRunningApplication runningApplicationWithProcessIdentifier:app].bundleIdentifier;
    return name && [names containsObject:name];
}

static CGRect windowOf(pid_t app) {
    NSArray *windows = CFBridgingRelease(CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly|kCGWindowListExcludeDesktopElements,kCGNullWindowID));
    for (NSDictionary *window in windows) {
        CGRect frame;
        if ([window[(id)kCGWindowOwnerPID] intValue] != app || [window[(id)kCGWindowLayer] intValue]) continue;
        if (CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)window[(id)kCGWindowBounds],&frame) && frame.size.height > 100) return frame;
    }
    return CGRectNull;
}

static BOOL boundsOf(AXUIElementRef field, CFTypeRef range, CFStringRef question, CGRect *rect) {
    CFTypeRef value = NULL;
    if (AXUIElementCopyParameterizedAttributeValue(field,question,range,&value) || !value) return NO;
    BOOL ok = CFGetTypeID(value) == AXValueGetTypeID() && AXValueGetValue(value,kAXValueTypeCGRect,rect);
    CFRelease(value);
    return ok;
}

static BOOL believable(CGRect rect, CGRect window) { // Some apps answer with zeros or the far corner of the screen.
    return rect.size.height >= 6 && rect.size.height <= 90 && (CGRectIsNull(window) || CGRectIntersectsRect(CGRectInset(rect,-1,0),window));
}

static NSString *roleOf(AXUIElementRef element) {
    CFTypeRef role = NULL;
    AXUIElementCopyAttributeValue(element,kAXRoleAttribute,&role);
    return CFBridgingRelease(role);
}

// Asks the app where the caret is, never what the text says.
static Spot measure(AXUIElementRef owner, CGRect window) {
    CGRect rect = CGRectZero;
    Spot spot = {window,2};
    CFTypeRef field = NULL, range = NULL;
    focusRole = nil;
    if (AXUIElementCopyAttributeValue(owner,kAXFocusedUIElementAttribute,&field) || !field) return spot;
    AXUIElementRef element = (AXUIElementRef)field;
    AXUIElementSetMessagingTimeout(element,.15);
    focusRole = roleOf(element);
    CFRange selected = {0,0};
    if (!AXUIElementCopyAttributeValue(element,kAXSelectedTextRangeAttribute,&range) && range && AXValueGetValue(range,kAXValueTypeCFRange,&selected)) {
        if (boundsOf(element,range,kAXBoundsForRangeParameterizedAttribute,&rect) && believable(rect,window)) spot = (Spot){rect,0};
        else if (selected.location > 0) { // Some apps only measure real characters, so ask for the one before the caret.
            CFRange last = {selected.location-1,1};
            AXValueRef before = AXValueCreate(kAXValueTypeCFRange,&last);
            if (boundsOf(element,before,kAXBoundsForRangeParameterizedAttribute,&rect) && believable(rect,window))
                spot = (Spot){CGRectMake(CGRectGetMaxX(rect),rect.origin.y,0,rect.size.height),0};
            CFRelease(before);
        }
    }
    CFTypeRef marked = NULL;
    if (spot.kind && !AXUIElementCopyAttributeValue(element,CFSTR("AXSelectedTextMarkerRange"),&marked) && marked &&
        boundsOf(element,marked,CFSTR("AXBoundsForTextMarkerRange"),&rect) && believable(rect,window)) spot = (Spot){rect,0};
    if (marked) CFRelease(marked);
    if (spot.kind) {
        CFTypeRef origin = NULL, extent = NULL;
        CGRect frame = CGRectZero;
        AXUIElementCopyAttributeValue(element,kAXPositionAttribute,&origin);
        AXUIElementCopyAttributeValue(element,kAXSizeAttribute,&extent);
        if (origin) { AXValueGetValue(origin,kAXValueTypeCGPoint,&frame.origin); CFRelease(origin); }
        if (extent) { AXValueGetValue(extent,kAXValueTypeCGSize,&frame.size); CFRelease(extent); }
        // Chromium gives a text box but no caret. On a single line, the number of characters says roughly how far along it is.
        if (range && frame.size.height >= 6 && frame.size.height <= 260 && CGRectIntersectsRect(CGRectInset(frame,-1,0),window)) {
            CGFloat along = frame.size.height < 48 ? selected.location*7.5 : 0;
            if (along < frame.size.width) { frame.origin.x += along; frame.size.width -= along; }
            spot = (Spot){frame,1};
        } else if (frame.size.width > pickerWidth && frame.size.height > pickerTallest && CGRectContainsRect(CGRectInset(window,-2,-2),frame)) spot.line = frame;
    }
    if (range) CFRelease(range);
    CFRelease(field);
    return spot;
}

// Chromium only describes a page after someone points at it and asks what it is. Voice Control wakes it the same way.
// This is the light kind of accessibility. The full kind would tell an editor that a screen reader is running.
static BOOL wakePage(AXUIElementRef owner, CGRect area) {
    if (CGRectIsNull(area)) return NO;
    AXUIElementRef page = NULL;
    if (AXUIElementCopyElementAtPosition(owner,CGRectGetMidX(area),CGRectGetMidY(area),&page) || !page) return NO;
    BOOL asleep = [roleOf(page) isEqual:@"AXScrollArea"];
    CFRelease(page);
    return asleep;
}

// Only on its own queue. A busy app answers late, and typing must not wait for it.
static Spot findCaret(pid_t app) {
    CGRect window = windowOf(app);
    AXUIElementRef owner = AXUIElementCreateApplication(app);
    AXUIElementSetMessagingTimeout(owner,.15);
    roleOf(owner);
    Spot spot = measure(owner,window);
    if (spot.kind == 2 && wakePage(owner,spot.line)) for (int turn=0; turn<5 && spot.kind == 2; turn++) {
        usleep(60000);
        spot = measure(owner,window);
    }
    CFRelease(owner);
    return spot;
}

static void placePicker(Spot spot) {
    CGFloat top = NSMaxY(NSScreen.screens.firstObject.frame);
    NSRect line = NSMakeRect(spot.line.origin.x,top-CGRectGetMaxY(spot.line),spot.line.size.width,spot.line.size.height);
    if (CGRectIsNull(spot.line)) line = NSScreen.mainScreen.visibleFrame;
    NSRect area = NSScreen.mainScreen.visibleFrame;
    NSPoint middle = NSMakePoint(spot.kind == 2 ? NSMidX(line) : NSMinX(line)+1,NSMidY(line));
    for (NSScreen *screen in NSScreen.screens) if (NSPointInRect(middle,screen.frame)) area = screen.visibleFrame;
    CGFloat x = spot.kind == 2 ? NSMidX(line)-pickerWidth/2 : NSMinX(line)-(spot.kind == 1 && NSWidth(line) > 60 ? 0 : 32);
    pickerAbove = spot.kind == 2 || NSMinY(line)-6-pickerTallest < NSMinY(area);
    CGFloat y = spot.kind == 2 ? NSMinY(line)+MIN(140,NSHeight(line)/4) : pickerAbove ? NSMaxY(line)+6 : NSMinY(line)-6;
    if (pickerAbove) y = MIN(y,NSMaxY(area)-pickerTallest);
    pickerCorner = NSMakePoint(round(MAX(NSMinX(area)+8,MIN(x,NSMaxX(area)-pickerWidth-8))),round(y));
}

static dispatch_queue_t finder(void) {
    static dispatch_queue_t queue;
    if (!queue) queue = dispatch_queue_create("Flame.caret",dispatch_queue_attr_make_with_qos_class(NULL,QOS_CLASS_USER_INTERACTIVE,0));
    return queue;
}

// The keyboard thread reports each change to the :name being typed. An empty name means there is none any more.
static void nameChanged(NSString *name, pid_t app) {
    BOOL began = name.length && !typedName.length;
    typedName = name;
    if (!began) { if (pickerPlaced) emit(83); if (!name.length) { pickerPlaced = NO; pickerVisit++; } return; }
    NSUInteger visit = ++pickerVisit;
    pickerPlaced = NO;
    if (leftToApp(app)) { pickerSpot = 3; return; }
    dispatch_async(finder(),^{
        Spot spot = findCaret(app);
        dispatch_async(dispatch_get_main_queue(),^{
            if (visit != pickerVisit || !typedName.length) return;
            placePicker(spot);
            pickerSpot = spot.kind;
            pickerPlaced = YES;
            emit(83);
        });
    });
}

static void swapSurface(void) { // Blood draws the menu with the same calls as the launcher.
    NSView *view = surface; surface = pickerSurface; pickerSurface = view;
    NSMutableDictionary *all = controls; controls = pickerControls; pickerControls = all;
    NSMutableSet *old = unused; unused = pickerUnused; pickerUnused = old;
}

static const CGFloat pickerRound = 16;

// The edge catches light from above. A plain border has the same strength all the way round and looks drawn on.
@interface Rim : NSView
@end
@implementation Rim
- (NSView *)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirtyRect {
    NSBezierPath *edge = [NSBezierPath bezierPathWithRoundedRect:self.bounds xRadius:pickerRound yRadius:pickerRound];
    [edge appendBezierPathWithRoundedRect:NSInsetRect(self.bounds,1,1) xRadius:pickerRound-1 yRadius:pickerRound-1];
    edge.windingRule = NSWindingRuleEvenOdd;
    [[[NSGradient alloc] initWithColorsAndLocations:[cream() colorWithAlphaComponent:.16],0.0,[cream() colorWithAlphaComponent:.2],.6,[cream() colorWithAlphaComponent:.42],1.0,nil] drawInBezierPath:edge angle:90];
}
@end

@interface Ground : NSView
@end
@implementation Ground
- (NSView *)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirtyRect {
    [[[NSGradient alloc] initWithStartingColor:rgb(14,11,10) endingColor:rgb(29,24,22)] drawInRect:self.bounds angle:90];
}
@end

static void spread(NSView *view, NSView *body) {
    view.frame = body.bounds;
    view.autoresizingMask = NSViewWidthSizable|NSViewHeightSizable;
    view.wantsLayer = YES;
    view.layerContentsRedrawPolicy = NSViewLayerContentsRedrawDuringViewResize;
    [body addSubview:view];
}

// It grows out of the caret, quickly enough not to hold up a fast typist.
static void openPicker(void) {
    highContrast = NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast;
    pickerPanel.alphaValue = 0;
    [pickerPanel orderFrontRegardless];
    [NSAnimationContext runAnimationGroup:^(NSAnimationContext *step) {
        step.duration = .11;
        step.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseOut];
        pickerPanel.animator.alphaValue = 1;
    } completionHandler:^{ pickerPanel.alphaValue = 1; }];
    if (NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion) return;
    CALayer *layer = pickerPanel.contentView.layer;
    CGFloat x = 32, y = pickerAbove ? 0 : NSHeight(pickerPanel.frame);
    CATransform3D small = CATransform3DTranslate(CATransform3DScale(CATransform3DMakeTranslation(x,y,0),.95,.95,1),-x,-y,0);
    CABasicAnimation *grow = [CABasicAnimation animationWithKeyPath:@"transform"];
    grow.fromValue = [NSValue valueWithCATransform3D:small];
    grow.duration = .16;
    grow.timingFunction = [CAMediaTimingFunction functionWithControlPoints:.2 :.9 :.3 :1];
    [layer addAnimation:grow forKey:@"grow"];
}

static void makePicker(void) {
    pickerControls = [NSMutableDictionary new];
    pickerUnused = [NSMutableSet new];
    pickerPanel = [[PickerPanel alloc] initWithContentRect:NSMakeRect(0,0,pickerWidth,pickerTallest) styleMask:NSWindowStyleMaskBorderless|NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO];
    pickerPanel.title = @"Flame suggestions";
    pickerPanel.opaque = NO; pickerPanel.backgroundColor = NSColor.clearColor; pickerPanel.hasShadow = YES;
    pickerPanel.animationBehavior = NSWindowAnimationBehaviorNone;
    pickerPanel.hidesOnDeactivate = NO;
    pickerPanel.level = NSPopUpMenuWindowLevel;
    pickerPanel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces|NSWindowCollectionBehaviorFullScreenAuxiliary|NSWindowCollectionBehaviorTransient;
    pickerPanel.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    Canvas *body = [[Canvas alloc] initWithFrame:NSMakeRect(0,0,pickerWidth,pickerTallest)];
    body.wantsLayer = YES;
    body.layer.cornerRadius = pickerRound;
    body.layer.masksToBounds = YES;
    pickerPanel.contentView = body;
    spread([Ground new],body);
    pickerSurface = [[Canvas alloc] initWithFrame:body.bounds];
    [pickerSurface addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect options:NSTrackingMouseMoved|NSTrackingActiveAlways|NSTrackingInVisibleRect owner:pickerPanel userInfo:nil]];
    [body addSubview:pickerSurface];
    spread([Rim new],body);
}

void mac_picker_begin(void) {
    if (!pickerPanel) makePicker();
    swapSurface();
    [unused addObjectsFromArray:controls.allKeys];
}

void mac_picker_end(uint64_t height) {
    for (NSString *key in unused) [controls[key] removeFromSuperview];
    [controls removeObjectsForKeys:unused.allObjects];
    [unused removeAllObjects];
    swapSurface();
    BOOL show = height && pickerPlaced;
    if (show) {
        NSRect frame = NSMakeRect(pickerCorner.x,pickerAbove ? pickerCorner.y : pickerCorner.y-height,pickerWidth,height);
        if (!NSEqualRects(pickerPanel.frame,frame)) { [pickerPanel setFrame:frame display:YES]; [pickerPanel invalidateShadow]; }
        if (!pickerPanel.visible) { pickerShown++; openPicker(); }
    } else if (pickerPanel.visible) [pickerPanel orderOut:nil];
    CGRect area = pickerPanel.frame;
    area.origin.y = NSMaxY(NSScreen.screens.firstObject.frame)-NSMaxY(pickerPanel.frame);
    os_unfair_lock_lock(&typingLock);
    typingLine.shown = show;
    pickerArea = area;
    os_unfair_lock_unlock(&typingLock);
}

// A click has no key to hold, so an empty one stands in for it.
bool mac_picker_click(void) {
    CGEventRef stand = CGEventCreateKeyboardEvent(NULL,0xFF,true);
    os_unfair_lock_lock(&typingLock);
    // A key typed since the click would make this the wrong row, and the wrong length to delete.
    BOOL current = [openName isEqual:typedName] && ![events containsObject:@83];
    BOOL ready = !held && typingLine.shown && typingLine.open && current && frontApp() == typingApp;
    if (ready) pickTicket = holdPick(stand);
    os_unfair_lock_unlock(&typingLock);
    CFRelease(stand);
    return ready;
}

void mac_pick(SLICE(text), bool emoji) {
    NSString *value = STR(text);
    typedName = @"";
    pickerPlaced = NO;
    pickerVisit++;
    os_unfair_lock_lock(&typingLock);
    if (held && pickTicket == expansion) {
        heldEmoji = emoji ? value : nil;
        if (!value.length) heldPick = NO;
    }
    os_unfair_lock_unlock(&typingLock);
    if (value.length) expand(value,pickTicket);
    else settle(pickTicket);
}

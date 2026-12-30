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
@end

typedef struct { CGRect line; int kind; } Spot; // Where the typing happens, measured from the top left of the first screen.
static NSString * const spotNames[] = {@"at the caret", @"at the text field", @"in the window", @"left to the app"};
static const CGFloat pickerWidth = 320, pickerTallest = 228;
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

// Asks the app where the caret is, never what the text says. Not on the main thread, because a busy app answers late.
static Spot findCaret(pid_t app) {
    CGRect window = windowOf(app), rect = CGRectZero;
    __block Spot spot = {window,2};
    AXUIElementRef owner = AXUIElementCreateApplication(app);
    AXUIElementSetMessagingTimeout(owner,.15);
    CFTypeRef role = NULL, field = NULL, range = NULL;
    AXUIElementCopyAttributeValue(owner,kAXRoleAttribute,&role); // Chromium starts describing its pages once this is asked.
    if (role) CFRelease(role);
    if (AXUIElementCopyAttributeValue(owner,kAXFocusedUIElementAttribute,&field) || !field) { focusRole = nil; CFRelease(owner); return spot; }
    AXUIElementRef element = (AXUIElementRef)field;
    role = NULL;
    AXUIElementCopyAttributeValue(element,kAXRoleAttribute,&role);
    focusRole = CFBridgingRelease(role);
    AXUIElementSetMessagingTimeout(element,.15);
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
    if (range) CFRelease(range);
    range = NULL;
    if (spot.kind && !AXUIElementCopyAttributeValue(element,CFSTR("AXSelectedTextMarkerRange"),&range) && range &&
        boundsOf(element,range,CFSTR("AXBoundsForTextMarkerRange"),&rect) && believable(rect,window)) spot = (Spot){rect,0};
    if (range) CFRelease(range);
    if (spot.kind) {
        CFTypeRef origin = NULL, extent = NULL;
        CGRect frame = CGRectZero;
        AXUIElementCopyAttributeValue(element,kAXPositionAttribute,&origin);
        AXUIElementCopyAttributeValue(element,kAXSizeAttribute,&extent);
        if (origin) { AXValueGetValue(origin,kAXValueTypeCGPoint,&frame.origin); CFRelease(origin); }
        if (extent) { AXValueGetValue(extent,kAXValueTypeCGSize,&frame.size); CFRelease(extent); }
        if (believable(frame,window)) spot = (Spot){frame,1};
        else if (frame.size.width > pickerWidth && frame.size.height > pickerTallest && CGRectContainsRect(CGRectInset(window,-2,-2),frame)) spot.line = frame;
    }
    CFRelease(field);
    CFRelease(owner);
    return spot;
}

static void placePicker(Spot spot) {
    CGFloat top = NSMaxY(NSScreen.screens.firstObject.frame);
    NSRect line = NSMakeRect(spot.line.origin.x,top-CGRectGetMaxY(spot.line),spot.line.size.width,spot.line.size.height);
    if (CGRectIsNull(spot.line)) line = NSScreen.mainScreen.visibleFrame;
    NSRect area = NSScreen.mainScreen.visibleFrame;
    for (NSScreen *screen in NSScreen.screens) if (NSPointInRect(NSMakePoint(NSMinX(line)+1,NSMidY(line)),screen.frame)) area = screen.visibleFrame;
    CGFloat x = spot.kind == 2 ? NSMidX(line)-pickerWidth/2 : spot.kind == 1 || NSWidth(line) > 60 ? NSMinX(line) : NSMinX(line)-32;
    pickerAbove = spot.kind == 2 || NSMinY(line)-6-pickerTallest < NSMinY(area);
    CGFloat y = spot.kind == 2 ? NSMinY(line)+MIN(140,NSHeight(line)/4) : pickerAbove ? NSMaxY(line)+6 : NSMinY(line)-6;
    if (pickerAbove) y = MIN(y,NSMaxY(area)-pickerTallest);
    pickerCorner = NSMakePoint(round(MAX(NSMinX(area)+8,MIN(x,NSMaxX(area)-pickerWidth-8))),round(y));
}

// The keyboard thread reports each change to the :name being typed. An empty name means there is none any more.
static void nameChanged(NSString *name, pid_t app) {
    static dispatch_queue_t finder;
    if (!finder) finder = dispatch_queue_create("Flame.caret",dispatch_queue_attr_make_with_qos_class(NULL,QOS_CLASS_USER_INTERACTIVE,0));
    BOOL began = name.length && !typedName.length;
    typedName = name;
    if (!began) { if (pickerPlaced) emit(83); if (!name.length) { pickerPlaced = NO; pickerVisit++; } return; }
    NSUInteger visit = ++pickerVisit;
    pickerPlaced = NO;
    if (leftToApp(app)) { pickerSpot = 3; return; }
    dispatch_async(finder,^{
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
    body.layer.backgroundColor = coal().CGColor;
    body.layer.cornerRadius = 14;
    body.layer.cornerCurve = kCACornerCurveContinuous;
    body.layer.masksToBounds = YES;
    body.layer.borderWidth = 1;
    body.layer.borderColor = [cream() colorWithAlphaComponent:.16].CGColor;
    pickerPanel.contentView = body;
    pickerSurface = [[Canvas alloc] initWithFrame:body.bounds];
    [body addSubview:pickerSurface];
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
        if (!pickerPanel.visible) { pickerShown++; [pickerPanel orderFrontRegardless]; }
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
    BOOL ready = !held && typingLine.shown && typingLine.open && frontApp() == typingApp;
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

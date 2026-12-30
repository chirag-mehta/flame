static NSMenu *windowMenu;
static NSArray<NSString *> *windowCommands;
static EventHotKeyRef snapKeys[32];
static NSMapTable *savedFrames;
static NSPanel *snapPreview;
static id dragMonitor, dragWindow, snapWindow;
static CGRect dragStart, snapFrame, snapArea;
static NSScreen *dragScreen;
static NSInteger dragAction = -1;
static NSUInteger snapSlot;
static BOOL showingPreview;
static NSUInteger fitting; // The latest move. A newer one stops the older one’s retries.
static id attr(AXUIElementRef element, CFStringRef name);

static CGRect screenRect(NSRect rect) {
    return CGRectMake(rect.origin.x, NSMaxY(NSScreen.screens.firstObject.frame)-NSMaxY(rect), rect.size.width, rect.size.height);
}

static id activeWindow(void) {
    NSRunningApplication *app = panel.visible ? target : NSWorkspace.sharedWorkspace.frontmostApplication;
    if (!app || app.terminated || app.processIdentifier == getpid()) return nil;
    AXUIElementRef owner = AXUIElementCreateApplication(app.processIdentifier);
    AXUIElementSetMessagingTimeout(owner,.15);
    id window = attr(owner,kAXFocusedWindowAttribute);
    CFRelease(owner);
    if (!window) return nil;
    AXUIElementRef el = (__bridge AXUIElementRef)window;
    AXUIElementSetMessagingTimeout(el,.15);
    if ([attr(el,CFSTR("AXFullScreen")) boolValue] || [attr(el,kAXMinimizedAttribute) boolValue]) return nil;
    Boolean movable = false;
    return AXUIElementIsAttributeSettable(el,kAXPositionAttribute,&movable)==kAXErrorSuccess && movable ? window : nil;
}

static BOOL windowFrame(id window, CGRect *frame) {
    if (!window) return NO;
    AXUIElementRef el = (__bridge AXUIElementRef)window;
    id pos = attr(el,kAXPositionAttribute), size = attr(el,kAXSizeAttribute);
    return pos && size && AXValueGetValue((__bridge AXValueRef)pos,kAXValueCGPointType,&frame->origin)
        && AXValueGetValue((__bridge AXValueRef)size,kAXValueCGSizeType,&frame->size) && !CGRectIsEmpty(*frame);
}

static NSScreen *owningScreen(CGRect rect) {
    NSScreen *best = NSScreen.mainScreen;
    CGFloat largest = 0;
    for (NSScreen *screen in NSScreen.screens) {
        CGRect overlap = CGRectIntersection(rect,screenRect(screen.frame));
        CGFloat area = overlap.size.width * overlap.size.height;
        if (area > largest) { best=screen; largest=area; }
    }
    return best;
}

static BOOL setWindowValue(AXUIElementRef el,CFStringRef key,AXValueType type,const void *value) {
    AXValueRef v = AXValueCreate(type,value);
    AXError error = AXUIElementSetAttributeValue(el,key,v);
    CFRelease(v);
    return error==kAXErrorSuccess;
}

static NSString *lastMove; // For `flame doctor`.
static BOOL restoring; // The move under way puts a window back where it was.

// macOS trims a new size to the display a window is on and to what fits below its top edge, so size it, move it and
// size it again. Some apps answer late or resize in steps, so repeat until the window fits or stops changing.
static BOOL fitWindow(id window, CGRect dest, CGRect area, CGRect before, double started) {
    AXUIElementRef el = (__bridge AXUIElementRef)window;
    Boolean resize = false;
    AXUIElementSetMessagingTimeout(el,.3);
    BOOL heard = AXUIElementIsAttributeSettable(el,kAXSizeAttribute,&resize) == kAXErrorSuccess;
    if (resize) setWindowValue(el,kAXSizeAttribute,kAXValueCGSizeType,&dest.size);
    heard = setWindowValue(el,kAXPositionAttribute,kAXValueCGPointType,&dest.origin) && heard;
    if (resize) heard = setWindowValue(el,kAXSizeAttribute,kAXValueCGSizeType,&dest.size) && heard;
    CGRect actual = CGRectNull;
    BOOL known = windowFrame(window,&actual);
    BOOL fits = known && fabs(actual.size.width-dest.size.width)<1 && fabs(actual.size.height-dest.size.height)<1;
    double elapsed = CACurrentMediaTime()-started;
    BOOL placed = known && fabs(actual.origin.x-dest.origin.x)<1 && fabs(actual.origin.y-dest.origin.y)<1 && (fits || !resize);
    BOOL settled = known && heard && elapsed>.35 && CGRectEqualToRect(actual,before);
    if (known) lastMove = [NSString stringWithFormat:@"asked for %.0f × %.0f, got %.0f × %.0f in %.0f ms",dest.size.width,dest.size.height,
        actual.size.width,actual.size.height,elapsed*1000];
    if (!placed && !settled && elapsed<2) {
        NSUInteger current = fitting;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,60*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
            if (current == fitting) fitWindow(window,dest,area,actual,started);
        });
        return YES;
    }
    if (!known) return NO;
    if (restoring && (placed || settled)) [savedFrames removeObjectForKey:window];
    // A window that can't take the exact size keeps to the edge it was sent to.
    CGPoint point = dest.origin;
    if (dest.origin.x>area.origin.x && CGRectGetMaxX(dest)==CGRectGetMaxX(area)) point.x = CGRectGetMaxX(area)-actual.size.width;
    if (dest.origin.y>area.origin.y && CGRectGetMaxY(dest)==CGRectGetMaxY(area)) point.y = CGRectGetMaxY(area)-actual.size.height;
    point.x = MAX(area.origin.x,MIN(point.x,CGRectGetMaxX(area)-actual.size.width));
    point.y = MAX(area.origin.y,MIN(point.y,CGRectGetMaxY(area)-actual.size.height));
    if (!CGPointEqualToPoint(point,actual.origin)) return setWindowValue(el,kAXPositionAttribute,kAXValueCGPointType,&point);
    return YES;
}

static void endDrag(void);
void mac_end_drag(void) { endDrag(); }

bool mac_focus_window(uint64_t slot, bool preview, bool drag) {
    if (!AXIsProcessTrusted() || slot >= windowCommands.count) return false;
    if (drag && (dragAction!=(NSInteger)slot || !dragWindow)) return false;
    snapWindow = drag ? dragWindow : activeWindow();
    if (!windowFrame(snapWindow,&snapFrame)) return false;
    snapSlot = slot;
    showingPreview = preview;
    NSScreen *screen = drag ? dragScreen : owningScreen(snapFrame);
    if (slot==16 || slot==17) {
        NSArray *screens = [NSScreen.screens sortedArrayUsingComparator:^NSComparisonResult(NSScreen *a,NSScreen *b){
            CGFloat diff = NSMidX(a.frame)-NSMidX(b.frame);
            if (diff==0) diff = NSMidY(b.frame)-NSMidY(a.frame);
            return diff < 0 ? NSOrderedAscending : diff > 0 ? NSOrderedDescending : NSOrderedSame;
        }];
        if (screens.count < 2) return false;
        screen = screens[([screens indexOfObject:screen]+(slot==16 ? screens.count-1 : 1))%screens.count];
    }
    snapArea = screenRect(screen.visibleFrame);
    return true;
}

bool mac_place_window(uint64_t x,uint64_t y,uint64_t w,uint64_t h) {
    CGRect dest = CGRectMake(snapArea.origin.x+x,snapArea.origin.y+y,w,h);
    if (showingPreview) {
        if (!snapPreview) {
            snapPreview = [[NSPanel alloc] initWithContentRect:NSZeroRect styleMask:NSWindowStyleMaskBorderless|NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO];
            snapPreview.opaque = NO;
            snapPreview.backgroundColor = NSColor.clearColor;
            snapPreview.ignoresMouseEvents = YES;
            snapPreview.level = NSFloatingWindowLevel;
            snapPreview.animationBehavior = NSWindowAnimationBehaviorNone;
            snapPreview.contentView.wantsLayer = YES;
            CALayer *layer = snapPreview.contentView.layer;
            layer.backgroundColor = [accent colorWithAlphaComponent:.16].CGColor;
            layer.cornerRadius = 14;
            layer.borderWidth = 2;
            layer.borderColor = [accent colorWithAlphaComponent:.88].CGColor;
        }
        [snapPreview setFrame:NSInsetRect(screenRect(dest),5,5) display:YES];
        [snapPreview orderFrontRegardless];
        return true;
    }
    if (!savedFrames) savedFrames = [NSMapTable strongToStrongObjectsMapTable];
    NSValue *original = [savedFrames objectForKey:snapWindow];
    if (snapSlot==10) {
        if (!original) return false;
        dest = original.rectValue;
        snapArea = screenRect(owningScreen(dest).visibleFrame);
        dest.size.width = MIN(dest.size.width,snapArea.size.width);
        dest.size.height = MIN(dest.size.height,snapArea.size.height);
        dest.origin.x = MAX(snapArea.origin.x,MIN(dest.origin.x,CGRectGetMaxX(snapArea)-dest.size.width));
        dest.origin.y = MAX(snapArea.origin.y,MIN(dest.origin.y,CGRectGetMaxY(snapArea)-dest.size.height));
    }
    if (snapSlot==20) dest.origin.x = snapFrame.origin.x;
    fitting++;
    restoring = snapSlot==10;
    if (!fitWindow(snapWindow,dest,snapArea,CGRectNull,CACurrentMediaTime())) return false;
    if (!original) {
        if (savedFrames.count>=64) [savedFrames removeObjectForKey:savedFrames.keyEnumerator.nextObject];
        [savedFrames setObject:[NSValue valueWithRect:dragAction>=0 && dragWindow==snapWindow ? dragStart : snapFrame] forKey:snapWindow];
    }
    return true;
}

static NSInteger edgeAction(CGPoint p,CGRect area) {
    CGFloat x=p.x-area.origin.x, y=p.y-area.origin.y;
    BOOL left=x<=10, right=x>=area.size.width-10, top=y<=10, bottom=y>=area.size.height-10;
    if (!left && !right && !top && !bottom) return -1;
    if (x<72 || x>area.size.width-72) {
        if (y<72) return x<72 ? 4 : 5;
        if (y>area.size.height-72) return x<72 ? 6 : 7;
    }
    return left ? 0 : right ? 1 : top ? 8 : 3;
}

static void endDrag(void) {
    [snapPreview orderOut:nil];
    dragWindow = nil;
    dragScreen = nil;
    dragAction = -1;
}

static NSInteger edgeUnder(CGPoint point, NSScreen **screen) {
    for (NSScreen *candidate in NSScreen.screens) if (CGRectContainsPoint(screenRect(candidate.frame),point)) {
        *screen = candidate;
        return edgeAction(point,screenRect(candidate.visibleFrame));
    }
    return -1;
}

static BOOL trackingDrag;
static void watchWindowDrag(NSEvent *event) {
    if (event.type==NSEventTypeLeftMouseDown) {
        endDrag();
        trackingDrag = !panel.visible && !(event.modifierFlags & NSEventModifierFlagOption);
        dragStart = CGRectZero;
        return;
    }
    if (!trackingDrag) return;
    CGPoint point = CGEventGetLocation(event.CGEvent); // Where the mouse was then, even if Flame is catching up.
    if ((event.modifierFlags & NSEventModifierFlagOption) || event.type==NSEventTypeLeftMouseUp) {
        trackingDrag = NO;
        NSScreen *screen = nil;
        if (dragAction>=0 && edgeUnder(point,&screen)==dragAction && screen==dragScreen && event.type==NSEventTypeLeftMouseUp && !(event.modifierFlags & NSEventModifierFlagOption) && [activeWindow() isEqual:dragWindow])
            emit(400+(int)dragAction);
        else endDrag();
        return;
    }
    if (CGRectIsEmpty(dragStart)) {
        dragWindow = activeWindow();
        if (!windowFrame(dragWindow,&dragStart) || !CGRectContainsPoint(dragStart,point) || point.y-dragStart.origin.y>64) {
            trackingDrag=NO;
            endDrag();
        }
        return;
    }
    NSScreen *screen = nil;
    NSInteger action = edgeUnder(point,&screen);
    if (action==dragAction && (action<0 || screen==dragScreen)) return;
    [snapPreview orderOut:nil];
    dragAction = -1;
    dragScreen = nil;
    if (action<0) return;
    id window = activeWindow();
    CGRect current;
    if (![window isEqual:dragWindow] || !windowFrame(window,&current) || !CGSizeEqualToSize(current.size,dragStart.size) || CGPointEqualToPoint(current.origin,dragStart.origin)) return;
    dragWindow=window;
    dragScreen=screen;
    dragAction=action;
    emit(300+(int)action);
}

static BOOL snappingEnabled(void) {
    return ![NSUserDefaults.standardUserDefaults boolForKey:@"disableSnapping"];
}

static void syncWindowKeys(void) {
    if (!windowCommands) return;
    BOOL rectangle = [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.knollsoft.Rectangle"].count>0;
    BOOL enabled = snappingEnabled() && AXIsProcessTrusted() && !rectangle;
    static int previous = -1;
    static BOOL missing;
    int state = (rectangle ? 1 : 0) | (enabled ? 2 : 0) | (snappingEnabled() ? 4 : 0);
    if (state == previous && !missing) return; // Another app can hold a shortcut until it quits.
    previous = state;
    missing = NO;
    NSMenuItem *toggle=[windowMenu itemWithTag:78];
    toggle.state=snappingEnabled() ? NSControlStateValueOn : NSControlStateValueOff;
    toggle.title=rectangle ? @"Use shortcuts after Rectangle quits" : @"Shortcuts & edge snapping";
    for (NSUInteger i=0;i<windowCommands.count;i++) {
        NSArray *fields = [windowCommands[i] componentsSeparatedByString:@"|"];
        NSString *keys=fields[1];
        if (!enabled && snapKeys[i]) { UnregisterEventHotKey(snapKeys[i]);snapKeys[i]=NULL; }
        if (enabled && !snapKeys[i]) {
            UInt32 flags=controlKey|optionKey|([keys containsString:@"⌘"] ? cmdKey : 0)|([keys containsString:@"⇧"] ? shiftKey : 0);
            if (RegisterEventHotKey([fields[2] intValue],flags,(EventHotKeyID){'Flme',(UInt32)(200+i)},GetApplicationEventTarget(),kEventHotKeyExclusive,&snapKeys[i])) { snapKeys[i]=NULL; missing=YES; }
        }
        NSMenuItem *item=[windowMenu itemWithTag:200+i];
        item.title=snapKeys[i] ? [NSString stringWithFormat:@"%@     %@",fields[0],keys] : fields[0];
    }
    if (!enabled && dragMonitor) { [NSEvent removeMonitor:dragMonitor];dragMonitor=nil;trackingDrag=NO;endDrag(); }
    if (enabled && !dragMonitor) dragMonitor=[NSEvent addGlobalMonitorForEventsMatchingMask:NSEventMaskLeftMouseDown|NSEventMaskLeftMouseDragged|NSEventMaskLeftMouseUp handler:^(NSEvent *event){watchWindowDrag(event);}];
}

void mac_windows(SLICE(actions)) {
    windowCommands=[STR(actions) componentsSeparatedByString:@"\n"];
    if (windowCommands.count>32) {windowCommands=nil;return;}
    windowMenu=[NSMenu new];
    NSMenuItem *root=[status.menu insertItemWithTitle:@"Window" action:nil keyEquivalent:@"" atIndex:3];
    root.image=[NSImage imageWithSystemSymbolName:@"rectangle.split.2x1" accessibilityDescription:nil];
    root.submenu=windowMenu;
    for (NSUInteger i=0;i<=windowCommands.count;i++){
        if (i==4||i==8||i==11||i==16||i==windowCommands.count) [windowMenu addItem:NSMenuItem.separatorItem];
        NSMenuItem *item=[windowMenu addItemWithTitle:@"Window" action:@selector(action:) keyEquivalent:@""];
        item.tag=i==windowCommands.count ? 78 : 200+i;
        item.target=panel;
    }
    syncWindowKeys();
}

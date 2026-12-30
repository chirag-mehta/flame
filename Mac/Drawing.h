#import <ImageIO/ImageIO.h>

static BOOL highContrast;
static NSColor *rgb(CGFloat r, CGFloat g, CGFloat b) { return [NSColor colorWithSRGBRed:r/255 green:g/255 blue:b/255 alpha:1]; }
static NSColor *blood(void) { return rgb(198,29,51); }
static NSColor *ember(void) { return rgb(255,142,130); }
static NSColor *caretRed(void) { return rgb(255,77,88); }
static NSColor *coal(void) { return rgb(25,21,20); }
static NSColor *soot(void) { return rgb(17,14,13); }
static NSColor *plate(void) { return rgb(37,31,29); }
static NSColor *manila(void) { return rgb(214,184,152); }
static NSColor *cream(void) { return rgb(247,239,233); }
static NSColor *ash(void) { return highContrast ? rgb(220,210,203) : rgb(175,161,153); }
static NSColor *cinder(void) { return highContrast ? rgb(190,178,170) : rgb(140,128,121); }

static BOOL has(NSString *style, NSString *word) { return [style containsString:word]; }

static NSColor *ink(NSString *style) {
    BOOL quiet = has(style,@"quiet");
    if (has(style,@"hot")) return quiet ? rgb(255,224,218) : NSColor.whiteColor;
    if (has(style,@"alert")) return ember();
    if (has(style,@"dim")) return cinder();
    if (has(style,@"soft")) return [cream() colorWithAlphaComponent:highContrast ? 1 : .8];
    return quiet ? ash() : cream();
}

static NSAttributedString *inked(NSString *text, NSString *style, CGFloat size) {
    BOOL trail = has(style,@"trail");
    NSMutableParagraphStyle *paragraph = [NSMutableParagraphStyle new];
    paragraph.alignment = has(style,@"center") ? NSTextAlignmentCenter : has(style,@"right") ? NSTextAlignmentRight : NSTextAlignmentLeft;
    paragraph.lineBreakMode = trail || has(style,@"path") ? NSLineBreakByTruncatingMiddle : NSLineBreakByTruncatingTail;
    NSFontWeight weight = has(style,@"strong") ? NSFontWeightSemibold : has(style,@"quiet") || has(style,@"dim") ? NSFontWeightRegular : NSFontWeightMedium;
    NSFont *font = has(style,@"dim") ? [NSFont monospacedDigitSystemFontOfSize:size weight:weight] : [NSFont systemFontOfSize:size weight:weight];
    NSDictionary *plain = @{NSFontAttributeName:font, NSForegroundColorAttributeName:ink(style), NSParagraphStyleAttributeName:paragraph};
    if (!trail) return [[NSAttributedString alloc] initWithString:text ?: @"" attributes:plain];
    NSMutableDictionary *lit = [plain mutableCopy];
    lit[NSFontAttributeName] = [NSFont systemFontOfSize:size weight:NSFontWeightSemibold];
    lit[NSForegroundColorAttributeName] = has(style,@"hot") ? NSColor.whiteColor : cream();
    NSMutableAttributedString *line = [NSMutableAttributedString new];
    BOOL landmark = NO;
    for (NSString *part in [text ?: @"" componentsSeparatedByString:@"/"]) {
        [line appendAttributedString:[[NSAttributedString alloc] initWithString:part attributes:landmark ? lit : plain]];
        landmark = !landmark;
    }
    return line;
}

@interface Caption : NSView
@property(copy) NSString *text;
@property(copy) NSString *style;
@property CGFloat size;
@end
@implementation Caption
- (BOOL)isFlipped { return YES; }
- (BOOL)isAccessibilityElement { return !has(self.style,@"dim"); }
- (NSString *)accessibilityRole { return NSAccessibilityStaticTextRole; }
- (NSString *)accessibilityValue { return has(self.style,@"trail") ? [self.text stringByReplacingOccurrencesOfString:@"/" withString:@""] : self.text; }
- (NSView *)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirtyRect {
    // Apple draws these emoji in one dark grey, for light backgrounds. On Flame's they would vanish.
    static NSSet *grey;
    if (!grey) grey = [NSSet setWithArray:[@"➕ ➖ ➗ 🟰 ✖️ ✔️ ➰ ➿ 〰️ ©️ ®️ ™️ 🔙 🔚 🔛 🔜 🔝 💱 💲 🐾 👣" componentsSeparatedByString:@" "]];
    BOOL lighten = [grey containsObject:self.text];
    CGContextRef context = NSGraphicsContext.currentContext.CGContext;
    if (lighten) CGContextBeginTransparencyLayer(context,NULL);
    [inked(self.text,self.style,self.size) drawInRect:self.bounds];
    if (!lighten) return;
    [cream() setFill];
    NSRectFillUsingOperation(self.bounds,NSCompositingOperationSourceAtop);
    CGContextEndTransparencyLayer(context);
}
@end

@interface Shape : NSView
@end
@implementation Shape
- (BOOL)isFlipped { return YES; }
- (NSView *)hitTest:(NSPoint)point { return nil; }
@end

@interface IconView : NSImageView
@end
@implementation IconView
- (BOOL)isAccessibilityElement { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }
@end

static NSFont *capFont(void) { return [NSFont systemFontOfSize:11.5 weight:NSFontWeightMedium]; }
static CGFloat capWidth(NSString *cap) {
    return cap.length ? MAX(22,ceil([cap sizeWithAttributes:@{NSFontAttributeName:capFont()}].width)+12) : 0;
}

@interface Hint : NSButton
@property(copy) NSString *word;
@property(copy) NSString *cap;
@property(copy) NSString *style;
@end
@implementation Hint
- (BOOL)isFlipped { return YES; }
- (BOOL)wantsUpdateLayer { return NO; }
- (NSView *)hitTest:(NSPoint)point { return self.tag ? [super hitTest:point] : nil; }
- (void)drawRect:(NSRect)dirtyRect {
    if (self.highlighted) CGContextSetAlpha(NSGraphicsContext.currentContext.CGContext,.6);
    CGFloat tail = capWidth(self.cap), width = NSWidth(self.bounds);
    if (self.word.length) [inked(self.word,self.style,13) drawInRect:NSMakeRect(0,3,width-tail-(tail ? 7 : 0),19)];
    if (!tail) return;
    BOOL hot = has(self.style,@"hot");
    NSRect cap = NSMakeRect(width-tail,1,tail,20);
    NSColor *fill = hot ? [NSColor colorWithWhite:0 alpha:.24] : [cream() colorWithAlphaComponent:.12];
    [fill setFill];
    [[NSBezierPath bezierPathWithRoundedRect:cap xRadius:5.5 yRadius:5.5] fill];
    NSMutableParagraphStyle *center = [NSMutableParagraphStyle new];
    center.alignment = NSTextAlignmentCenter;
    [self.cap drawInRect:NSOffsetRect(cap,0,3) withAttributes:@{NSFontAttributeName:capFont(), NSForegroundColorAttributeName:hot ? NSColor.whiteColor : cream(), NSParagraphStyleAttributeName:center}];
}
@end

static NSMutableDictionary<NSString *,NSView *> *controls;
static NSMutableSet<NSString *> *unused;
static NSImage *logo;

static NSString *at(NSRect rect) { return [NSString stringWithFormat:@"%d,%d",(int)rect.origin.x,(int)rect.origin.y]; }

static id control(Class cls, NSString *name, NSRect rect) {
    NSString *key = [NSString stringWithFormat:@"%@:%@",NSStringFromClass(cls),name];
    NSView *v = controls[key];
    if (!v) {
        v = [[cls alloc] initWithFrame:rect];
        controls[key] = v;
        BOOL behind = cls == NSButton.class || (cls == Shape.class && !IS(name,"thumb") && ![name hasPrefix:@"tile"]);
        [surface addSubview:v positioned:behind ? NSWindowBelow : NSWindowAbove relativeTo:nil];
    }
    [unused removeObject:key];
    if (!NSEqualRects(v.frame,rect)) v.frame = rect;
    return v;
}

static IconView *picture(NSImage *image, NSRect rect, NSImageScaling scaling, NSColor *tint) {
    IconView *v = control(IconView.class,at(rect),rect);
    if (v.image != image) v.image = image;
    if (v.imageScaling != scaling) v.imageScaling = scaling;
    if (v.contentTintColor != tint && ![v.contentTintColor isEqual:tint]) v.contentTintColor = tint;
    return v;
}

static NSImage *glyph(NSString *name, CGFloat size) {
    NSString *key = [NSString stringWithFormat:@"symbol:%@:%g",name,size];
    NSImage *image = [icons objectForKey:key];
    if (!image) {
        NSImageSymbolConfiguration *shape = [NSImageSymbolConfiguration configurationWithPointSize:size weight:NSFontWeightMedium];
        image = [[NSImage imageWithSystemSymbolName:name accessibilityDescription:nil] imageWithSymbolConfiguration:shape];
        if (image) [icons setObject:image forKey:key];
    }
    return image;
}

static NSImage *fileIcon(NSString *path) {
    NSImage *image = [icons objectForKey:path];
    if (!image) {
        image = [NSWorkspace.sharedWorkspace iconForFile:path];
        if (image) [icons setObject:image forKey:path];
    }
    return image;
}

static void speak(NSWindow *window, NSString *text) {
    if (!window || !text.length || !NSWorkspace.sharedWorkspace.voiceOverEnabled) return;
    NSAccessibilityPostNotificationWithUserInfo(window,NSAccessibilityAnnouncementRequestedNotification,
        @{NSAccessibilityAnnouncementKey:text, NSAccessibilityPriorityKey:@(NSAccessibilityPriorityHigh)});
}

static void press(NSRect rect, NSInteger tag, NSString *name, NSString *help, BOOL selected) {
    NSButton *v = control(NSButton.class,at(rect),rect);
    if (!v.transparent) {
        v.title = @"";
        v.bordered = NO;
        v.transparent = YES;
        v.refusesFirstResponder = YES;
        v.target = panel;
        v.action = @selector(action:);
    }
    v.tag = tag;
    v.accessibilityLabel = name;
    v.accessibilityHelp = help;
    v.accessibilitySelected = selected;
    if (v.toolTip != help && ![v.toolTip isEqual:help]) v.toolTip = help;
}

static NSString *thumbKey(uint64_t clip) { return [NSString stringWithFormat:@"clip:%llu",clip]; }

static NSMutableSet<NSNumber *> *pendingThumbnails;

static void decodeImage(NSData *imageData, NSNumber *archived, CGFloat edge, void (^complete)(NSImage *)) {
    static NSOperationQueue *decoders;
    if (!decoders) {
        decoders = [NSOperationQueue new];
        decoders.maxConcurrentOperationCount = 8;
        decoders.qualityOfService = NSQualityOfServiceUserInitiated;
    }
    dispatch_queue_t reader = historyQueue;
    [decoders addOperationWithBlock:^{
        NSDictionary *options = @{
            (__bridge NSString *)kCGImageSourceCreateThumbnailFromImageAlways: @YES,
            (__bridge NSString *)kCGImageSourceCreateThumbnailWithTransform: @YES,
            (__bridge NSString *)kCGImageSourceShouldCacheImmediately: @YES,
            (__bridge NSString *)kCGImageSourceThumbnailMaxPixelSize: @(edge*2)
        };
        NSData *data = imageData;
        if (!data && archived && reader) {
            __block NSArray *items;
            dispatch_sync(reader,^{ items = readItems(archived); });
            NSDictionary *first = items.firstObject;
            data = first[NSPasteboardTypePNG] ?: first[NSPasteboardTypeTIFF] ?: first[@"public.jpeg"];
        }
        CGImageSourceRef source = data ? CGImageSourceCreateWithData((__bridge CFDataRef)data,NULL) : NULL;
        CGImageRef thumb = source ? CGImageSourceCreateThumbnailAtIndex(source,0,(__bridge CFDictionaryRef)options) : NULL;
        if (source) CFRelease(source);
        dispatch_async(dispatch_get_main_queue(), ^{
            if (!thumb) { complete(nil); return; }
            CGFloat w = CGImageGetWidth(thumb), h = CGImageGetHeight(thumb);
            CGFloat scale = MIN(1,edge/MAX(w,h));
            complete([[NSImage alloc] initWithCGImage:thumb size:NSMakeSize(w*scale,h*scale)]);
            CGImageRelease(thumb);
        });
    }];
}

static NSImage *thumbnail(uint64_t clip) {
    if (!pendingThumbnails) pendingThumbnails = [NSMutableSet new];
    NSImage *ready = [icons objectForKey:thumbKey(clip)];
    if (ready || !IS(clips[@(clip)][@"kind"],"Image") || [pendingThumbnails containsObject:@(clip)]) return ready;
    NSData *data = clips[@(clip)][@"image"] ?: [payloads objectForKey:@(clip)][@"image"];
    [pendingThumbnails addObject:@(clip)];
    decodeImage(data,@(clip),32,^(NSImage *small){
        if (!small) return;
        [pendingThumbnails removeObject:@(clip)];
        if (!clips[@(clip)]) return;
        [icons setObject:small forKey:thumbKey(clip)];
        emit(67);
    });
    return nil;
}

static QLPreviewView *inspector;
static BOOL inspecting;
static void closeInspector(void) {
    [inspector close];
    [inspector removeFromSuperview];
    inspector = nil;
}

void mac_inspect(SLICE(path),uint64_t x,uint64_t y,uint64_t width,uint64_t height) {
    inspecting = YES;
    if (!inspector) {
        inspector = [[QLPreviewView alloc] initWithFrame:NSMakeRect(x,y,width,height) style:QLPreviewViewStyleCompact];
        [surface addSubview:inspector];
    }
    NSURL *url = [NSURL fileURLWithPath:STR(path)];
    if (![inspector.previewItem isEqual:url]) inspector.previewItem = url;
}

static NSView *previewView;
static NSString *previewKey;
static BOOL previewing;
static NSDictionary *loadedPreview;
static void finishClipPreview(uint64_t index, NSDictionary *entry) {
    if (![previewKey isEqual:thumbKey(index)]) return;
    loadedPreview = entry;
    [previewView removeFromSuperview];
    previewView = nil;
}
static void closePreview(void) {
    [previewView removeFromSuperview];
    previewView = nil;
    previewKey = nil;
    loadedPreview = nil;
}

void mac_preview(uint64_t index,SLICE(text),uint64_t x,uint64_t y,uint64_t width,uint64_t height) {
    previewing = YES;
    NSString *plain = STR(text) ?: @"";
    NSString *key = index ? thumbKey(index) : [@"text:" stringByAppendingString:plain];
    if (previewView && [previewKey isEqual:key]) return;
    NSDictionary *entry = [previewKey isEqual:key] ? loadedPreview : nil;
    closePreview();
    previewKey = key;
    NSRect rect = NSMakeRect(x,y,width,height);
    if (!entry && index) entry = clipEntry(index,NO);
    NSData *image = entry[@"image"];
    if (image.length) {
        NSImageView *view = [[NSImageView alloc] initWithFrame:rect];
        view.image = [icons objectForKey:thumbKey(index)] ?: glyph(@"photo",28);
        __weak NSImageView *current = view;
        decodeImage(image, nil, MAX(width,height), ^(NSImage *result) {
            if (result) current.image = result;
        });
        view.imageScaling = NSImageScaleProportionallyDown;
        view.accessibilityLabel = @"Copied image";
        previewView = view;
    } else {
        NSScrollView *scroll = [NSTextView scrollableTextView];
        scroll.frame = rect;
        scroll.drawsBackground = NO;
        scroll.autohidesScrollers = YES;
        NSTextView *view = (NSTextView *)scroll.documentView;
        view.editable = NO;
        view.drawsBackground = NO;
        view.textContainer.lineFragmentPadding = 0;
        view.string = entry ? entry[@"text"] : plain;
        view.font = [NSFont systemFontOfSize:15];
        view.textColor = cream();
        NSData *data = [entry[@"items"] firstObject][NSPasteboardTypeRTF];
        if (data.length && data.length < 1000000) {
            NSAttributedString *rich = [[NSAttributedString alloc] initWithRTF:data documentAttributes:nil];
            if (rich) {
                NSRange all = NSMakeRange(0,rich.length);
                [view.textStorage setAttributedString:rich];
                [view.textStorage removeAttribute:NSBackgroundColorAttributeName range:all];
                [view.textStorage addAttribute:NSForegroundColorAttributeName value:cream() range:all];
            }
        }
        previewView = scroll;
    }
    [surface addSubview:previewView];
}

void mac_frame(SLICE(prompt),uint64_t x,uint64_t y,uint64_t width,uint64_t height,uint64_t size) {
    static NSString *shown;
    static CGFloat line;
    inspecting = previewing = NO;
    [unused addObjectsFromArray:controls.allKeys];
    NSString *text = STR(prompt);
    if (!line || input.font.pointSize != size) {
        input.font = [NSFont systemFontOfSize:size weight:NSFontWeightMedium];
        line = ceil(input.cell.cellSize.height);
        shown = nil;
    }
    if (![shown isEqual:text]) {
        shown = text;
        input.placeholderAttributedString = [[NSAttributedString alloc] initWithString:text attributes:@{NSFontAttributeName:input.font, NSForegroundColorAttributeName:cinder()}];
        input.accessibilityLabel = text;
    }
    NSRect rect = NSMakeRect(x,y+floor((height-line)/2),width,line);
    if (!NSEqualRects(input.frame,rect)) input.frame = rect;
}

void mac_mark(uint64_t x,uint64_t y,uint64_t size,bool working) {
    IconView *v = picture(logo,NSMakeRect(x,y,size,size),NSImageScaleProportionallyUpOrDown,nil);
    BOOL burning = [v.layer animationForKey:@"burn"] != nil;
    if (burning == working) return;
    if (!working) { [v.layer removeAnimationForKey:@"burn"]; return; }
    if (NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion) return;
    v.wantsLayer = YES;
    CABasicAnimation *burn = [CABasicAnimation animationWithKeyPath:@"opacity"];
    burn.fromValue = @1;
    burn.toValue = @.45;
    burn.duration = .55;
    burn.autoreverses = YES;
    burn.repeatCount = HUGE_VALF;
    burn.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseInEaseOut];
    burn.beginTime = [v.layer convertTime:CACurrentMediaTime() fromLayer:nil]+.25;
    [v.layer addAnimation:burn forKey:@"burn"];
}

// A surface that stands a little above the one behind it: lighter at the top, with a thin edge.
static void lift(CALayer *layer, CGFloat radius, NSColor *top, NSColor *bottom, NSColor *edge) {
    layer.backgroundColor = NSColor.clearColor.CGColor;
    layer.cornerRadius = radius;
    layer.cornerCurve = kCACornerCurveContinuous;
    layer.masksToBounds = YES;
    layer.borderWidth = .5;
    layer.borderColor = edge.CGColor;
    CAGradientLayer *light = [CAGradientLayer layer];
    light.frame = layer.bounds;
    light.colors = @[(id)top.CGColor,(id)bottom.CGColor];
    light.startPoint = CGPointMake(.5,0);
    light.endPoint = CGPointMake(.5,1);
    [layer addSublayer:light];
}

static const CGFloat popupRound = 16;

// The edge of a popup catches light from above. A plain border is as strong all the way round and looks drawn on.
@interface Rim : NSView
@end
@implementation Rim
- (NSView *)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirtyRect {
    NSBezierPath *edge = [NSBezierPath bezierPathWithRoundedRect:self.bounds xRadius:popupRound yRadius:popupRound];
    [edge appendBezierPathWithRoundedRect:NSInsetRect(self.bounds,1,1) xRadius:popupRound-1 yRadius:popupRound-1];
    edge.windingRule = NSWindingRuleEvenOdd;
    [[[NSGradient alloc] initWithColorsAndLocations:[cream() colorWithAlphaComponent:.16],0.0,[cream() colorWithAlphaComponent:.2],.6,[cream() colorWithAlphaComponent:.42],1.0,nil] drawInBezierPath:edge angle:90];
}
@end

@interface Ground : NSView
@property NSColor *top, *bottom;
@end
@implementation Ground
- (NSView *)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirtyRect { [[[NSGradient alloc] initWithStartingColor:self.bottom endingColor:self.top] drawInRect:self.bounds angle:90]; }
@end

static void spread(NSView *view, NSView *body) {
    view.frame = body.bounds;
    view.autoresizingMask = NSViewWidthSizable|NSViewHeightSizable;
    view.wantsLayer = YES;
    view.layerContentsRedrawPolicy = NSViewLayerContentsRedrawDuringViewResize;
    [body addSubview:view];
}

// Opens a popup out of one of its corners, quickly enough not to hold up a fast typist.
static void unfold(CALayer *layer, CGFloat x, CGFloat y, BOOL fade) {
    if (fade) {
        CABasicAnimation *show = [CABasicAnimation animationWithKeyPath:@"opacity"];
        show.fromValue = @0;
        show.duration = .11;
        show.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseOut];
        [layer addAnimation:show forKey:@"show"];
    }
    if (NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion) return;
    CATransform3D small = CATransform3DTranslate(CATransform3DScale(CATransform3DMakeTranslation(x,y,0),.95,.95,1),-x,-y,0);
    CABasicAnimation *grow = [CABasicAnimation animationWithKeyPath:@"transform"];
    grow.fromValue = [NSValue valueWithCATransform3D:small];
    grow.duration = .16;
    grow.timingFunction = [CAMediaTimingFunction functionWithControlPoints:.2 :.9 :.3 :1];
    [layer addAnimation:grow forKey:@"grow"];
}

// Blood draws a popup with the same calls as the launcher, on a surface of its own.
static void swapSurface(NSView *__strong *view, NSMutableDictionary *__strong *all, NSMutableSet *__strong *old) {
    NSView *front = surface; surface = *view; *view = front;
    NSMutableDictionary *shown = controls; controls = *all; *all = shown;
    NSMutableSet *spare = unused; unused = *old; *old = spare;
}

static void dropUnused(void) {
    for (NSString *key in unused) [controls[key] removeFromSuperview];
    [controls removeObjectsForKeys:unused.allObjects];
    [unused removeAllObjects];
}

void mac_box(SLICE(style),uint64_t x,uint64_t y,uint64_t width,uint64_t height) {
    NSString *look = STR(style);
    Shape *v = control(Shape.class,look,NSMakeRect(x,y,width,height));
    v.wantsLayer = YES;
    if (v.layer.backgroundColor) return;
    if (IS(look,"pick")) { lift(v.layer,10,rgb(158,24,44),rgb(108,13,30),[ember() colorWithAlphaComponent:.55]); return; }
    if ([look hasPrefix:@"tile"]) { lift(v.layer,8,[cream() colorWithAlphaComponent:.24],[cream() colorWithAlphaComponent:.14],[cream() colorWithAlphaComponent:.34]); return; }
    NSColor *fill = IS(look,"hot") ? accent : IS(look,"plate") ? plate() : IS(look,"deep") ? soot() : [cream() colorWithAlphaComponent:IS(look,"thumb") ? .4 : IS(look,"thread") ? .34 : .13];
    v.layer.backgroundColor = fill.CGColor;
    v.layer.cornerRadius = IS(look,"chip") ? 9 : IS(look,"thumb") ? 1.5 : IS(look,"thread") ? 1 : 0;
}

// Red, green, blue and opacity, one byte each.
void mac_paint(uint64_t colour,uint64_t x,uint64_t y,uint64_t width,uint64_t height,uint64_t round) {
    NSRect rect = NSMakeRect(x,y,width,height);
    Shape *v = control(Shape.class,[@"tile paint " stringByAppendingString:at(rect)],rect);
    v.wantsLayer = YES;
    // Mixed with the launcher's own black, or a see-through colour would change with the row behind it.
    v.layer.backgroundColor = [coal() blendedColorWithFraction:(colour & 255)/255.0 ofColor:rgb(colour >> 24 & 255,colour >> 16 & 255,colour >> 8 & 255)].CGColor;
    v.layer.cornerRadius = round;
    v.layer.cornerCurve = kCACornerCurveContinuous;
    v.layer.borderWidth = 1;
    v.layer.borderColor = [cream() colorWithAlphaComponent:.3].CGColor;
}

void mac_symbol(SLICE(name),uint64_t x,uint64_t y,uint64_t width,uint64_t height,uint64_t size,SLICE(style)) {
    picture(glyph(STR(name),size),NSMakeRect(x,y,width,height),NSImageScaleNone,ink(STR(style)));
}

void mac_button(uint64_t tag,SLICE(name),uint64_t x,uint64_t y,uint64_t width,uint64_t height,bool selected) {
    NSString *text = STR(name);
    press(NSMakeRect(x,y,width,height),tag,text,text,selected);
}

void mac_label(SLICE(t),uint64_t x,uint64_t y,uint64_t width,uint64_t size,SLICE(s)) {
    NSString *text = STR(t), *style = STR(s);
    if (text.length > 400) text = [text substringToIndex:[text rangeOfComposedCharacterSequenceAtIndex:400].location];
    text = [text stringByReplacingOccurrencesOfString:@"\n" withString:@" "];
    NSRect rect = NSMakeRect(x,y,width,size+7);
    Caption *v = control(Caption.class,at(rect),rect);
    if ([v.text isEqual:text] && [v.style isEqual:style] && v.size == size) return;
    v.text = text;
    v.style = style;
    v.size = size;
    v.needsDisplay = YES;
    [v.layer removeAnimationForKey:@"late"];
    if (!has(style,@"late")) return;
    v.wantsLayer = YES;
    CAKeyframeAnimation *wait = [CAKeyframeAnimation animationWithKeyPath:@"opacity"];
    wait.values = @[@0,@0,@1];
    wait.keyTimes = @[@0,@.7,@1];
    wait.duration = .45;
    [v.layer addAnimation:wait forKey:@"late"];
}

uint64_t mac_hint(uint64_t tag,SLICE(w),SLICE(k),uint64_t anchor,uint64_t y,SLICE(s)) {
    NSString *word = STR(w), *cap = STR(k), *style = STR(s);
    CGFloat lead = word.length ? MIN(320,ceil(inked(word,style,13).size.width)+1) : 0, tail = capWidth(cap);
    CGFloat width = lead+tail+(lead && tail ? 7 : 0);
    CGFloat x = has(style,@"left") ? anchor : has(style,@"center") ? round(anchor-width/2) : anchor-width;
    NSRect rect = NSMakeRect(x,y,width,22);
    Hint *v = control(Hint.class,word.length ? word : [cap stringByAppendingString:at(rect)],rect); // Several rows can show ⌘.
    v.tag = tag;
    if ([v.word isEqual:word] && [v.cap isEqual:cap] && [v.style isEqual:style]) return width;
    v.title = @"";
    v.bordered = NO;
    v.refusesFirstResponder = YES;
    v.target = panel;
    v.action = @selector(action:);
    v.word = word;
    v.cap = cap;
    v.style = style;
    v.accessibilityElement = tag > 0;
    v.accessibilityLabel = word.length ? word : cap;
    v.accessibilityHelp = cap;
    v.needsDisplay = YES;
    return width;
}

static NSString *announced;

void mac_row(uint64_t index,uint64_t y,uint64_t width,bool selected,SLICE(kind),SLICE(path),uint64_t clip,SLICE(title),SLICE(detail)) {
    NSString *type = STR(kind), *value = STR(path), *about = STR(detail);
    NSRect spot = NSMakeRect(24,y+8,32,32);
    NSColor *tint = selected ? NSColor.whiteColor : ash();
    NSImageScaling fit = NSImageScaleProportionallyUpOrDown;
    BOOL located = IS(type,"File") || IS(type,"Folder");
    if (IS(type,"File") && protectedLocation(value)) picture(glyph(@"doc",22),spot,fit,ash());
    else if (IS(type,"Application") || IS(type,"File")) picture(fileIcon(value),spot,fit,nil);
    else if (IS(type,"Window")) picture(glyph(@"rectangle.split.2x1",22),spot,fit,tint);
    else if (IS(type,"Setting")) picture(fileIcon(@"/System/Applications/System Settings.app"),spot,fit,nil);
    else if (IS(type,"Preferences")) picture(logo,spot,fit,nil);
    else if (IS(type,"Folder")) picture(glyph(@"folder.fill",22),spot,NSImageScaleNone,selected ? NSColor.whiteColor : manila());
    else if (IS(type,"Google")) picture(glyph(@"globe",21),spot,NSImageScaleNone,tint);
    else if (clip) {
        NSString *form = clips[@(clip)][@"kind"];
        NSImage *small = thumbnail(clip);
        NSString *symbol = IS(form,"Image") ? @"photo" : IS(form,"File") ? @"doc" : IS(form,"Rich text") ? @"textformat" : @"text.alignleft";
        if (small) picture(small,spot,NSImageScaleProportionallyDown,nil);
        else picture(glyph(symbol,18),spot,NSImageScaleNone,tint);
    }
    if (located) about = [about stringByReplacingOccurrencesOfString:@"/" withString:@""];
    NSString *spoken = about.length ? [NSString stringWithFormat:@"%@, %@",STR(title),about] : STR(title);
    press(NSMakeRect(0,y,width,48),100+index,spoken,located ? value.stringByAbbreviatingWithTildeInPath : nil,selected);
    if (selected && ![announced isEqual:spoken]) {
        announced = spoken;
        speak(panel,spoken);
    }
}

void mac_finish(void) {
    if (!inspecting && inspector) closeInspector();
    if (!previewing && previewView) closePreview();
    dropUnused();
    surface.hidden = NO;
}

static void forgetFrame(void) {
    closeInspector();
    closePreview();
    announced = nil;
    surface.hidden = YES;
    for (NSView *view in controls.allValues) {
        [view.layer removeAllAnimations];
        if ([view isKindOfClass:Caption.class]) ((Caption *)view).text = nil;
        if ([view isKindOfClass:Hint.class]) ((Hint *)view).word = nil;
        if ([view isKindOfClass:IconView.class]) ((IconView *)view).image = nil;
        if ([view isKindOfClass:NSButton.class]) {
            view.toolTip = nil;
            view.accessibilityHelp = nil;
            view.accessibilityLabel = nil;
        }
    }
}

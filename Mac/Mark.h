static NSImage *flameMark(void) {
    return [NSImage imageWithSize:NSMakeSize(32,32) flipped:YES drawingHandler:^BOOL(NSRect r) {
        NSBezierPath *outer = [NSBezierPath bezierPath];
        [outer moveToPoint:NSMakePoint(15,0.5)];
        [outer curveToPoint:NSMakePoint(21,15) controlPoint1:NSMakePoint(21,4) controlPoint2:NSMakePoint(24,10)];
        [outer curveToPoint:NSMakePoint(26,10) controlPoint1:NSMakePoint(24,14) controlPoint2:NSMakePoint(25,12)];
        [outer curveToPoint:NSMakePoint(17,31) controlPoint1:NSMakePoint(33,23) controlPoint2:NSMakePoint(24,31)];
        [outer curveToPoint:NSMakePoint(5,13) controlPoint1:NSMakePoint(7,31) controlPoint2:NSMakePoint(1,23)];
        [outer lineToPoint:NSMakePoint(8,17)];
        [outer curveToPoint:NSMakePoint(15,0.5) controlPoint1:NSMakePoint(7,10) controlPoint2:NSMakePoint(17,8)];
        [outer closePath];
        NSGradient *g = [[NSGradient alloc] initWithColors:@[
            [NSColor colorWithSRGBRed:1 green:.48 blue:.42 alpha:1],
            [NSColor colorWithSRGBRed:1 green:.09 blue:.225 alpha:1],
            [NSColor colorWithSRGBRed:.81 green:.035 blue:.22 alpha:1]]];
        [g drawInBezierPath:outer angle:95];
        NSBezierPath *core = [NSBezierPath bezierPath];
        [core moveToPoint:NSMakePoint(17,13)];
        [core curveToPoint:NSMakePoint(19,23) controlPoint1:NSMakePoint(21,17) controlPoint2:NSMakePoint(17,19)];
        [core lineToPoint:NSMakePoint(22,20)];
        [core curveToPoint:NSMakePoint(16,31) controlPoint1:NSMakePoint(24,26) controlPoint2:NSMakePoint(20,30)];
        [core curveToPoint:NSMakePoint(17,13) controlPoint1:NSMakePoint(4,25) controlPoint2:NSMakePoint(16,20)];
        [core closePath];
        [[[NSGradient alloc] initWithStartingColor:[NSColor colorWithSRGBRed:1 green:.63 blue:.41 alpha:1] endingColor:[NSColor colorWithSRGBRed:1 green:.96 blue:.93 alpha:1]] drawInBezierPath:core angle:90];
        return YES;
    }];
}

#import <Cocoa/Cocoa.h>
#import "Mark.h"

int main(void) {
    @autoreleasepool {
        for (int size=16;size<=512;size*=2) {
            if (size == 64) continue;
            for (int scale=1;scale<=2;scale++) {
                int px = size * scale;
                NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:px pixelsHigh:px bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
                NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
                NSAffineTransform *t = NSAffineTransform.transform;
                [t scaleBy:px/128.0]; [t concat];
                NSBezierPath *tile = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(6,6,116,116) xRadius:27 yRadius:27];
                [[[NSGradient alloc] initWithStartingColor:[NSColor colorWithWhite:.04 alpha:1] endingColor:[NSColor colorWithSRGBRed:.23 green:.09 blue:.1 alpha:1]] drawInBezierPath:tile angle:60];
                [flameMark() drawInRect:NSMakeRect(19,20,90,90)];
                NSString *file = [NSString stringWithFormat:@"build/Flame.iconset/icon_%dx%d%@.png",size,size,scale==1 ? @"" : @"@2x"];
                if (![[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:file atomically:YES]) return 1;
            }
        }
    }
}

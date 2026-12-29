#import "../Mac/Bridge.m"
#include <assert.h>

static void verifyCopy(void) {
    NSPasteboard *pb = [NSPasteboard pasteboardWithUniqueName];
    NSPasteboardItem *a = [NSPasteboardItem new], *b = [NSPasteboardItem new];
    [a setString:@"Flame" forType:NSPasteboardTypeString];
    [a setString:@"{\\rtf1\\ansi\\b Flame}" forType:NSPasteboardTypeRTF];
    [a setString:@"<strong>Flame</strong>" forType:NSPasteboardTypeHTML];
    NSData *png = [[[NSBitmapImageRep alloc] initWithData:flameMark().TIFFRepresentation] representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    [b setData:png forType:NSPasteboardTypePNG];
    assert(([pb writeObjects:@[a,b]]));
    NSDictionary *saved = snapshot(pb);
    assert(restore(pb,saved));
    assert([snapshot(pb)[@"items"] isEqual:saved[@"items"]]);
    assert([[pb.pasteboardItems.lastObject dataForType:NSPasteboardTypePNG] isEqual:png]);
    [pb clearContents];
    [pb setString:@"excluded" forType:@"org.nspasteboard.ConcealedType"];
    assert(!snapshot(pb));
    [pb releaseGlobally];
    puts("Private pasteboard: plain, HTML, RTF, PNG, multi-item and concealed checks passed");
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        events = [NSMutableArray new];
        accent = NSColor.redColor;
        verifyCopy();
        NSDictionary *item = @{NSMetadataItemFSNameKey: @"Assets"};
        assert([filenameQuery(@[@"studio", @"assets"], YES) evaluateWithObject:item]);
        assert([filenameQuery(@[@"assets", @"studio"], YES) evaluateWithObject:item]);
        NSDictionary *compound = @{NSMetadataItemFSNameKey: @"studio-site-assets"};
        assert(![filenameQuery(@[@"assets"], YES) evaluateWithObject:compound]);
        assert([filenameQuery(@[@"assets"], NO) evaluateWithObject:compound]);
        assert(!included(@"/code/node_modules/pkg/assets"));
        assert(!included(@"/code/.cache/assets"));
        catalog();
        double boot = CACurrentMediaTime();
        while (!apps && CACurrentMediaTime()-boot < 8) [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.005]];
        printf("Apps %lu loaded in %.1fms\n", apps.count,(CACurrentMediaTime()-boot)*1000);
        for (NSString *candidate in @[@"ChatGPT",@"Cursor",@"Safari"]) {
            NSString *path = [NSString stringWithFormat:@"/Applications/%@.app",candidate];
            if (![NSFileManager.defaultManager fileExistsAtPath:path]) continue;
            NSUInteger idx = [apps indexOfObject:path];
            uint8_t name[100] = {0};
            if (idx != NSNotFound) mac_read((const uint8_t *)"name",4,idx,name,99);
            printf("%s: %s, rank seed %lld\n", candidate.UTF8String, name, [baseline[path] longLongValue]);
        }
        double start = CACurrentMediaTime();
        warmIndex();
        while (!spotlightPaths && CACurrentMediaTime()-start < 30) [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.005]];
        printf("Warm index: %lu entries, %lu assets in %.2f seconds\n",warm.count,[warm filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"SELF ENDSWITH[cd] %@",@"/assets"]].count,CACurrentMediaTime()-start);
        assert(warm.count > 0);
        for (NSString *term in @[@"assets", @"saf", @"zzzz-flamenomatch-78787", @"assets", @"project assets", @"assets project", @"project public assets"]) {
            double t = CACurrentMediaTime();
            assert(mac_query((const uint8_t *)term.UTF8String,strlen(term.UTF8String)));
            while (lookup && CACurrentMediaTime()-t < 6) [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.005]];
            assert(!lookup);
            printf("%s: %.1f ms Spotlight + path sort, %lu results\n",term.UTF8String,(CACurrentMediaTime()-t)*1000,files.count);
        }
    }
}

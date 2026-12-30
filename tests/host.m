#import "../Mac/Bridge.m"
#include <assert.h>

#import "history.m"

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
    verifyHistory(saved);
    assert(restore(pb,saved));
    assert([snapshot(pb)[@"items"] isEqual:saved[@"items"]]);
    assert([[pb.pasteboardItems.lastObject dataForType:NSPasteboardTypePNG] isEqual:png]);
    [pb clearContents];
    [pb setString:@"excluded" forType:@"org.nspasteboard.ConcealedType"];
    assert(!snapshot(pb));
    [pb releaseGlobally];
    puts("Private pasteboard: plain, HTML, RTF, PNG, multi-item and concealed checks passed");
}

static void verifyDrawing(void) {
    icons = [NSCache new];
    clips = [NSMutableDictionary new];
    clips[@1] = @{@"image":flameMark().TIFFRepresentation, @"kind":@"Image"};
    assert(!thumbnail(1));
    double start=CACurrentMediaTime();
    while (![icons objectForKey:thumbKey(1)] && CACurrentMediaTime()-start < 4) {
        [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.01]];
    }
    NSImage *icon = [icons objectForKey:thumbKey(1)];
    assert(icon && icon.size.width <= 32 && icon.size.height <= 32);
    mac_discard(1);
    assert(![icons objectForKey:thumbKey(1)]);
    assert(!clips[@1]);
    NSString *trail = @"Work  ›  /North/  ›  build";
    NSAttributedString *shown = inked(trail,@"trail quiet",13);
    assert([shown.string isEqual:@"Work  ›  North  ›  build"]);
    NSRange name = [shown.string rangeOfString:@"North"];
    assert(![[shown attributesAtIndex:0 effectiveRange:nil] isEqual:[shown attributesAtIndex:name.location effectiveRange:nil]]);
    puts("Drawing: duplicate path emphasis and thumbnail lifetime passed");
}

static void verifyPreferences(void) {
    assert([bindingName(defaultBinding(0)) isEqual:@"⌘Space"]);
    assert([bindingName(defaultBinding(1)) isEqual:@"⌥⌘C"]);
    assert([bindingName(temporaryBinding(0)) isEqual:@"⌃⌥Space"]);
    assert([bindingName(temporaryBinding(1)) isEqual:@"⌃⌥V"]);
    assert([NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:spotlightShortcutsURL()]);
    NSMutableDictionary *spotlight = [@{(__bridge id)kHISymbolicHotKeyCode:@(kVK_Space),
        (__bridge id)kHISymbolicHotKeyModifiers:@(cmdKey), (__bridge id)kHISymbolicHotKeyEnabled:@YES} mutableCopy];
    assert(systemUsesSpace(@[spotlight]));
    spotlight[(__bridge id)kHISymbolicHotKeyEnabled] = @NO;
    assert(!systemUsesSpace(@[spotlight]));
    spotlight[(__bridge id)kHISymbolicHotKeyEnabled] = @YES;
    spotlight[(__bridge id)kHISymbolicHotKeyModifiers] = @(optionKey|cmdKey);
    assert(!systemUsesSpace(@[spotlight]));
    for (int i=0;i<2;i++) assert([NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:privacyPane(i)]);
    setup();
    NSEvent *comma = [NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:NSEventModifierFlagCommand timestamp:0 windowNumber:panel.windowNumber context:nil characters:@"," charactersIgnoringModifiers:@"," isARepeat:NO keyCode:kVK_ANSI_Comma];
    [panel sendEvent:comma];
    assert([events.lastObject intValue] == 35);
    [events removeAllObjects];
    mac_preferences(37,true);
    NSString *sample = [@"sample🌻" stringByPaddingToLength:16000 withString:@"x" startingAtIndex:0];
    mac_widget((uint8_t *)"text",4,0,(uint8_t *)sample.UTF8String,strlen(sample.UTF8String),0,0,460,130);
    size_t n = mac_count((uint8_t *)"replacement",11);
    assert(n == strlen(sample.UTF8String));
    NSMutableData *data = [NSMutableData dataWithLength:n];
    assert(mac_read((uint8_t *)"replacement",11,0,data.mutableBytes,n)==n);
    assert(!memcmp(data.bytes,sample.UTF8String,n));
    puts("Preferences: default shortcuts, Command-comma, privacy URL handlers and long Unicode text passed");
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        events = [NSMutableArray new];
        accent = NSColor.redColor;
        verifyCopy();
        verifyPreferences();
        verifyDrawing();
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

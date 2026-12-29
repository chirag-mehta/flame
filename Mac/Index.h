static NSArray<NSString *> *warm;
static BOOL included(NSString *p) {
    return p && ![p containsString:@"/."] && ![p containsString:@"/Library/"] && ![p containsString:@".app/"] &&
        !IS(p.pathExtension,"app") && ![p containsString:@"/node_modules/"] && ![p containsString:@"/vendor/"];
}

static NSArray *projectNames(void) {
    NSURL *binary = NSBundle.mainBundle.executableURL;
    if (!IS(binary.lastPathComponent,"Flame")) return @[];
    NSTask *task = [NSTask new];
    task.executableURL = binary;
    task.arguments = @[@"--scan"];
    NSPipe *pipe = [NSPipe pipe];
    task.standardOutput = pipe;
    if (![task launchAndReturnError:nil]) return @[];
    NSData *data = [pipe.fileHandleForReading readDataToEndOfFile];
    [task waitUntilExit];
    if (task.terminationStatus) return @[];
    return [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] ?: @[];
}

static void warmIndex(void) {
    NSArray *previous = counts.allKeys;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0), ^{
        NSMutableOrderedSet *paths = [NSMutableOrderedSet new];
        for (NSString *p in previous) if (included(p) && [NSFileManager.defaultManager fileExistsAtPath:p]) [paths addObject:p];
        [paths addObjectsFromArray:projectNames()];
        NSUInteger limit = paths.count + 30000;
        for (NSString *filter in @[@"kMDItemLastUsedDate >= $time.today(-60)", @"kMDItemContentType == 'public.folder'"]) {
            MDQueryRef q = MDQueryCreate(NULL,(__bridge CFStringRef)filter,NULL,NULL);
            if (!q) continue;
            MDQuerySetSearchScope(q,(__bridge CFArrayRef)@[NSHomeDirectory()],0);
            if (MDQueryExecute(q,kMDQuerySynchronous)) {
                CFIndex n = MDQueryGetResultCount(q);
                for (CFIndex i=0; i<n && paths.count < limit; i++) @autoreleasepool {
                    MDItemRef item = (MDItemRef)MDQueryGetResultAtIndex(q,i);
                    NSString *path = CFBridgingRelease(MDItemCopyAttribute(item,kMDItemPath));
                    if (included(path) && ![path containsString:@"/dist/"] && ![path containsString:@"/build/"]) [paths addObject:path];
                }
            }
            CFRelease(q);
        }
        NSArray *result = [paths.array sortedArrayUsingComparator:^NSComparisonResult(NSString *a, NSString *b) {
            if (a.length != b.length) return a.length < b.length ? NSOrderedAscending : NSOrderedDescending;
            return [a compare:b];
        }];
        dispatch_async(dispatch_get_main_queue(), ^{ warm = result; emit(19); });
    });
}

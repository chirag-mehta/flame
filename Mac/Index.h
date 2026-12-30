static NSArray<NSString *> *warm;
static BOOL included(NSString *p) {
    return p && ![p containsString:@"/."] && ![p containsString:@"/Library/"] && ![p containsString:@".app/"] &&
        !IS(p.pathExtension,"app") && ![p containsString:@"/node_modules/"] && ![p containsString:@"/vendor/"];
}

static NSString *indexNotice;
static NSString *missingRoot;
static NSUInteger indexGeneration;
static NSTask *folderTask;
static NSDictionary<NSString *,NSNumber *> *warmKinds, *searchKinds;

static BOOL protectedLocation(NSString *path) {
    static NSArray<NSString *> *prefixes;
    static dispatch_once_t once;
    dispatch_once(&once,^{
        NSString *home = NSHomeDirectory();
        prefixes = @[[home stringByAppendingString:@"/Desktop/"], [home stringByAppendingString:@"/Documents/"],
                     [home stringByAppendingString:@"/Downloads/"]];
    });
    for (NSString *prefix in prefixes) if ([path hasPrefix:prefix]) return YES;
    return NO;
}

static NSNumber *metadataKind(NSString *type) {
    return IS(type,"public.folder") ? @2 : @1;
}

static void configureScan(NSTask *task, BOOL full, NSArray<NSString *> *picked) {
    task.arguments = full ? @[@"index"] : @[@"--background-index"];
    if (full || !picked.count) return;
    NSMutableDictionary *env = [NSProcessInfo.processInfo.environment mutableCopy];
    env[@"FLAME_PICKED_ROOTS"] = [picked componentsJoinedByString:@"\n"];
    task.environment = env;
}

static NSDictionary *projectNames(NSTask *task) {
    NSURL *binary = NSBundle.mainBundle.executableURL.URLByResolvingSymlinksInPath;
    if (!IS(binary.lastPathComponent,"Flame")) return nil;
    task.executableURL = binary;
    NSPipe *pipe = [NSPipe pipe];
    task.standardOutput = pipe;
    if (![task launchAndReturnError:nil]) return nil;
    NSData *data = [pipe.fileHandleForReading readDataToEndOfFile];
    [task waitUntilExit];
    if (task.terminationStatus) return nil;
    return [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
}

static NSArray *spotlightPaths, *projectPaths;
static NSSet<NSString *> *explicitProjectPaths;

static BOOL inProject(NSString *path) {
    return [explicitProjectPaths containsObject:path];
}
static BOOL scanning, refreshRequested;

static void publishIndex(void) {
    warm = [(projectPaths ?: @[]) arrayByAddingObjectsFromArray:spotlightPaths ?: @[]];
    emit(19);
}

static void scanFolders(void) {
    if (scanning) { refreshRequested = YES; return; }
    scanning = YES;
    NSTask *task = [NSTask new];
    configureScan(task,fullScanRequested,[NSUserDefaults.standardUserDefaults stringArrayForKey:@"pickedSearchFolders"]);
    fullScanRequested = NO;
    folderTask = task;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0), ^{
        NSDictionary *scan = projectNames(task);
        dispatch_async(dispatch_get_main_queue(), ^{
            scanning = NO;
            folderTask = nil;
            missingRoot = [scan[@"unavailable"] firstObject];
            if (missingRoot) indexNotice = [NSString stringWithFormat:@"Check access to %@",missingRoot.lastPathComponent];
            else if (!scan) indexNotice = @"Folder scan failed";
            else if ([scan[@"limited"] boolValue]) indexNotice = @"Folder scan limit reached";
            else indexNotice = nil;
            NSMenuItem *item = [status.menu itemWithTag:30];
            item.hidden = !indexNotice;
            item.title = indexNotice ?: @"Search folders";
            item.toolTip = missingRoot;
            explicitProjectPaths = [NSSet setWithArray:scan[@"paths"] ?: @[]];
            projectPaths = [(scan[@"paths"] ?: @[]) arrayByAddingObjectsFromArray:scan[@"discovered"] ?: @[]];
            publishIndex();
            if (refreshRequested) { refreshRequested = NO; scanFolders(); }
        });
    });
}

static void warmIndex(void) {
    scanFolders();
    NSUInteger generation = ++indexGeneration;
    NSArray *previous = counts.allKeys;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0), ^{
        NSMutableOrderedSet *paths = [NSMutableOrderedSet new];
        NSMutableDictionary *metadata = [NSMutableDictionary new];
        for (NSString *p in previous) if (included(p) && !protectedLocation(p)) [paths addObject:p];
        NSUInteger limit = paths.count + 30000;
        for (NSString *filter in @[@"kMDItemLastUsedDate >= $time.today(-60)", @"kMDItemContentType == 'public.folder'", @"kMDItemContentTypeTree == 'public.content'"]) {
            BOOL content = [filter containsString:@"public.content"];
            if (content) limit = paths.count + 5000;
            MDQueryRef q = MDQueryCreate(NULL,(__bridge CFStringRef)filter,NULL,NULL);
            if (!q) continue;
            MDQuerySetSearchScope(q,(__bridge CFArrayRef)@[NSHomeDirectory()],0);
            if (content) MDQuerySetMaxCount(q, 8000);
            if (MDQueryExecute(q,kMDQuerySynchronous)) {
                CFIndex n = MDQueryGetResultCount(q);
                for (CFIndex i=0; i<n && paths.count < limit; i++) @autoreleasepool {
                    MDItemRef item = (MDItemRef)MDQueryGetResultAtIndex(q,i);
                    NSString *path = CFBridgingRelease(MDItemCopyAttribute(item,kMDItemPath));
                    if (!included(path) || [path containsString:@"/dist/"] || [path containsString:@"/build/"]) continue;
                    BOOL protected = protectedLocation(path);
                    if (content && !protected) continue;
                    if (protected) metadata[path] = metadataKind(CFBridgingRelease(MDItemCopyAttribute(item,kMDItemContentType)));
                    [paths addObject:path];
                }
            }
            CFRelease(q);
        }
        NSArray *result = [paths.array sortedArrayUsingComparator:^NSComparisonResult(NSString *a, NSString *b) {
            if (a.length != b.length) return a.length < b.length ? NSOrderedAscending : NSOrderedDescending;
            return [a compare:b];
        }];
        dispatch_async(dispatch_get_main_queue(), ^{
            if (generation != indexGeneration) return;
            warmKinds = metadata;
            spotlightPaths = result;
            publishIndex();
        });
    });
}

static void addSearchFolder(void) {
    [NSApp activateIgnoringOtherApps:YES];
    NSOpenPanel *picker = [NSOpenPanel openPanel];
    picker.canChooseDirectories = YES;
    picker.canChooseFiles = NO;
    picker.prompt = @"Add to Flame";
    picker.message = @"Search this folder and the names of files inside it.";
    if (missingRoot) picker.directoryURL = [NSURL fileURLWithPath:missingRoot.stringByDeletingLastPathComponent];
    if ([picker runModal] != NSModalResponseOK) return;
    NSString *folder = picker.URL.path;
    if (!folder.length || IS(folder,"/") || [folder rangeOfCharacterFromSet:NSCharacterSet.newlineCharacterSet].location != NSNotFound) {
        NSBeep();
        return;
    }
    NSString *dir = [@"~/Library/Application Support/Flame" stringByExpandingTildeInPath];
    NSString *file = [dir stringByAppendingPathComponent:@"roots.txt"];
    NSError *error = nil;
    NSFileManager *manager = NSFileManager.defaultManager;
    if (![manager createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:&error]) {
        [NSApp presentError:error];
        return;
    }
    NSString *old = [manager fileExistsAtPath:file] ? [NSString stringWithContentsOfFile:file encoding:NSUTF8StringEncoding error:&error] : @"";
    if (!old) { [NSApp presentError:error]; return; }
    if (![[old componentsSeparatedByString:@"\n"] containsObject:folder]) {
        NSString *next = [NSString stringWithFormat:@"%@%@%@\n",old,old.length && ![old hasSuffix:@"\n"] ? @"\n" : @"",folder];
        if (![next writeToFile:file atomically:YES encoding:NSUTF8StringEncoding error:&error]) {
            [NSApp presentError:error];
            return;
        }
    }
    if (protectedLocation([folder stringByAppendingString:@"/"])) {
        NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
        NSArray *picked = [defaults stringArrayForKey:@"pickedSearchFolders"] ?: @[];
        if (![picked containsObject:folder]) [defaults setObject:[picked arrayByAddingObject:folder] forKey:@"pickedSearchFolders"];
    }
    emit(20);
    scanFolders();
}

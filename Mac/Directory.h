static NSUInteger directoryGeneration;
static BOOL directoryPending;
static NSData *directoryData;
static NSString *directoryError;

static void cancelDirectory(void) {
    directoryGeneration++;
    directoryPending = NO;
    directoryData = nil;
    directoryError = nil;
}

void mac_directory(SLICE(path)) {
    cancelSearch();
    NSString *dir = STR(path);
    NSUInteger generation = directoryGeneration;
    directoryPending = YES;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
        NSError *error = nil;
        NSURL *url = [NSURL fileURLWithPath:dir isDirectory:YES];
        NSArray *keys = @[NSURLIsDirectoryKey,NSURLIsPackageKey,NSURLIsHiddenKey];
        NSArray *urls = [NSFileManager.defaultManager contentsOfDirectoryAtURL:url includingPropertiesForKeys:keys options:0 error:&error];
        NSMutableArray *items = [NSMutableArray new];
        for (NSURL *child in urls) @autoreleasepool {
            NSDictionary *properties = [child resourceValuesForKeys:keys error:nil];
            NSString *name = child.lastPathComponent;
            if ([properties[NSURLIsHiddenKey] boolValue] && ![name hasPrefix:@"."]) continue;
            BOOL folder = [properties[NSURLIsDirectoryKey] boolValue] && ![properties[NSURLIsPackageKey] boolValue];
            [items addObject:@{@"name":name, @"key":fold(name), @"folder":@(folder)}];
        }
        [items sortUsingComparator:^NSComparisonResult(NSDictionary *a, NSDictionary *b) {
            NSComparisonResult order = [b[@"folder"] compare:a[@"folder"]];
            return order ?: [a[@"name"] localizedStandardCompare:b[@"name"]];
        }];
        NSData *data = urls ? [NSJSONSerialization dataWithJSONObject:items options:0 error:&error] : nil;
        dispatch_async(dispatch_get_main_queue(), ^{
            if (generation != directoryGeneration) return;
            directoryPending = NO;
            directoryData = data;
            directoryError = error.localizedDescription ?: @"Unable to read this folder";
            emit(34);
        });
    });
}

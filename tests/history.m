#include <sys/stat.h>

static void settleHistory(void) {
    dispatch_sync(historyQueue,^{});
    __block BOOL done = NO;
    dispatch_async(dispatch_get_main_queue(),^{ done = YES; });
    while (!done) [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.01]];
}

// An early build saved clips with a Keychain key. The next build must stay usable before and after the one approval.
static void verifyMigration(NSDictionary *sample) {
    NSURL *folder = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString]];
    NSURL *keys = [folder URLByAppendingPathComponent:@"history.key"];
    startHistory(folder,0);
    for (int i=1;i<=6;i++) storeEntry(@(i*1000000),sample);
    settleHistory();
    NSData *raw = [NSData dataWithContentsOfURL:keys];
    keychainKey = (SecKeyRef)CFBridgingRetain(keyFromData(raw));
    mac_history_finish();
    assert([NSFileManager.defaultManager removeItemAtURL:keys error:nil]);
    [clips removeAllObjects];
    startHistory(folder,0);
    settleHistory();
    assert(historyLocked && !clips.count && !keychainPrompts);
    storeEntry(@7000000,sample);
    settleHistory();
    assert(clips.count==1 && [clipEntry(7000000,YES)[@"text"] isEqual:@"Flame"]);
    unlockHistory();
    unlockHistory();
    settleHistory();
    assert(historyLocked && keychainPrompts==1 && clips.count==1);
    approves = YES;
    unlockHistory();
    mac_discard(5000000); // Removed while the database is being read.
    settleHistory();
    assert(!historyLocked && !historyNotice && keychainPrompts==2 && clips.count==6);
    assert(mac_history_next()==6000000);
    assert([clipEntry(1000000,YES)[@"items"] isEqual:sample[@"items"]]);
    keychainLookups = 0;
    for (int update=0; update<3; update++) {
        mac_history_finish();
        [clips removeAllObjects];
        startHistory(folder,0);
        settleHistory();
        assert(!historyLocked && !historyNotice && clips.count==6);
    }
    assert(!keychainLookups && keychainPrompts==2);
    mac_history_finish();
    [clips removeAllObjects];
    assert([[NSData dataWithBytes:"broken" length:6] writeToURL:keys atomically:YES]);
    startHistory(folder,0);
    settleHistory();
    assert(historyNotice && !clips.count && [NSData dataWithContentsOfURL:keys].length==6);
    mac_history_finish();
    historyNotice = nil;
    CFRelease(keychainKey);
    keychainKey = NULL;
    assert([NSFileManager.defaultManager removeItemAtURL:folder error:nil]);
    puts("Updates: new clips save before the old key is approved, one approval opens the rest, three restarts never touch the Keychain");
}

static void verifyHistory(NSDictionary *sample) {
    NSURL *folder = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString]];
    NSURL *keys = [folder URLByAppendingPathComponent:@"history.key"];
    clips = [NSMutableDictionary new];
    startHistory(folder,0);
    settleHistory();
    assert(!historyNotice && !mac_history_next());
    for (int i=1;i<=100;i++) storeEntry(@(i*1000000), sample);
    @autoreleasepool {
        NSData *payload = [NSMutableData dataWithLength:65*1024*1024];
        NSDictionary *large = entryFromItems(@[@{@"org.example.test":payload}]);
        assert([large[@"bytes"] unsignedIntegerValue]==payload.length);
        storeEntry(@101000000,large);
        settleHistory();
    }
    assert(!historyNotice && clips.count==101);
    assert(!clips[@100000000][@"items"]);
    mac_discard(9000000);
    mac_history_finish();
    [clips removeAllObjects];
    @autoreleasepool {
        NSData *db = [NSData dataWithContentsOfURL:[folder URLByAppendingPathComponent:@"history.sqlite"] options:NSDataReadingMappedIfSafe error:nil];
        NSData *marker = [@"<strong>Flame</strong>" dataUsingEncoding:NSUTF8StringEncoding];
        assert(db.length>64*1024*1024);
        assert([db rangeOfData:marker options:0 range:NSMakeRange(0,db.length)].location==NSNotFound);
    }
    struct stat info;
    assert(!stat(keys.fileSystemRepresentation,&info) && (info.st_mode & 0777)==0600 && info.st_size==97);
    startHistory(folder,3);
    settleHistory();
    assert(!historyLocked && !historyNotice && clips.count==98 && !keychainLookups);
    assert(!clips[@2000000] && clips[@3000000] && !clips[@9000000]);
    assert(mac_history_next()==101000000 && mac_history_next()==100000000);
    assert(mac_clip_size(101000000)==65*1024*1024);
    @autoreleasepool {
        NSDictionary *large = clipEntry(101000000,YES);
        assert([large[@"items"][0][@"org.example.test"] length]==65*1024*1024);
    }
    assert(!clipEntry(100000000,NO)[@"items"]);
    settleHistory();
    NSDictionary *restored = clipEntry(100000000,YES);
    assert([restored[@"items"] isEqual:sample[@"items"]]);
    assert([restored[@"text"] isEqual:@"Flame"]);
    storeEntry(@102000000,sample);
    mac_history_clear();
    settleHistory();
    assert(!clips.count && !newIDs.count && !historyNotice);
    mac_history_finish();
    startHistory(folder,0);
    settleHistory();
    assert(!historyNotice && !mac_history_next());
    mac_history_finish();
    [events removeAllObjects];
    assert([NSFileManager.defaultManager removeItemAtURL:folder error:nil]);
    assert(!keychainLookups);
    verifyMigration(sample);
    puts("History: encrypted reopen, 101 items, 65 MiB copy, order, expiry, removal, clear and original formats passed");
}

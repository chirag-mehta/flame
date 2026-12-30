static void settleHistory(void) {
    dispatch_sync(historyQueue,^{});
    __block BOOL done = NO;
    dispatch_async(dispatch_get_main_queue(),^{ done = YES; });
    while (!done) [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.01]];
}

static void verifyHistory(NSDictionary *sample) {
    NSURL *folder = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString]];
    NSDictionary *attrs = @{(__bridge id)kSecAttrKeyType:(__bridge id)kSecAttrKeyTypeECSECPrimeRandom,
                            (__bridge id)kSecAttrKeySizeInBits:@256};
    SecKeyRef key = SecKeyCreateRandomKey((__bridge CFDictionaryRef)attrs,NULL);
    assert(key);
    clips = [NSMutableDictionary new];
    startHistory(folder,0,key);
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
    requiresApproval = YES;
    startHistory(folder,3,key);
    settleHistory();
    assert(historyLocked && !interactiveRequests && clips.count==0);
    unlockHistory();
    unlockHistory();
    settleHistory();
    assert(historyLocked && interactiveRequests==1 && clips.count==0);
    persistApproval = YES;
    unlockHistory();
    settleHistory();
    assert(!historyLocked && interactiveRequests==2 && clips.count==98);
    mac_history_finish();
    [clips removeAllObjects];
    startHistory(folder,3,key);
    settleHistory();
    assert(!historyNotice && clips.count==98 && interactiveRequests==2);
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
    startHistory(folder,0,key);
    settleHistory();
    assert(!historyNotice && !mac_history_next());
    mac_history_finish();
    CFRelease(key);
    [events removeAllObjects];
    assert([NSFileManager.defaultManager removeItemAtURL:folder error:nil]);
    puts("Locked Keychain: silent startup, single approval per unlock, 98 records recovered, quiet restart passed");
    puts("History: encrypted reopen, 101 items, 65 MiB copy, order, expiry, removal, clear and original formats passed");
}

#import <Security/Security.h>
#import <sqlite3.h>

static sqlite3 *historyDB;
static NSURL *historyFolder;
static NSArray *historyKeys; // SecKeyRefs. The first one saves new clips, all of them open old ones.
static dispatch_queue_t historyQueue;
static NSCache *payloads;
static NSMutableSet *fetching;
static NSMutableArray *restoredIDs, *newIDs;
static NSMutableSet *removedIDs; // Removed since the last read of the database started.
static NSUInteger pendingBytes;
static NSUInteger historyGeneration;
static NSString *historyNotice;
static BOOL historyLocked, unlockingHistory;
static uint64_t historyCutoff;
static void finishClipPreview(uint64_t index, NSDictionary *entry);

static void historyMessage(NSString *message) {
    historyNotice = message;
    NSMenuItem *item = [status.menu itemWithTag:69];
    item.hidden = !message;
    item.action = historyLocked ? @selector(action:) : NULL;
    item.title = message ?: @"Clipboard history";
    emit(67);
}

// The key is a file that only this Mac account can read. Without an Apple team ID, macOS ties a Keychain key to
// one exact build, so every update would lock the history again.
static const NSUInteger keySize = 97; // Uncompressed P-256 point, then the private number.

static NSURL *keyFile(void) { return [historyFolder URLByAppendingPathComponent:@"history.key"]; }

static id keyFromData(NSData *raw) {
    return CFBridgingRelease(SecKeyCreateWithData((__bridge CFDataRef)raw,(__bridge CFDictionaryRef)@{
        (__bridge id)kSecAttrKeyType:(__bridge id)kSecAttrKeyTypeECSECPrimeRandom,
        (__bridge id)kSecAttrKeyClass:(__bridge id)kSecAttrKeyClassPrivate},NULL));
}

// A new file never replaces one that another copy of Flame has just made.
static BOOL saveKeys(NSData *raw, BOOL replace) {
    const char *path = [keyFile() URLByAppendingPathExtension:NSUUID.UUID.UUIDString].fileSystemRepresentation;
    int file = open(path,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
    if (file < 0) return NO;
    BOOL ok = write(file,raw.bytes,raw.length) == (ssize_t)raw.length && fsync(file) == 0;
    ok = close(file) == 0 && ok;
    const char *final = keyFile().fileSystemRepresentation;
    ok = ok && (replace ? rename(path,final) : link(path,final)) == 0;
    unlink(path);
    return ok;
}

// Returns nil if the file exists but can't be used. It is never replaced, because old clips may still need it.
static NSArray *loadKeys(void) {
    NSError *error = nil;
    NSData *raw = [NSData dataWithContentsOfURL:keyFile() options:0 error:&error];
    if (!raw) {
        if (error.code != NSFileReadNoSuchFileError) return nil;
        id key = CFBridgingRelease(SecKeyCreateRandomKey((__bridge CFDictionaryRef)@{
            (__bridge id)kSecAttrKeyType:(__bridge id)kSecAttrKeyTypeECSECPrimeRandom,
            (__bridge id)kSecAttrKeySizeInBits:@256},NULL));
        raw = key ? CFBridgingRelease(SecKeyCopyExternalRepresentation((__bridge SecKeyRef)key,NULL)) : nil;
        if (raw.length != keySize || !saveKeys(raw,NO)) raw = [NSData dataWithContentsOfURL:keyFile()];
    }
    if (!raw.length || raw.length % keySize) return nil;
    NSMutableArray *keys = [NSMutableArray new];
    for (NSUInteger i=0; i<raw.length; i+=keySize) {
        id key = keyFromData([raw subdataWithRange:NSMakeRange(i,keySize)]);
        if (!key) return nil;
        [keys addObject:key];
    }
    return keys;
}

// Clips saved by early builds need a key from the Keychain. Looking for it never prompts. Copying it does, once.
static id oldKey(BOOL copy) {
    CFTypeRef found = NULL;
    OSStatus status = SecItemCopyMatching((__bridge CFDictionaryRef)@{(__bridge id)kSecClass:(__bridge id)kSecClassKey,
        (__bridge id)kSecAttrKeyClass:(__bridge id)kSecAttrKeyClassPrivate,
        (__bridge id)kSecAttrApplicationTag:[@"local.chirag.Flame.clipboard.v1" dataUsingEncoding:NSUTF8StringEncoding],
        (__bridge id)(copy ? kSecReturnRef : kSecReturnAttributes):@YES},&found);
    id item = CFBridgingRelease(found);
    if (status != errSecSuccess || !copy) return status == errSecSuccess ? item : nil;
    return CFBridgingRelease(SecKeyCopyExternalRepresentation((__bridge SecKeyRef)item,NULL));
}

static void importOldKey(void) {
    if (historyKeys.count != 1) return;
    NSData *raw = oldKey(YES);
    if (raw.length != keySize || !keyFromData(raw)) return;
    NSMutableData *both = [NSMutableData dataWithContentsOfURL:keyFile()];
    if (both.length != keySize) return;
    [both appendData:raw];
    if (saveKeys(both,YES)) historyKeys = loadKeys();
}

static NSData *sealClip(id object) {
    if (!historyKeys.count) return nil;
    NSData *plain = [NSPropertyListSerialization dataWithPropertyList:object format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
    SecKeyRef pub = SecKeyCopyPublicKey((__bridge SecKeyRef)historyKeys.firstObject);
    if (!pub) return nil;
    NSData *data = plain ? CFBridgingRelease(SecKeyCreateEncryptedData(pub,kSecKeyAlgorithmECIESEncryptionCofactorX963SHA256AESGCM,(__bridge CFDataRef)plain,NULL)) : nil;
    CFRelease(pub);
    return data;
}

static id openClip(sqlite3_stmt *stmt) {
    NSData *data = [NSData dataWithBytesNoCopy:(void *)sqlite3_column_blob(stmt,0) length:sqlite3_column_bytes(stmt,0) freeWhenDone:NO];
    for (id key in historyKeys) {
        NSData *plain = CFBridgingRelease(SecKeyCreateDecryptedData((__bridge SecKeyRef)key,kSecKeyAlgorithmECIESEncryptionCofactorX963SHA256AESGCM,(__bridge CFDataRef)data,NULL));
        if (plain) return [NSPropertyListSerialization propertyListWithData:plain options:NSPropertyListImmutable format:NULL error:nil];
    }
    return nil;
}

static BOOL openHistory(NSURL *directory) {
    if (![NSFileManager.defaultManager createDirectoryAtURL:directory withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions:@0700} error:nil]) return NO;
    [directory setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
    char canonical[PATH_MAX];
    if (!realpath(directory.fileSystemRepresentation,canonical)) return NO;
    NSString *url = [@(canonical) stringByAppendingPathComponent:@"history.sqlite"];
    if (sqlite3_open_v2(url.fileSystemRepresentation,&historyDB,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_NOFOLLOW,NULL) != SQLITE_OK) return NO;
    return sqlite3_exec(historyDB,"PRAGMA auto_vacuum=FULL; CREATE TABLE IF NOT EXISTS clips(id INTEGER PRIMARY KEY, info BLOB NOT NULL, data BLOB NOT NULL)",NULL,NULL,NULL) == SQLITE_OK;
}

static BOOL eraseHistory(const char *sql, uint64_t value) {
    sqlite3_stmt *stmt = NULL;
    if (!historyDB || sqlite3_prepare_v2(historyDB,sql,-1,&stmt,NULL) != SQLITE_OK) return NO;
    sqlite3_bind_int64(stmt,1,value);
    BOOL ok = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return ok;
}

static BOOL writeClip(NSNumber *key, NSDictionary *summary, NSArray *items) {
    if (!historyDB) return NO;
    NSData *info = sealClip(summary), *data = sealClip(items);
    if (!info || !data) return NO;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(historyDB,"INSERT INTO clips VALUES(?,?,?)",-1,&stmt,NULL) != SQLITE_OK) return NO;
    sqlite3_bind_int64(stmt,1,key.longLongValue);
    BOOL ok = sqlite3_bind_blob64(stmt,2,info.bytes,info.length,SQLITE_TRANSIENT) == SQLITE_OK &&
        sqlite3_bind_blob64(stmt,3,data.bytes,data.length,SQLITE_TRANSIENT) == SQLITE_OK &&
        sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return ok;
}

static NSArray *readItems(NSNumber *key) {
    sqlite3_stmt *stmt = NULL;
    if (!historyDB || sqlite3_prepare_v2(historyDB,"SELECT data FROM clips WHERE id=?",-1,&stmt,NULL) != SQLITE_OK) return nil;
    sqlite3_bind_int64(stmt,1,key.longLongValue);
    id result = sqlite3_step(stmt)==SQLITE_ROW ? openClip(stmt) : nil;
    sqlite3_finalize(stmt);
    return [result isKindOfClass:NSArray.class] ? result : nil;
}

static NSDictionary *readSummaries(NSMutableArray *order, NSUInteger *unread) {
    sqlite3_stmt *stmt = NULL;
    if (!historyDB || sqlite3_prepare_v2(historyDB,"SELECT info,id FROM clips ORDER BY id",-1,&stmt,NULL) != SQLITE_OK) return nil;
    NSMutableDictionary *records = [NSMutableDictionary new];
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) @autoreleasepool {
        NSNumber *key = @(sqlite3_column_int64(stmt,1));
        NSDictionary *summary = openClip(stmt);
        if (![summary isKindOfClass:NSDictionary.class]) { ++*unread; continue; }
        records[key] = summary;
        [order addObject:key];
    }
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? records : nil;
}

static NSURL *historyDirectory(void) {
    return [NSURL fileURLWithPath:[@"~/Library/Application Support/Flame/Clipboard" stringByExpandingTildeInPath] isDirectory:YES];
}

static void queueErase(const char *sql, uint64_t value) {
    if (!historyQueue) return;
    dispatch_async(historyQueue,^{
        if (!eraseHistory(sql,value)) dispatch_async(dispatch_get_main_queue(),^{ historyMessage(@"Couldn’t remove saved clips"); });
    });
}

static void restoreHistory(BOOL unlock) {
    removedIDs = [NSMutableSet new];
    NSUInteger generation = historyGeneration;
    dispatch_async(historyQueue,^{ @autoreleasepool {
        BOOL ready = (historyDB || openHistory(historyFolder)) && eraseHistory("DELETE FROM clips WHERE id < ?",historyCutoff*1000000);
        if (ready && !historyKeys) historyKeys = loadKeys();
        if (ready && unlock) importOldKey();
        NSMutableArray *order = [NSMutableArray new];
        NSUInteger unread = 0;
        NSDictionary *records = ready && historyKeys ? readSummaries(order,&unread) : nil;
        BOOL locked = records && unread && historyKeys.count == 1 && oldKey(NO);
        dispatch_async(dispatch_get_main_queue(),^{
            unlockingHistory = NO;
            if (generation != historyGeneration) return;
            historyLocked = locked;
            [order removeObjectsInArray:clips.allKeys];
            [order removeObjectsInArray:removedIDs.allObjects];
            for (NSNumber *key in order) clips[key] = records[key];
            restoredIDs = order;
            if (!records) historyMessage(@"Can’t open saved clips. Check storage.");
            else if (locked) historyMessage(@"Unlock earlier clips…");
            else if (unread) historyMessage(@"Some saved clips can’t be opened");
            else if (historyNotice) historyMessage(nil);
            emit(68);
        });
    }});
}

static void unlockHistory(void) {
    if (!historyLocked || unlockingHistory || !historyQueue) return;
    unlockingHistory = YES;
    restoreHistory(YES);
}

static void startHistory(NSURL *folder, uint64_t cutoff) {
    historyFolder = folder;
    historyCutoff = cutoff;
    historyLocked = unlockingHistory = NO;
    historyQueue = dispatch_queue_create("Flame.clipboard",DISPATCH_QUEUE_SERIAL);
    payloads = [NSCache new];
    payloads.totalCostLimit = 32 * 1024 * 1024;
    newIDs = [NSMutableArray new];
    fetching = [NSMutableSet new];
    serial = (uint64_t)(NSDate.date.timeIntervalSince1970*1000000);
    restoreHistory(NO);
}

void mac_history_start(uint64_t cutoff) {
    startHistory(historyDirectory(),cutoff);
}

uint64_t mac_history_next(void) {
    NSNumber *key = restoredIDs.lastObject;
    if (!key) return 0;
    [restoredIDs removeLastObject];
    return key.unsignedLongLongValue;
}

uint64_t mac_clip_size(uint64_t index) { return [clips[@(index)][@"bytes"] unsignedLongLongValue]; }

void mac_history_finish(void) {
    if (!historyQueue) return;
    dispatch_sync(historyQueue,^{
        if (historyDB) sqlite3_close(historyDB);
        historyDB = NULL;
        historyKeys = nil;
    });
    historyQueue = nil;
}

static void storeEntry(NSNumber *key, NSDictionary *entry) {
    NSDictionary *summary = [entry dictionaryWithValuesForKeys:@[@"kind",@"bytes",@"title"]];
    pendingBytes += [summary[@"bytes"] unsignedIntegerValue];
    NSUInteger generation = historyGeneration;
    dispatch_async(historyQueue,^{ @autoreleasepool {
        NSNumber *available = nil;
        [historyFolder getResourceValue:&available forKey:NSURLVolumeAvailableCapacityKey error:nil];
        BOOL low = available && available.longLongValue < 1073741824LL + 2 * [summary[@"bytes"] longLongValue];
        BOOL ok = !low && writeClip(key,summary,entry[@"items"]);
        dispatch_async(dispatch_get_main_queue(),^{
            pendingBytes -= [summary[@"bytes"] unsignedIntegerValue];
            if (generation != historyGeneration) return;
            if (!ok) {
                historyMessage(low ? @"Clip not saved. Free up disk space." : @"Clip not saved. Check storage.");
                return;
            }
            if ([historyNotice hasPrefix:@"Clip not saved"]) historyMessage(historyLocked ? @"Unlock earlier clips…" : nil);
            clips[key] = summary;
            [payloads setObject:entry forKey:key cost:[entry[@"bytes"] unsignedIntegerValue]];
            [newIDs addObject:key];
            emit(12);
        });
    }});
}

static NSDictionary *entryFromItems(NSArray *items);

static NSDictionary *loadEntry(NSNumber *key) {
    NSDictionary *entry = entryFromItems(readItems(key));
    if (entry) [payloads setObject:entry forKey:key cost:[entry[@"bytes"] unsignedIntegerValue]];
    return entry;
}

static NSDictionary *clipEntry(uint64_t index, BOOL immediate) {
    NSNumber *key = @(index);
    NSDictionary *meta = clips[key];
    if (!meta || !historyQueue) return meta;
    __block NSDictionary *entry = [payloads objectForKey:key];
    if (entry) return entry;
    if (immediate) {
        dispatch_sync(historyQueue,^{ entry = [payloads objectForKey:key] ?: loadEntry(key); });
        return entry;
    }
    if (![fetching containsObject:key]) {
        [fetching addObject:key];
        dispatch_async(historyQueue,^{ @autoreleasepool {
            NSDictionary *loaded = loadEntry(key);
            dispatch_async(dispatch_get_main_queue(),^{
                if (!clips[key]) { [payloads removeObjectForKey:key]; return; }
                [fetching removeObject:key];
                if (!loaded) { historyMessage(@"Couldn’t read a saved clip"); return; }
                finishClipPreview(index,loaded);
                emit(67);
            });
        }});
    }
    return @{@"text":meta[@"title"]};
}

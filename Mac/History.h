#import <Security/Security.h>
#import <sqlite3.h>

static sqlite3 *historyDB;
static NSURL *historyFolder;
static SecKeyRef historyKey;
static dispatch_queue_t historyQueue;
static NSCache *payloads;
static NSMutableSet *fetching;
static NSMutableArray *restoredIDs, *newIDs;
static NSUInteger pendingBytes;
static NSUInteger historyGeneration;
static NSString *historyNotice;
static BOOL historyLocked, unlockingHistory;
static uint64_t historyCutoff;
static BOOL keychainDenied;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
static id quietKeychain(id (^operation)(void)) {
    Boolean saved = false;
    if (SecKeychainGetUserInteractionAllowed(&saved) != errSecSuccess ||
        (saved && SecKeychainSetUserInteractionAllowed(false) != errSecSuccess)) {
        keychainDenied = YES;
        return nil;
    }
    @try { return operation(); }
    @finally { if (saved) SecKeychainSetUserInteractionAllowed(true); }
}
#pragma clang diagnostic pop

static BOOL denied(OSStatus status) {
    return status == errSecInteractionNotAllowed || status == errSecAuthFailed || status == errSecUserCanceled;
}
static void finishClipPreview(uint64_t index, NSDictionary *entry);

static void historyMessage(NSString *message) {
    historyNotice = message;
    NSMenuItem *item = [status.menu itemWithTag:69];
    item.hidden = !message;
    item.action = historyLocked ? @selector(action:) : NULL;
    item.title = message ?: @"Clipboard history";
    emit(67);
}

static SecKeyRef clipboardKey(BOOL create) {
    NSData *tag = [@"local.chirag.Flame.clipboard.v1" dataUsingEncoding:NSUTF8StringEncoding];
    NSDictionary *query = @{(__bridge id)kSecClass:(__bridge id)kSecClassKey,
        (__bridge id)kSecAttrKeyType:(__bridge id)kSecAttrKeyTypeECSECPrimeRandom,
        (__bridge id)kSecAttrKeyClass:(__bridge id)kSecAttrKeyClassPrivate,
        (__bridge id)kSecAttrApplicationTag:tag, (__bridge id)kSecReturnRef:@YES};
    CFTypeRef result = NULL;
    OSStatus err = SecItemCopyMatching((__bridge CFDictionaryRef)query,&result);
    if (!err) return (SecKeyRef)result;
    if (denied(err)) keychainDenied = YES;
    if (err != errSecItemNotFound || !create) return NULL;
    NSDictionary *options = @{(__bridge id)kSecAttrKeyType:(__bridge id)kSecAttrKeyTypeECSECPrimeRandom,
        (__bridge id)kSecAttrKeySizeInBits:@256,
        (__bridge id)kSecPrivateKeyAttrs:@{(__bridge id)kSecAttrIsPermanent:@YES,
            (__bridge id)kSecAttrApplicationTag:tag, (__bridge id)kSecAttrLabel:@"Flame Clipboard History"}};
    CFErrorRef error = NULL;
    SecKeyRef key = SecKeyCreateRandomKey((__bridge CFDictionaryRef)options,&error);
    if (error) {
        keychainDenied = denied((OSStatus)CFErrorGetCode(error));
        CFRelease(error);
    }
    return key;
}

static NSData *sealClip(id object) {
    if (!historyKey) return nil;
    NSData *plain = [NSPropertyListSerialization dataWithPropertyList:object format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
    SecKeyRef pub = SecKeyCopyPublicKey(historyKey);
    if (!pub) return nil;
    NSData *data = plain ? CFBridgingRelease(SecKeyCreateEncryptedData(pub,kSecKeyAlgorithmECIESEncryptionCofactorX963SHA256AESGCM,(__bridge CFDataRef)plain,NULL)) : nil;
    CFRelease(pub);
    return data;
}

static id openClip(sqlite3_stmt *stmt, BOOL interactive) {
    if (!historyKey) return nil;
    NSData *data = [NSData dataWithBytesNoCopy:(void *)sqlite3_column_blob(stmt,0) length:sqlite3_column_bytes(stmt,0) freeWhenDone:NO];
    id (^decrypt)(void) = ^{
        CFErrorRef error = NULL;
        id result = CFBridgingRelease(SecKeyCreateDecryptedData(historyKey,kSecKeyAlgorithmECIESEncryptionCofactorX963SHA256AESGCM,(__bridge CFDataRef)data,&error));
        if (error) {
            keychainDenied = denied((OSStatus)CFErrorGetCode(error));
            CFRelease(error);
        }
        return result;
    };
    NSData *plain = interactive ? decrypt() : quietKeychain(decrypt);
    return plain ? [NSPropertyListSerialization propertyListWithData:plain options:NSPropertyListImmutable format:NULL error:nil] : nil;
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
    if (!historyDB || !historyKey) return NO;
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
    id result = sqlite3_step(stmt)==SQLITE_ROW ? openClip(stmt,NO) : nil;
    sqlite3_finalize(stmt);
    return [result isKindOfClass:NSArray.class] ? result : nil;
}

static NSDictionary *readSummaries(NSMutableArray *order, BOOL interactive) {
    sqlite3_stmt *stmt = NULL;
    if (!historyDB || sqlite3_prepare_v2(historyDB,"SELECT info,id FROM clips ORDER BY id",-1,&stmt,NULL) != SQLITE_OK) return nil;
    NSMutableDictionary *records = [NSMutableDictionary new];
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) @autoreleasepool {
        NSNumber *key = @(sqlite3_column_int64(stmt,1));
        NSDictionary *summary = openClip(stmt,interactive && !order.count);
        if (![summary isKindOfClass:NSDictionary.class]) { records = nil; break; }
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

static void restoreHistory(uint64_t cutoff, SecKeyRef fixtureKey, BOOL interactive) {
    NSUInteger generation = historyGeneration;
    dispatch_async(historyQueue,^{ @autoreleasepool {
        keychainDenied = NO;
        BOOL ready = (historyDB || openHistory(historyFolder)) && eraseHistory("DELETE FROM clips WHERE id < ?",cutoff*1000000);
        BOOL unlockingWithKey = interactive && historyKey != NULL;
        if (ready && !historyKey) {
            sqlite3_stmt *check = NULL;
            if (sqlite3_prepare_v2(historyDB,"SELECT 1 FROM clips LIMIT 1",-1,&check,NULL)==SQLITE_OK) {
                BOOL empty = sqlite3_step(check) == SQLITE_DONE;
                sqlite3_finalize(check);
                if (fixtureKey) historyKey = (SecKeyRef)CFRetain(fixtureKey);
                else if (interactive) historyKey = clipboardKey(empty);
                else quietKeychain(^id{ historyKey = clipboardKey(empty); return nil; });
            }
        }
        NSMutableArray *order = [NSMutableArray new];
        NSDictionary *records = ready && historyKey ? readSummaries(order,unlockingWithKey) : nil;
        BOOL locked = keychainDenied;
        dispatch_async(dispatch_get_main_queue(),^{
            unlockingHistory = NO;
            if (generation != historyGeneration) return;
            historyLocked = locked;
            if (!records) {
                historyMessage(locked ? @"Unlock clipboard history…" : @"Can’t open saved clips. Check Keychain and storage.");
                return;
            }
            [order removeObjectsInArray:clips.allKeys];
            [clips addEntriesFromDictionary:records];
            restoredIDs = order;
            if (interactive) historyMessage(nil);
            emit(68);
        });
    }});
}

static void unlockHistory(void) {
    if (!historyLocked || unlockingHistory || !historyQueue) return;
    unlockingHistory = YES;
    restoreHistory(historyCutoff,NULL,YES);
}

static void startHistory(NSURL *folder, uint64_t cutoff, SecKeyRef fixtureKey) {
    historyFolder = folder;
    historyCutoff = cutoff;
    historyLocked = unlockingHistory = NO;
    historyQueue = dispatch_queue_create("Flame.clipboard",DISPATCH_QUEUE_SERIAL);
    payloads = [NSCache new];
    payloads.totalCostLimit = 32 * 1024 * 1024;
    newIDs = [NSMutableArray new];
    fetching = [NSMutableSet new];
    serial = (uint64_t)(NSDate.date.timeIntervalSince1970*1000000);
    restoreHistory(cutoff,fixtureKey,NO);
}

void mac_history_start(uint64_t cutoff) {
    startHistory(historyDirectory(),cutoff,NULL);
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
        if (historyKey) CFRelease(historyKey);
        historyKey = NULL;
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
        BOOL ok = !low && [quietKeychain(^id{ return @(writeClip(key,summary,entry[@"items"])); }) boolValue];
        dispatch_async(dispatch_get_main_queue(),^{
            pendingBytes -= [summary[@"bytes"] unsignedIntegerValue];
            if (generation != historyGeneration) return;
            if (!ok) {
                if (historyLocked) return;
                historyMessage(low ? @"Clip not saved. Free up disk space." : @"Clip not saved. Check Keychain and storage.");
                return;
            }
            if ([historyNotice hasPrefix:@"Clip not saved"]) historyMessage(nil);
            clips[key] = summary;
            [payloads setObject:entry forKey:key cost:[entry[@"bytes"] unsignedIntegerValue]];
            [newIDs addObject:key];
            emit(12);
        });
    }});
}

static NSDictionary *entryFromItems(NSArray *items);

static NSDictionary *loadEntry(NSNumber *key) {
    keychainDenied = NO;
    NSArray *items = readItems(key);
    if (!items && keychainDenied) dispatch_async(dispatch_get_main_queue(),^{
        historyLocked = YES;
        historyMessage(@"Unlock clipboard history…");
    });
    NSDictionary *entry = entryFromItems(items);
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
                if (!loaded) { if (!historyLocked) historyMessage(@"Couldn’t read a saved clip"); return; }
                finishClipPreview(index,loaded);
                emit(67);
            });
        }});
    }
    return @{@"text":meta[@"title"]};
}

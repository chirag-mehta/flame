// `flame doctor` asks the running app how it is doing. The answer has counts and states, never anything you typed or copied.
extern uint64_t flame_login(void); // login.blood
static CFStringRef doctorPort = CFSTR("local.chirag.Flame.doctor");

static NSString *checkup(void) {
    NSMutableArray *lines = [NSMutableArray new];
    void (^line)(NSString *,NSString *) = ^(NSString *name,NSString *value) {
        [lines addObject:[[name stringByPaddingToLength:12 withString:@" " startingAtIndex:0] stringByAppendingString:value]];
    };
    NSDictionary *about = NSBundle.mainBundle.infoDictionary;
    line(@"version",[NSString stringWithFormat:@"%@, build %@, commit %@",about[@"CFBundleShortVersionString"],about[@"CFBundleVersion"],about[@"FlameCommit"] ?: @"unknown"]);
    line(@"access",AXIsProcessTrusted() ? @"on" : @"off. Turn on Flame in System Settings, Privacy & Security, Accessibility");
    os_unfair_lock_lock(&typingLock);
    uint64_t seen = keysSeen, pasted = snippetsPasted, skipped = snippetsSkipped;
    NSUInteger count = replacements.count;
    os_unfair_lock_unlock(&typingLock);
    line(@"snippets",[NSString stringWithFormat:@"%lu saved, %@, %llu keys seen, %llu sent, %llu not sent",
        count,tapLoop && CGEventTapIsEnabled(tap) ? @"listening" : @"not listening",seen,pasted,skipped]);
    pid_t front = frontApp();
    __block int spot = 3;
    __block NSString *role;
    if (!leftToApp(front)) dispatch_sync(finder(),^{ spot = findCaret(front).kind; role = focusRole; });
    line(@"menu",[NSString stringWithFormat:@"shown %lu times%@. In the front app: %@%@",pickerShown,
        pickerShown ? [@", last " stringByAppendingString:spotNames[pickerSpot]] : @"",spotNames[spot],
        spot == 2 ? [NSString stringWithFormat:@", because it names %@",role ?: @"no text field"] : @""]);
    if (IsSecureEventInputEnabled()) line(@"",@"paused by macOS while an app asks for a password");
    line(@"clipboard",[NSString stringWithFormat:@"%lu clips, %@%@",clips.count,
        historyLocked ? @"earlier ones locked" : @"unlocked",historyNotice ? [@". " stringByAppendingString:historyNotice] : @""]);
    NSUInteger keys = 0;
    for (NSUInteger i=0; i<windowCommands.count; i++) if (snapKeys[i]) keys++;
    line(@"windows",[NSString stringWithFormat:@"%lu of %lu shortcuts on. Last move: %@",keys,windowCommands.count,lastMove ?: @"none yet"]);
    line(@"login",@[@"off",@"opens when you log in",@"turned off in System Settings, Login Items"][flame_login()]);
    return [lines componentsJoinedByString:@"\n"];
}

static CFDataRef answer(CFMessagePortRef port, SInt32 message, CFDataRef data, void *info) {
    return CFBridgingRetain([checkup() dataUsingEncoding:NSUTF8StringEncoding]);
}

static void answerDoctor(void) {
    CFMessagePortRef port = CFMessagePortCreateLocal(NULL,doctorPort,answer,NULL,NULL);
    if (!port) return;
    CFRunLoopSourceRef source = CFMessagePortCreateRunLoopSource(NULL,port,0);
    CFRunLoopAddSource(CFRunLoopGetMain(),source,kCFRunLoopCommonModes);
    CFRelease(source);
}

bool mac_doctor(void) {
    @autoreleasepool {
        CFMessagePortRef port = CFMessagePortCreateRemote(NULL,doctorPort);
        if (!port) { puts("Flame isn't running."); return false; }
        CFDataRef reply = NULL;
        SInt32 status = CFMessagePortSendRequest(port,0,NULL,3,3,kCFRunLoopDefaultMode,&reply);
        CFRelease(port);
        NSData *data = CFBridgingRelease(reply);
        if (status || !data) { puts("Flame didn't answer."); return false; }
        puts([[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding].UTF8String);
        return true;
    }
}

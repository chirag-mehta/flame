// Runs a typed command in the terminal, as if you had opened a tab there and typed it yourself.

static BOOL hasGhostty(void) { return [NSWorkspace.sharedWorkspace URLForApplicationWithBundleIdentifier:@"com.mitchellh.ghostty"] != nil; }
static NSString *terminalName(void) { return hasGhostty() ? @"Ghostty" : @"Terminal"; }

// The command arrives as an argument, so nothing in it can be read as part of the script.
// A new Ghostty would open an empty window of its own, unless it already has one by the time it comes to the front.
static NSString * const inGhostty = @"on run argv\n tell application \"Ghostty\"\n  set plan to new surface configuration\n  set initial input of plan to (item 1 of argv) & linefeed\n"
    "  if (count of windows) is 0 then\n   new window with configuration plan\n  else\n   new tab in front window with configuration plan\n  end if\n  activate\n end tell\nend run";
static NSString * const inTerminal = @"on run argv\n tell application \"Terminal\"\n  do script (item 1 of argv)\n  activate\n end tell\nend run";

static void terminalRefused(NSString *reason) {
    BOOL denied = [reason containsString:@"-1743"];
    NSAlert *alert = [NSAlert new];
    alert.messageText = [NSString stringWithFormat:denied ? @"Flame isn’t allowed to use %@" : @"%@ didn’t run the command",terminalName()];
    alert.informativeText = denied ? [NSString stringWithFormat:@"Turn on %@ under Flame in System Settings → Privacy & Security → Automation, then try again.",terminalName()] : reason;
    [alert addButtonWithTitle:denied ? @"Open Settings" : @"OK"];
    if (denied) [alert addButtonWithTitle:@"Cancel"];
    [NSApp activateIgnoringOtherApps:YES];
    if ([alert runModal] == NSAlertFirstButtonReturn && denied)
        [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.preference.security?Privacy_Automation"]];
}

static bool runCommand(NSString *command) {
    NSTask *task = [NSTask new];
    NSPipe *errors = [NSPipe pipe];
    task.executableURL = [NSURL fileURLWithPath:@"/usr/bin/osascript"];
    task.arguments = @[@"-e",hasGhostty() ? inGhostty : inTerminal,@"--",command];
    task.standardOutput = NSFileHandle.fileHandleWithNullDevice;
    task.standardError = errors;
    task.terminationHandler = ^(NSTask *done) {
        if (!done.terminationStatus) return;
        NSString *reason = [[NSString alloc] initWithData:[errors.fileHandleForReading readDataToEndOfFile] encoding:NSUTF8StringEncoding];
        dispatch_async(dispatch_get_main_queue(),^{ terminalRefused([reason stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet] ?: @""); });
    };
    return [task launchAndReturnError:nil];
}

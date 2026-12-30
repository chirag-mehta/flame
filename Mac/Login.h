#import <ServiceManagement/ServiceManagement.h>

// macOS owns the list of apps that open at login. Blood signs Flame up once and never again, so if you turn it off,
// here or in System Settings, it stays off.
static NSString *const loginDecided = @"loginDecided";

static uint64_t loginState(void) {
    SMAppServiceStatus now = SMAppService.mainAppService.status;
    return now == SMAppServiceStatusEnabled ? 1 : now == SMAppServiceStatusRequiresApproval ? 2 : 0;
}

static BOOL openAtLogin(BOOL on) {
    SMAppService *service = SMAppService.mainAppService;
    BOOL done = on ? [service registerAndReturnError:nil] : [service unregisterAndReturnError:nil];
    uint64_t state = loginState();
    if (done || state == 2 || (on && state == 1)) [NSUserDefaults.standardUserDefaults setBool:YES forKey:loginDecided];
    return on ? state == 1 : state != 1;
}

// A copy that runs from a build folder must not sign itself up.
static BOOL loginSettled(void) {
    NSString *folder = NSBundle.mainBundle.bundlePath.stringByDeletingLastPathComponent;
    BOOL installed = [folder isEqual:@"/Applications"] || [folder isEqual:[NSHomeDirectory() stringByAppendingPathComponent:@"Applications"]];
    return !installed || [NSUserDefaults.standardUserDefaults boolForKey:loginDecided];
}

// Only true while macOS reports that the app has finished launching.
static BOOL openedAtLogin(void) {
    NSAppleEventDescriptor *event = NSAppleEventManager.sharedAppleEventManager.currentAppleEvent;
    return event.eventID == kAEOpenApplication && [event paramDescriptorForKeyword:keyAEPropData].enumCodeValue == keyAELaunchedAsLogInItem;
}

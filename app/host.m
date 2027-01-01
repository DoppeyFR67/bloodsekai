// Bloodsekai in the Mac's menu bar: starts `bloodsekai serve` (in Contents/Helpers), starts it again when it ends, says how it is, and starts with the Mac.
// The server is a child of this app, so macOS asks for screen, mouse and keys once, for "Bloodsekai". What happens is written to ~/Library/Logs/Bloodsekai.log.
#import <Cocoa/Cocoa.h>
#import <ServiceManagement/ServiceManagement.h>
typedef NS_ENUM(int, How) { Starting, NoScreen, NoHands, Taken, NoKey, Waiting, Here, Off };
@interface Host : NSObject <NSApplicationDelegate, NSMenuDelegate> @end
@implementation Host { NSStatusItem *item; NSTask *task; NSMutableData *rest; How how; BOOL hands, off, asked, soon; id<NSObject> awake; NSFileHandle *log; }
- (void)write:(NSString *)s { static NSDateFormatter *f; if (!f) { f = [NSDateFormatter new]; f.dateFormat = @"yyyy-MM-dd HH:mm:ss"; } [log writeData:[[NSString stringWithFormat:@"%@  %@\n", [f stringFromDate:NSDate.date], s] dataUsingEncoding:NSUTF8StringEncoding] error:nil]; }
- (NSString *)words { switch (how) { case Starting: return @"Starting"; case NoScreen: return @"Needs permission to see the screen"; case NoHands: return @"Needs permission for mouse and keyboard"; case Taken: return @"Another Bloodsekai is already running"; case NoKey: return @"The key is missing"; case Waiting: return @"Ready for your PC"; case Here: return hands ? @"Your PC is connected" : @"Your PC is connected, but can only watch"; case Off: return @"Turned off"; } }
- (void)set:(How)h {
    if (h != how) { how = h; [self write:self.words]; } NSString *n = h == Here ? @"display.and.arrow.down" : h == NoScreen || h == NoHands || h == NoKey ? @"exclamationmark.triangle" : @"display"; NSImage *i = [NSImage imageWithSystemSymbolName:n accessibilityDescription:@"Bloodsekai"]; i.template = YES; item.button.image = i; item.button.appearsDisabled = h == Off || h == Starting || h == Taken; item.button.toolTip = [@"Bloodsekai: " stringByAppendingString:self.words];
    // While the PC looks at it the Mac stays awake.
    if (h == Here && !awake) awake = [NSProcessInfo.processInfo beginActivityWithOptions:NSActivityUserInitiated | NSActivityIdleDisplaySleepDisabled reason:@"The PC is connected"]; if (h != Here && awake) { [NSProcessInfo.processInfo endActivity:awake]; awake = nil; }
}
- (void)heard:(NSString *)l {
    if ([l containsString:@"does not let this program see the screen"]) [self set:NoScreen]; else if ([l containsString:@"does not let this program use mouse"]) hands = NO; else if ([l containsString:@"is taken"]) [self set:hands ? Taken : NoHands]; else if ([l hasPrefix:@"no key"]) [self set:NoKey];
    else if ([l hasPrefix:@"waiting for the PC"] || [l hasPrefix:@"the PC has gone"]) [self set:hands ? Waiting : NoHands]; else if ([l hasPrefix:@"the PC is here"]) [self set:Here]; else [self write:[@"  " stringByAppendingString:l]];
}
- (void)start {
    if (off || task) return; hands = YES; rest = [NSMutableData data]; NSTask *t = [NSTask new]; t.executableURL = [NSBundle.mainBundle.bundleURL URLByAppendingPathComponent:@"Contents/Helpers/bloodsekai-serve"]; t.arguments = [NSUserDefaults.standardUserDefaults boolForKey:@"smooth"] ? @[ @"serve", @"smooth" ] : @[ @"serve" ]; NSMutableDictionary *e = NSProcessInfo.processInfo.environment.mutableCopy; e[@"BLOODSEKAI_CHILD"] = @"1"; t.environment = e;
    NSPipe *p = [NSPipe pipe]; t.standardError = p; t.standardOutput = p; p.fileHandleForReading.readabilityHandler = ^(NSFileHandle *f) { NSData *d = f.availableData; if (!d.length) { f.readabilityHandler = nil; return; } dispatch_async(dispatch_get_main_queue(), ^{ if (self->task != t) return; [self->rest appendData:d]; for (;;) { NSRange r = [self->rest rangeOfData:[NSData dataWithBytes:"\n" length:1] options:0 range:NSMakeRange(0, self->rest.length)]; if (r.location == NSNotFound) break; NSString *l = [[NSString alloc] initWithData:[self->rest subdataWithRange:NSMakeRange(0, r.location)] encoding:NSUTF8StringEncoding]; [self->rest replaceBytesInRange:NSMakeRange(0, r.location + 1) withBytes:NULL length:0]; if (l.length) [self heard:l]; } }); };
    t.terminationHandler = ^(NSTask *x) { dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 5), dispatch_get_main_queue(), ^{ if (self->task != x) return; self->task = nil; if (self->off) { [self set:Off]; return; } if (self->how == Here || self->how == Waiting || self->how == NoHands) { [self write:[NSString stringWithFormat:@"the server ended (%d), it starts again", x.terminationStatus]]; [self set:Starting]; } int64_t wait = self->soon ? 0 : 3; self->soon = NO; dispatch_after(dispatch_time(DISPATCH_TIME_NOW, wait * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ [self start]; }); }); };
    NSError *err; task = t; if (![t launchAndReturnError:&err]) { [self write:err.localizedDescription]; task = nil; }
}
- (void)applicationDidFinishLaunching:(NSNotification *)n {
    NSString *path = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Logs/Bloodsekai.log"]; NSDictionary *a = [NSFileManager.defaultManager attributesOfItemAtPath:path error:nil]; if (!a || a.fileSize > 1000000) [NSFileManager.defaultManager createFileAtPath:path contents:nil attributes:nil]; log = [NSFileHandle fileHandleForWritingAtPath:path]; [log seekToEndReturningOffset:nil error:nil]; [self write:@"Bloodsekai begins"];
    item = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength]; item.menu = [NSMenu new]; item.menu.delegate = self; how = Off; [self set:Starting];
    // From the first start on it comes with the Mac; whoever turns that off in the menu is not asked again.
    if (![NSUserDefaults.standardUserDefaults boolForKey:@"login-was-set"]) { NSError *e; BOOL ok = [SMAppService.mainAppService registerAndReturnError:&e]; [self write:ok ? @"starts with the Mac from now on" : [@"could not be set to start with the Mac: " stringByAppendingString:e.localizedDescription ?: @"?"]]; if (ok) [NSUserDefaults.standardUserDefaults setBool:YES forKey:@"login-was-set"]; }
    if (!CGPreflightScreenCaptureAccess()) CGRequestScreenCaptureAccess(); if (!CGPreflightPostEventAccess()) CGRequestPostEventAccess(); [self start];
    // Mouse and keys allowed in the meantime: the server looks only when it starts.
    [NSTimer scheduledTimerWithTimeInterval:3 repeats:YES block:^(NSTimer *t) { if (!self->hands && self->how != Here && self->task && AXIsProcessTrusted()) [self->task terminate]; }];
}
- (void)menuNeedsUpdate:(NSMenu *)m {
    [m removeAllItems]; [m addItemWithTitle:self.words action:nil keyEquivalent:@""]; NSMenuItem *(^add)(NSString *, SEL) = ^(NSString *t, SEL s) { NSMenuItem *i = [m addItemWithTitle:t action:s keyEquivalent:@""]; i.target = self; return i; };
    if (how == NoScreen) add(@"Allow Screen Recording…", @selector(allowScreen)); if (!hands) add(@"Allow Mouse and Keyboard…", @selector(allowHands)); [m addItem:NSMenuItem.separatorItem];
    add(off ? @"Turn On" : @"Turn Off", @selector(toggle)); add(@"Smoother: up to 240 fps, Slightly Softer", @selector(smooth)).state = [NSUserDefaults.standardUserDefaults boolForKey:@"smooth"]; add(@"Start at Login", @selector(login)).state = SMAppService.mainAppService.status == SMAppServiceStatusEnabled; add(@"Show Log", @selector(showLog)); [m addItem:NSMenuItem.separatorItem]; add(@"Quit Bloodsekai", @selector(quit));
}
- (void)open:(NSString *)s { [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:s]]; }
- (void)allowScreen { CGRequestScreenCaptureAccess(); [self open:@"x-apple.systempreferences:com.apple.preference.security?Privacy_ScreenCapture"]; }
- (void)allowHands { CGRequestPostEventAccess(); [self open:@"x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility"]; }
- (void)toggle { off = !off; if (off) { if (task) [task terminate]; else [self set:Off]; } else { [self set:Starting]; [self start]; } }
/// The PC is gone for a moment and comes back by itself.
- (void)smooth { NSUserDefaults *d = NSUserDefaults.standardUserDefaults; BOOL on = ![d boolForKey:@"smooth"]; [d setBool:on forKey:@"smooth"]; [self write:on ? @"smoother: 3200x1800" : @"sharpest: 4K"]; if (task) { soon = YES; [task terminate]; } }
- (void)login { SMAppService *s = SMAppService.mainAppService; NSError *e; if (s.status == SMAppServiceStatusEnabled) [s unregisterAndReturnError:&e]; else if (![s registerAndReturnError:&e]) [SMAppService openSystemSettingsLoginItems]; if (e) [self write:e.localizedDescription]; }
- (void)showLog { [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:[NSHomeDirectory() stringByAppendingPathComponent:@"Library/Logs/Bloodsekai.log"]]]; }
- (void)quit { [NSApp terminate:nil]; }
- (void)applicationWillTerminate:(NSNotification *)n { off = YES; [task terminate]; [self write:@"Bloodsekai ends"]; }
@end
int main(void) { @autoreleasepool {
    // Only one of us.
    for (NSRunningApplication *a in [NSRunningApplication runningApplicationsWithBundleIdentifier:NSBundle.mainBundle.bundleIdentifier ?: @"-"]) if (a.processIdentifier != getpid()) return 0;
    NSApplication *app = NSApplication.sharedApplication; app.activationPolicy = NSApplicationActivationPolicyAccessory; static Host *h; h = [Host new]; app.delegate = h; [app run]; } return 0; }

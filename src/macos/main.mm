#import <Cocoa/Cocoa.h>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include <memory>
#include <string>

#include "status_bar_controller.hpp"

namespace {

int gInstanceLockFd = -1;

bool AcquireSingleInstanceLock() {
    NSString* bundleId = NSBundle.mainBundle.bundleIdentifier;
    if (bundleId != nil && bundleId.length > 0) {
        NSArray<NSRunningApplication*>* running =
            [NSRunningApplication runningApplicationsWithBundleIdentifier:bundleId];
        const pid_t selfPid = getpid();
        for (NSRunningApplication* app in running) {
            if (app.processIdentifier != selfPid && !app.terminated) {
                return false;
            }
        }
    }

    NSArray<NSString*>* dirs =
        NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES);
    NSString* baseDir = dirs.firstObject;
    if (baseDir == nil) {
        return true;
    }
    NSString* appDir = [baseDir stringByAppendingPathComponent:@"com.ayubsoftware.segah"];
    [[NSFileManager defaultManager] createDirectoryAtPath:appDir
                              withIntermediateDirectories:YES
                                               attributes:nil
                                                    error:nil];
    NSString* lockPath = [appDir stringByAppendingPathComponent:@"instance.lock"];
    const int fd = open(lockPath.fileSystemRepresentation, O_CREAT | O_RDWR, 0600);
    if (fd < 0) {
        return true;
    }
    if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
        close(fd);
        return false;
    }
    gInstanceLockFd = fd;
    return true;
}

void ReleaseSingleInstanceLock() {
    if (gInstanceLockFd >= 0) {
        flock(gInstanceLockFd, LOCK_UN);
        close(gInstanceLockFd);
        gInstanceLockFd = -1;
    }
}

}  // namespace

@interface SegahAppDelegate : NSObject <NSApplicationDelegate> {
    std::unique_ptr<segah::mac::StatusBarController> _controller;
}
@end

@implementation SegahAppDelegate

- (void)applicationDidFinishLaunching:(NSNotification*)notification {
    (void)notification;
    _controller = std::make_unique<segah::mac::StatusBarController>();
    if (!_controller->Start()) {
        NSAlert* alert = [[NSAlert alloc] init];
        alert.alertStyle = NSAlertStyleCritical;
        alert.messageText = @"سه‌گاه";
        alert.informativeText = @"راه‌اندازی سه‌گاه ممکن نشد.";
        [alert runModal];
        [NSApp terminate:nil];
    }
}

- (void)applicationWillTerminate:(NSNotification*)notification {
    (void)notification;
    if (_controller) {
        _controller->Stop();
        _controller.reset();
    }
    ReleaseSingleInstanceLock();
}

@end

int main(int argc, const char* argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        if (!AcquireSingleInstanceLock()) {
            return 0;
        }

        NSApplication* app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];

        SegahAppDelegate* delegate = [[SegahAppDelegate alloc] init];
        app.delegate = delegate;
        [app run];
    }
    return 0;
}

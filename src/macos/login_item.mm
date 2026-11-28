#import "login_item.hpp"

#import <Foundation/Foundation.h>
#import <ServiceManagement/ServiceManagement.h>

namespace segah::mac {
namespace {

NSString* const kLaunchAgentLabel = @"com.ayubsoftware.segah";

NSString* LaunchAgentPlistPath() {
    NSArray<NSString*>* dirs =
        NSSearchPathForDirectoriesInDomains(NSLibraryDirectory, NSUserDomainMask, YES);
    NSString* libraryDir = dirs.firstObject;
    if (libraryDir == nil) {
        return nil;
    }
    return [[libraryDir stringByAppendingPathComponent:@"LaunchAgents"]
        stringByAppendingPathComponent:@"com.ayubsoftware.segah.plist"];
}

bool HasLaunchAgentPlist() {
    NSString* path = LaunchAgentPlistPath();
    return path != nil && [[NSFileManager defaultManager] fileExistsAtPath:path];
}

void RemoveLaunchAgentPlist() {
    NSString* path = LaunchAgentPlistPath();
    if (path != nil && [[NSFileManager defaultManager] fileExistsAtPath:path]) {
        [[NSFileManager defaultManager] removeItemAtPath:path error:nil];
    }
}

bool WriteLaunchAgentPlist() {
    NSString* path = LaunchAgentPlistPath();
    NSString* execPath = NSBundle.mainBundle.executablePath;
    if (path == nil || execPath == nil || execPath.length == 0) {
        return false;
    }
    NSString* dir = path.stringByDeletingLastPathComponent;
    NSError* error = nil;
    if (![[NSFileManager defaultManager] createDirectoryAtPath:dir
                                   withIntermediateDirectories:YES
                                                    attributes:nil
                                                         error:&error]) {
        return false;
    }
    NSDictionary* plist = @{
        @"Label" : kLaunchAgentLabel,
        @"ProgramArguments" : @[ execPath ],
        @"RunAtLoad" : @YES,
        @"ProcessType" : @"Interactive",
    };
    return [plist writeToFile:path atomically:YES];
}

bool IsRunningFromAppBundle() {
    NSString* bundlePath = NSBundle.mainBundle.bundlePath;
    return bundlePath != nil && [bundlePath.pathExtension isEqualToString:@"app"];
}

}  // namespace

bool IsStartAtLoginEnabled() {
    @autoreleasepool {
        if (IsRunningFromAppBundle()) {
            if (@available(macOS 13.0, *)) {
                if (SMAppService.mainAppService.status == SMAppServiceStatusEnabled) {
                    return true;
                }
            }
        }
        return HasLaunchAgentPlist();
    }
}

bool SetStartAtLoginEnabled(bool enabled) {
    @autoreleasepool {
        if (!enabled) {
            bool ok = true;
            if (IsRunningFromAppBundle()) {
                if (@available(macOS 13.0, *)) {
                    if (SMAppService.mainAppService.status == SMAppServiceStatusEnabled ||
                        SMAppService.mainAppService.status == SMAppServiceStatusRequiresApproval) {
                        NSError* error = nil;
                        if (![SMAppService.mainAppService unregisterAndReturnError:&error]) {
                            ok = false;
                        }
                    }
                }
            }
            RemoveLaunchAgentPlist();
            return ok && !IsStartAtLoginEnabled();
        }

        if (IsRunningFromAppBundle()) {
            if (@available(macOS 13.0, *)) {
                NSError* error = nil;
                if ([SMAppService.mainAppService registerAndReturnError:&error]) {
                    RemoveLaunchAgentPlist();
                    return true;
                }
            }
        }
        return WriteLaunchAgentPlist();
    }
}

}  // namespace segah::mac

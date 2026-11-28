#import <Foundation/Foundation.h>

#include <cstdio>
#include <fstream>
#include <string>

#include "calendar/calendar_platform.hpp"

namespace segah::platform {
namespace {

constexpr NSUInteger kMaxResponseBytes = 4ULL * 1024 * 1024;

std::string CacheFilePath() {
    @autoreleasepool {
        NSArray<NSString*>* dirs =
            NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES);
        NSString* baseDir = dirs.firstObject;
        if (baseDir == nil || baseDir.length == 0) {
            return {};
        }
        NSString* appDir = [baseDir stringByAppendingPathComponent:@"com.ayubsoftware.segah"];
        NSError* error = nil;
        if (![[NSFileManager defaultManager] createDirectoryAtPath:appDir
                                       withIntermediateDirectories:YES
                                                        attributes:nil
                                                             error:&error]) {
            return {};
        }
        NSString* fullPath = [appDir stringByAppendingPathComponent:@"today.json"];
        return std::string(fullPath.fileSystemRepresentation);
    }
}

}  // namespace

bool HttpGetToday(std::string& body) {
    @autoreleasepool {
        NSURL* url = [NSURL URLWithString:@"https://www.time.ir/today"];
        if (url == nil) {
            return false;
        }

        NSURLSessionConfiguration* config =
            [NSURLSessionConfiguration ephemeralSessionConfiguration];
        config.timeoutIntervalForRequest = 6.0;
        config.timeoutIntervalForResource = 10.0;
        config.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;

        NSURLSession* session = [NSURLSession sessionWithConfiguration:config];
        NSMutableURLRequest* request = [NSMutableURLRequest requestWithURL:url];
        request.HTTPMethod = @"GET";
        [request
            setValue:@"Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 "
                     @"(KHTML, like Gecko) Version/18.0 Safari/605.1.15"
            forHTTPHeaderField:@"User-Agent"];
        [request setValue:@"text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8"
            forHTTPHeaderField:@"Accept"];
        [request setValue:@"fa-IR,fa;q=0.9,en;q=0.8" forHTTPHeaderField:@"Accept-Language"];

        dispatch_semaphore_t semaphore = dispatch_semaphore_create(0);
        __block NSData* receivedData = nil;
        __block NSInteger statusCode = 0;

        NSURLSessionDataTask* task = [session
            dataTaskWithRequest:request
              completionHandler:^(NSData* data, NSURLResponse* response, NSError* error) {
                  if (error == nil && [response isKindOfClass:[NSHTTPURLResponse class]]) {
                      NSHTTPURLResponse* http = (NSHTTPURLResponse*)response;
                      statusCode = http.statusCode;
                      if (statusCode == 200 && data != nil && data.length > 0 &&
                          data.length <= kMaxResponseBytes) {
                          receivedData = data;
                      }
                  }
                  dispatch_semaphore_signal(semaphore);
              }];
        [task resume];

        const dispatch_time_t deadline =
            dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(12.0 * NSEC_PER_SEC));
        const long timedOut = dispatch_semaphore_wait(semaphore, deadline);
        if (timedOut != 0) {
            [task cancel];
        }
        [session finishTasksAndInvalidate];

        if (timedOut != 0 || statusCode != 200 || receivedData == nil ||
            receivedData.length == 0) {
            return false;
        }
        body.assign(static_cast<const char*>(receivedData.bytes), receivedData.length);
        return !body.empty();
    }
}

bool ReadCacheFile(std::string& body) {
    const std::string path = CacheFilePath();
    if (path.empty()) {
        return false;
    }
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return false;
    }
    const std::streamoff size = file.tellg();
    if (size <= 0 || static_cast<NSUInteger>(size) > kMaxResponseBytes) {
        return false;
    }
    file.seekg(0, std::ios::beg);
    body.resize(static_cast<size_t>(size));
    if (!file.read(body.data(), size)) {
        body.clear();
        return false;
    }
    return !body.empty();
}

bool WriteCacheFile(const std::string& body) {
    const std::string path = CacheFilePath();
    if (path.empty() || body.empty()) {
        return false;
    }
    const std::string temporary = path + ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) {
            return false;
        }
        file.write(body.data(), static_cast<std::streamsize>(body.size()));
        if (!file.good()) {
            file.close();
            std::remove(temporary.c_str());
            return false;
        }
    }
    if (std::rename(temporary.c_str(), path.c_str()) == 0) {
        return true;
    }
    std::remove(temporary.c_str());
    return false;
}

}  // namespace segah::platform

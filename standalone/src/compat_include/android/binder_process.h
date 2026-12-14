#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Present in every Android libbinder_ndk build the target vendors ship; the
// NDK sysroot just does not publish the header. Return value is bool in
// current platform headers, void in older ones; callers ignore it.
void ABinderProcess_setThreadPoolMaxThreadCount(uint32_t numThreads);
void ABinderProcess_startThreadPool(void);
void ABinderProcess_joinThreadPool(void);

#ifdef __cplusplus
}
#endif

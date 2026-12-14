#pragma once

#include <android/binder_ibinder.h>
#include <android/binder_status.h>

#ifdef __cplusplus
extern "C" {
#endif

// Platform libbinder_ndk exports AServiceManager_addService with the
// binder_exception_t ABI (int32); the NDK sysroot has no header for it.
binder_status_t AServiceManager_addService(AIBinder* binder, const char* instance);
AIBinder* AServiceManager_checkService(const char* instance);
AIBinder* AServiceManager_waitForService(const char* instance);

#ifdef __cplusplus
}
#endif

// vendor.oplus.hardware.gameopt.IGameOptHalService/default entry point.
//
// Donor main(): log init, setThreadPoolMaxThreadCount(0), addService,
// GameMsgServer::runLoop(), joinThreadPool(), return 1. Reproduced except
// the message server (dispatch is synchronous into GameOptCore here).
#define LOG_TAG "gameoptHal"

#include <sys/system_properties.h>

#include <aidl/vendor/oplus/hardware/gameopt/IGameOptHalService.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <log/log.h>

#include <memory>
#include <string>

#include "GameOptService.h"

int main() {
  ALOGI("oplus gameopt service init!");

  // Migration: v65/v66 persisted persist.sys.oiface.enable=0 (oiface
  // paused-at-boot experiment, reverted in v71 — pausing oiface deadlocks
  // boost release since oiface sends the type-100 exit events). Force the
  // stock value 2 once; oiface's own rc triggers handle start/stop.
  ::__system_property_set("persist.sys.oiface.enable", "2");

  ABinderProcess_setThreadPoolMaxThreadCount(0);

  std::shared_ptr<oplus::gameopt::GameOptService> service =
      ::ndk::SharedRefBase::make<oplus::gameopt::GameOptService>();

  const std::string instance =
      std::string(::aidl::vendor::oplus::hardware::gameopt::IGameOptHalService::descriptor) +
      "/default";
  const binder_status_t status =
      AServiceManager_addService(service->asBinder().get(), instance.c_str());
  if (status != STATUS_OK) {
    ALOGE("Check failed: status == STATUS_OK (%d)", status);
    return 1;
  }

  ALOGI("registered %s", instance.c_str());
  ABinderProcess_joinThreadPool();
  return 1;  // donor main returns 1
}

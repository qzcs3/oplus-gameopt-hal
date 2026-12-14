#pragma once

#include <aidl/vendor/oplus/hardware/gameopt/BnGameOptHalService.h>

#include <map>
#include <memory>
#include <mutex>
#include <string>

#include "GameOptCore.h"

namespace oplus::gameopt {

// vendor.oplus.hardware.gameopt.IGameOptHalService/default (V2)
//
// Donor dispatch layer ported faithfully (see GameOptCore). The donor's
// downstream strategy/GPA engines (freq boosting, Q-learning frame
// analysis, GameoptIoctl) run on OPlus kernel interfaces that do not exist
// on the A52s, so bus messages are accepted and logged but produce no
// hardware action and no synthetic callbacks. Registered callbacks are
// held exactly as the donor holds them; nothing is ever invoked
// fabricately.
class GameOptService final
    : public aidl::vendor::oplus::hardware::gameopt::BnGameOptHalService {
 public:
  ndk::ScopedAStatus notifyGameInfo(int32_t type, const std::string& jsonData) override;
  ndk::ScopedAStatus notifySFBufferProduced(int32_t surfaceId,
                                             int64_t produceTime) override;
  ndk::ScopedAStatus notifyTGPAfps(int32_t tgpaId, int32_t* _aidl_return) override;
  ndk::ScopedAStatus setCallback(
      const std::shared_ptr<aidl::vendor::oplus::hardware::gameopt::IGameCallback>&
          callback,
      int32_t* _aidl_return) override;
  ndk::ScopedAStatus setKeyThread(const std::string& keyThread) override;
  ndk::ScopedAStatus unsetCallback(
      const std::shared_ptr<aidl::vendor::oplus::hardware::gameopt::IGameCallback>&
          callback,
      int32_t* _aidl_return) override;
  ndk::ScopedAStatus registerCallback(
      const std::string& name,
      const std::shared_ptr<aidl::vendor::oplus::hardware::gameopt::IGameCallback>&
          callback) override;
  ndk::ScopedAStatus unregisterCallback(const std::string& name) override;
  ndk::ScopedAStatus notifyCommonIntValue(int32_t type, int64_t value) override;
  ndk::ScopedAStatus notifyCommonStringValue(int32_t type,
                                              const std::string& value) override;
  ndk::ScopedAStatus notifyCommonIntPair(int32_t type, int32_t key,
                                         int64_t value) override;
  ndk::ScopedAStatus notifyCommonStringPair(int32_t type, const std::string& key,
                                            const std::string& value) override;
  ndk::ScopedAStatus notifySchedFrameTime(int32_t bufferNum, int64_t produceTime,
                                          int64_t consumeTime,
                                          int64_t reserveTime) override;
  ndk::ScopedAStatus notifyRptStatus(int32_t totalRp, int32_t currentRp,
                                     int64_t time) override;

 private:
  GameOptCore core_;
  std::mutex mutex_;
  std::shared_ptr<aidl::vendor::oplus::hardware::gameopt::IGameCallback> callback_;
  std::map<std::string,
           std::shared_ptr<aidl::vendor::oplus::hardware::gameopt::IGameCallback>>
      named_callbacks_;
};

}  // namespace oplus::gameopt

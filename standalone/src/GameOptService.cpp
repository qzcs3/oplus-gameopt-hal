#include "GameOptService.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <sys/system_properties.h>

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>

#define LOG_TAG "gameoptHal"
#include <log/log.h>

namespace oplus::gameopt {
namespace {

using ::aidl::vendor::oplus::hardware::gameopt::IGameCallback;

const char* RouteName(GameOptCore::GameInfoRoute route) {
  switch (route) {
    case GameOptCore::GameInfoRoute::kBus:
      return "bus";
    case GameOptCore::GameInfoRoute::kSceneBus:
      return "scene-bus";
    case GameOptCore::GameInfoRoute::kSceneChange:
      return "scene-change";
    case GameOptCore::GameInfoRoute::kScheduleFrameResult:
      return "schedule-frame-result";
    case GameOptCore::GameInfoRoute::kLogicStart:
      return "logic-start";
    case GameOptCore::GameInfoRoute::kGmsDirect:
      return "gms-direct";
  }
  return "?";
}

constexpr const char* kPolicy0MinFreq =
    "/sys/devices/system/cpu/cpufreq/policy0/scaling_min_freq";
constexpr const char* kPolicy4MinFreq =
    "/sys/devices/system/cpu/cpufreq/policy4/scaling_min_freq";

bool ReadIntFile(const char* path, int32_t* out) {
  FILE* file = ::fopen(path, "re");
  if (file == nullptr) return false;
  char buffer[64];
  const char* got = ::fgets(buffer, sizeof(buffer), file);
  ::fclose(file);
  if (got == nullptr) return false;
  *out = static_cast<int32_t>(std::strtol(buffer, nullptr, 10));
  return true;
}

bool WriteIntFile(const char* path, int32_t value) {
  const int fd = ::open(path, O_WRONLY | O_CLOEXEC);
  if (fd < 0) return false;
  const std::string text = std::to_string(value);
  const ssize_t written = ::write(fd, text.data(), text.size());
  ::close(fd);
  return written == static_cast<ssize_t>(text.size());
}

}  // namespace

bool GameOptService::ApplyBoost(GameOptCore::BoostTier tier) {
  std::lock_guard<std::mutex> lock(mutex_);
  const bool active = tier != GameOptCore::BoostTier::kOff;
  bool floors_ok = true;
  if (tier != applied_tier_) {
    if (active) {
      if (saved_policy0_min_ < 0) {
        ReadIntFile(kPolicy0MinFreq, &saved_policy0_min_);
      }
      if (saved_policy4_min_ < 0) {
        ReadIntFile(kPolicy4MinFreq, &saved_policy4_min_);
      }
      const auto floors = GameOptCore::FloorsForTier(tier);
      const bool ok0 = WriteIntFile(kPolicy0MinFreq, floors.first);
      const bool ok4 = WriteIntFile(kPolicy4MinFreq, floors.second);
      ALOGI("GameOpt boost tier=%d policy0 %d->%d policy4 %d->%d (ok=%d%d)",
            static_cast<int>(tier), saved_policy0_min_, floors.first,
            saved_policy4_min_, floors.second, ok0 ? 1 : 0, ok4 ? 1 : 0);
      floors_ok = ok0 && ok4;
      if (floors_ok) {
        applied_tier_ = tier;
      }
    } else {
      bool restored = true;
      if (saved_policy0_min_ >= 0) {
        restored &= WriteIntFile(kPolicy0MinFreq, saved_policy0_min_);
      }
      if (saved_policy4_min_ >= 0) {
        restored &= WriteIntFile(kPolicy4MinFreq, saved_policy4_min_);
      }
      ALOGI("GameOpt boost off (restored=%d)", restored ? 1 : 0);
      applied_tier_ = tier;
      floors_ok = restored;
    }
  }
  // NOTE (HAL-M14c retracted): oiface is deliberately NOT paused while
  // boosted. Live testing proved oiface is the sender of the type-100
  // package-exit events this service relies on to release boosts, and
  // Game Space (type-103 sender) is a different process. Pausing oiface
  // deadlocks exit detection (floors stuck). Boost composition is safe:
  // oiface's perf locks and these scaling_min_freq floors compose by
  // taking the max in the kernel/cpufreq layer.
  return active && floors_ok;
}

ndk::ScopedAStatus GameOptService::notifyGameInfo(int32_t type,
                                                  const std::string& jsonData) {
  const auto decision = core_.NotifyGameInfo(type, jsonData);
  const char* extra = "";
  std::string extra_storage;
  if (decision.route == GameOptCore::GameInfoRoute::kSceneChange) {
    extra_storage = " value=" + std::to_string(decision.scene.value);
    if (decision.scene.sceneA.has_value()) {
      extra_storage += " scene17=" + std::to_string(*decision.scene.sceneA);
    }
    if (decision.scene.sceneB.has_value()) {
      extra_storage += " scene18=" + std::to_string(*decision.scene.sceneB);
    }
    extra = extra_storage.c_str();
  } else if (decision.route == GameOptCore::GameInfoRoute::kLogicStart) {
    extra_storage = " time=" + std::to_string(decision.logicStartTime);
    extra = extra_storage.c_str();
  }
  ALOGD("notifyGameInfo type:%d route=%s%s json=%.240s", type,
        RouteName(decision.route), extra, jsonData.c_str());
  if (type == 103) {  // MSG_GAME_MODE: BALANCE/POWERSAVE/HIGHPERF(XMODE)
    ApplyBoost(core_.OnGameMode(jsonData));
  } else if (type == 100) {  // MSG_PACKAGE_SWITCH
    using Action = GameOptCore::PackageAction;
    switch (core_.OnPackageEvent(jsonData)) {
      case Action::kExit:
        ALOGI("game package exited (pid<0), releasing boosts");
        ApplyBoost(GameOptCore::BoostTier::kOff);
        break;
      case Action::kSwitch:
        ALOGI("game package switched, releasing boosts");
        ApplyBoost(GameOptCore::BoostTier::kOff);
        break;
      case Action::kEnter:
      case Action::kNone:
        break;
    }
  }
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::notifySFBufferProduced(int32_t surfaceId,
                                                          int64_t produceTime) {
  core_.NotifySFBufferProduced(surfaceId, produceTime);
  ALOGV("notifySFBufferProduced surfaceId=%d produceTime=%lld", surfaceId,
        static_cast<long long>(produceTime));
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::notifyTGPAfps(int32_t tgpaId,
                                                 int32_t* _aidl_return) {
  ALOGD("notifyTGPAfps targetFps:%d", tgpaId);
  *_aidl_return = core_.NotifyTgpaFps(tgpaId);
  ApplyBoost(core_.OnTgpaFps(tgpaId));
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::setCallback(
    const std::shared_ptr<IGameCallback>& callback, int32_t* _aidl_return) {
  ALOGI("GameOptHalService setCallback");
  const int32_t result = core_.SetCallback(callback == nullptr);
  if (callback == nullptr) {
    ALOGW("gameopthalservice::setCallback get nullptr");
  } else {
    std::lock_guard<std::mutex> lock(mutex_);
    callback_ = callback;
  }
  *_aidl_return = result;
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::setKeyThread(const std::string& keyThread) {
  ALOGD("setKeyThread: %s", keyThread.c_str());
  if (keyThread.empty()) {
    ALOGW("invalid params");
    return ndk::ScopedAStatus::ok();
  }
  core_.SetKeyThread(keyThread);
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::unsetCallback(
    const std::shared_ptr<IGameCallback>& callback, int32_t* _aidl_return) {
  ALOGI("GameOptHalService unsetCallback");
  const int32_t result = core_.UnsetCallback(callback == nullptr);
  if (callback == nullptr) {
    ALOGI("gameopthalservice::unsetcallback get nullptr");
  }
  // Donor-verified: nothing is unregistered here (callback_ intentionally
  // kept). See GameOptCore::UnsetCallback.
  *_aidl_return = result;
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::registerCallback(
    const std::string& name, const std::shared_ptr<IGameCallback>& callback) {
  ALOGI("GameOptHalService registerCallback %s", name.c_str());
  if (!core_.RegisterCallback(name, callback == nullptr)) {
    ALOGW("registerCallback %s is nullptr", name.c_str());
    return ndk::ScopedAStatus::ok();
  }
  std::lock_guard<std::mutex> lock(mutex_);
  named_callbacks_[name] = callback;
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::unregisterCallback(const std::string& name) {
  ALOGI("GameOptHalService unregisterCallback %s", name.c_str());
  if (name.empty()) {
    ALOGW("unregisterCallback %s is nullptr", name.c_str());
    return ndk::ScopedAStatus::ok();
  }
  core_.UnregisterCallback(name);
  std::lock_guard<std::mutex> lock(mutex_);
  named_callbacks_.erase(name);
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::notifyCommonIntValue(int32_t type,
                                                        int64_t value) {
  ALOGV("notifyCommonIntValue type: %d, value %lld", type,
        static_cast<long long>(value));
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::notifyCommonStringValue(
    int32_t type, const std::string& value) {
  ALOGV("notifyCommonStringValue type: %d, value %s", type, value.c_str());
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::notifyCommonIntPair(int32_t type, int32_t key,
                                                       int64_t value) {
  ALOGV("notifyCommonIntPair type: %d, key: %d, value %ld", type, key,
        static_cast<long>(value));
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::notifyCommonStringPair(
    int32_t type, const std::string& key, const std::string& value) {
  ALOGV("notifyCommonStringPair type: %d, key: %s, value %s", type, key.c_str(),
        value.c_str());
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::notifySchedFrameTime(int32_t bufferNum,
                                                        int64_t produceTime,
                                                        int64_t consumeTime,
                                                        int64_t reserveTime) {
  core_.NotifySchedFrameTime(bufferNum, produceTime, consumeTime, reserveTime);
  ALOGV("notifySchedFrameTime bufferNum: %d, produce: %lld, consume: %lld, "
        "reserve: %lld",
        bufferNum, static_cast<long long>(produceTime),
        static_cast<long long>(consumeTime), static_cast<long long>(reserveTime));
  return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus GameOptService::notifyRptStatus(int32_t totalRp,
                                                   int32_t currentRp,
                                                   int64_t time) {
  ALOGV("notifyRptStatus totalRp: %d, currentRp: %d, time: %lld", totalRp,
        currentRp, static_cast<long long>(time));
  return ndk::ScopedAStatus::ok();
}

}  // namespace oplus::gameopt

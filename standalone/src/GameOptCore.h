#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace oplus::gameopt {

// Pure (binder-free) core of the donor GameOptHalService dispatch layer.
// Everything here mirrors semantics recovered by decompiling the donor
// vendor.oplus.hardware.gameopt-service (see
// patches/Decompilation/oplus-gameopt/oplus-gameopt_V2/RE_SUMMARY.md):
//
//  - setCallback/unsetCallback return -1 for a null callback, 0 otherwise;
//    the donor's unsetCallback notably does NOT unregister anything.
//  - registerCallback(name, cb) with a null callback or an empty name is
//    logged and dropped; a successful registration lazily creates the GPA
//    service object, without which all notifyCommon* calls are no-ops.
//  - notifyGameInfo special types: 141 sets a flag from the payload's
//    emptiness and still goes to the bus; 142 (with the flag set) is a
//    scene-change request parsed from "value[+a+b]"; 143 is a frame-result
//    report; 151 is a logic-start notification (atoll of payload); 185 is a
//    direct GMS-to-GameOpt forward; 900 goes to the scene message server;
//    everything else is a plain bus message with what=type.
//  - notifyTGPAfps always returns 0.
class GameOptCore {
 public:
  enum class GameInfoRoute {
    kBus,                 // GameMsgServer::sendMsg(what=type, str1=json)
    kSceneBus,            // type 900: SceneMsgServer::sendMessage
    kSceneChange,         // type 142 with scene flag: parse + scene requests
    kScheduleFrameResult, // type 143
    kLogicStart,          // type 151
    kGmsDirect,           // type 185
  };

  struct SceneChange {
    int64_t value = 0;                 // stoll(first token)
    std::optional<int32_t> sceneA;     // atoi(second token), scene 0x17
    std::optional<int32_t> sceneB;     // atoi(third token), scene 0x18
  };

  struct GameInfoDecision {
    GameInfoRoute route;
    int64_t logicStartTime = 0;  // valid for kLogicStart
    SceneChange scene;           // valid for kSceneChange
  };

  // Returns 0 on success, -1 when the callback is null (donor).
  int32_t SetCallback(bool isNull);
  // Donor quirk: only the null check happens here; nothing is unregistered.
  int32_t UnsetCallback(bool isNull) const;
  bool HasCallback() const;

  // GPA named-callback channel. Returns true when stored.
  bool RegisterCallback(const std::string& name, bool isNull);
  void UnregisterCallback(const std::string& name);
  bool GpaActive() const;
  size_t NamedCallbackCount() const;

  // Type-100 (PACKAGE_SWITCH) handling. Payloads look like
  // {"package":<pkg>,"pid":<pid>,...}: pid>0 = game entered/foregrounded,
  // pid<0 = game exited. BALANCE mode events only engage boosts while a
  // game is active (the exit burst re-sends BALANCE after pid<0, which
  // must not re-apply). Verified live against oiface/Game Space traffic.
  enum class PackageAction { kNone, kEnter, kSwitch, kExit };
  PackageAction OnPackageEvent(const std::string& jsonData);
  bool GameActive() const { return game_active_.load(); }
  static std::optional<std::string> ExtractPackage(const std::string& text);
  // Type-100 payloads look like
  // {"package":<pkg>,"pid":<pid>,"pkgStatus":<n>,"secondPackage":<pkg>}.
  // Exit events carry pid=-1 (observed live); enter events carry pid>0.
  static std::optional<long> PackagePid(const std::string& jsonData);

  void SetKeyThread(const std::string& name);
  const std::string& KeyThread() const { return key_thread_; }

  GameInfoDecision NotifyGameInfo(int32_t type, const std::string& jsonData);
  bool NotifyCommonDropCheck() const { return gpa_active_.load(); }

  void NotifySFBufferProduced(int32_t surfaceId, int64_t produceTime);
  void NotifySchedFrameTime(int32_t bufferNum, int64_t produceTime,
                            int64_t consumeTime, int64_t reserveTime);
  int32_t NotifyTgpaFps(int32_t tgpaId);

  // Boost tiers (HAL-M14b): the donor's strategy engine turned TGPA fps and
  // GAME_MODE events into cpufreq floors via perf locks. This port applies
  // the same decisions as scaling_min_freq floors on the A52s policies
  // (policy0 = cpu0-5, max 1804800 kHz; policy4 = cpu6-7, max 2400000 kHz),
  // clamped to verified available frequencies. Thermal capping still
  // applies on top via the cpufreq thermal restriction.
  enum class BoostTier { kOff = 0, kLow = 1, kMid = 2, kHigh = 3 };

  static BoostTier TierForFps(int32_t fps);
  // notifyGameInfo type 103 (GAME_MODE) payloads carry BALANCE / POWERSAVE /
  // HIGHPERF (XMODE) strings, forwarded verbatim by the donor bus.
  static BoostTier TierForGameMode(const std::string& jsonData);
  // {policy0_kHz, policy4_kHz} floors; {0,0} for kOff (restore defaults).
  static std::pair<int32_t, int32_t> FloorsForTier(BoostTier tier);

  BoostTier OnTgpaFps(int32_t fps);
  BoostTier OnGameMode(const std::string& jsonData);
  BoostTier CurrentTier() const {
    return static_cast<BoostTier>(tier_.load());
  }

  int64_t LastTargetFps() const { return last_target_fps_.load(); }
  int64_t FrameBufferProduceCount() const { return frame_count_.load(); }
  bool SceneFlag() const { return scene_flag_.load(); }
  bool UxRegistered() const { return ux_registered_.load(); }

 private:
  static SceneChange ParseSceneChange(const std::string& json);

  mutable std::mutex mutex_;
  std::string current_pkg_;
  bool has_callback_ = false;
  std::map<std::string, bool> named_callbacks_;  // name -> present
  bool gpa_active_flag_ = false;
  std::string key_thread_;

  std::atomic<bool> scene_flag_{false};
  std::atomic<bool> ux_registered_{false};
  std::atomic<bool> gpa_active_{false};
  std::atomic<int64_t> last_target_fps_{0};
  std::atomic<int64_t> frame_count_{0};
  std::atomic<int64_t> last_surface_{0};
  std::atomic<int64_t> last_produce_{0};
  std::atomic<int64_t> last_consume_{0};
  std::atomic<int64_t> last_reserve_{0};
  std::atomic<int> tier_{0};
  std::atomic<bool> game_active_{false};
};

}  // namespace oplus::gameopt

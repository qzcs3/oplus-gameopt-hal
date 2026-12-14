#include "GameOptCore.h"

#include <cstdlib>
#include <vector>

namespace oplus::gameopt {
namespace {

// util::splitString on '+' (donor delimiter 0x2b02 seen in notifyGameInfo).
std::vector<std::string> SplitPlus(const std::string& value) {
  std::vector<std::string> parts;
  size_t start = 0;
  while (true) {
    const size_t pos = value.find('+', start);
    if (pos == std::string::npos) {
      parts.push_back(value.substr(start));
      break;
    }
    parts.push_back(value.substr(start, pos - start));
    start = pos + 1;
  }
  return parts;
}

int64_t StollOr(const std::string& value) {
  // Donor uses std::stoll (which terminates the process on garbage under
  // its -fno-exceptions build); strtoll returning 0 keeps binder threads
  // alive on malformed payloads instead. Well-formed input is identical.
  return static_cast<int64_t>(std::strtoll(value.c_str(), nullptr, 10));
}

}  // namespace

int32_t GameOptCore::SetCallback(bool isNull) {
  if (isNull) {
    return -1;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  has_callback_ = true;
  return 0;
}

int32_t GameOptCore::UnsetCallback(bool isNull) const {
  // Donor-verified: unsetCallback only null-checks and returns; the
  // previously registered callback stays registered.
  return isNull ? -1 : 0;
}

bool GameOptCore::HasCallback() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return has_callback_;
}

bool GameOptCore::RegisterCallback(const std::string& name, bool isNull) {
  if (isNull || name.empty()) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  named_callbacks_[name] = true;
  gpa_active_flag_ = true;
  gpa_active_.store(true);
  return true;
}

void GameOptCore::UnregisterCallback(const std::string& name) {
  if (name.empty()) {
    return;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  named_callbacks_.erase(name);
}

bool GameOptCore::GpaActive() const {
  return gpa_active_.load();
}

size_t GameOptCore::NamedCallbackCount() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return named_callbacks_.size();
}

void GameOptCore::SetKeyThread(const std::string& name) {
  std::lock_guard<std::mutex> lock(mutex_);
  key_thread_ = name;
}

typename GameOptCore::GameInfoDecision GameOptCore::NotifyGameInfo(
    int32_t type, const std::string& jsonData) {
  GameInfoDecision decision;
  decision.route = GameInfoRoute::kBus;

  // First call registers the calling thread as a UX task (donor
  // GameoptSelfUx::addUxTask(gettid())); bookkeeping only.
  ux_registered_.store(true);

  if (type > 142) {
    if (type == 185) {
      decision.route = GameInfoRoute::kGmsDirect;
    } else if (type == 151) {
      decision.route = GameInfoRoute::kLogicStart;
      decision.logicStartTime = std::atoll(jsonData.c_str());
    } else if (type == 143) {
      decision.route = GameInfoRoute::kScheduleFrameResult;
    }
    // everything else >142 falls through to the generic bus below
  } else {
    if (type == 141) {
      scene_flag_.store(!jsonData.empty());
    } else if (type == 142 && scene_flag_.load()) {
      decision.route = GameInfoRoute::kSceneChange;
      decision.scene = ParseSceneChange(jsonData);
      return decision;
    }
  }

  if (decision.route == GameInfoRoute::kBus && type == 900) {
    decision.route = GameInfoRoute::kSceneBus;
  }
  return decision;
}

typename GameOptCore::SceneChange GameOptCore::ParseSceneChange(
    const std::string& json) {
  SceneChange change;
  const std::vector<std::string> parts = SplitPlus(json);
  if (parts.size() < 3) {
    change.value = StollOr(json);
    return change;
  }
  change.value = StollOr(parts[0]);
  change.sceneA = static_cast<int32_t>(std::atoi(parts[1].c_str()));
  change.sceneB = static_cast<int32_t>(std::atoi(parts[2].c_str()));
  return change;
}

void GameOptCore::NotifySFBufferProduced(int32_t surfaceId, int64_t produceTime) {
  last_surface_.store(surfaceId);
  last_produce_.store(produceTime);
  frame_count_.fetch_add(1);
}

void GameOptCore::NotifySchedFrameTime(int32_t bufferNum, int64_t produceTime,
                                       int64_t consumeTime, int64_t reserveTime) {
  last_surface_.store(bufferNum);
  last_produce_.store(produceTime);
  last_consume_.store(consumeTime);
  last_reserve_.store(reserveTime);
  frame_count_.fetch_add(1);
}

int32_t GameOptCore::NotifyTgpaFps(int32_t tgpaId) {
  last_target_fps_.store(tgpaId);
  return 0;
}

}  // namespace oplus::gameopt

// Host unit tests for GameOptCore (donor dispatch semantics).
#include <cstdio>
#include <string>

#include "GameOptCore.h"

namespace {

using oplus::gameopt::GameOptCore;
using Route = GameOptCore::GameInfoRoute;

int failures = 0;

void expect(const char* test, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", test);
    ++failures;
  } else {
    std::printf("PASS %s\n", test);
  }
}

void testCallbackReturns() {
  GameOptCore core;
  expect("setCallback(null) -> -1", core.SetCallback(true) == -1);
  expect("setCallback(cb) -> 0", core.SetCallback(false) == 0);
  expect("has callback after set", core.HasCallback());
  expect("unsetCallback(null) -> -1", core.UnsetCallback(true) == -1);
  expect("unsetCallback(cb) -> 0", core.UnsetCallback(false) == 0);
  // Donor quirk: unsetCallback does not unregister anything.
  expect("callback survives unsetCallback (donor quirk)", core.HasCallback());
}

void testNamedCallbacks() {
  GameOptCore core;
  expect("no GPA before register", !core.GpaActive());
  expect("register null dropped", !core.RegisterCallback("gpa", true));
  expect("register empty name dropped", !core.RegisterCallback("", false));
  expect("still no GPA after drops", !core.GpaActive());
  expect("register ok", core.RegisterCallback("gpa", false));
  expect("GPA active after register", core.GpaActive());
  expect("named count 1", core.NamedCallbackCount() == 1);
  expect("re-register same name keeps count", core.RegisterCallback("gpa", false) &&
                                                  core.NamedCallbackCount() == 1);
  core.UnregisterCallback("gpa");
  expect("named count 0 after unregister", core.NamedCallbackCount() == 0);
  core.UnregisterCallback("");
  expect("empty unregister is a no-op", core.NamedCallbackCount() == 0);
}

void testNotifyGameInfoRoutes() {
  GameOptCore core;
  auto d = core.NotifyGameInfo(100, "{}");
  expect("type 100 -> bus", d.route == Route::kBus);
  expect("ux registered on first call", core.UxRegistered());

  d = core.NotifyGameInfo(900, "{}");
  expect("type 900 -> scene bus", d.route == Route::kSceneBus);

  d = core.NotifyGameInfo(141, "");
  expect("type 141 empty json -> bus, flag cleared",
         d.route == Route::kBus && !core.SceneFlag());
  d = core.NotifyGameInfo(141, "x");
  expect("type 141 nonempty -> flag set", core.SceneFlag());

  d = core.NotifyGameInfo(142, "5+23+7");
  expect("type 142 with flag -> scene change",
         d.route == Route::kSceneChange && d.scene.value == 5 &&
             d.scene.sceneA.has_value() && *d.scene.sceneA == 23 &&
             d.scene.sceneB.has_value() && *d.scene.sceneB == 7);

  d = core.NotifyGameInfo(142, "42");
  expect("scene change short payload -> value only",
         d.route == Route::kSceneChange && d.scene.value == 42 &&
             !d.scene.sceneA.has_value());

  d = core.NotifyGameInfo(143, "{}");
  expect("type 143 -> schedule frame result",
         d.route == Route::kScheduleFrameResult);

  d = core.NotifyGameInfo(151, "123456");
  expect("type 151 -> logic start atoll",
         d.route == Route::kLogicStart && d.logicStartTime == 123456);

  d = core.NotifyGameInfo(185, "{}");
  expect("type 185 -> gms direct", d.route == Route::kGmsDirect);

  GameOptCore fresh;
  d = fresh.NotifyGameInfo(142, "5+1+2");
  expect("type 142 without flag -> bus", d.route == Route::kBus);
}

void testFrameAndFps() {
  GameOptCore core;
  expect("tgpa returns 0", core.NotifyTgpaFps(120) == 0);
  expect("tgpa stored", core.LastTargetFps() == 120);
  core.NotifySFBufferProduced(7, 1000);
  core.NotifySchedFrameTime(9, 2000, 2100, 2200);
  expect("frame count 2", core.FrameBufferProduceCount() == 2);
}

void testKeyThread() {
  GameOptCore core;
  core.SetKeyThread("RenderThread");
  expect("key thread stored", core.KeyThread() == "RenderThread");
  core.SetKeyThread("");
  expect("key thread overwritten by empty (Bn layer rejects empty)",
         core.KeyThread().empty());
}

}  // namespace

int main() {
  testCallbackReturns();
  testNamedCallbacks();
  testNotifyGameInfoRoutes();
  testFrameAndFps();
  testKeyThread();
  if (failures != 0) {
    std::fprintf(stderr, "%d test(s) failed\n", failures);
    return 1;
  }
  std::printf("all GameOptCore tests passed\n");
  return 0;
}

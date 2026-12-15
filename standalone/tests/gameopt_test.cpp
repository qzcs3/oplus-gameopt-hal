// Host unit tests for GameOptCore (donor dispatch semantics).
#include <cstdio>
#include <string>
#include <utility>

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

void testBoostTiers() {
  using Tier = GameOptCore::BoostTier;
  expect("fps 0 -> off", GameOptCore::TierForFps(0) == Tier::kOff);
  expect("fps 30 -> low", GameOptCore::TierForFps(30) == Tier::kLow);
  expect("fps 60 -> mid", GameOptCore::TierForFps(60) == Tier::kMid);
  expect("fps 120 -> high", GameOptCore::TierForFps(120) == Tier::kHigh);
  expect("mode HIGHPERF -> high",
         GameOptCore::TierForGameMode("{\"mode\":\"HIGHPERF\"}") == Tier::kHigh);
  expect("mode HIGHPERF XMODE -> high",
         GameOptCore::TierForGameMode("HIGHPERF XMODE") == Tier::kHigh);
  expect("mode POWERSAVE -> off",
         GameOptCore::TierForGameMode("{\"mode\":\"POWERSAVE\"}") == Tier::kOff);
  expect("mode BALANCE -> low",
         GameOptCore::TierForGameMode("BALANCE") == Tier::kLow);
  expect("mode unknown -> off", GameOptCore::TierForGameMode("{}") == Tier::kOff);
  // Donor wire format: numeric strings via stoi (0/1/2/3).
  expect("mode '0' -> low", GameOptCore::TierForGameMode("0") == Tier::kLow);
  expect("mode '1' -> off", GameOptCore::TierForGameMode("1") == Tier::kOff);
  expect("mode '2' -> high", GameOptCore::TierForGameMode("2") == Tier::kHigh);
  expect("mode '3' -> high", GameOptCore::TierForGameMode("3") == Tier::kHigh);
  expect("mode '9' -> off", GameOptCore::TierForGameMode("9") == Tier::kOff);
  expect("high floors within SM7325 maxima",
         GameOptCore::FloorsForTier(Tier::kHigh) == std::make_pair(1516800, 2054400));
  expect("off floors zero",
         GameOptCore::FloorsForTier(Tier::kOff) == std::make_pair(0, 0));

  GameOptCore core;
  expect("starts off", core.CurrentTier() == Tier::kOff);
  core.OnTgpaFps(90);
  expect("tgpa90 -> high", core.CurrentTier() == Tier::kHigh);
  core.OnGameMode("POWERSAVE");
  expect("powersave -> off", core.CurrentTier() == Tier::kOff);
}

void testPackageSwitch() {
  expect("extract json package",
         GameOptCore::ExtractPackage("{\"package\":\"com.foo.bar\"}") ==
             std::optional<std::string>("com.foo.bar"));
  expect("extract plain quoted",
         GameOptCore::ExtractPackage("\"me.weishu.kernelsu\"") ==
             std::optional<std::string>("me.weishu.kernelsu"));
  expect("no package in payload", !GameOptCore::ExtractPackage("{}").has_value());
  expect("no dotted token skipped",
         !GameOptCore::ExtractPackage("{\"mode\":\"BALANCE\"}").has_value());

  using Action = GameOptCore::PackageAction;
  GameOptCore core;
  expect("enter sets active",
         core.OnPackageEvent("{\"package\":com.game.one,\"pid\":111}") == Action::kEnter &&
             core.GameActive());
  expect("same pkg enter again",
         core.OnPackageEvent("{\"package\":com.game.one,\"pid\":111}") == Action::kEnter);
  expect("different pkg switches",
         core.OnPackageEvent("{\"package\":com.android.launcher,\"pid\":222}") ==
             Action::kSwitch);
  expect("exit clears active",
         core.OnPackageEvent("{\"package\":com.android.launcher,\"pid\":-1}") ==
             Action::kExit &&
             !core.GameActive());
  expect("BALANCE without active game -> off",
         core.OnGameMode("0") == GameOptCore::BoostTier::kOff);
  core.OnPackageEvent("{\"package\":com.game.one,\"pid\":333}");
  expect("BALANCE with active game -> low",
         core.OnGameMode("0") == GameOptCore::BoostTier::kLow);

  // Real oiface payloads (observed live 2026-12-15).
  const std::string enter =
      "{\"package\":me.weishu.kernelsu,\"pid\":8240,\"pkgStatus\":12,"
      "\"secondPackage\":com.android.launcher}";
  const std::string exit =
      "{\"package\":me.weishu.kernelsu,\"pid\":-1,\"pkgStatus\":1,"
      "\"secondPackage\":com.android.launcher:8240}";
  expect("extract oiface enter package",
         GameOptCore::ExtractPackage(enter) ==
             std::optional<std::string>("me.weishu.kernelsu"));
  expect("oiface enter pid > 0",
         GameOptCore::PackagePid(enter).has_value() && *GameOptCore::PackagePid(enter) == 8240);
  expect("oiface exit pid < 0",
         GameOptCore::PackagePid(exit).has_value() && *GameOptCore::PackagePid(exit) < 0);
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
  testBoostTiers();
  testPackageSwitch();
  testKeyThread();
  if (failures != 0) {
    std::fprintf(stderr, "%d test(s) failed\n", failures);
    return 1;
  }
  std::printf("all GameOptCore tests passed\n");
  return 0;
}

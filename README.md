# OplusGameopt

A standalone C++ implementation of the OPlus gameopt AIDL HAL service.

> **A52s / ColorOS 17 port (HAL-M14, 2026-12-14):** the shipped implementation
> is the clean-room C++ tree in `standalone/` (NDK 27 + AIDL 34) serving the
> donor's **V2** interface (`79187eec…`, all 14 transactions — the upstream
> `src/` tree implements V1's six). Donor strategy decisions are applied as SM7325-clamped cpufreq
> floors (HAL-M14b; oiface paused at boot so boost writers cannot
> conflict); GPA frame analysis is not fabricated. See `standalone/` and the root project's
> `patches/Decompilation/oplus-gameopt/oplus-gameopt_V2/RE_SUMMARY.md`.

## What it does

Functionally, gameopt is the framework's game-mode control surface. The
framework reports game state, frame-buffer production and key threads to it,
and registers a callback so the HAL can push optimisation hints back.

`OplusGameopt` registers
`vendor.oplus.hardware.gameopt.IGameOptHalService` (version 2) with the Android
service manager and serves its six methods plus the reserved
`getInterfaceVersion` and `getInterfaceHash` transactions. Notifications are
accepted and callbacks can be registered or removed; the service stays resident
in the binder thread pool.

The binder transport uses the NDK C API. The service needs no OPlus libraries
and does not shadow `libcutils`: it links only to `libbinder_ndk`, `liblog`,
`libm`, `libdl`, `libc` and `libc++`.

## Layout

- `aidl/` — the interface definitions. Method order defines transaction codes
  and is load-bearing.
- `include/`, `src/` — the reconstructed service and its internal controllers.
- `standalone/` — `build.sh` builds the service without an AOSP tree;
  `dist/` receives the stripped AArch64 binary.

## Requirements

- An Android NDK providing `aarch64-linux-android34-clang` and `llvm-strip`.
  Set `NDK` to the NDK root.
- AIDL 34.0.0 (`AIDL`) and AOSP platform binder headers (`BINDER_HEADERS`).
- A platform `libbinder_ndk.so` exporting `AServiceManager_addService` and the
  `ABinderProcess_*` entry points (`LIBBINDER_NDK`).

## Prebuilt

No prebuilt archives are published for this A52s fork — build from source (see below) and stage into the A52s ColorOS 17.0.1 vendor image.

## Central debug logging

All verbose logging in this repo is gated by one property shared across the
Rianixia HALs:

```
persist.vendor.rianixia.debug   # vendor alias, checked FIRST
persist.sys.rianixia.debug      # canonical property
```

Set either to `1` or `true` (case-insensitive) to enable, for example:

```sh
adb root
adb shell setprop persist.sys.rianixia.debug 1
```

Unset, `0`, `false` or any other value disables verbose logging. Production
devices are quiet by default. ERROR/FATAL lines for genuine failures are
always emitted. Diagnostic-only hooks (instance-suffix overrides, dump
triggers, runtime log-level switches) are honoured only while this debug prop
is enabled.

## Build

```bash
NDK=/path/to/android-ndk \
AIDL=/path/to/build-tools/34.0.0/aidl \
BINDER_HEADERS=/path/to/include_platform \
LIBBINDER_NDK=/path/to/platform/libbinder_ndk.so \
  standalone/build.sh
```

The stripped release binary is written to
`standalone/dist/vendor.oplus.hardware.gameopt-service`.

## Staging

Copy the built service to `vendor/bin/hw/vendor.oplus.hardware.gameopt-service`
in an unpacked vendor tree. The init rc and VINTF manifest that reference that
path are supplied by the target platform.

---

## Target device & community

Ported for **ColorOS 17.0.1 (Android 17) on the Samsung Galaxy A52s 5G
(`a52sxq`, SM7325)** — clean-room implementation bound to the real A52s
sysfs/hardware nodes; no donor-only nodes and no fabricated values.

**Telegram**
- Main channel: [@CoreXports](https://t.me/CoreXports)
- Discussion group: [@CoreXHubb](https://t.me/CoreXHubb)

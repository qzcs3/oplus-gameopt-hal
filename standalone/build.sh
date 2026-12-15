#!/usr/bin/env bash
# Standalone build for the A52s GameOpt HAL (HAL-M14).
#
# Produces one arm64 vendor binary:
#   vendor.oplus.hardware.gameopt-service   IGameOptHalService V2 79187eec...
# plus an init .rc and VINTF manifest fragment (donor manifest shape).
#
# Toolchain: Android NDK 27 + SDK build-tools 34 aidl. Links only LL-NDK
# libraries (libbinder_ndk.so from the vendor image, liblog/libdl/libc)
# with a static libc++.
#
# AIDL stability: the donor interface is VINTF-stable V2; the generator is
# invoked with --structured --stability=vintf, --version=2 and the donor
# hash, both interfaces sharing it (as in the donor libraries/jar).
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
ROM_TREE="$(cd "$ROOT/../../../target" && pwd)"
BUILD="$HERE/build"
DIST="$HERE/dist"
API=30
VERSION=2
HASH=79187eecf42abc41850736c8590e8c5e0bea0660

find_ndk() {
    local c
    for c in "${NDK:-}" "${ANDROID_NDK_ROOT:-}" "${ANDROID_NDK_HOME:-}" \
             /home/spize/dev/Android/Sdk/ndk/27.0.12077973 \
             /home/spize/dev/Android/Sdk/ndk/28.2.13676358 \
             /opt/android-sdk/ndk/27.3.13750724; do
        [ -n "$c" ] || continue
        if [ -x "$c/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android${API}-clang++" ]; then
            echo "$c/toolchains/llvm/prebuilt/linux-x86_64"; return 0
        fi
        if [ -x "$c/bin/aarch64-linux-android${API}-clang++" ]; then
            echo "$c"; return 0
        fi
    done
    return 1
}

find_aidl() {
    local c
    for c in "${AIDL:-}" \
             /home/spize/dev/Android/Sdk/build-tools/34.0.0/aidl \
             /home/spize/dev/Android/Sdk/build-tools/35.0.0/aidl \
             /opt/android-sdk/build-tools/34.0.0/aidl; do
        [ -n "$c" ] || continue
        [ -x "$c" ] && { echo "$c"; return 0; }
    done
    return 1
}

find_libbinder_ndk() {
    local c
    for c in "${LIBBINDER_NDK:-}" "${BINDER_LIB:-}" \
             "$ROM_TREE/system/system/lib64/libbinder_ndk.so" \
             "$ROM_TREE/vendor/lib64/libbinder_ndk.so"; do
        [ -n "$c" ] || continue
        [ -f "$c" ] || continue
        # grep -c (not -q): with pipefail, -q's early exit can SIGPIPE llvm-nm.
        if "$TOOLCHAIN/bin/llvm-nm" -D --defined-only "$c" 2>/dev/null \
                | grep -c AServiceManager_addService >/dev/null; then
            echo "$c"; return 0
        fi
    done
    return 1
}

TOOLCHAIN="$(find_ndk)" || { echo "ERROR: NDK 27 toolchain not found (set NDK=...)"; exit 1; }
AIDL_BIN="$(find_aidl)" || { echo "ERROR: SDK aidl 34 not found (set AIDL=...)"; exit 1; }
LIBBINDER_NDK_PATH="$(find_libbinder_ndk)" || { echo "ERROR: LL-NDK libbinder_ndk.so not found"; exit 1; }

CXX="$TOOLCHAIN/bin/aarch64-linux-android${API}-clang++"
LLVM_STRIP="$TOOLCHAIN/bin/llvm-strip"
SYSROOT="$TOOLCHAIN/sysroot"
GEN="$BUILD/aidl_gen"
OBJ="$BUILD/obj"
BIN="vendor.oplus.hardware.gameopt-service"
OUTDIR="$DIST/vendor/bin/hw"

echo "toolchain : $TOOLCHAIN"
echo "aidl      : $AIDL_BIN"
echo "binder lib: $LIBBINDER_NDK_PATH"
echo "api       : $API"
echo "gameopt   : V$VERSION ($HASH)"

rm -rf "$BUILD" "$DIST"
mkdir -p "$GEN" "$OBJ" "$OUTDIR" \
    "$DIST/vendor/etc/init" "$DIST/vendor/etc/vintf/manifest"

echo "== generating AIDL stubs =="
"$AIDL_BIN" --lang=ndk --structured --stability=vintf \
    --version="$VERSION" --hash="$HASH" \
    -I "$ROOT/aidl" --header_out="$GEN" -o "$GEN" \
    "$ROOT/aidl/vendor/oplus/hardware/gameopt/IGameOptHalService.aidl" \
    "$ROOT/aidl/vendor/oplus/hardware/gameopt/IGameCallback.aidl"

COMMON_FLAGS=(
    --target=aarch64-linux-android${API}
    -std=c++20 -fno-exceptions -fno-rtti -fPIC -fvisibility=hidden
    -ffunction-sections -fdata-sections -DBINDER_STABILITY_SUPPORT -O2
    -I"$HERE/src" -I"$HERE/src/compat_include" -I"$HERE/include"
    -I"$GEN"
    --sysroot="$SYSROOT"
)
STRICT_FLAGS=(-Wall -Wextra -Werror -Wno-unused-parameter -Wno-deprecated-declarations)

echo "== compiling service sources =="
compile_own() { # compile_own <source> <object>
    "$CXX" "${COMMON_FLAGS[@]}" "${STRICT_FLAGS[@]}" -c "$1" -o "$2"
}
compile_own "$HERE/src/GameOptCore.cpp" "$OBJ/GameOptCore.o"
compile_own "$HERE/src/GameOptService.cpp" "$OBJ/GameOptService.o"
compile_own "$HERE/src/bin/gameopt_service.cpp" "$OBJ/gameopt_service.o"

compile_gen() { # compile_gen <source> <object>
    "$CXX" "${COMMON_FLAGS[@]}" -Wno-deprecated-declarations -c "$1" -o "$2"
}
i=0
while IFS= read -r src; do
    compile_gen "$src" "$OBJ/gen_$i.o"; i=$((i+1))
done < <(find "$GEN" -name '*.cpp' | sort)

echo "== linking =="
binder_dir="$(dirname "$LIBBINDER_NDK_PATH")"
OBJS=("$OBJ/GameOptCore.o" "$OBJ/GameOptService.o" "$OBJ/gameopt_service.o")
OBJS+=($(find "$OBJ" -name 'gen_*.o' | sort))
"$CXX" "${COMMON_FLAGS[@]}" -fPIC -pie \
    -Wl,-z,relro,-z,now -Wl,--gc-sections -Wl,--as-needed -Wl,--no-undefined \
    "${OBJS[@]}" \
    "$SYSROOT/usr/lib/aarch64-linux-android/libc++_static.a" \
    "$SYSROOT/usr/lib/aarch64-linux-android/libc++abi.a" \
    -L"$binder_dir" -Wl,--no-as-needed -lbinder_ndk -llog -Wl,--as-needed -ldl \
    -o "$OUTDIR/$BIN"
"$LLVM_STRIP" --strip-unneeded "$OUTDIR/$BIN"

echo "== emitting init rc + vintf manifest (donor shape) =="
# Donor rc deviations (documented in RE_SUMMARY.md): user root->system (the
# port performs no privileged operations), disabled dropped (auto-start like
# the other ported HALs), donor property triggers (sde tracing enable,
# perfdog timerslack) omitted — no A52s consumer sets those props.
cat > "$DIST/vendor/etc/init/vendor.oplus.hardware.gameopt-service.rc" <<'EOF'
service gameopt_hal_service-1-0 /vendor/bin/hw/vendor.oplus.hardware.gameopt-service
    class hal
    user system
    group system
    interface aidl vendor.oplus.hardware.gameopt.IGameOptHalService/default

# HAL-M14b: GameOpt (this service) owns cpufreq boosting on the A52s.
# Pause oiface (its own rc starts it from persist.sys.oiface.enable=1/2 at
# boot_completed) so the two boost writers cannot fight over
# scaling_min_freq. Reversible: remove this block and set the prop back.
on boot
    setprop persist.sys.oiface.enable 0
EOF

cat > "$DIST/vendor/etc/vintf/manifest/manifest_oplus_gameopt.xml" <<'EOF'
<?xml version="1.0" encoding="utf-8"?>
<manifest version="1.0" type="device">
    <hal format="aidl">
        <name>vendor.oplus.hardware.gameopt</name>
        <version>2</version>
        <fqname>IGameOptHalService/default</fqname>
    </hal>
</manifest>
EOF

echo "== host unit tests (pure logic only) =="
HOST_CXX=""
for c in g++ clang++ "$TOOLCHAIN/bin/clang++"; do
    if [ -x "$c" ] || command -v "$c" >/dev/null 2>&1; then HOST_CXX="$c"; break; fi
done
if [ -n "$HOST_CXX" ]; then
    "$HOST_CXX" -std=c++20 -Wall -Wextra -Werror -O2 \
        -I"$HERE/tests/host_include" -I"$HERE/include" -I"$HERE/src" \
        "$HERE/src/GameOptCore.cpp" \
        "$HERE/tests/host_log.cpp" \
        "$HERE/tests/gameopt_test.cpp" \
        -o "$BUILD/gameopt_test_host"
    "$BUILD/gameopt_test_host"
else
    echo "SKIP  no host compiler found"
fi

echo "== verifying artifacts =="
"$HERE/verify.sh"

echo "OK: $OUTDIR/$BIN"

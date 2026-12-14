#!/usr/bin/env bash
# Offline verification of the built GameOpt HAL binary and packaging.
set -uo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BIN="${1:-$HERE/dist/vendor/bin/hw/vendor.oplus.hardware.gameopt-service}"
MAN="$HERE/dist/vendor/etc/vintf/manifest/manifest_oplus_gameopt.xml"
RC="$HERE/dist/vendor/etc/init/vendor.oplus.hardware.gameopt-service.rc"
GEN_H="$HERE/build/aidl_gen/aidl/vendor/oplus/hardware/gameopt/IGameOptHalService.h"
CB_H="$HERE/build/aidl_gen/aidl/vendor/oplus/hardware/gameopt/IGameCallback.h"

fail=0
check() { # check <description> <command...>
    local desc="$1"; shift
    if "$@" >/dev/null 2>&1; then echo "PASS  $desc"; else echo "FAIL  $desc"; fail=1; fi
}
has_string() { # has_string <file> <needle>
    # grep -F (not -q): with pipefail, -q's early exit can SIGPIPE strings.
    strings -a "$1" | grep -F -- "$2" >/dev/null
}

READELF="$(command -v llvm-readelf || command -v readelf || true)"

echo "== artifacts =="
ls -l "$BIN"
file "$BIN"
check "binary is AArch64 PIE" bash -c "file '$BIN' | grep -q 'ELF 64-bit LSB pie executable, ARM aarch64'"
check "uses Android linker64" bash -c "file '$BIN' | grep -q '/system/bin/linker64'"

echo "== dynamic dependencies (strict LL-NDK) =="
ALLOWED=" libc.so libdl.so libm.so liblog.so libbinder_ndk.so "
NEEDED=""
if [ -n "$READELF" ]; then
    NEEDED="$("$READELF" -d "$BIN" 2>/dev/null | awk '/NEEDED/ {gsub(/[\[\]]/,"",$NF); print $NF}')"
fi
echo "gameopt: $NEEDED"
for lib in $NEEDED; do
    case "$ALLOWED" in
        *" $lib "*) check "$lib is LL-NDK / bionic core" true ;;
        *) check "$lib is LL-NDK / bionic core" false ;;
    esac
done
check "does not link libc++.so (static libc++)" bash -c "! ('$READELF' -d '$BIN' 2>/dev/null | grep -q 'libc++')"

echo "== donor identity strings =="
for needle in \
    "vendor.oplus.hardware.gameopt.IGameOptHalService" \
    "vendor.oplus.hardware.gameopt.IGameCallback" \
    "79187eecf42abc41850736c8590e8c5e0bea0660" \
    "gameoptHal" \
    "oplus gameopt service init!" \
    "notifyGameInfo type:%d" \
    "notifySchedFrameTime bufferNum: %d" \
    "registerCallback %s is nullptr"; do
    check "binary carries: $needle" has_string "$BIN" "$needle"
done

echo "== generated AIDL constants =="
check "generated IGameOptHalService declares version 2" grep -q 'version = 2' "$GEN_H"
check "generated IGameOptHalService declares donor hash" grep -q '79187eecf42abc41850736c8590e8c5e0bea0660' "$GEN_H"
check "generated IGameCallback declares version 2" grep -q 'version = 2' "$CB_H"
check "generated IGameCallback declares donor hash" grep -q '79187eecf42abc41850736c8590e8c5e0bea0660' "$CB_H"

echo "== rc (donor shape, documented deviations) =="
check "rc service name" grep -q '^service gameopt_hal_service-1-0 ' "$RC"
check "rc class hal" grep -q '^    class hal$' "$RC"
check "rc interface aidl line" grep -q 'interface aidl vendor.oplus.hardware.gameopt.IGameOptHalService/default' "$RC"
check "rc points at /vendor/bin/hw" grep -q '^service gameopt_hal_service-1-0 /vendor/bin/hw/' "$RC"

echo "== donor-exact VINTF manifest =="
check "manifest name" grep -q '<name>vendor.oplus.hardware.gameopt</name>' "$MAN"
check "manifest version 2" grep -q '<version>2</version>' "$MAN"
check "manifest fqname" grep -q '<fqname>IGameOptHalService/default</fqname>' "$MAN"

if [ "$fail" -ne 0 ]; then
    echo "VERIFY FAILED"
    exit 1
fi
echo "VERIFY OK"

// vendor.oplus.hardware.gameopt.IGameCallback — donor version 2.
//
// Recovered from the shipped AIDL Java backend
//   system_ext/framework/vendor.oplus.hardware.gameopt-V2-java.jar
//   (classes.dex, class vendor/oplus/hardware/gameopt/IGameCallback)
//
// Descriptor : vendor.oplus.hardware.gameopt.IGameCallback
// Version    : 2 (BnGameCallback::getInterfaceVersion() in the donor V2 NDK
//              library returns 2; the V2 jar's HASH field is
//              79187eecf42abc41850736c8590e8c5e0bea0660, shared with
//              IGameOptHalService — the pair is frozen together)
// Method set and transaction order are unchanged from V1.
// Transaction ids are FIRST_CALL_TRANSACTION + declaration order and were read
// out of IGameCallback$Stub$Proxy transact() call sites:
//   1 onNotify        2 onReadTop        3 onFrameLimit     4 onBigDataReport
//   5 onNotifyTemp    6 onFrameProduce   7 onInputCollect   8 onCommonCall
//
// Every callback carries a single JSON string; onCommonCall carries an extra
// integer discriminator. GameCallBackManager::invoke() dispatches on a
// CALLBACKTYPE enum whose numeric values are the callback ids used by the
// internal message bus.

package vendor.oplus.hardware.gameopt;

/** @VintfStability added for OS16: referenced by a VINTF-stable interface. */
@VintfStability
interface IGameCallback {
    void onNotify(String json);
    void onReadTop(String json);
    void onFrameLimit(String json);
    void onBigDataReport(String json);
    void onNotifyTemp(String json);
    void onFrameProduce(String json);
    void onInputCollect(String json);
    void onCommonCall(String json, int type);
}

// vendor.oplus.hardware.gameopt.IGameOptHalService — donor version 2.
//
// Identity (proven from the shipped artifacts):
//   descriptor  vendor.oplus.hardware.gameopt.IGameOptHalService
//   version     2   (donor VINTF manifest_oplus_gameopt.xml <version>2</version>;
//                    BnGameOptHalService::getInterfaceVersion() returns 2)
//   hash        79187eecf42abc41850736c8590e8c5e0bea0660
//               (donor vendor.oplus.hardware.gameopt-V2-ndk.so +
//                target-system_ext vendor.oplus.hardware.gameopt-V2-java.jar)
//
// Transaction order is declaration order and was read from the V2 Java
// stub's TRANSACTION_* constants (IGameOptHalService$Stub.smali):
//   1 notifyGameInfo   2 notifySFBufferProduced   3 notifyTGPAfps
//   4 setCallback      5 setKeyThread             6 unsetCallback
//   7 registerCallback 8 unregisterCallback      9 notifyCommonIntValue
//  10 notifyCommonStringValue 11 notifyCommonIntPair
//  12 notifyCommonStringPair  13 notifySchedFrameTime   14 notifyRptStatus
//
// V1 carried only transactions 1-6. The V2 additions (7-14) are the GPA
// (game performance analysis) callback channel: named callbacks plus
// common-info notifications forwarded to them.

package vendor.oplus.hardware.gameopt;

import vendor.oplus.hardware.gameopt.IGameCallback;

@VintfStability
interface IGameOptHalService {
    /** type: notification discriminator; jsonData: free-form payload. */
    void notifyGameInfo(int type, String jsonData);

    /** surfaceId: frame buffer identifier; produceTime: production timestamp. */
    void notifySFBufferProduced(int surfaceId, long produceTime);

    /** Returns 0 on success. */
    int notifyTGPAfps(int tgpaId);

    /** Registers the client callback. Returns 0, or -1 for a null callback. */
    int setCallback(IGameCallback callback);

    /** Name of the thread treated as the key/UX thread. */
    void setKeyThread(String keyThread);

    /** Returns 0, or -1 for a null callback. (Donor does not unregister here.) */
    int unsetCallback(IGameCallback callback);

    /** Registers a named GPA callback. Null callback / empty name is dropped. */
    void registerCallback(String name, IGameCallback callback);

    /** Removes a named GPA callback. Empty name is dropped. */
    void unregisterCallback(String name);

    /** Forwards to the GPA engine (named-callback channel). */
    void notifyCommonIntValue(int type, long value);
    void notifyCommonStringValue(int type, String value);
    void notifyCommonIntPair(int type, int key, long value);
    void notifyCommonStringPair(int type, String key, String value);

    /** Frame timeline report: buffer, produce/consume/reserve timestamps. */
    void notifySchedFrameTime(int bufferNum, long produceTime, long consumeTime, long reserveTime);

    /** Report-status ping; donor logs and ignores it. */
    void notifyRptStatus(int totalRp, int currentRp, long time);
}

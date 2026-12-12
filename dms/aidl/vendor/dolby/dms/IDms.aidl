// Reconstructed from Sony's vendor.dolby.dms-V1-ndk.so (version 1, hash 5c2581dfb90f07602031a9d4d0bf34575da57bb5).
package vendor.dolby.dms;

import vendor.dolby.dms.IDmsCallbacks;
import vendor.dolby.dms.IVqeCallbacks;

@VintfStability
interface IDms {
    oneway void sendCommand(int cmd, in byte[] data);
    byte[] handleRequest(int req, in byte[] data);
    void registerCallback(int id, IDmsCallbacks cb, in byte[] data);
    void unregisterCallback(int id, IDmsCallbacks cb, in byte[] data);
    void registerVqeCallback(IVqeCallbacks cb);
    void unregisterVqeCallback(IVqeCallbacks cb);
}

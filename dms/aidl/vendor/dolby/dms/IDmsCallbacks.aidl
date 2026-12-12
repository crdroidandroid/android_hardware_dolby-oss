package vendor.dolby.dms;

@VintfStability
interface IDmsCallbacks {
    oneway void onEvent(int id, in byte[] data);
    byte[] handleEvent(int id, in byte[] data);
}

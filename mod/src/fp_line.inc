// The route line drawn on the map (DSMarkerLineEffectInstance): its shader gets the camera's place from the first view of the list
// (exe+0x32d5390, used by nothing else). In first person it gets the middle between the player's eyes; what the game had is logged.
using FnFpLineCam = double*(__fastcall*)(double*, uint8_t*);
static FnFpLineCam o_fpLineCam;
static int g_fpLine = 1;  // [FirstPerson] RouteLine: 0 = the game's own place, only logged
static double* __fastcall H_FpLineCam(double* out, uint8_t* views) {
    double* r = o_fpLineCam(out, views);
    const EyeCamRec &a = g_eyeCam[0], &b = g_eyeCam[1];
    if (!g_fpOn || *reinterpret_cast<int*>(views) <= 0 || !a.serial || a.serial != b.serial || a.serial + 4 < g_poseSerial) return r;
    double eye[3], e = 0, g = 0;
    for (int k = 0; k < 3; ++k) { eye[k] = (a.pos[k] + b.pos[k]) * 0.5; e += (r[k] - eye[k]) * (r[k] - eye[k]); g += (r[k] - g_lastCam[k]) * (r[k] - g_lastCam[k]); }
    static double at = 0, most = 0; static int n = 0;
    ++n; most = std::max(most, std::sqrt(e));
    if (Now() - at > 10.0) {
        at = Now();
        Log("FPB route line: %d views, its camera place was %.2f m from your eyes (most %.2f) and %.2f m from the game camera, %d times, %s", *reinterpret_cast<int*>(views), std::sqrt(e), most, std::sqrt(g), n, g_fpLine ? "now your eyes" : "left");
        n = 0; most = 0;
    }
    if (g_fpLine) memcpy(r, eye, 24);
    return r;
}
static void FpLineInstall() {
    static const uint8_t want[] = {0x83, 0x3A, 0x00, 0x75, 0x11, 0x33, 0xC0, 0x48, 0x89, 0x01, 0x48, 0x89, 0x41, 0x08, 0x48, 0x89, 0x41, 0x10, 0x48, 0x8B, 0xC1, 0xC3, 0x48, 0x8B, 0x42, 0x08, 0xC5, 0xF8, 0x10, 0x80, 0x30, 0x04};
    uint8_t* f = g_base + 0x32d5390;
    g_fpLine = IniInt(L"FirstPerson", L"RouteLine", 1);
    if (memcmp(f, want, sizeof want)) { Log("FPB route line: the game's code is different here, left alone"); return; }
    MH_STATUS s = MH_CreateHook(f, reinterpret_cast<void*>(&H_FpLineCam), reinterpret_cast<void**>(&o_fpLineCam));
    if (s == MH_OK) s = MH_EnableHook(f);
    Log("FPB route line hook: %s", MH_StatusToString(s));
}

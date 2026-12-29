// VR controllers through OpenXR actions. Read once per headset frame on the XR thread; XrPad gives the newest, XrHand a hand's
// pointing pose for the current frame. Without controllers in use (put down, or another pad only) both say false.
XRFN(xrStringToPath)
XRFN(xrCreateActionSet)
XRFN(xrCreateAction)
XRFN(xrSuggestInteractionProfileBindings)
XRFN(xrAttachSessionActionSets)
XRFN(xrSyncActions)
XRFN(xrGetActionStateBoolean)
XRFN(xrGetActionStateFloat)
XRFN(xrGetActionStateVector2f)
XRFN(xrGetActionStatePose)
XRFN(xrCreateActionSpace)
XRFN(xrLocateSpace)
XRFN(xrApplyHapticFeedback)
XRFN(xrStopHapticFeedback)
static bool g_padWanted = true;
static std::atomic<int> g_padPlay{0};
void XrSetPadPlay(int mode) { g_padPlay = mode; }
static std::atomic<bool> g_padOk{false}, g_handLive[2];
static XrActionSet g_actSet = XR_NULL_HANDLE;
enum { kAStickL, kAStickR, kATrigL, kATrigR, kAGripL, kAGripR, kAa, kAb, kAx, kAy, kAMenu, kAL3, kAR3, kAAimL, kAAimR, kAHoldL, kAHoldR, kABuzzL, kABuzzR, kActs };
static std::atomic<bool> g_packOver[2]{}, g_packHolds[2]{}, g_packAsked[2]{}, g_packBack[2]{};
void XrSetPack(int h, bool over, bool holds, bool back) { g_packOver[h] = over; g_packHolds[h] = holds; g_packBack[h] = back; }
bool XrPackAsked(int h) { return g_packAsked[h].exchange(false); }
static std::atomic<float> g_buzz[2]{};
void XrSetBuzz(float left, float right) { g_buzz[0] = left; g_buzz[1] = right; }
static XrAction g_act[kActs];
static XrSpace g_aimSpace[4];  // aim left, right, grip left, right
static SRWLOCK g_padLock = SRWLOCK_INIT;
static VrPad g_padNow;
static uint64_t g_padAt = 0;
void XrSetControllers(bool on) { g_padWanted = on; }
static void PadSetup() {  // once, after the session was made
    if (!g_padWanted) { Log("VRPAD off ([VR] Controllers=0)"); return; }
    if (!Fn("xrStringToPath", p_xrStringToPath) || !Fn("xrCreateActionSet", p_xrCreateActionSet) || !Fn("xrCreateAction", p_xrCreateAction) || !Fn("xrSuggestInteractionProfileBindings", p_xrSuggestInteractionProfileBindings) ||
        !Fn("xrAttachSessionActionSets", p_xrAttachSessionActionSets) || !Fn("xrSyncActions", p_xrSyncActions) || !Fn("xrGetActionStateBoolean", p_xrGetActionStateBoolean) || !Fn("xrGetActionStateFloat", p_xrGetActionStateFloat) ||
        !Fn("xrGetActionStateVector2f", p_xrGetActionStateVector2f) || !Fn("xrGetActionStatePose", p_xrGetActionStatePose) || !Fn("xrCreateActionSpace", p_xrCreateActionSpace) || !Fn("xrLocateSpace", p_xrLocateSpace) || !Fn("xrApplyHapticFeedback", p_xrApplyHapticFeedback) || !Fn("xrStopHapticFeedback", p_xrStopHapticFeedback)) return;
    XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO};
    strcpy_s(si.actionSetName, "play"); strcpy_s(si.localizedActionSetName, "Play");
    XrResult r = p_xrCreateActionSet(g_inst, &si, &g_actSet);
    if (XR_FAILED(r)) { Log("VRPAD no action set: %d", int(r)); return; }
    static const struct { const char* name; XrActionType type; const char* path; } k[kActs] = {
        {"stick_left", XR_ACTION_TYPE_VECTOR2F_INPUT, "/user/hand/left/input/thumbstick"}, {"stick_right", XR_ACTION_TYPE_VECTOR2F_INPUT, "/user/hand/right/input/thumbstick"},
        {"trigger_left", XR_ACTION_TYPE_FLOAT_INPUT, "/user/hand/left/input/trigger/value"}, {"trigger_right", XR_ACTION_TYPE_FLOAT_INPUT, "/user/hand/right/input/trigger/value"},
        {"grip_left", XR_ACTION_TYPE_FLOAT_INPUT, "/user/hand/left/input/squeeze/value"}, {"grip_right", XR_ACTION_TYPE_FLOAT_INPUT, "/user/hand/right/input/squeeze/value"},
        {"button_a", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/right/input/a/click"}, {"button_b", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/right/input/b/click"},
        {"button_x", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/x/click"}, {"button_y", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/y/click"},
        {"menu", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/menu/click"}, {"click_left", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/thumbstick/click"},
        {"click_right", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/right/input/thumbstick/click"}, {"aim_left", XR_ACTION_TYPE_POSE_INPUT, "/user/hand/left/input/aim/pose"},
        {"aim_right", XR_ACTION_TYPE_POSE_INPUT, "/user/hand/right/input/aim/pose"},
        {"hold_left", XR_ACTION_TYPE_POSE_INPUT, "/user/hand/left/input/grip/pose"}, {"hold_right", XR_ACTION_TYPE_POSE_INPUT, "/user/hand/right/input/grip/pose"},
        {"buzz_left", XR_ACTION_TYPE_VIBRATION_OUTPUT, "/user/hand/left/output/haptic"}, {"buzz_right", XR_ACTION_TYPE_VIBRATION_OUTPUT, "/user/hand/right/output/haptic"}};
    XrActionSuggestedBinding b[kActs];
    for (int i = 0; i < kActs; ++i) {
        XrActionCreateInfo ci{XR_TYPE_ACTION_CREATE_INFO};
        strcpy_s(ci.actionName, k[i].name); strcpy_s(ci.localizedActionName, k[i].name); ci.actionType = k[i].type;
        r = p_xrCreateAction(g_actSet, &ci, &g_act[i]);
        if (XR_FAILED(r)) { Log("VRPAD no action %s: %d", k[i].name, int(r)); return; }
        b[i].action = g_act[i];
        if (XR_FAILED(p_xrStringToPath(g_inst, k[i].path, &b[i].binding))) return;
    }
    XrInteractionProfileSuggestedBinding sb{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    p_xrStringToPath(g_inst, "/interaction_profiles/oculus/touch_controller", &sb.interactionProfile);
    sb.countSuggestedBindings = kActs; sb.suggestedBindings = b;
    r = p_xrSuggestInteractionProfileBindings(g_inst, &sb);
    if (XR_FAILED(r)) { Log("VRPAD bindings refused: %d", int(r)); return; }
    for (int h = 0; h < 4; ++h) {
        XrActionSpaceCreateInfo sc{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        sc.action = g_act[kAAimL + h]; sc.poseInActionSpace.orientation.w = 1;
        r = p_xrCreateActionSpace(g_sess, &sc, &g_aimSpace[h]);
        if (XR_FAILED(r)) { Log("VRPAD no hand space: %d", int(r)); return; }
    }
    XrSessionActionSetsAttachInfo ai{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    ai.countActionSets = 1; ai.actionSets = &g_actSet;
    r = p_xrAttachSessionActionSets(g_sess, &ai);
    Log("VRPAD controllers set up: %d", int(r));
    g_padOk = XR_SUCCEEDED(r);
}
static bool PadBool(int a, bool* live) { XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO}; g.action = g_act[a]; XrActionStateBoolean s{XR_TYPE_ACTION_STATE_BOOLEAN}; if (XR_FAILED(p_xrGetActionStateBoolean(g_sess, &g, &s)) || !s.isActive) return false; *live = true; return s.currentState != 0; }
static float PadFloat(int a, bool* live) { XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO}; g.action = g_act[a]; XrActionStateFloat s{XR_TYPE_ACTION_STATE_FLOAT}; if (XR_FAILED(p_xrGetActionStateFloat(g_sess, &g, &s)) || !s.isActive) return 0; *live = true; return s.currentState; }
static void PadStick(int a, float* x, float* y, bool* live) { XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO}; g.action = g_act[a]; XrActionStateVector2f s{XR_TYPE_ACTION_STATE_VECTOR2F}; if (XR_FAILED(p_xrGetActionStateVector2f(g_sess, &g, &s)) || !s.isActive) return; *live = true; *x = s.currentState.x; *y = s.currentState.y; }
static void PadBuzz(bool live) {  // each short push is replaced by the next one, so the strength can change while it goes on
    static float was[2] = {}; static uint64_t at[2] = {}; static int says = 0;
    for (int h = 0; h < 2; ++h) {
        const float v = live ? g_buzz[h].load() : 0.0f; const uint64_t now = NowUs();
        XrHapticActionInfo hi{XR_TYPE_HAPTIC_ACTION_INFO}; hi.action = g_act[kABuzzL + h];
        if (v <= 0.01f) { if (was[h] > 0) p_xrStopHapticFeedback(g_sess, &hi); was[h] = 0; continue; }
        if (std::fabs(v - was[h]) < 0.04f && now - at[h] < 40000) continue;
        XrHapticVibration vb{XR_TYPE_HAPTIC_VIBRATION}; vb.amplitude = v; vb.duration = 100000000; vb.frequency = XR_FREQUENCY_UNSPECIFIED;
        const XrResult r = p_xrApplyHapticFeedback(g_sess, &hi, reinterpret_cast<const XrHapticBaseHeader*>(&vb));
        if (says < 4 && (was[h] == 0 || XR_FAILED(r))) { ++says; Log("VRPAD vibration %s hand %.2f: %d", h ? "right" : "left", v, int(r)); }
        was[h] = v; at[h] = now;
    }
}
static void PadSync() {  // XR thread, after xrWaitFrame
    static VrPadMap map; static bool was = false; static uint16_t told = 0; static int lines = 0;
    if (!g_padOk.load()) return;
    XrActiveActionSet as{g_actSet, XR_NULL_PATH};
    XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO}; si.countActiveActionSets = 1; si.activeActionSets = &as;
    bool live = false; VrRaw w;
    if (p_xrSyncActions(g_sess, &si) == XR_SUCCESS) {
        PadStick(kAStickL, &w.lx, &w.ly, &live); PadStick(kAStickR, &w.rx, &w.ry, &live);
        w.lt = PadFloat(kATrigL, &live); w.rt = PadFloat(kATrigR, &live); w.lg = PadFloat(kAGripL, &live); w.rg = PadFloat(kAGripR, &live);
        w.a = PadBool(kAa, &live); w.b = PadBool(kAb, &live); w.x = PadBool(kAx, &live); w.y = PadBool(kAy, &live); w.menu = PadBool(kAMenu, &live); w.l3 = PadBool(kAL3, &live); w.r3 = PadBool(kAR3, &live);
        for (int h = 0; h < 2; ++h) { XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO}; g.action = g_act[kAAimL + h]; XrActionStatePose s{XR_TYPE_ACTION_STATE_POSE}; g_handLive[h] = XR_SUCCEEDED(p_xrGetActionStatePose(g_sess, &g, &s)) && s.isActive; }
    } else g_handLive[0] = g_handLive[1] = false;
    if (live != was) { was = live; Log("VRPAD controllers %s", live ? "in use" : "not in use"); if (!live) map = VrPadMap{}; }
    PadBuzz(live);
    for (int h = 0; h < 2; ++h) { map.over[h] = g_packOver[h].load(); map.holds[h] = g_packHolds[h].load(); map.back[h] = g_packBack[h].load(); }
    const VrPad p = map.Step(w, NowUs() / 1e6, g_padPlay.load());
    for (int h = 0; h < 2; ++h) if (map.asked[h]) { map.asked[h] = false; g_packAsked[h] = true; }
    for (int h = 0; h < 2; ++h) if (map.drew[h]) { static int says = 0; if (says++ < 200) Log("VRPAD %s hand behind the lower back: %s", h ? "right" : "left", map.drew[h] == 1 ? "last tool or weapon" : "wheel"); map.drew[h] = 0; }
    if (live && p.buttons != told) { told = p.buttons; if (lines++ < 150) Log("VRPAD buttons %04x, triggers %.1f %.1f", p.buttons, p.lt, p.rt); }
    AcquireSRWLockExclusive(&g_padLock);
    if (live) { g_padNow = p; g_padAt = NowUs(); } else g_padAt = 0;
    ReleaseSRWLockExclusive(&g_padLock);
}
bool XrPad(VrPad* out) {
    AcquireSRWLockShared(&g_padLock);
    const bool ok = g_padAt && NowUs() - g_padAt < 500000;
    if (ok) *out = g_padNow;
    ReleaseSRWLockShared(&g_padLock);
    return ok;
}
bool XrHand(int hand, XrEyePose* out, bool grip) {
    if (!g_padOk.load() || !g_handLive[hand].load() || !g_predicted.load()) return false;
    XrSpaceLocation l{XR_TYPE_SPACE_LOCATION};
    const XrSpaceLocationFlags need = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
    if (XR_FAILED(p_xrLocateSpace(g_aimSpace[hand + (grip ? 2 : 0)], CurSpace(), g_predicted.load(), &l)) || (l.locationFlags & need) != need) return false;
    *out = {l.pose.orientation.x, l.pose.orientation.y, l.pose.orientation.z, l.pose.orientation.w, l.pose.position.x, l.pose.position.y, l.pose.position.z, 0, 0, 0, 0};
    return true;
}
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
enum { kAStickL, kAStickR, kATrigL, kATrigR, kAGripL, kAGripR, kAa, kAb, kAx, kAy, kAMenu, kAL3, kAR3, kAAimL, kAAimR, kAHoldL, kAHoldR, kABuzzL, kABuzzR, kAThumbL, kAThumbR, kActs };
static std::atomic<bool> g_packOver[2]{}, g_packHolds[2]{}, g_packAsked[2]{}, g_packBack[2]{};
void XrSetPack(int h, bool over, bool holds, bool back) { g_packOver[h] = over; g_packHolds[h] = holds; g_packBack[h] = back; }
static std::atomic<bool> g_padDs2{false}, g_padMoves{true}, g_padSteady{false}, g_worldArmed{false}, g_worldTips{false}, g_worldPanel{false}, g_panelAsked{false}, g_padTick[2]{};
static std::atomic<int> g_worldCrouched{-1};
void XrSetDs2(bool on) { g_padDs2 = on; }
void XrSetWorld(bool armed, bool tips, bool panel, int crouched) { g_worldArmed = armed; g_worldTips = tips; g_worldPanel = panel; g_worldCrouched = crouched; }
void XrSetMoves(bool on) { g_padMoves = on; }
bool XrSteady() { return g_padSteady.load(); }
static std::atomic<bool> g_plantOut{false}, g_padStill{false}; void XrSetPlant(bool on) { g_plantOut = on; }  bool XrStill() { return g_padStill.load(); }
static std::atomic<bool> g_padLook{false}; static std::atomic<int> g_padClimb{0};  // climbs: 1, raw: 2, up: 4, down: 8
static SRWLOCK g_samLock = SRWLOCK_INIT; static struct { int action = -1; bool known = false; uint32_t f[9] = {}; double z = 0; uint64_t at = 0; } g_samNow;
static std::atomic<uint32_t> g_padFunc{0};
uint32_t XrFunc() { return XrRunning() ? g_padFunc.load() : 0; }
void XrSetSam(int action, const uint32_t* flags, double z) { AcquireSRWLockExclusive(&g_samLock); g_samNow.action = action; g_samNow.known = flags != nullptr; if (flags) memcpy(g_samNow.f, flags, 36); g_samNow.z = z; g_samNow.at = NowUs(); ReleaseSRWLockExclusive(&g_samLock); }
static std::atomic<int> g_magState{-1}; static int PadRounds(); static std::atomic<bool> g_magHeld{false}, g_magNear{false}, g_magPull{false}, g_cockNear{false}, g_cockHeld{false};
void XrSetMag(int state, bool near_) { g_magState = state; g_magNear = near_; }
void XrSetCock(bool near_) { g_cockNear = near_; }
static std::atomic<uint64_t> g_podAt{0}; static std::atomic<int> g_podNow{0}, g_podHeld{0};  // g_podNow: 1 out, 2 can be taken, 4 and 8 left and right hand at it
static std::atomic<bool> g_sprayOut{false}; static std::atomic<int> g_sprayTo{0}; static std::atomic<uint64_t> g_sprayAt{0};  // FP74
void XrSetSpray(bool on) { g_sprayOut = on; }  void XrSetSprayTo(int way) { g_sprayTo = way; g_sprayAt = NowUs(); }
static std::atomic<uint64_t> g_grippedAt{0}; void XrSetGripped() { g_grippedAt = NowUs(); }
static std::atomic<uint64_t> g_collectAt{0}; static std::atomic<int> g_collectKind{0}; void XrSetCollect(int kind) { g_collectKind = kind; g_collectAt = NowUs(); }  // FP80
void XrSetPod(bool out, bool can, int near_) { g_podNow = (out ? 1 : 0) | (can ? 2 : 0) | (near_ & 3) << 2; g_podAt = NowUs(); }
static std::atomic<bool> g_strapOnly{false}; static std::atomic<float> g_bodyYaw{0}, g_bodyDrop{0.25f}; static std::atomic<uint64_t> g_bodyAt{0}; static std::atomic<int> g_strapHeld{0};  // FP69
void XrSetStrapOnly(bool on) { g_strapOnly = on; }  void XrSetBody(float yaw, float drop, bool ok) { g_bodyYaw = yaw; g_bodyDrop = drop; g_bodyAt = ok ? NowUs() : 0; }  int XrStrapHeld() { return XrRunning() ? g_strapHeld.load() : 0; }
static std::atomic<bool> g_strandOut{false}; void XrSetStrand(bool on) { g_strandOut = on; }
int XrPodHeld() { return XrRunning() ? g_podHeld.load() : 0; }
bool XrCockHeld() { return XrRunning() && g_cockHeld.load(); }
bool XrMagPull() { return XrRunning() && g_magPull.load(); }
bool XrMagHeld() { return XrRunning() && g_magHeld.load(); }
static std::atomic<int> g_barNear{0}; static std::atomic<uint64_t> g_barAt{0}, g_touchAt{0}; static std::atomic<bool> g_barHeld[2]{};
void XrSetBars(bool known, bool left, bool right) { g_barNear = (left ? 1 : 0) | (right ? 2 : 0); g_barAt = known ? NowUs() : 0; }
bool XrBarHeld(int h) { return XrRunning() && g_barHeld[h].load(); }
static std::atomic<int> g_touchWhat{0}; static std::atomic<uint64_t> g_seatAt[2]{}, g_roomAt{0};
void XrSetTouch(int what) { g_touchWhat = what; g_touchAt = what ? NowUs() : 0; }
void XrSetSeat(bool l, bool r) { g_seatAt[0] = l ? NowUs() : 0; g_seatAt[1] = r ? NowUs() : 0; }
static std::atomic<int> g_roomFunc{0}; void XrSetRoom(int f) { g_roomFunc = f; g_roomAt = f ? NowUs() : 0; }
bool XrLook() { return g_padLook.load(); }
static std::atomic<bool> g_handLow[2]{}, g_handLeaf[2]{}; void XrSetLow(int h, bool low) { g_handLow[h] = low; } void XrSetLeaf(int h, bool leaf) { g_handLeaf[h] = leaf; }  // FP83
static std::atomic<int> g_gearNow{0}, g_gearHeld[2]{}, g_gearLaid[2]{}, g_hoodPull{0};  // FP86
void XrSetGear(int bits) { g_gearNow = bits; } int XrGearHeld(int h) { return XrRunning() ? g_gearHeld[h].load() : 0; } int XrGearLaid(int h) { return g_gearLaid[h].exchange(0); } int XrHoodPull() { return g_hoodPull.exchange(0); }
static std::atomic<int> g_padHas{0}; int XrCollects() { return g_padHas.load(); }  // FP82
int XrClimbHands() { return g_padClimb.load() >> 4 & 3; }  // 1 the left, 2 the right one holds a ladder or rope
bool XrClimb(int* way, bool* raw) { const int c = g_padClimb.load(); *way = c & 4 ? 1 : c & 8 ? -1 : 0; *raw = (c & 2) != 0; return (c & 1) != 0; }
bool XrPanelAsked() { return g_panelAsked.exchange(false); }
bool XrTick(int h) { return g_padTick[h].exchange(false); }
bool XrPackAsked(int h) { return g_packAsked[h].exchange(false); }
static std::atomic<uint64_t> g_flungAt{0}; double XrFlung() { const uint64_t t = g_flungAt.load(); return t ? (NowUs() - t) / 1e6 : 99.0; }
static std::atomic<bool> g_packToss{false}, g_packLet[2]{}; void XrSetToss(bool on) { g_packToss = on; } bool XrPackLet(int h) { return g_packLet[h].exchange(false); }  // FP84
static std::atomic<bool> g_packShut[2]{}, g_packPass[2]{}; bool XrPackShut(int h) { return g_packShut[h].exchange(false); } void XrSetPass(int h, bool on) { g_packPass[h] = on; }  // FP90
static std::atomic<float> g_buzz[2]{};
// Left-handed: Sam is drawn as his mirror image, so his right hand is the player's left one. Everything after this file goes on speaking of Sam's hands.
static std::atomic<bool> g_padLefty{false};
void XrSetLefty(bool on) { if (g_padLefty.exchange(on) != on) Log("VRPAD hands %s", on ? "swapped: left-handed" : "as usual"); }
static int PadReal(int h) { return g_padLefty.load() ? 1 - h : h; }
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
        {"buzz_left", XR_ACTION_TYPE_VIBRATION_OUTPUT, "/user/hand/left/output/haptic"}, {"buzz_right", XR_ACTION_TYPE_VIBRATION_OUTPUT, "/user/hand/right/output/haptic"},
        {"thumb_left", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/thumbstick/touch"}, {"thumb_right", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/right/input/thumbstick/touch"}};
    XrActionSuggestedBinding b[kActs + 6];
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
    static const struct { int act; const char* path; } more[6] = {{kAThumbL, "/user/hand/left/input/x/touch"}, {kAThumbL, "/user/hand/left/input/y/touch"}, {kAThumbL, "/user/hand/left/input/thumbrest/touch"},
        {kAThumbR, "/user/hand/right/input/a/touch"}, {kAThumbR, "/user/hand/right/input/b/touch"}, {kAThumbR, "/user/hand/right/input/thumbrest/touch"}};
    bool all = true;
    for (int i = 0; i < 6; ++i) { b[kActs + i].action = g_act[more[i].act]; all = all && XR_SUCCEEDED(p_xrStringToPath(g_inst, more[i].path, &b[kActs + i].binding)); }
    sb.countSuggestedBindings = kActs + (all ? 6 : 0); sb.suggestedBindings = b;
    r = p_xrSuggestInteractionProfileBindings(g_inst, &sb);
    if (XR_FAILED(r)) { Log("VRPAD bindings with the thumbs refused: %d, without them", int(r)); sb.countSuggestedBindings = kAThumbL; r = p_xrSuggestInteractionProfileBindings(g_inst, &sb); }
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
        const float v = live ? g_buzz[PadReal(h)].load() : 0.0f; const uint64_t now = NowUs();
        XrHapticActionInfo hi{XR_TYPE_HAPTIC_ACTION_INFO}; hi.action = g_act[kABuzzL + h];
        if (v <= 0.01f) { if (was[h] > 0) p_xrStopHapticFeedback(g_sess, &hi); was[h] = 0; continue; }
        if (std::fabs(v - was[h]) < 0.04f && now - at[h] < 40000) continue;
        XrHapticVibration vb{XR_TYPE_HAPTIC_VIBRATION}; vb.amplitude = v; vb.duration = 100000000; vb.frequency = XR_FREQUENCY_UNSPECIFIED;
        const XrResult r = p_xrApplyHapticFeedback(g_sess, &hi, reinterpret_cast<const XrHapticBaseHeader*>(&vb));
        if (says < 4 && (was[h] == 0 || XR_FAILED(r))) { ++says; Log("VRPAD vibration %s hand %.2f: %d", h ? "right" : "left", v, int(r)); }
        was[h] = v; at[h] = now;
    }
}
static std::atomic<uint64_t> g_handsAt{0};
bool XrByHand() { return XrRunning() && NowUs() - g_handsAt.load() < 500000; }
static void PadBody(ds2::Body& b, ds2::World& w, bool mirror = true) {  // mirror: for a left-handed player the gestures see him in a mirror, so all of them work as for the right hand
    XrVector3f p{}; XrQuaternionf q{};
    if (HeadIn(CurSpace(), g_predicted.load(), &p, &q)) { b.head = true; b.up = p.y; b.eyes.p = {p.x, p.y, p.z}; b.eyes.q[0] = q.x; b.eyes.q[1] = q.y; b.eyes.q[2] = q.z; b.eyes.q[3] = q.w; }
    for (int h = 0; h < 2; ++h) {
        XrEyePose g{};
        if (XrHand(h, &g, true)) { b.hand[h] = true; b.grip[h].p = {g.px, g.py, g.pz}; b.grip[h].q[0] = g.qx; b.grip[h].q[1] = g.qy; b.grip[h].q[2] = g.qz; b.grip[h].q[3] = g.qw; }
        w.holds[h] = g_packHolds[h].load(); w.over[h] = g_packOver[h].load(); w.passing[h] = g_packPass[h].load();
    }
    const bool flip = mirror && g_padLefty.load();
    if (flip) { auto over = [](auto& e) { e.p.x = -e.p.x; e.q[1] = -e.q[1]; e.q[2] = -e.q[2]; }; over(b.eyes); over(b.grip[0]); over(b.grip[1]); }
    if (b.hand[0] && b.hand[1]) g_handsAt = NowUs();
    w.bars = NowUs() - g_barAt.load() < 700000; for (int h = 0; h < 2; ++h) w.nearBar[h] = w.bars && (g_barNear.load() >> h & 1); w.touch = NowUs() - g_touchAt.load() < 300000 ? g_touchWhat.load() : 0; w.room = NowUs() - g_roomAt.load() < 300000 ? g_roomFunc.load() : 0; for (int h = 0; h < 2; ++h) w.seat[h] = NowUs() - g_seatAt[h].load() < 300000;
    if (NowUs() - g_podAt.load() < 2000000) { const int k = g_podNow.load(); w.lou = k & 1; w.canLou = k & 2; w.nearPod[0] = k & 4; w.nearPod[1] = k & 8; }
    for (int h = 0; h < 2; ++h) { w.low[h] = g_handLow[h].load(); w.leaf[h] = g_handLeaf[h].load(); }
    w.gripped = NowUs() - g_grippedAt.load() < 500000; w.collect = NowUs() - g_collectAt.load() < 120000 ? g_collectKind.load() : 0;
    w.strand = g_strandOut.load(); w.plant = g_plantOut.load(); w.spray = g_sprayOut.load(); w.sprayTo = NowUs() - g_sprayAt.load() < 150000 ? g_sprayTo.load() : 0; w.strapOnly = g_strapOnly.load(); w.toss = g_packToss.load(); w.gear = g_gearNow.load();
    if (NowUs() - g_bodyAt.load() < 300000) { b.turned = true; b.torso = flip ? -g_bodyYaw.load() : g_bodyYaw.load(); b.drop = g_bodyDrop.load(); }
    w.armed = (g_worldArmed.load() || w.strand) && !w.holds[1]; w.tips = g_worldTips.load(); w.panel = g_worldPanel.load(); w.crouched = g_worldCrouched.load(); w.mag = g_magState.load(); w.nearMag = g_magNear.load(); w.nearCock = g_cockNear.load(); w.rounds = PadRounds();
    AcquireSRWLockShared(&g_samLock); const auto s = g_samNow; ReleaseSRWLockShared(&g_samLock);
    if (s.at && NowUs() - s.at < 300000) {
        const auto on = [&](int k) { return s.known && (s.f[k / 32] >> (k % 32) & 1) != 0; };
        w.action = s.action; w.z = s.z; w.ladder = s.action == 19; w.rope = s.action == 9; w.bb = s.action == 5;  // Elude, RopeMove, CareForBB
        w.gripped = w.gripped || on(182) || on(183) || on(184);  // HUNTER_SWINGING: the prompt is away while he swings
        w.collects = (on(152) ? 1 : 0) | (on(153) ? 2 : 0); w.reload = on(85); w.guard = on(111) || on(112); w.unsteady = on(207) || on(209); w.offer[0] = on(155); w.offer[1] = on(154); w.pick[0] = on(153) || on(146); w.pick[1] = on(152) || on(146);
    } else if (s.at && NowUs() - s.at < 2000000 && s.action == 5) { w.action = 5; w.bb = true; }  // the game stood still for a moment: he has the BB still
}
static VrPad PadDs2(ds2::Map& m, const VrRaw& raw, int mode) {
    ds2::Body b; ds2::World w; PadBody(b, w);
    const VrPad o = m.Step(raw, NowUs() / 1e6, mode, b, w);
    static int says = 0, modeWas = -1;
    if (mode != modeWas) { modeWas = mode; static int n = 0; if (n++ < 200) Log("DS2PAD now %s", mode == 1 ? "on foot" : mode == 2 ? "zipline" : mode == 3 ? "vehicle" : "menus"); }
    if (m.said) { if (says++ < 400) Log("DS2PAD %s", m.said); m.said = nullptr; }
    for (int h = 0; h < 2; ++h) { if (m.tick[h]) { m.tick[h] = false; g_padTick[h] = true; } if (m.asked[h]) { m.asked[h] = false; g_packAsked[h] = true; } }
    if (m.panel) { m.panel = false; g_panelAsked = true; }
    return o;
}
static ds2::Add PadMoves(ds2::Moves& m, VrRaw& r, int mode) {
    ds2::Body b; ds2::World w; PadBody(b, w);
    static bool felt[2] = {};  // a thumb was felt once: this controller has the sensors
    for (int h = 0; h < 2; ++h) { bool live = false; const bool on = PadBool(kAThumbL + PadReal(h), &live); felt[h] = felt[h] || on; m.thumbOff[h] = live && felt[h] && !on; m.back[h] = g_packBack[h].load(); }
    m.lefty = g_padLefty.load();
    const ds2::Add a = m.Do(r, NowUs() / 1e6, mode, b, w);
    if (m.hood) { g_hoodPull = m.hood; m.hood = 0; }
    if (m.said) { static int says = 0; if (says++ < 500) Log("MOVE %s", m.said); m.said = nullptr; }
    if (m.flung) { m.flung = false; g_flungAt = NowUs(); }
    if (a.climbs) { static double at = 0; static int n = 0; const double now = NowUs() / 1e6; if (now - at > 0.1 && n < 600) { at = now; ++n; Log("CLIMB way %d, raw %d, height %.3f, action %d, hands %.2f %.2f, grips %.1f %.1f", a.way, a.raw ? 1 : 0, w.z, w.action, b.grip[0].p.y, b.grip[1].p.y, r.lg, r.rg); } }
    for (int h = 0; h < 2; ++h) { if (m.tick[h]) { m.tick[h] = false; g_padTick[h] = true; } if (m.let[h]) { m.let[h] = false; g_packLet[h] = true; } if (m.shutOn[h]) { m.shutOn[h] = false; g_packShut[h] = true; } if (m.laid[h]) { g_gearLaid[h] = m.laid[h]; m.laid[h] = 0; } }
    return a;
}
static void PadSync() {  // XR thread, after xrWaitFrame
    static VrPadMap map; static ds2::Map map2; static ds2::Moves moves; static bool was = false; static uint16_t told = 0; static int lines = 0;
    if (!g_padOk.load()) return;
    XrActiveActionSet as{g_actSet, XR_NULL_PATH};
    XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO}; si.countActiveActionSets = 1; si.activeActionSets = &as;
    bool live = false, lefty = false; VrRaw w;
    if (p_xrSyncActions(g_sess, &si) == XR_SUCCESS) {
        PadStick(kAStickL, &w.lx, &w.ly, &live); PadStick(kAStickR, &w.rx, &w.ry, &live);
        w.lt = PadFloat(kATrigL, &live); w.rt = PadFloat(kATrigR, &live); w.lg = PadFloat(kAGripL, &live); w.rg = PadFloat(kAGripR, &live);
        w.a = PadBool(kAa, &live); w.b = PadBool(kAb, &live); w.x = PadBool(kAx, &live); w.y = PadBool(kAy, &live); w.menu = PadBool(kAMenu, &live); w.l3 = PadBool(kAL3, &live); w.r3 = PadBool(kAR3, &live);
        for (int h = 0; h < 2; ++h) { XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO}; g.action = g_act[kAAimL + h]; XrActionStatePose s{XR_TYPE_ACTION_STATE_POSE}; g_handLive[h] = XR_SUCCEEDED(p_xrGetActionStatePose(g_sess, &g, &s)) && s.isActive; }
        lefty = g_padLefty.load(); if (lefty) { std::swap(w.lt, w.rt); std::swap(w.lg, w.rg); }  // sticks and buttons stay where they are
    } else g_handLive[0] = g_handLive[1] = false;
    if (live != was) { was = live; Log("VRPAD controllers %s", live ? "in use" : "not in use"); if (!live) { map = VrPadMap{}; map2 = ds2::Map{}; moves = ds2::Moves{}; } }
    PadBuzz(live);
    for (int h = 0; h < 2; ++h) { map.over[h] = g_packOver[h].load(); map.holds[h] = g_packHolds[h].load(); map.back[h] = g_packBack[h].load(); }
    int mode = g_padPlay.load();
    {   // the layout does not change while he takes the BB, whatever the view does
        static bool foot = false; AcquireSRWLockShared(&g_samLock); const bool bb = g_samNow.action == 5 && g_samNow.at && NowUs() - g_samNow.at < 2000000; ReleaseSRWLockShared(&g_samLock);
        if (mode == 0 && bb && foot && !g_worldPanel.load()) mode = 1;
        foot = mode == 1;
    } const bool theirs = g_padDs2.load();
    static bool theirsWas = theirs; if (theirs != theirsWas) { theirsWas = theirs; map = VrPadMap{}; map2 = ds2::Map{}; }
    ds2::Add add; if (!theirs && live && g_padMoves.load()) { const VrRaw raw = w; add = ds2::WheelGrip(map, raw, w, PadMoves(moves, w, mode));
        if (lefty) { if (mode == 3 && w.lx != raw.lx) w.lx = -w.lx; if (add.dodge) add.mx = -add.mx; } }  // the moves saw him in a mirror, the vehicle and the ground are not mirrored
    // FP77: in menus and vehicles left stays left: tabs, D-pad, gas. The moves above still get the hand that did them.
    if (lefty && (mode == 0 || mode >= 3)) { std::swap(w.lt, w.rt); std::swap(w.lg, w.rg); }
    g_strapHeld = live ? (add.belt[0] ? 1 : 0) | (add.belt[1] ? 2 : 0) : 0;
    map.items = add.items; g_magHeld = live && add.mag; g_magPull = live && add.out; g_cockHeld = live && add.cock; g_podHeld = live ? (add.pod[0] ? 1 : 0) | (add.pod[1] ? 2 : 0) : 0; for (int h = 0; h < 2; ++h) g_barHeld[h] = live && add.bar[h];
    for (int h = 0; h < 2; ++h) g_gearHeld[h] = live ? add.wear[h] : 0;
    g_padHas = live ? add.has : 0; g_padSteady = add.steady; g_padStill = add.still; g_padLook = add.look; g_padFunc = live ? (add.reload ? 1u : 0u) | (add.cargo ? 2u : 0u) | (add.boost ? 4u : 0u) | (add.hop ? 8u : 0u) | (add.noGrab ? 16u : 0u) : 0u; g_padClimb = add.climbs ? 1 | (add.raw ? 2 : 0) | (add.way > 0 ? 4 : add.way < 0 ? 8 : 0) | (add.grip[0] ? 16 : 0) | (add.grip[1] ? 32 : 0) : 0;
    VrPad p = theirs ? live ? PadDs2(map2, w, mode == 4 ? 0 : mode) : VrPad{} : ds2::Join(map.Step(w, NowUs() / 1e6, mode == 3 ? 1 : mode), add);
    if (!theirs && live && g_padMoves.load()) { static ds2::Pointer point; ds2::Body b; ds2::World pw; PadBody(b, pw, false); const bool was = point.on; point.Step(map.Wheel(), b, NowUs() / 1e6, p); if (point.tick) { point.tick = false; g_padTick[1] = true; } static int says = 0; if (point.on && !was && says++ < 100) Log("MOVE the right hand picks from the wheel"); }
    if (theirs && live && lefty && mode == 3 && p.lx != w.lx) p.lx = -p.lx;
    for (int h = 0; h < 2; ++h) if (map.asked[h]) { map.asked[h] = false; g_packAsked[h] = true; }
    for (int h = 0; h < 2; ++h) if (map.drew[h]) { static int says = 0; if (says++ < 200) Log("VRPAD %s hand behind the lower back: %s", h ? "right" : "left", map.drew[h] == 1 ? "last tool or weapon" : "wheel"); map.drew[h] = 0; }
    if (live && p.buttons != told) { told = p.buttons; if (lines++ < 1500) Log("VRPAD buttons %04x, triggers %.1f %.1f", p.buttons, p.lt, p.rt); }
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
std::atomic<int64_t> g_xrHandAhead{0};
bool XrHand(int hand, XrEyePose* out, bool grip, bool ahead) { return XrHandReal(PadReal(hand), out, grip, ahead); }
bool XrHandReal(int hand, XrEyePose* out, bool grip, bool ahead) {
    if (!g_padOk.load() || !g_handLive[hand].load() || !g_predicted.load()) return false;
    XrSpaceLocation l{XR_TYPE_SPACE_LOCATION};
    const XrSpaceLocationFlags need = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
    if (XR_FAILED(p_xrLocateSpace(g_aimSpace[hand + (grip ? 2 : 0)], CurSpace(), g_predicted.load() + (ahead ? g_xrHandAhead.load() : 0), &l)) || (l.locationFlags & need) != need) return false;
    *out = {l.pose.orientation.x, l.pose.orientation.y, l.pose.orientation.z, l.pose.orientation.w, l.pose.position.x, l.pose.position.y, l.pose.position.z, 0, 0, 0, 0};
    return true;
}
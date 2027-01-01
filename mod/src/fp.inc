// First person from Sam's head (personal test version, not part of the public 1.2).
// The game stays in its normal third person play, so everything Sam can do there still works. Only the picture is taken from
// Sam's head: position from Sam's shown pose, heading from FpTurn (fp_math.h). The orbit camera's place is never used, so its
// cinematic swing does not reach the view; the right stick the game gets is corrected so that its camera comes along behind.
// [FirstPerson] Mode: 1 this, 0 the 1.2 way (the game's own look-around camera).
#include "fp_math.h"
#include "fp_stock.h"
#include "fp_body.h"
#include "fp_odr.h"
static int g_fpChestOn = 1, g_fpStrapOnly = 0;  // [FirstPerson] ChestFollows, StrapsOnly
static fpbody::Size g_fpSize; static fpbody::Chest g_fpChest; static fpbody::Learn g_fpLearn; static bool g_fpSized = false;
static uint8_t* RpGetSam();
// Reads through the system call: a bad address gives false and never an exception. The game's own exception handler runs before
// any __except and shows an error box (seen 2026-12-28), so __try is not enough here.
static bool FpRead(void* d, const void* src, size_t n) {
    SIZE_T got = 0;
    return src && ReadProcessMemory(GetCurrentProcess(), src, d, n, &got) && got == n;
}

static int g_fpMode = 1;
static int g_fpHeight = 165, g_fpUp = 10, g_fpFwd = 10, g_fpNear = 8, g_fpTurnDeg = 120;  // cm, cm, cm, degrees per second
static int g_fpSteer = 1;   // [FirstPerson] SteerGameCamera
static int g_fpHide = 1;    // [FirstPerson] HideHead: 0 nothing, 1 the whole head, 2 the head but not hats and hood
static int g_fpBob = 1;     // [FirstPerson] HeadMotion: how much of the head's own motion reaches the view, 0 little, 1 most, 2 all
static int g_fpOdrView = 1, g_fpOdrDeg = 34;  // [FirstPerson] ScannerView: the working scanner comes to where the player sees it, ScannerDeg at most so far left of the look
static float g_fpOdrAct = 0;  // how far the scanner works, 0 to 1 (FpOdrTick): the hood then slides back to 12 cm at least, for the sky where BTs float
static int g_fpHoodBack = 7;  // [FirstPerson] HoodBack: cm that hat and hood sit further back (and half of it higher)
static int g_fpHat = 1;     // [FirstPerson] HatFollows: hat and hood turn and lean with the player's own head
static int g_fpNeckPct = 90;  // [FirstPerson] NeckFollows: how much of that the upper neck does (the raised hood hangs on it), the lower neck a bit over half of it
// FP76: left-handed play. Sam is drawn as his own mirror image, about the plane through his middle: 0 off, 1 on, lab 2: only the body, 3: only what hangs on him
static std::atomic<int> g_fpLeft{0}, g_fpLeftOn{0};  // now / as chosen: in a cutscene Sam is as the game made him (FP77)
struct FpMirror { double at[3]; float n[3]; double t; };  // under g_fpHeadLock: a place on the plane, the way across it
static FpMirror g_fpMirror{};
static void FpMirV(const float* n, float* v) { const float s = 2 * (v[0] * n[0] + v[1] * n[1] + v[2] * n[2]); for (int k = 0; k < 3; ++k) v[k] -= s * n[k]; }  // a direction, or a place from Sam's own, in his mirror (n: his side)
static int g_fpLeftWant = 0;     // [FirstPerson] LeftHanded, the player's choice
static int g_fpLeftSides = 0;    // read at start: a mirrored surface shows its other side, so models on bones are drawn from both
static int g_fpInside = 1;    // [FirstPerson] HoodInside: 1 = the raised hood is drawn from the inside too (read at start)
static int g_fpScan = 0;      // [FirstPerson] ScanMarks: 1 = line effects for both eyes, 2 = area effects for both eyes, 3 = both (fp_scan.inc)
static int g_fpWave = 0;      // [FirstPerson] ScanOutline: 0 = drawn as the game does, 1 = hidden, 2 = hidden and mostly not updated either
static int g_fpBodyTurn = 1;  // [FirstPerson] BodyFollows: Sam turns to where the player looks while he stands
static FpNeck g_fpNeck;
static FpBody g_fpBody;
static FpRide g_fpRideT;
static FpTilt g_fpTilt;
static int g_fpHandAim = 1;   // [FirstPerson] HandAim: 1 = shots go where the right VR controller points, when it is in use
static int g_fpStock = 1;     // [FirstPerson] Stock: with both hands on a weapon both aim it
static int g_fpVisor = 0;     // [FirstPerson] MaskVisor: 1 = the oxygen mask's visor stays in front of the player's eyes (dark, other colours for each eye)
static int g_fpGlasses = 1;   // [FirstPerson] Glasses: the pair Sam wears is drawn, its lenses in front of the player's eyes. 2: the frame only (some lenses mirror so much that one hardly sees through)
static std::atomic<int> g_fpGlassUp{45}, g_fpGlassFwd{107}, g_fpGlassGap{28}, g_fpGlassForce{0};  // mm: the lenses from the head joint, and from the eyes; lab: a pair he does not wear
static int g_fpLookOn = 1;    // [FirstPerson] MenuLook: menus over the live world, the head stays free
static int g_fpCuff = 1;  // [FirstPerson] MenuFromWrist
static std::atomic<bool> g_fpMenu{false};   // a menu opened in first person: the head stays free until it closes, also on the cargo page, which has a stage and a camera of its own
static std::atomic<double> g_fpAskAt[3] = {-9.0, -9.0, -9.0};  // FP67: when a prompt was last shown for 0 Access (242) at anything, 1 Use Vehicle (kind 5, 243: a short X), 2 the elevator down to a private room (kind 177, 261)
struct FpRoomThing { void* o = nullptr; double t = -9, p[3] = {}; int func = 0; };  // a prompt with a place that can be used now
static FpRoomThing g_fpRoomThings[16]; static SRWLOCK g_fpRoomLock = SRWLOCK_INIT;
static std::atomic<double> g_fpRoomSeen{-9};  // things to be used with a place were there: the private room, awake. The view stays in his head then
static std::atomic<double> g_fpRoomBack{-9};  // the button back (220) is offered: a close-up of the table, the lockers: the game's own camera shows those
static std::atomic<double> g_fpRoomAt{-9}; static std::atomic<int> g_fpRoomFunc{0};  // the thing in a private room the right hand is held out to, and its function
static std::atomic<double> g_fpTermAt{-9};  // when the game last offered a terminal to be used
static std::atomic<bool> g_fpTerm{false};   // a terminal: the game calls it a cutscene, but it is a menu Sam stands at (FP64)
static std::atomic<bool> g_fpWorld{false};  // a menu asked the game to stop drawing the world and we did not let it
static int g_fpSightOn = 1;   // [FirstPerson] Sight: guns with a sight get glass and a floating reticle: 1 the gun's own, 2 a red one, 0 all as the game has it
static int g_fpCockOn = 1;    // [FirstPerson] Cock: an empty gun is cocked by hand after loading
static int g_fpHandBeam = 1;  // [FirstPerson] HandBeam: a thin line from that hand while aiming
static int g_fpTiltMode = 2;  // [FirstPerson] VehicleTilt: 0 level, 1 up and down, 2 leaning too
static float g_fpWasVeh[9]; static bool g_fpHadVeh = false;
static int g_fpVehicles = 1;  // [FirstPerson] Vehicles: 1 = first person on bikes and in trucks too
static int g_fpWith = 1;    // [FirstPerson] BodyWithYou: the drawn body, with all it carries, faces where the player does
static int g_fpSwingOn = 1;  // [FirstPerson] ViewComesRound: walking backwards the view turns towards it instead of the legs going right round
static int g_fpBuzz = 100;  // [FirstPerson] Vibration: percent
static std::atomic<uint8_t*> g_fpVehicle{nullptr};  // the one Sam sits in or on (nullptr: attached to nothing, or to something else)
static float g_fpSpeed = 0;
static bool g_fpHudAim = false;
static FpTurn g_fpT;
static double g_fpOffS[3] = {};  // the head's place from Sam's, eased
static bool g_fpHeadUsed = false;
static std::atomic<uint8_t*> g_fpSam{nullptr}, g_fpRep{nullptr};
static std::atomic<bool> g_fpParent{false};
static bool g_fpOn = false;
static double g_fpEye[3] = {};
static float g_fpAx[9] = {};           // right, forward, up of the level view
static int g_fpArms = 1;                          // [FirstPerson] Arms
static int g_fpShots = 0; static double g_fpFarAt = 12.0;  // [FirstPerson] CameraShots: 1 the game may show Sam from far away while he walks (its scripted zoom-outs), 0 the view stays in his head (FP90)
static int g_fpToss = 1;                          // [FirstPerson] ThrowByHand: a package leaves the hand when it opens, as fast as the hand is, without Sam's throw
static int g_fpGearOn = 1;                        // [FirstPerson] WearByHand: hats, glasses and the hood by hand
static int g_fpTouchOn = 1;                       // [FirstPerson] GrabWhereTouched: a package the hand touches stays in the hand as it was touched
static int g_fpGrab = 1;                          // [FirstPerson] GrabByHand: each hand takes the package it is at or points at; over the shoulder = on his back
static int g_fpDs2 = 0;  // [FirstPerson] Ds2Controls: 1 the controls of the Death Stranding 2 VR mod, 0 our own from FP39
static int g_fpMoves = 1;  // [FirstPerson] HandMoves: that mod's hand moves on top of our own buttons
static int g_fpSnap = 0;   // [FirstPerson] SnapTurn: degrees per push of the right stick, 0 turns smoothly
static int g_fpWrist = 1, g_fpWristCm = 11, g_fpWristBack = 13, g_fpWristOff = 6;  // [FirstPerson] WristHud, WristHudCm (width), WristHudBackCm (from the grip to the elbow), WristHudOffCm (off the arm)
static int g_fpRack = 1;                          // [FirstPerson] ToolRack: a grip closed behind the lower back takes the last tool or weapon, held = the wheel
static FpTorso g_fpTorso;
static std::atomic<double> g_fpTapAt[2]{};        // a short buzz in that hand
static void FpGrabTick(uint8_t* sam);             // fp_grab.inc
static int g_fpHandBack = 9, g_fpHandOut = 2;     // [FirstPerson] HandBackCm, HandOutCm: the wrist from the middle of the grip
static double g_fpLast = 0, g_fpSince = 0, g_fpBadSince = 0, g_fpLogAt = 0, g_fpZ = 0;
static const char* g_fpWhy = "start";
// To and from the pad hooks (other threads).
static std::atomic<float> g_fpPadRx{0}, g_fpPadL{0}, g_fpPadOffset{0}, g_fpPadCorr{0}, g_fpPadPitch{0};
static std::atomic<float> g_fpTurnBy{0};  // for the next game tick: Sam's turn on the spot, radians
static std::atomic<uint32_t> g_fpPadBits{0};   // 1 left trigger, 2 D-pad
static std::atomic<ULONGLONG> g_fpPadAt{0}, g_fpViewAt{0};
static std::atomic<uint32_t> c_fpPad{0};

static void FpLoad() {
    // FP75: a settings file from the first release (FP38: it has HideHead, not yet HandMoves) keeps values that were right then: lines and circles by the mod
    // (since FP52 the game's own are right in both eyes) and nothing drawn nearer than 8 cm (took the edges off the hood). Once: HandMoves is there afterwards.
    if (IniInt(L"FirstPerson", L"HideHead", -1) >= 0 && IniInt(L"FirstPerson", L"HandMoves", -1) < 0) {
        for (const wchar_t* k : {L"RouteLineByMod", L"GunLineByMod", L"CirclesByMod", L"LaserByMod"}) IniPut(L"FirstPerson", k, 0);
        IniPut(L"FirstPerson", L"HideNear", 2); IniPut(L"FirstPerson", L"HandMoves", 1);
        Log("FPB settings of an older version: lines and circles are the game's own now, near things are drawn");
    }
    g_fpMode = IniInt(L"FirstPerson", L"Mode", 1) ? 1 : 0;
    g_fpHeight = std::clamp(IniInt(L"FirstPerson", L"EyeHeight", 165), 100, 220);
    g_fpFwd = std::clamp(IniInt(L"FirstPerson", L"EyeForward", 0), -20, 60);
    g_fpNear = std::clamp(IniInt(L"FirstPerson", L"HideNear", 2), 2, 60);
    g_fpTurnDeg = std::clamp(IniInt(L"FirstPerson", L"TurnSpeed", 120), 30, 300);
    g_fpUp = std::clamp(IniInt(L"FirstPerson", L"EyeUp", 8), -20, 40);
    g_fpHide = std::clamp(IniInt(L"FirstPerson", L"HideHead", 2), 0, 2);
    g_fpBob = std::clamp(IniInt(L"FirstPerson", L"HeadMotion", 2), 0, 2);
    g_fpBodyTurn = IniInt(L"FirstPerson", L"BodyFollows", 1) ? 1 : 0;
    g_fpVehicles = IniInt(L"FirstPerson", L"Vehicles", 1) ? 1 : 0;
    g_fpTiltMode = std::clamp(IniInt(L"FirstPerson", L"VehicleTilt", 2), 0, 2);
    g_fpHandAim = IniInt(L"FirstPerson", L"HandAim", 1) ? 1 : 0;
    g_fpHandBeam = IniInt(L"FirstPerson", L"HandBeam", 1) ? 1 : 0;
    g_fpStock = IniInt(L"FirstPerson", L"Stock", 1) ? 1 : 0;
    g_fpCockOn = IniInt(L"FirstPerson", L"Cock", 1) ? 1 : 0; g_fpSightOn = std::clamp(IniInt(L"FirstPerson", L"Sight", 1), 0, 2); g_fpLookOn = IniInt(L"FirstPerson", L"MenuLook", 1) ? 1 : 0; g_fpGlasses = std::clamp(IniInt(L"FirstPerson", L"Glasses", 1), 0, 2); g_fpVisor = IniInt(L"FirstPerson", L"MaskVisor", 0) ? 1 : 0; g_fpCuff = IniInt(L"FirstPerson", L"MenuFromWrist", 1) ? 1 : 0;
    g_fpBeamPct = std::clamp(IniInt(L"FirstPerson", L"LaserStrength", 45), 5, 100);
    g_fpArms = IniInt(L"FirstPerson", L"Arms", 1) ? 1 : 0;
    g_fpGrab = IniInt(L"FirstPerson", L"GrabByHand", 1) ? 1 : 0;
    g_fpShots = IniInt(L"FirstPerson", L"CameraShots", 0) ? 1 : 0; g_fpToss = IniInt(L"FirstPerson", L"ThrowByHand", 1) ? 1 : 0; g_fpTouchOn = IniInt(L"FirstPerson", L"GrabWhereTouched", 1) ? 1 : 0; g_fpGearOn = IniInt(L"FirstPerson", L"WearByHand", 1) ? 1 : 0;
    g_fpRack = IniInt(L"FirstPerson", L"ToolRack", 1) ? 1 : 0;
    g_fpWrist = IniInt(L"FirstPerson", L"WristHud", 1) ? 1 : 0;
    g_fpDs2 = IniInt(L"FirstPerson", L"Ds2Controls", 0) ? 1 : 0;
    XrSetDs2(g_fpDs2 != 0);
    g_fpMoves = IniInt(L"FirstPerson", L"HandMoves", 1) ? 1 : 0;
    XrSetMoves(g_fpMoves != 0);
    g_fpSnap = std::clamp(IniInt(L"FirstPerson", L"SnapTurn", 0), 0, 90);
    g_fpWristCm = std::clamp(IniInt(L"FirstPerson", L"WristHudCm", 11), 5, 30);
    g_fpWristBack = std::clamp(IniInt(L"FirstPerson", L"WristHudBackCm", 13), -10, 35);
    g_fpWristOff = std::clamp(IniInt(L"FirstPerson", L"WristHudOffCm", 6), 0, 25);
    g_fpHandBack = std::clamp(IniInt(L"FirstPerson", L"HandBackCm", 9), -5, 25);
    g_fpHandOut = std::clamp(IniInt(L"FirstPerson", L"HandOutCm", 2), -10, 10);
    g_fpSteer = IniInt(L"FirstPerson", L"SteerGameCamera", 1) ? 1 : 0;
    g_fpHat = IniInt(L"FirstPerson", L"HatFollows", 1) ? 1 : 0;
    g_fpWave = std::clamp(IniInt(L"FirstPerson", L"ScanOutline", 0), 0, 2);
    g_fpRoute = IniInt(L"FirstPerson", L"RouteLineByMod", 0) ? 1 : 0;
    g_fpGun = IniInt(L"FirstPerson", L"GunLineByMod", 0) ? 1 : 0;
    g_fpRings = IniInt(L"FirstPerson", L"CirclesByMod", 0) ? 1 : 0;
    g_fpBeam = IniInt(L"FirstPerson", L"LaserByMod", 0) ? 1 : 0;
    g_fpScan = std::clamp(IniInt(L"FirstPerson", L"ScanMarks", 0), 0, 3);
    g_fpLeftWant = IniInt(L"FirstPerson", L"LeftHanded", 0) ? 1 : 0; g_fpLeft = g_fpLeftWant; g_fpLeftOn = g_fpLeftWant; g_fpLeftSides = g_fpLeft.load() || IniInt(L"FirstPerson", L"LeftSides", 0); g_psoBothSides = g_fpLeftSides;
    g_fpInside = IniInt(L"FirstPerson", L"HoodInside", 1) ? 1 : 0;
    g_fpWith = IniInt(L"FirstPerson", L"BodyWithYou", 1) ? 1 : 0;
    g_fpSwingOn = IniInt(L"FirstPerson", L"ViewComesRound", 1) ? 1 : 0;
    g_fpOdrView = IniInt(L"FirstPerson", L"ScannerView", 1) ? 1 : 0; g_fpOdrDeg = std::clamp(IniInt(L"FirstPerson", L"ScannerDeg", 34), 0, 90); g_fpHoodBack = std::clamp(IniInt(L"FirstPerson", L"HoodBack", 7), 0, 15);
    g_fpChestOn = IniInt(L"FirstPerson", L"ChestFollows", 1) ? 1 : 0; g_fpStrapOnly = IniInt(L"FirstPerson", L"StrapsOnly", 0) ? 1 : 0; XrSetStrapOnly(g_fpStrapOnly != 0);
    if (const int sp = IniInt(L"FirstPerson", L"ArmSpanMm", 0); sp > 1000 && sp < 2400) { g_fpSized = true; g_fpSize.span = sp / 1000.0f; g_fpSize.drop = std::clamp(IniInt(L"FirstPerson", L"ShoulderDropMm", 250), 20, 500) / 1000.0f; g_fpSize.back = std::clamp(IniInt(L"FirstPerson", L"ShoulderBackMm", 80), 0, 200) / 1000.0f; }
    g_fpBuzz = std::clamp(IniInt(L"FirstPerson", L"Vibration", 100), 0, 200);
    g_fpNeckPct = std::clamp(IniInt(L"FirstPerson", L"NeckFollows", 90), 0, 100);
    Log("FPB first person test 51: mode %d, eyes %d cm over the head joint (fixed height %d cm without it), head hidden %d, head motion %d, forward %d cm, hidden nearer than %d cm, turn %d deg/s, steer game camera %d", g_fpMode, g_fpUp, g_fpHeight, g_fpHide, g_fpBob, g_fpFwd, g_fpNear, g_fpTurnDeg, g_fpSteer);
}
static void FpSave() {
    IniPut(L"FirstPerson", L"EyeUp", g_fpUp);
    IniPut(L"FirstPerson", L"ScannerView", g_fpOdrView); IniPut(L"FirstPerson", L"HoodBack", g_fpHoodBack);
    IniPut(L"FirstPerson", L"ChestFollows", g_fpChestOn); IniPut(L"FirstPerson", L"StrapsOnly", g_fpStrapOnly);
    if (g_fpSized) { IniPut(L"FirstPerson", L"ArmSpanMm", int(g_fpSize.span * 1000 + 0.5f)); IniPut(L"FirstPerson", L"ShoulderDropMm", int(g_fpSize.drop * 1000 + 0.5f)); IniPut(L"FirstPerson", L"ShoulderBackMm", int(g_fpSize.back * 1000 + 0.5f)); }
    IniPut(L"FirstPerson", L"HideHead", g_fpHide);
    IniPut(L"FirstPerson", L"HeadMotion", g_fpBob);
    IniPut(L"FirstPerson", L"BodyFollows", g_fpBodyTurn);
    IniPut(L"FirstPerson", L"Vehicles", g_fpVehicles);
    IniPut(L"FirstPerson", L"HandAim", g_fpHandAim);
    IniPut(L"FirstPerson", L"Arms", g_fpArms);
    IniPut(L"FirstPerson", L"GrabByHand", g_fpGrab);
    IniPut(L"FirstPerson", L"CameraShots", g_fpShots); IniPut(L"FirstPerson", L"ThrowByHand", g_fpToss); IniPut(L"FirstPerson", L"GrabWhereTouched", g_fpTouchOn); IniPut(L"FirstPerson", L"WearByHand", g_fpGearOn);
    IniPut(L"FirstPerson", L"ToolRack", g_fpRack);
    IniPut(L"FirstPerson", L"WristHud", g_fpWrist);
    IniPut(L"FirstPerson", L"Ds2Controls", g_fpDs2);
    IniPut(L"FirstPerson", L"HandMoves", g_fpMoves);
    IniPut(L"FirstPerson", L"SnapTurn", g_fpSnap);
    IniPut(L"FirstPerson", L"WristHudCm", g_fpWristCm);
    IniPut(L"FirstPerson", L"HandBeam", g_fpHandBeam);
    IniPut(L"FirstPerson", L"Stock", g_fpStock);
    IniPut(L"FirstPerson", L"Cock", g_fpCockOn); IniPut(L"FirstPerson", L"Sight", g_fpSightOn); IniPut(L"FirstPerson", L"MenuLook", g_fpLookOn); IniPut(L"FirstPerson", L"Glasses", g_fpGlasses); IniPut(L"FirstPerson", L"MaskVisor", g_fpVisor);
    IniPut(L"FirstPerson", L"LeftHanded", g_fpLeftWant);
    IniPut(L"FirstPerson", L"VehicleTilt", g_fpTiltMode);
    IniPut(L"FirstPerson", L"EyeForward", g_fpFwd);
    IniPut(L"FirstPerson", L"HideNear", g_fpNear);
    IniPut(L"FirstPerson", L"TurnSpeed", g_fpTurnDeg);
    IniPut(L"FirstPerson", L"ScanMarks", g_fpScan);
    IniPut(L"FirstPerson", L"ScanOutline", g_fpWave);
    IniPut(L"FirstPerson", L"RouteLineByMod", g_fpRoute);
    IniPut(L"FirstPerson", L"GunLineByMod", g_fpGun);
    IniPut(L"FirstPerson", L"CirclesByMod", g_fpRings);
    IniPut(L"FirstPerson", L"LaserByMod", g_fpBeam);
}
static bool FpWanted() { return g_fpMode == 1 && g_set.view == 1; }

static std::atomic<bool> g_fpTruck{false};  // he sits in a truck
static std::atomic<bool> g_fpHang{false};  // Sam hangs on a zipline
static std::atomic<bool> g_fpAttached{false};  // on anything that is no bike or truck: ziplines, a floating carrier, ...
static FpTwist g_fpTwist;
static FpSwing g_fpSwing;
static std::atomic<float> g_fpPadDir{0};  // where the player pushes the left stick, 0 ahead
static std::atomic<float> g_fpTip{0}; static std::atomic<double> g_fpTipAt{0};  // how far Sam tips over to his right, radians
// What Sam does, in the game's own words: his controller's action number and the flags of his parameters (tools/enums_big.py, flagcheck.py).
static std::atomic<int> g_fpAction{-1};
static std::atomic<float> g_fpPadSam{0};  // Sam's front from the game camera, as g_fpPadOffset
static std::atomic<bool> g_fpFlagLog{false};
static void FpStateTick(uint8_t* sam) {
    static const char* const kAct[28] = {"None", "Basic", "LowerHack", "Dodge", "Pickup", "CareForBB", "TakeABreak", "Interactive", "Climb", "RopeMove", "Natural", "Jump", "RideVehicle", "Zipline", "14", "15", "FastAttack", "Fall", "StepOn", "Elude", "Damage", "InGameGesture", "Ghost", "HiggsPhase", "Death", "Sequence", "PrivateRoom", "HeartmanRoom"};
    static const struct { int n; const char* s; } kFlag[] = {{78, "ATTACK_MODE"}, {79, "AIM_MODE"}, {84, "RELOAD_READY"}, {85, "RELOAD_MODE"}, {98, "GUARD_MODE"}, {107, "TRY_GUARD_MODE"}, {111, "GUARD_LEFT_ICON"}, {112, "GUARD_RIGHT_ICON"}, {146, "CAN_CATCH_BAGGAGE"}, {152, "COLLECTIBLE_RIGHT"}, {153, "COLLECTIBLE_LEFT"}, {154, "PACKAGE_OFFER_RIGHT"}, {155, "PACKAGE_OFFER_LEFT"}, {174, "SWING_RIGHT"}, {175, "SWING_LEFT"}, {207, "SLIPPING"}, {209, "UNSTABLE_BALANCE"}, {218, "USING_ROPE"}, {187, "BB_HOLD"}, {48, "TOUCH_WALL"}, {60, "VIEW_CLIFF_EDGE"}, {70, "HUNTER_DRAG_TO_BACK"}, {182, "HUNTER_SWINGING_L"}, {183, "HUNTER_SWINGING_R"}, {184, "HUNTER_SWINGING_ATTACKING"}, {213, "DRAGED_BY_GAZER"}, {214, "DRAGGED_BY_GAZER_CAMERA"}};
    int act = -1; uint32_t f[9] = {}; uint8_t *me = nullptr, *par = nullptr; double z = 0;
    if (!sam || !FpRead(&me, sam + 0x330, 8) || !me || !FpRead(&act, me - 0x20 + 0x54b8, 4) || act < 0 || act > 27) act = -1;
    bool ok = sam && FpRead(&par, sam + 0x54c0, 8) && par && FpRead(f, par + 0x5b0, 36);
    const bool have = ok;
    if (sam) FpRead(&z, sam + 0xd8, 8);
    g_fpAction = act;
    XrSetSam(act, ok ? f : nullptr, z);
    if (!sam) return;
    if (g_fpFlagLog && ok) {  // lab: flaglog 1: every flag that changes
        static uint32_t had[9] = {}; static bool begun = false;
        for (int k = 0; begun && k < 262; ++k) if ((f[k / 32] ^ had[k / 32]) >> (k % 32) & 1) Log("FLAG %d %s, action %d", k, f[k / 32] >> (k % 32) & 1 ? "on" : "off", act);
        memcpy(had, f, 36); begun = true;
    }
    static int was = -2, says = 0, first = 0; static bool okWas = false; static uint32_t old[9] = {};
    if (first < 6 && (!first || ok != okWas)) { ++first; okWas = ok; Log("FPB Sam's own state: action %d, flags %s: %08x %08x %08x %08x %08x %08x %08x %08x %08x", act, ok ? "good" : have ? "NOT what we think, not used" : "not readable", f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8]); }
    if (act != was) { if (says++ < 700) Log("FPB Sam does: %s (%d), height %.2f", act < 0 ? "?" : kAct[act], act, z); was = act; }
    if (ok) { for (const auto& k : kFlag) { const uint32_t bit = 1u << (k.n % 32); if ((f[k.n / 32] ^ old[k.n / 32]) & bit && says++ < 700) Log("FPB   %s %s", k.s, f[k.n / 32] & bit ? "on" : "off"); } memcpy(old, f, 36); }
}
static void FpAmmoTick(uint8_t* sam);  // fp_hands.inc
static std::atomic<uint8_t*> g_fpCtrl{nullptr};  // Sam's controller, for H_FpRaw
static std::atomic<double> g_fpReloadAsk{-1};    // the player asked for a reload, by button or by hand
// The game's own button functions (kDSFunction...): the controller has the ones held down at +0x240, one bit each (exe+0x26a0560 asks there). Told once per
// button and function, so the log says what every button really does; the reload button is taken from it.
static void FpKeysTick(uint8_t* sam) {
    static const char* const kName[] = {"Decide", "Cancel", "CommonDecide", "CommonCancel", "SkipMessage", "MainMenu", "SystemMenu", "ChangeAmmoType", "Sensor", "Shout", "RideAndGetOff", "Marker", "MarkerPrev", "MarkerNext", "ADS", "Fire", "LeftSideAction", "RightSideAction", "LeftGrab", "RightGrab", "LeftBrace", "RightBrace", "Reload", "Melee", "Pickup", "Access", "Action", "BreathStop", "ActionSensor", "SwitchOdradekLight", "InventoryMenu", "BuildAngleUp", "BuildAngleDown", "SwitchCamera", "ZoomIn", "FirstPersonView", "RaceFront", "RaceBack", "RaceLeft", "RaceRight", "MoveForward", "MoveBack", "MoveLeft", "MoveRight", "ChangeStance", "Jump", "Sprint", "Walk"};  // from 217
    static uint32_t old[11] = {}; static uint16_t padOld = 0, fresh = 0; static double freshAt = 0; static uint32_t seen[352] = {}; static int says = 0;
    uint8_t* me = nullptr; uint32_t f[11] = {};
    if (!sam || !FpRead(&me, sam + 0x330, 8) || !me || !FpRead(f, me - 0x20 + 0x240, sizeof f)) { g_fpCtrl = nullptr; return; }
    g_fpCtrl = me - 0x20;
    const double now = Now(); VrPad v; const uint16_t pad = XrPad(&v) ? v.buttons : uint16_t(0);
    if (pad & ~padOld) { fresh = pad & ~padOld; freshAt = now; }
    padOld = pad;
    const bool one = fresh && !(fresh & (fresh - 1)) && now - freshAt < 0.10;  // one button went down just now
    int learned = 0;
    for (int k = 200; k < 352; ++k) {
        const uint32_t bit = 1u << (k % 32); if (!(f[k / 32] & bit) || old[k / 32] & bit) continue;
        if (k == 239 && one && (fresh & 0xF300)) learned = fresh;
        const uint32_t key = uint32_t(pad) | 0x10000u | (v.lt > 0.25f ? 0x20000u : 0) | (v.rt > 0.25f ? 0x40000u : 0);
        if (seen[k] == key || says >= 400) continue;
        seen[k] = key; ++says; Log("FPB the game sees: %s (%d) with buttons %04x%s%s%s", k >= 217 && k < 265 ? kName[k - 217] : k == 281 ? "WeaponSelector" : k == 282 ? "MagazineSelector" : k == 283 ? "EquipmentSelector" : k == 284 ? "ItemSelector" : k == 287 ? "SelectItemUseOrEquip" : k == 304 ? "CareBB" : "function", k, pad, v.lt > 0.25f ? " L2" : "", v.rt > 0.25f ? " R2" : "", now - freshAt < 0.10 ? "" : " (not just pressed)");
    }
    memcpy(old, f, sizeof f);
    if (learned) { static int was = 0; if (was != learned) { was = learned; Log("FPB the reload button is %04x, says the game", learned); } }
}
static double g_fpGo[3]; static std::atomic<bool> g_fpGoAsk{false};  // lab: fpgo x y z
static void FpGrownTick(uint8_t* sam); static void FpGearTick(uint8_t* sam);  // fp_collect.inc, fp_gear.inc
// Game thread, once per frame: who Sam is.
static void FpGameTick() {
    FpLineHold(!g_heldMenuOn && !(g_pCap60 && *g_pCap60));
    if (!FpWanted()) { g_fpSam = nullptr; FpStateTick(nullptr); FpGrabTick(nullptr); FpGrownTick(nullptr); FpGearTick(nullptr); return; }
    uint8_t* sam = RpGetSam(), *rep = nullptr, *par = nullptr;
    if (sam && !(FpRead(&rep, sam + 0x60, 8) && FpRead(&par, sam + 0x70, 8))) sam = rep = par = nullptr;
    uint8_t* kind = nullptr;  // DSVehicleMotorbike, DSVehicleTruck
    const bool vehicle = par && FpRead(&kind, par, 8) && (kind == g_base + 0x3e25db8 || kind == g_base + 0x3e26790);
    static uint8_t* told = nullptr; static int tells = 0;
    if (par != told) { told = par; if (par && tells++ < 40) Log("FPB Sam is on %s (type exe+%llx)", !vehicle ? "something else" : kind == g_base + 0x3e25db8 ? "a bike" : "a truck", (unsigned long long)(kind - g_base)); }
    g_fpVehicle = vehicle ? par : nullptr; g_fpTruck = vehicle && kind == g_base + 0x3e26790;
    g_fpHang = par && !vehicle && kind == g_base + 0x3d04050;  // plain Entity: ziplines
    g_fpParent = par != nullptr; g_fpAttached = par && !vehicle;
    g_fpRep = rep;
    g_fpSam = sam;
    FpStateTick(sam); FpAmmoTick(sam); FpKeysTick(sam);
    FpGrabTick(vehicle ? nullptr : sam); FpGrownTick(vehicle ? nullptr : sam); FpGearTick(sam);
    // The game's own Entity_ExportedSetWorldTransform (exe+0x2361ea0, for its scripts): same place, turned about the vertical.
    const float by = g_fpTurnBy.exchange(0.0f);
    const bool go = g_fpGoAsk.exchange(false);
    if ((by == 0 && !go) || !sam || par || !g_sigs[S_FPSETXF].at) return;
    struct alignas(32) { double p[3]; float a[9]; float pad[7]; } w{};
    if (!FpRead(&w, sam + 0xc8, 60)) return;
    const float c = std::cos(by), s = std::sin(by);
    for (int k = 0; k < 9; k += 3) { const float x = w.a[k], y = w.a[k + 1]; w.a[k] = c * x - s * y; w.a[k + 1] = s * x + c * y; }
    if (go) {  // lab only: the game's DSPlayerSystem PopWorldTransform (exe+0x26e9940), which also tells his body that he was moved
        uint8_t* sys = nullptr; memcpy(w.p, g_fpGo, 24); static const uint8_t is[4] = {0x48, 0x83, 0xEC, 0x78};
        if (FpRead(&sys, g_base + 0x7be7980, 8) && sys && !memcmp(g_base + 0x26e9940, is, 4)) { memcpy(sys + 0x202c0, &w, 60); sys[0x206d0] |= 1; reinterpret_cast<void(__fastcall*)()>(g_base + 0x26e9940)(); }
        return;
    }
    reinterpret_cast<void(__fastcall*)(uint8_t*, const void*)>(g_sigs[S_FPSETXF].at)(sam, &w);
}
static bool FpSamPos(double p[3], bool* shown) {
    uint8_t* sam = g_fpSam.load(), *rep = g_fpRep.load();
    double w[3], s[3];
    if (!sam || !FpRead((w), sam + 0xc8, 24)) return false;
    *shown = rep && FpRead((s), rep + 0xa0, 24) && std::fabs(s[0] - w[0]) < 3 && std::fabs(s[1] - w[1]) < 3 && std::fabs(s[2] - w[2]) < 3;
    memcpy(p, *shown ? s : w, 24);
    return std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]) && (p[0] != 0 || p[1] != 0 || p[2] != 0);
}
static void FpDumpTick(double now);

// ---- Sam's head. His finished bone matrices (4x4, rows: right, up, forward, position; model space) are complete when the game's
// SkinnedModelRep blend returns: rep record +0x180 + flip * 0x70, matrices at +0x40, bones at +0x30, skeleton at +0x20 whose joints
// (+0x28, 0x10 bytes each) have the parent index at +8. Chain: 5 upper spine, 29 and 30 neck, 31 head.
static const int kFpNeck1 = 29, kFpNeck2 = 30, kFpHead = 31;
struct FpHeadNow { double at[3]; float off[3]; float yaw; double t; float view[3]; };  // world; off: from Sam's place; yaw: where his body faces; view: off on the drawn body, which may be turned
static SRWLOCK g_fpHeadLock = SRWLOCK_INIT;
static FpHeadNow g_fpHead{};
static uint8_t* g_fpSkel = nullptr;       // the skeleton the list below belongs to
static bool g_fpSkelOk = false;
static std::vector<int> g_fpHeadBones;    // the head and everything under it
struct FpMoveBone { int bone, part; };   // part 0: lower neck, 1: upper neck, 2: head; each with the helper bones that belong to it
static std::vector<FpMoveBone> g_fpMoveBones;
static SRWLOCK g_fpSkinLock = SRWLOCK_INIT;
static std::atomic<uint32_t> c_fpHid{0}, c_fpStillDrawn{0}, c_fpTurned{0};
// The drawn body's turn: wanted (heading and weight, from the view) and done (about Sam's place, directions v -> v * b; from the skin). Under g_fpHeadLock.
static struct { float at, w; double t; } g_fpTwistWant{};
struct FpTurnNow { bool on; double at[3]; float b[9], from[3], to[3]; double t; };  // b about the back: from there to there, off Sam's place
static FpTurnNow g_fpTurnNow{};
static int g_fpHips = -1;
static int g_fpSpine[5] = {-1, -1, -1, -1, -1};  // hips and the four spine joints
static const float kFpShare[5] = {0.0f, 0.35f, 0.70f, 0.95f, 1.0f};  // how much of the twist each has
static std::vector<char> g_fpSeg;  // per bone: which of the five it goes with; empty: names not found, no twist
// Where the right hand points; with the left hand on the weapon too, steadied: small shakes are eased over a tenth of a second, a real turn is followed at once (FP61: it trailed by 9 degrees at 90 a second).
static bool FpAimHand(XrEyePose* out) {
    static float q[4] = {}; static double at = 0; static bool on = false;
    if (XrLook() || !XrHand(1, out, false, true)) { on = false; return false; }
    const double now = Now();
    {   // FP73: while the hand pushes a ladder down, the aim from just before the push
        static struct { double t; XrEyePose p; } was[32] = {}; static int n = 0; static bool held = false; static XrEyePose keep{};
        if (!XrStill()) { held = false; if (now - was[(n + 31) & 31].t > 0.008) { was[n] = {now, *out}; n = (n + 1) & 31; } }
        else { if (!held) { held = true; keep = *out; double best = 1; for (const auto& e : was) { const double d = std::fabs(now - e.t - 0.08); if (e.t > 0 && d < best && d < 0.15) { best = d; keep = e.p; } } } out->qx = keep.qx; out->qy = keep.qy; out->qz = keep.qz; out->qw = keep.qw; on = false; return true; }
    }
    static fpstock::Stock stock; static double sAt = 0; const bool both = XrSteady(); const float sdt = float(std::clamp(now - sAt, 0.0, 0.05)); sAt = now;
    if (!both || !g_fpStock) { on = false; stock.on = false; if (!both) return true; }
    XrEyePose rg{}, lg{};
    if (g_fpStock && XrHand(1, &rg, true, true) && XrHand(0, &lg, true, true)) {  // FP62: the barrel goes with both hands
        float a[4] = {out->qx, out->qy, out->qz, out->qw}; const float R[3] = {rg.px, rg.py, rg.pz}, L[3] = {lg.px, lg.py, lg.pz}; float S[3]; const bool body = g_poseValid && g_fpTorso.have;
        if (body) { const float c = std::cos(g_fpTorso.yaw), sn = std::sin(g_fpTorso.yaw), side = g_fpLeft == 1 ? -0.15f : 0.15f, back = 0.06f;  // the right shoulder: from the middle of the eyes to the side, down and back
            S[0] = (g_pose[0].px + g_pose[1].px) * 0.5f + c * side - sn * back; S[1] = (g_pose[0].py + g_pose[1].py) * 0.5f - 0.19f; S[2] = (g_pose[0].pz + g_pose[1].pz) * 0.5f + sn * side + c * back; }
        const bool first = !stock.on, was = stock.near_; stock.Step(true, a, R, L, body ? S : nullptr, sdt);
        static int says = 0; if ((first || was != stock.near_) && says++ < 200) Log("FPB both hands on the weapon: %.0f cm apart along it, the line counts %.0f%%, %s", -stock.line[2] * 100, stock.two * 100, stock.near_ ? "at the shoulder" : "free");
        out->qx = a[0]; out->qy = a[1]; out->qz = a[2]; out->qw = a[3];
    }
    float n[4] = {out->qx, out->qy, out->qz, out->qw};
    if (!on || now - at > 0.2) { memcpy(q, n, 16); on = true; at = now; }
    else if (now > at) {
        const float dot = q[0] * n[0] + q[1] * n[1] + q[2] * n[2] + q[3] * n[3], s = dot < 0 ? -1.0f : 1.0f; float l = 0;
        const float off = 2 * std::acos(std::min(std::fabs(dot), 1.0f)) * 57.2958f, ease = std::clamp(1.0f - (off - 0.4f) / 1.1f, 0.0f, 1.0f);  // all of it up to 0.4 degrees, none from 1.5
        const float k = std::max(1.0f - std::exp(-float(now - at) / 0.10f), 1.0f - ease);
        for (int i = 0; i < 4; ++i) { q[i] += (n[i] * s - q[i]) * k; l += q[i] * q[i]; }
        for (float& v : q) v /= std::sqrt(l);
        at = now;
    }
    out->qx = q[0]; out->qy = q[1]; out->qz = q[2]; out->qw = q[3];
    return true;
}
static FpHeadNow FpHeadGet() { AcquireSRWLockShared(&g_fpHeadLock); const FpHeadNow h = g_fpHead; ReleaseSRWLockShared(&g_fpHeadLock); return h; }

// ---- the player's own head on Sam (FP12). FpViewTick says where it is; FpSkin puts Sam's finished head bones there, which the hood takes
// over (the cover models copy the bones they hang on from these matrices, exe+0x22c5140), and FpModel moves the hats, which the game
// places by itself from its own copy of the pose (exe+0x23a6780). What the view follows stays Sam's own, unturned head.
// The head bone's rows are left, up, forward (recorded skeleton, all four poses).
struct FpHeadWant { float off[3], f[3], u[3]; double t; float eye[3]; float ax[9], neck[3], base[3], rest[3], fwd, hood, up, step; bool pose; double joint[3]; float dt; int bob; bool follows; };          // the head joint from Sam's place, forward and up; world
struct FpHeadMove { float d[9], from[3], to[3]; float deg; double t; float eye[3], f[3], u[3]; };  // world: directions v -> v * d, the joint from -> to (off Sam's place)
static FpHeadWant g_fpWant{};    // both under g_fpHeadLock
static FpHeadMove g_fpMove{};
static std::atomic<uint32_t> c_fpHats{0}, c_fpHoods{0};
static void FpMul3(const float* a, const float* b, float* o) { for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) o[r * 3 + c] = a[r * 3] * b[c] + a[r * 3 + 1] * b[3 + c] + a[r * 3 + 2] * b[6 + c]; }
static void FpMulT3(const float* a, const float* b, float* o) { for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) o[r * 3 + c] = a[r] * b[c] + a[3 + r] * b[3 + c] + a[6 + r] * b[6 + c]; }  // a transposed, times b
static bool FpFollows() { return g_fpOn && g_fpHat && g_fpHide == 2; }
static bool FpMoveGet(FpHeadMove& m) { AcquireSRWLockShared(&g_fpHeadLock); m = g_fpMove; ReleaseSRWLockShared(&g_fpHeadLock); return FpFollows() && Now() - m.t < 0.25; }
// The game places Sam and what he wears before the frame's view is worked out, so that wish is one frame old: with the head turning, glasses
// slid across the view (12-31). Here the headset is asked again, for the same moment the view will be asked for.
static std::atomic<int> g_fpFresh{1}, g_fpGlassTrace{0};  // glasstrace n: lab, the next n placings of the glasses
static float g_fpFreshF[3] = {}; static bool g_fpFreshHave = false;  // under g_fpHeadLock: the look the head was last placed with
static float g_fpGlassF[3] = {}; static double g_fpGlassT = 0; static std::atomic<int> g_fpOffGlass{0}, g_fpGlassLate{0}, g_fpGlassN{0};  // the same for the glasses
static std::atomic<int> g_fpOffNow{0}, g_fpOffOld{0};                // hundredths of a degree, most since the last line in the log
// FP88: the view also goes along with Sam's head joint, and in a throw that moves centimetres from one frame to the next. Sam is placed first, so
// the glasses hung where the eyes had been (they slid aside or were gone for a moment). Here the view's coming step is taken ahead, by the joint of this frame.
static std::atomic<int> g_fpAhead{1}, g_fpEyeGap{0}, g_fpEyeGapN{0}; static float g_fpPutEye[3] = {}; static double g_fpPutT = 0;  // the eyes what he wears was placed by; tenths of a mm, most
static double FpEaseBy(int bob, bool ride, bool useHead, float gap, double ease, double dt) { const double e = bob == 1 && !ride && useHead ? FpEase(gap) : ease; return e > 0 ? 1.0 - std::exp(-std::clamp(dt, 0.0, 0.1) / e) : 1.0; }
static const double kFpHeadEase[3] = {0.30, 0.04, 0.0};
static void FpStepAhead(FpHeadWant& w, const float* view) {
    if (!g_fpAhead || !w.follows || !view || !(view[2] > 0.1f && view[2] < 2.2f)) return;
    const double want[3] = {view[0], view[1], view[2] + w.up}, sx = want[0] - w.joint[0], sy = want[1] - w.joint[1], sz = want[2] - w.joint[2];
    if (!(sx * sx + sy * sy + sz * sz < 0.5 * 0.5)) return;  // a change of place
    const float side = float(std::sqrt(sx * sx + sy * sy));
    for (int k = 0; k < 3; ++k) { const float by = float((want[k] - w.joint[k]) * FpEaseBy(w.bob, false, true, k < 2 ? side : float(sz), kFpHeadEase[w.bob], w.dt)); w.base[k] += by; w.eye[k] += by; w.off[k] += by; }
}
static FpHeadWant FpWantFresh(FpHeadWant w, const float* view = nullptr) {
    if (Now() - w.t < 0.25) FpStepAhead(w, view);
    XrEyePose q[2];
    if (g_fpFresh && w.pose && Now() - w.t < 0.25 && XrPeek(q)) {
        const V3 f = QRot(q[0], {0, 0, -1}), u = QRot(q[0], {0, 1, 0});
        const float x = (q[0].px + q[1].px) * 0.5f - w.neck[0], y = (q[0].py + q[1].py) * 0.5f - w.neck[1], z = (q[0].pz + q[1].pz) * 0.5f - w.neck[2];
        if (x * x + y * y + z * z < 1.5f * 1.5f) {
            float ax[9]; const float c = std::cos(w.step), s = std::sin(w.step);  // the view goes on turning by the stick
            for (int k = 0; k < 9; k += 3) { ax[k] = w.ax[k] * c - w.ax[k + 1] * s; ax[k + 1] = w.ax[k] * s + w.ax[k + 1] * c; ax[k + 2] = w.ax[k + 2]; }
            const float was = std::atan2(w.f[1], w.f[0]);
            for (int k = 0; k < 3; ++k) { w.f[k] = ax[k] * f.x + ax[6 + k] * f.y - ax[3 + k] * f.z; w.u[k] = ax[k] * u.x + ax[6 + k] * u.y - ax[3 + k] * u.z; }
            const float d = std::fabs(w.f[2]) < 0.98f ? FpWrap(std::atan2(w.f[1], w.f[0]) - was) : 0, cd = std::cos(d), sd = std::sin(d);
            const float r[3] = {w.rest[0] * cd - w.rest[1] * sd, w.rest[0] * sd + w.rest[1] * cd, w.rest[2]};  // the eyes ahead of the neck, on the side looked to
            for (int k = 0; k < 3; ++k) w.eye[k] = w.base[k] + r[k] + ax[k] * x + ax[6 + k] * y - ax[3 + k] * z;
            for (int k = 0; k < 3; ++k) w.off[k] = w.eye[k] - w.f[k] * (w.fwd + w.hood) - w.u[k] * (w.up - w.hood * 0.5f);
        }
    }
    AcquireSRWLockExclusive(&g_fpHeadLock); memcpy(g_fpFreshF, w.f, 12); g_fpFreshHave = true; memcpy(g_fpPutEye, w.eye, 12); g_fpPutT = Now(); ReleaseSRWLockExclusive(&g_fpHeadLock);
    return w;
}
// Under g_fpSkinLock. h: Sam's own head matrix (model space), rot: his model's axes.
static void FpPutHead(uint8_t* mats, const float* h, const float* rot, const float* own, const float* gameOwn, const float* B) {
    AcquireSRWLockShared(&g_fpHeadLock); FpHeadWant w = g_fpWant; ReleaseSRWLockShared(&g_fpHeadLock);
    if (!FpFollows() || Now() - w.t > 0.25) return;
    w = FpWantFresh(w, own);
    if (g_fpLeft == 1) { FpMirV(rot, w.off); FpMirV(rot, w.f); FpMirV(rot, w.u); FpMirV(rot, w.eye); }  // the whole of him is mirrored afterwards
    float was[9], to[9] = {w.u[1] * w.f[2] - w.u[2] * w.f[1], w.u[2] * w.f[0] - w.u[0] * w.f[2], w.u[0] * w.f[1] - w.u[1] * w.f[0], w.u[0], w.u[1], w.u[2], w.f[0], w.f[1], w.f[2]};
    for (int r = 0; r < 3; ++r) {
        const float len = std::sqrt(h[r * 4] * h[r * 4] + h[r * 4 + 1] * h[r * 4 + 1] + h[r * 4 + 2] * h[r * 4 + 2]);
        if (!(len > 0.2f && len < 5.0f)) return;
        for (int c = 0; c < 3; ++c) was[r * 3 + c] = (h[r * 4] * rot[c] + h[r * 4 + 1] * rot[3 + c] + h[r * 4 + 2] * rot[6 + c]) / len;
    }
    FpHeadMove m{};
    FpMulT3(was, to, m.d);
    float gap = 0;
    for (int k = 0; k < 3; ++k) { m.from[k] = own[k]; m.to[k] = w.off[k]; gap += (m.to[k] - m.from[k]) * (m.to[k] - m.from[k]); }
    gap = std::sqrt(gap);
    if (!std::isfinite(gap) || gap > 1.0f) return;  // not together at all: a change of place
    if (gap > 0.30f) for (int k = 0; k < 3; ++k) m.to[k] = m.from[k] + (m.to[k] - m.from[k]) * 0.30f / gap;
    m.deg = std::acos(std::clamp((m.d[0] + m.d[4] + m.d[8] - 1.0f) * 0.5f, -1.0f, 1.0f)) * 57.2958f;
    m.t = Now(); memcpy(m.eye, w.eye, 12); memcpy(m.f, w.f, 12); memcpy(m.u, w.u, 12);
    float back[9], dm[9], a[3], b[3];   // the same turn in the model's space
    FpMul3(rot, m.d, back);
    for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) dm[r * 3 + c] = back[r * 3] * rot[c * 3] + back[r * 3 + 1] * rot[c * 3 + 1] + back[r * 3 + 2] * rot[c * 3 + 2];
    for (int k = 0; k < 3; ++k) { a[k] = h[12 + k]; b[k] = m.to[0] * rot[k * 3] + m.to[1] * rot[k * 3 + 1] + m.to[2] * rot[k * 3 + 2]; }
    // The neck does a share of the turn, each joint from where the one below it went; what is left to the head's place is spread.
    float turn[3][9], pivot[3][3], put[3][3], low[16], up[16];
    if (!FpRead(low, mats + kFpNeck1 * 64, 64) || !FpRead(up, mats + kFpNeck2 * 64, 64)) return;
    const float share[3] = {g_fpNeckPct * 0.006f, g_fpNeckPct * 0.01f, 1.0f};
    {
        const float s = std::sin(m.deg / 57.2958f), ang = m.deg / 57.2958f;
        float e[3] = {dm[5] - dm[7], dm[6] - dm[2], dm[1] - dm[3]};  // the axis, for v * dm
        const float len = std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
        const bool axis = len > 1e-4f && s > 1e-3f;
        for (int q = 0; q < 2; ++q) {
            const float t = axis ? std::min(ang * share[q], 1.4f) : 0.0f, c = std::cos(t), sn = std::sin(t);
            const float x = axis ? e[0] / len : 0, y = axis ? e[1] / len : 0, z = axis ? e[2] / len : 0;
            const float r[9] = {c + x * x * (1 - c), x * y * (1 - c) + z * sn, x * z * (1 - c) - y * sn, x * y * (1 - c) - z * sn, c + y * y * (1 - c), y * z * (1 - c) + x * sn, x * z * (1 - c) + y * sn, y * z * (1 - c) - x * sn, c + z * z * (1 - c)};
            memcpy(turn[q], r, 36);
        }
        memcpy(turn[2], dm, 36);
        const float* at[3] = {low + 12, up + 12, a};
        float goal[3];
        for (int k = 0; k < 3; ++k) { pivot[0][k] = put[0][k] = at[0][k]; pivot[1][k] = at[1][k]; pivot[2][k] = at[2][k]; }
        for (int q = 1; q < 3; ++q) { float* to_ = q == 1 ? put[1] : goal; for (int c = 0; c < 3; ++c) { to_[c] = put[q - 1][c]; for (int k = 0; k < 3; ++k) to_[c] += (at[q][k] - at[q - 1][k]) * turn[q - 1][k * 3 + c]; } }
        for (int k = 0; k < 3; ++k) { const float left = g_fpNeckPct ? b[k] - goal[k] : 0; put[0][k] += left * 0.3f; put[1][k] += left * 0.7f; put[2][k] = b[k]; }
    }
    for (const FpMoveBone& mb : g_fpMoveBones) {
        const int i = mb.bone; const float* dm = turn[mb.part], *a = pivot[mb.part], *b = put[mb.part];
        float* x = reinterpret_cast<float*>(mats + i * 64), y[16];
        memcpy(y, x, 64);
        for (int r = 0; r < 4; ++r) {
            const float v[3] = {y[r * 4] - (r == 3 ? a[0] : 0), y[r * 4 + 1] - (r == 3 ? a[1] : 0), y[r * 4 + 2] - (r == 3 ? a[2] : 0)};
            for (int c = 0; c < 3; ++c) x[r * 4 + c] = v[0] * dm[c] + v[1] * dm[3 + c] + v[2] * dm[6 + c] + (r == 3 ? b[c] : 0);
        }
    }
    ++c_fpHoods;
    { float t[9]; FpMul3(B, m.d, t); memcpy(m.d, t, 36); memcpy(m.from, gameOwn, 12); }  // the hats are where the game has them, on the body as it was
    AcquireSRWLockExclusive(&g_fpHeadLock); g_fpMove = m; ReleaseSRWLockExclusive(&g_fpHeadLock);
}
// Hats. A model's shown place is +0x88 (3 doubles, 9 floats); its parts have their own, worked out from it (+0x40 count, +0x48 list and
// +0x50, +0x58; 0x1b0 each, place +0x60, axes +0x78; +0x10e set: stands on its own). Only from the model's own update.
#pragma pack(push, 4)
struct FpPlace { double p[3]; float a[9]; };
#pragma pack(pop)
static_assert(sizeof(FpPlace) == 60, "place");
struct FpHat { std::atomic<uint8_t*> mr; FpPlace game, mine, repGame, repMine; bool mirrored; uint32_t heldN; FpPlace rel; };  // game: what the game gave, mine: what was put there
static FpHat g_fpHats[256];
static std::atomic<int> g_fpHatN{0};
static FpHat* FpHatOf(uint8_t* mr, bool add) {
    if (!add && g_fpHatN.load(std::memory_order_relaxed) == 0) return nullptr;
    for (FpHat& h : g_fpHats) if (h.mr.load(std::memory_order_relaxed) == mr) return &h;
    if (add) for (FpHat& h : g_fpHats) { uint8_t* none = nullptr; if (h.mr.compare_exchange_strong(none, mr)) { ++g_fpHatN; memset(&h.mine, 0, sizeof h.mine); memset(&h.repMine, 0, sizeof h.repMine); h.heldN = 0; return &h; } }
    return nullptr;
}
// The place the game gave the model, also when the game left it alone since it was last moved here.
static FpPlace FpHatPlace(uint8_t* mr, FpHat* h) {
    FpPlace now; memcpy(&now, mr + 0x88, 60);
    if (h && !memcmp(&now, &h->mine, 60)) return h->game;
    if (h) h->game = now;
    return now;
}
static std::atomic<uint32_t> c_fpOwnPlace{0};
static void FpHatPut(uint8_t* mr, const FpPlace& to, bool all = false) {  // all: also the parts that stand on their own, when they are at the model (what is loaded in a gun)
    FpPlace from; memcpy(&from, mr + 0x88, 60);
    if (!memcmp(&from, &to, 60)) return;
    float d[9]; FpMulT3(from.a, to.a, d);
    for (int k = 0; k < 2; ++k) {
        int n = 0; uint8_t* list = nullptr; uint8_t part[0x110];
        if (!FpRead(&n, mr + 0x40 + k * 0x10, 4) || !FpRead(&list, mr + 0x48 + k * 0x10, 8) || n <= 0 || n > 64) continue;
        for (int i = 0; i < n; ++i) {
            uint8_t* p = list + size_t(i) * 0x1b0;
            if (!FpRead(part, p, sizeof part) || (part[0x10e] && !all)) continue;
            FpPlace a, b; memcpy(&a, part + 0x60, 60);
            if (part[0x10e]) { double q = 0; for (int c = 0; c < 3; ++c) q += (a.p[c] - from.p[c]) * (a.p[c] - from.p[c]); if (!(q < 0.8 * 0.8)) continue; ++c_fpOwnPlace; }
            FpMul3(a.a, d, b.a);
            const float v[3] = {float(a.p[0] - from.p[0]), float(a.p[1] - from.p[1]), float(a.p[2] - from.p[2])};
            for (int c = 0; c < 3; ++c) b.p[c] = to.p[c] + v[0] * d[c] + v[1] * d[3 + c] + v[2] * d[6 + c];
            memcpy(p + 0x60, &b, 60);
        }
    }
    memcpy(mr + 0x88, &to, 60);
}
// The owner's shown place (rep +0xa0) goes along. The game makes the model's box around that place (exe+0x237f430) and hands this box to
// every mesh (draw message +0x40, sent by exe+0x237e740), where the visibility test sets it at the model's place (exe+0x1c9b1d2). With only the model moved the
// way from the game's hand to the player's counted twice, and pieces vanished while the box, not the piece, was out of view (FP28 to FP30).
static void FpRepPut(uint8_t* mr, FpHat* h, const FpPlace& from, const FpPlace& to) {
    uint8_t* rep = *reinterpret_cast<uint8_t**>(mr + 0x28); FpPlace r;
    if (!h || !rep || rep == g_fpRep.load() || !FpRead(&r, rep + 0xa0, 60)) return;
    if (memcmp(&r, &h->repMine, 60)) h->repGame = r;  // else the game left it since
    r = h->repGame;
    double q = 0; for (int k = 0; k < 3; ++k) q += (r.p[k] - from.p[k]) * (r.p[k] - from.p[k]);
    if (!(q < 4.0)) return;
    float d[9]; FpMulT3(from.a, to.a, d);
    FpPlace o; FpMul3(r.a, d, o.a);
    const float v[3] = {float(r.p[0] - from.p[0]), float(r.p[1] - from.p[1]), float(r.p[2] - from.p[2])};
    for (int c = 0; c < 3; ++c) o.p[c] = to.p[c] + v[0] * d[c] + v[1] * d[3 + c] + v[2] * d[6 + c];
    memcpy(rep + 0xa0, &o, 60); h->repMine = o;
}
static bool FpGearPlace(FpHat* h, int cat, const FpHeadMove& m, FpPlace& to);  // fp_gear.inc: in the hand
static std::atomic<uint8_t*> g_fpGlassMr{nullptr};
static void FpGlassSay(const FpPlace& g, const FpPlace& to, const FpHeadMove& m) {
    if (g_fpGlassTrace <= 0) return; --g_fpGlassTrace;
    const float W[9] = {m.u[1] * m.f[2] - m.u[2] * m.f[1], m.u[2] * m.f[0] - m.u[0] * m.f[2], m.u[0] * m.f[1] - m.u[1] * m.f[0], m.u[0], m.u[1], m.u[2], m.f[0], m.f[1], m.f[2]};
    float L[9]; for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) L[r * 3 + c] = to.a[r * 3] * W[c * 3] + to.a[r * 3 + 1] * W[c * 3 + 1] + to.a[r * 3 + 2] * W[c * 3 + 2];
    double sam[3] = {}; bool shown = false; FpSamPos(sam, &shown); float a[3], b[3];
    for (int k = 0; k < 3; ++k) { a[k] = float(g.p[k] - sam[k]) - m.from[k]; b[k] = float(to.p[k] - sam[k]) - m.eye[k]; }
    auto in = [&](const float* v, int r) { return (v[0] * W[r * 3] + v[1] * W[r * 3 + 1] + v[2] * W[r * 3 + 2]) * 100; };
    Log("GLASS from the head joint %.1f %.1f %.1f cm, from the eyes %.1f %.1f %.1f, axes %.2f %.2f %.2f / %.2f %.2f %.2f, move %.0f ms old, turned %.0f", in(a, 0), in(a, 1), in(a, 2), in(b, 0), in(b, 1), in(b, 2), L[3], L[4], L[5], L[6], L[7], L[8], (Now() - m.t) * 1000, m.deg);
}
static void FpHatFollow(uint8_t* mr, FpHat* h, bool hat, int glass = 0) {
    FpHeadMove m;
    if (hat && FpMoveGet(m)) {
        const bool fresh = !h;
        if (!h && !(h = FpHatOf(mr, true))) return;
        const FpPlace g = FpHatPlace(mr, h);
        FpPlace to; FpMul3(g.a, m.d, to.a);
        for (int k = 0; k < 3; ++k) to.p[k] = g.p[k] + m.to[k] - m.from[k];
        if (glass) {  // by the eyes, not by the joint: how far the eyes are from it is a setting
            const float up = g_fpGlassUp / 1000.0f, on = (g_fpGlassGap + (glass == 3 ? 14 : 0) - g_fpGlassFwd) / 1000.0f;  // the Ludens frame bends back past the eyes, where nothing is drawn nearer than HideNear
            for (int k = 0; k < 3; ++k) to.p[k] = g.p[k] - m.from[k] + m.eye[k] + m.f[k] * on - m.u[k] * up;
        }
        if (glass) { AcquireSRWLockExclusive(&g_fpHeadLock); memcpy(g_fpGlassF, m.f, 12); if (g_fpLeft == 1) FpMirV(g_fpMirror.n, g_fpGlassF); g_fpGlassT = Now(); ReleaseSRWLockExclusive(&g_fpHeadLock); }
        if (glass) { g_fpGlassMr = mr; FpGlassSay(g, to, m); }
        FpGearPlace(h, glass ? 0 : 1, m, to);
        FpHatPut(mr, to); FpRepPut(mr, h, g, to); h->mine = to; ++c_fpHats;
        static std::atomic<int> says{0};
        if (fresh && says++ < 40) Log("FPB hat %p now goes with your head: turned %.0f degrees", mr, m.deg);
    } else if (h) { const FpPlace g = FpHatPlace(mr, h); FpHatPut(mr, g); h->mr = nullptr; --g_fpHatN; }
}

static std::string FpBonesOf(uint8_t* mr);
static uint8_t* FpSmrType();
static float FpTwistBy(float gameYaw) {
    AcquireSRWLockShared(&g_fpHeadLock); const auto w = g_fpTwistWant; ReleaseSRWLockShared(&g_fpHeadLock);
    if (!g_fpOn || !g_fpWith || w.w <= 0 || Now() - w.t > 0.25 || g_fpSeg.empty()) return 0;
    const float a = std::clamp(FpWrap(w.at - gameYaw), -FpTwist::kMost, FpTwist::kMost) * w.w; return std::fabs(a) < 0.004f ? 0.0f : g_fpLeft == 1 ? -a : a;
}
static bool FpTurnGet(FpTurnNow& t) { AcquireSRWLockShared(&g_fpHeadLock); t = g_fpTurnNow; ReleaseSRWLockShared(&g_fpHeadLock); return g_fpOn && t.on && Now() - t.t < 0.25; }
static FpPlace FpTurnPlace(const FpTurnNow& t, const FpPlace& g) {
    double s[3]; bool shown; if (!FpSamPos(s, &shown)) memcpy(s, t.at, 24);
    FpPlace o; FpMul3(g.a, t.b, o.a); const float v[3] = {float(g.p[0] - s[0]) - t.from[0], float(g.p[1] - s[1]) - t.from[1], float(g.p[2] - s[2]) - t.from[2]};
    for (int c = 0; c < 3; ++c) o.p[c] = s[c] + t.to[c] + v[0] * t.b[c] + v[1] * t.b[3 + c] + v[2] * t.b[6 + c];
    return o;
}
#include "fp_hands.inc"
static void FpSkeleton(uint8_t* skel, size_t n, const uint8_t* bones) {  // under g_fpSkinLock
    g_fpSkel = skel; g_fpSkelOk = false; g_fpHeadBones.clear(); g_fpMoveBones.clear();
    uint8_t* joints = nullptr;
    std::vector<uint8_t> j(n * 0x10);
    float l[3][3] = {};
    bool ok = n > 31 && FpRead(&joints, skel + 0x28, 8) && FpRead(j.data(), joints, j.size());
    for (int i = 0; ok && i < 3; ++i) ok = FpRead(l[i], bones + (kFpNeck1 + i) * 0x30 + 0x10, 12);
    auto parent = [&](int i) { return int(*reinterpret_cast<int16_t*>(j.data() + i * 0x10 + 8)); };
    auto len = [&](int i) { return std::sqrt(l[i][0] * l[i][0] + l[i][1] * l[i][1] + l[i][2] * l[i][2]); };
    if (ok) ok = parent(kFpHead) == kFpNeck2 && parent(kFpNeck2) == kFpNeck1 && std::fabs(len(0) - 0.215f) < 0.02f && std::fabs(len(1) - 0.060f) < 0.01f && std::fabs(len(2) - 0.085f) < 0.01f;
    if (ok) {
        std::vector<char> in(n, 0);
        in[kFpHead] = 1;
        for (size_t i = kFpHead; i < n; ++i) { const int p = parent(int(i)); if (p >= 0 && p < int(i) && in[p]) in[i] = 1; if (in[i]) g_fpHeadBones.push_back(int(i)); }
        // By parents; helper bones made by the game (JNT_C_B_007_Neck_0_PRO, JNT_C_B_006_Hoodneck_0_PRO) may hang elsewhere: by name.
        std::vector<int> part(n, -1);
        std::string l;
        for (size_t i = 0; i < n; ++i) {
            const int p = parent(int(i));
            char t[48] = {}; uint8_t* a = *reinterpret_cast<uint8_t**>(j.data() + i * 0x10);
            for (int k = 0; a && k < 47 && FpRead(t + k, a + k, 1) && t[k] > 32 && t[k] < 127; ++k) {}
            t[47] = 0; for (char& ch : t) if (ch && !(ch > 32 && ch < 127)) ch = 0;
            const bool neck = strstr(t, "Neck") || strstr(t, "neck");
            part[i] = in[i] ? 2 : i == size_t(kFpNeck2) ? 1 : i == size_t(kFpNeck1) ? 0 : p >= 0 && p < int(i) && part[p] >= 0 ? part[p] : neck && strstr(t, "_007_") ? 1 : neck ? 0 : -1;
            if (part[i] >= 0) { g_fpMoveBones.push_back({int(i), part[i]}); if (l.size() < 1200) l += " " + std::to_string(i) + ":" + t + (part[i] == 0 ? "(low)" : part[i] == 1 ? "(up)" : "(head)"); }
        }
        Log("FPB bones that go with the head:%s", l.c_str());
    }
    g_fpSkelOk = ok;
    Log("FPB Sam's skeleton: %zu bones, head %s (parents %d %d %d, lengths %.3f %.3f %.3f), %zu bones in the head", n, ok ? "found" : "NOT FOUND, fixed eye height is used", n > 31 && joints ? parent(kFpNeck1) : -9,
        n > 31 && joints ? parent(kFpNeck2) : -9, n > 31 && joints ? parent(kFpHead) : -9, len(0), len(1), len(2), g_fpHeadBones.size());
}
// ---- hiding. The game can switch any model off for the camera: exe+0x23a8e20 gives every part's byte +0x10d (0 hidden, 255 shown),
// marks the owner changed (exe+0x2377010, 2) and wakes it (exe+0x1c6af30); the parts' meshes are then switched off, which part
// +0x10c shows. FP2 shrank the parts' places instead, which the drawing of these models does not read (exe+0x23a6daa).
using FpVisFn = void(__fastcall*)(uint8_t* mr);
using FpNotifyFn = void(__fastcall*)(uint8_t* rep, uint32_t what);
using FpWakeFn = void(__fastcall*)(uint8_t* obj);
// exe+0x2395de0: one part's meshes off, or on again with the value in part +0x1a8. The three above only change what the next build of
// the meshes starts with (FP3's log: 6 of the 8 models on the head stayed drawn), this changes what is there.
using FpPartFn = void(__fastcall*)(uint8_t* part, bool on);
static FpPartFn g_fpPart = nullptr;
// FP71: the value is a mask that goes into every drawn mesh (exe+0x1d914d0 writes it at each instance's +0x50), one bit per kind of view: with only the
// shadows' bit left the head is not in the picture and still throws its shadow. 0: nothing at all.
// Measured 12-30: 1 = left eye, 2 = right eye, 4 = the sun's shadow. So 252 = everything but the two eyes.
static std::atomic<int> g_fpHeadMask{252};  // lab: headmask
struct FpHidden { int to = 0; double asked = 0; int n = 0; struct { uint8_t* part; uint8_t val; } was[96]; };  // what each part had before
static FpVisFn g_fpVis = nullptr; static FpNotifyFn g_fpNotify = nullptr; static FpWakeFn g_fpWake = nullptr;
static bool FpHideReady() {
    static int st = 0;
    if (!st) {
        g_fpVis = reinterpret_cast<FpVisFn>(g_sigs[S_FPVIS].at); g_fpNotify = reinterpret_cast<FpNotifyFn>(g_sigs[S_FPNOTIFY].at); g_fpWake = reinterpret_cast<FpWakeFn>(g_sigs[S_FPWAKE].at);
        g_fpPart = reinterpret_cast<FpPartFn>(g_sigs[S_FPPART].at);
        st = g_fpVis && g_fpNotify && g_fpWake && g_fpPart ? 1 : -1;
        if (st < 0) Log("FPB a function for hiding is missing (%p %p %p): Sam's head stays visible", g_fpVis, g_fpNotify, g_fpWake);
    }
    return st > 0;
}
// Hides the parts of a model that `which` picks; asks again when one is still being drawn after a while. Only from the model's own update.
template <class W> static int FpHideParts(uint8_t* mr, uint8_t* rep, FpHidden& h, W which, uint8_t to = 0) {
    h.to = to;
    int n = 0, hid = 0; uint8_t** list = nullptr, *ptr[256];
    if (!FpHideReady() || !FpRead(&n, mr + 0x60, 4) || !FpRead(&list, mr + 0x68, 8) || n <= 0 || n > 256 || !FpRead(ptr, list, size_t(n) * 8)) return 0;
    bool changed = false, drawn = false, off = false;
    for (int i = 0; i < n; ++i) {
        uint8_t* p = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(ptr[i]) & ~uintptr_t(3));
        uint8_t b[2];  // +0x10c being drawn, +0x10d shown or hidden
        if (!FpRead(b, p + 0x10c, 2) || !which(p)) continue;
        ++hid;
        int k = 0; while (k < h.n && h.was[k].part != p) ++k;
        if (b[1] != to) {
            if (k < 96) { if (k == h.n) h.n = k + 1; h.was[k].part = p; if (b[0] != to || !to) h.was[k].val = b[0]; }
            p[0x10d] = to; changed = true;
        }
        if (b[0] && b[0] != to) {  // one that the game itself has switched off (0) stays off
            drawn = drawn || b[1] == to;
            if (to) { if (k < h.n && !h.was[k].val) h.was[k].val = b[0]; p[0x1a8] = to; }
            g_fpPart(p, to != 0); off = true;
        }
    }
    const double now = Now();
    if (off) _InterlockedOr(reinterpret_cast<volatile long*>(rep + 0x1a4), 0x1000000);  // as the game does after that call
    if (changed || (drawn && now - h.asked > 0.25)) { h.asked = now; g_fpNotify(rep, 2); g_fpWake(rep + 0x10); }
    if (drawn) ++c_fpStillDrawn;
    c_fpHid += uint32_t(hid);
    return hid;
}
// Gives a model's parts back what they had. Only from the model's own update.
static void FpShowParts(uint8_t* mr, uint8_t* rep, FpHidden& h) {
    int n = 0; uint8_t** list = nullptr, *ptr[256];
    if (h.n && FpHideReady() && FpRead(&n, mr + 0x60, 4) && FpRead(&list, mr + 0x68, 8) && n > 0 && n <= 256 && FpRead(ptr, list, size_t(n) * 8)) {
        g_fpVis(mr);  // the game's own value for every part
        for (int i = 0; i < n; ++i) {
            uint8_t* p = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(ptr[i]) & ~uintptr_t(3));
            for (int k = 0; k < h.n; ++k) if (h.was[k].part == p && h.was[k].val && p[0x10d]) { p[0x1a8] = h.was[k].val; if (!h.to || p[0x10c]) g_fpPart(p, true); }
        }
        _InterlockedOr(reinterpret_cast<volatile long*>(rep + 0x1a4), 0x1000000);
    }
    h.n = 0;
}
// ---- which parts of a body model are the head: by the bones their meshes hang on. Layouts from the game's own type data:
// Skeleton +0x20 count, +0x28 joints (0x10 each: name +0, int16 parent +8). Part +0x10 bone it is fixed to (-1 none), +0xe0 mesh.
// LodMeshResource +0x88 count, +0x90 list (0x10 each, mesh first). MultiMeshResource +0x80, +0x88 list of meshes.
// RegularSkinnedMeshResource +0x98 joint bindings (+0x20 count, +0x28 uint16 joints), +0xa0 bone boxes (+0x20 count, +0x28 boxes of
// 0x20, +0x30 count, +0x38 uint16 indices, +0x40 uses them). An empty box: nothing of the mesh hangs on that bone.
// The game frees things and puts others at the same address, so everything remembered by address carries a mark of what was there.
static uint64_t FpMix(uint64_t h, const void* d, size_t n) { for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<const uint8_t*>(d)[i]) * 0x100000001b3ull; return h; }
static uint64_t FpSkelMark(uint8_t* skel) {
    int n = 0; uint8_t* joints = nullptr; uint8_t j[0x50] = {};
    if (!skel || !FpRead(&n, skel + 0x20, 4) || !FpRead(&joints, skel + 0x28, 8) || !joints || n < 1 || n > 1024) return 1;
    const int first = std::min(n, 4);
    if (!FpRead(j, joints, size_t(first) * 0x10) || !FpRead(j + 0x40, joints + size_t(n - 1) * 0x10, 0x10)) return 1;
    return FpMix(FpMix(FpMix(0xcbf29ce484222325ull, &n, 4), &joints, 8), j, sizeof j);
}
struct FpHeadSet { uint64_t mark = 0; int n = 0, head = -1; std::vector<char> in, near_; std::vector<std::string> name; };  // in: head and below; near_: neck too
static SRWLOCK g_fpMeshLock = SRWLOCK_INIT;
static std::unordered_map<uint8_t*, FpHeadSet>* g_fpSets = nullptr;     // by skeleton
static std::unordered_map<uint64_t, int>* g_fpMeshHead = nullptr;      // by mesh and skeleton: 1 head, 2 on the neck bones alone
static std::string g_fpHeadName;                                       // the name of Sam's head bone, for other skeletons
static const FpHeadSet* FpSetOf(uint8_t* skel) {  // under g_fpMeshLock
    if (!g_fpSets) { g_fpSets = new std::unordered_map<uint8_t*, FpHeadSet>; g_fpMeshHead = new std::unordered_map<uint64_t, int>; }
    auto it = g_fpSets->find(skel);
    const uint64_t mark = FpSkelMark(skel);
    if (it != g_fpSets->end() && it->second.mark == mark) return &it->second;
    FpHeadSet s; s.mark = mark; uint8_t* joints = nullptr;
    if (!FpRead(&s.n, skel + 0x20, 4) || s.n < 1 || s.n > 1024 || !FpRead(&joints, skel + 0x28, 8)) s.n = 0;
    std::vector<uint8_t> j(size_t(s.n) * 0x10);
    if (s.n && !FpRead(j.data(), joints, j.size())) s.n = 0;
    s.in.assign(s.n, 0); s.near_.assign(s.n, 0); s.name.resize(s.n);
    auto parent = [&](int i) { return int(*reinterpret_cast<int16_t*>(j.data() + i * 0x10 + 8)); };
    for (int i = 0; i < s.n; ++i) {
        char t[48] = {}; uint8_t* a = *reinterpret_cast<uint8_t**>(j.data() + i * 0x10);
        for (int k = 0; a && k < 47 && FpRead(t + k, a + k, 1) && t[k] > 32 && t[k] < 127; ++k) {}
        for (char& ch : t) if (ch && !(ch > 32 && ch < 127)) ch = 0;
        s.name[i] = t;
    }
    if (skel == g_fpSkel && g_fpSkelOk && s.n > kFpHead) { s.head = kFpHead; if (!s.name[kFpHead].empty()) g_fpHeadName = s.name[kFpHead]; }
    else if (!g_fpHeadName.empty()) for (int i = 0; i < s.n; ++i) if (s.name[i] == g_fpHeadName) { s.head = i; break; }
    if (s.head >= 0) {
        s.in[s.head] = 1;
        for (int i = s.head + 1; i < s.n; ++i) { const int p = parent(i); if (p >= 0 && p < i && s.in[p]) s.in[i] = 1; }
        s.near_ = s.in;
        int p = parent(s.head);
        for (int k = 0; k < 2 && p > 0; ++k) { s.near_[p] = 1; p = parent(p); }  // the two neck bones
    }
    std::string l;
    for (int i = 0; i < s.n; ++i) if (s.near_[i]) l += " " + std::to_string(i) + ":" + s.name[i];
    Log("FPB skeleton %p: %d bones, head bone %d, head and neck:%s", skel, s.n, s.head, l.c_str());
    return &(*g_fpSets)[skel].operator=(std::move(s));
}
static void FpMeshJoints(uint8_t* mesh, int depth, std::vector<char>& use, std::string& what) {
    uint8_t* vt = nullptr; int n = 0; uint8_t* list = nullptr;
    if (!mesh || depth > 4 || !FpRead(&vt, mesh, 8)) return;
    const uintptr_t kind = uintptr_t(vt - g_base);
    if (kind == 0x3bbc630 || kind == 0x3bbc868) {
        const bool lod = kind == 0x3bbc630; const size_t at = lod ? 0x88 : 0x80, step = lod ? 0x10 : 8;
        if (depth == 0) what += lod ? "lod" : "multi";
        if (!FpRead(&n, mesh + at, 4) || !FpRead(&list, mesh + at + 8, 8) || n < 0 || n > 64) return;
        for (int i = 0; i < n; ++i) { uint8_t* m = nullptr; if (FpRead(&m, list + i * step, 8)) FpMeshJoints(m, depth + 1, use, what); }
        return;
    }
    if (kind != 0x3c11e80 && kind != 0x3c112b8) { char t[32]; sprintf_s(t, " type+%llx", (unsigned long long)kind); if (what.size() < 60) what += t; return; }
    uint8_t* bind = nullptr, *box = nullptr;
    FpRead(&bind, mesh + 0x98, 8); FpRead(&box, mesh + 0xa0, 8);
    std::vector<uint16_t> joint, idx; std::vector<float> b;
    if (bind && FpRead(&n, bind + 0x20, 4) && FpRead(&list, bind + 0x28, 8) && n > 0 && n <= 1024) { joint.resize(n); if (!FpRead(joint.data(), list, size_t(n) * 2)) joint.clear(); }
    if (box && FpRead(&n, box + 0x20, 4) && FpRead(&list, box + 0x28, 8) && n > 0 && n <= 1024) { b.resize(size_t(n) * 8); if (!FpRead(b.data(), list, size_t(n) * 32)) b.clear(); }
    uint8_t uses = 0;
    if (box && FpRead(&uses, box + 0x40, 1) && uses && FpRead(&n, box + 0x30, 4) && FpRead(&list, box + 0x38, 8) && n > 0 && n <= 1024) { idx.resize(n); if (!FpRead(idx.data(), list, size_t(n) * 2)) idx.clear(); }
    const size_t boxes = b.size() / 8;
    auto full = [&](size_t i) { const float* v = b.data() + i * 8; return v[0] <= v[4] && v[1] <= v[5] && v[2] <= v[6] && std::fabs(v[0]) < 100 && std::fabs(v[6]) < 100; };
    int hits = 0;
    auto mark = [&](size_t j) { if (j < use.size()) { use[j] = 1; ++hits; } };
    if (idx.size() == use.size() && boxes < idx.size()) { for (size_t j = 0; j < idx.size(); ++j) if (idx[j] < boxes && full(idx[j])) mark(j); }
    else for (size_t i = 0; i < boxes; ++i) if (full(i)) { if (uses) { if (i < idx.size()) mark(idx[i]); } else mark(boxes == joint.size() ? joint[i] : i); }
    if (!hits) for (uint16_t j : joint) mark(j);
    if (what.size() < 60) { char t[64]; sprintf_s(t, " skin(%zu joints, %zu boxes%s, %d used)", joint.size(), boxes, uses ? " idx" : "", hits); what += t; }
}
// FP78: is a mesh see-through all over? Each drawing step has a kind (+0x38): 18 blends over the picture, 3 to 5 are solid (measured 12-31 on all 46 parts).
static bool FpAllGlass(uint8_t* mesh, int depth = 0, int* why = nullptr) {
    static int none; if (!why) why = &none; *why = 0; const auto no = [&](int a, int b = 0) { *why = a * 1000 + b; return false; };
    uint8_t* vt = nullptr, *list = nullptr; int n = 0;
    if (!mesh || depth > 4 || !FpRead(&vt, mesh, 8)) return no(1);
    const uintptr_t kind = uintptr_t(vt - g_base);
    if (kind == 0x3bbc630 || kind == 0x3bbc868) {
        const bool lod = kind == 0x3bbc630; const size_t at = lod ? 0x88 : 0x80, step = lod ? 0x10 : 8; int some = 0;
        if (!FpRead(&n, mesh + at, 4) || !FpRead(&list, mesh + at + 8, 8) || n < 1 || n > 64) return no(2, n);
        for (int i = 0; i < n; ++i) { uint8_t* m = nullptr, *is = nullptr; if (!FpRead(&m, list + i * step, 8) || !m || !FpRead(&is, m, 8)) continue; ++some; if (!FpAllGlass(m, depth + 1, why)) return false; }  // a level may be empty or lead nowhere (the visor: seen 12-31)
        return some > 0 || no(3);
    }
    if ((kind != 0x3c11e80 && kind != 0x3c112b8) || !FpRead(&n, mesh + 0xf8, 4) || !FpRead(&list, mesh + 0x100, 8) || n < 1 || n > 64) return no(4, n);
    for (int g = 0; g < n; ++g) {
        uint8_t* sg = nullptr, *fx = nullptr, *sets = nullptr; int ns = 0; bool blends = false;
        if (!FpRead(&sg, list + g * 8, 8) || !sg || !FpRead(&fx, sg + 0x20, 8) || !fx || !FpRead(&ns, fx + 0x28, 4) || !FpRead(&sets, fx + 0x30, 8) || ns < 1 || ns > 8) return no(5, ns);
        for (int i = 0; i < ns; ++i) {
            uint8_t* t = nullptr; int nt = 0; if (!FpRead(&nt, sets + i * 0x60, 4) || !FpRead(&t, sets + i * 0x60 + 8, 8) || nt < 0 || nt > 64) return no(6, nt);
            for (int k = 0; k < nt; ++k) { int kd = -1; if (!FpRead(&kd, t + k * 0xb0 + 0x38, 4) || (kd >= 3 && kd <= 5)) return no(7, kd); blends = blends || kd == 18; }
        }
        if (!blends) return no(8, ns);
    }
    return true;
}
static bool FpIsHeadPart(uint8_t* p, uint8_t* skel, bool* fresh = nullptr, std::string* text = nullptr) {
    uint8_t* mesh = nullptr; int bone = -1;
    if (!skel || !FpRead(&mesh, p + 0xe0, 8) || !mesh || !FpRead(&bone, p + 0x10, 4)) return false;
    uint8_t about[0x20] = {}; FpRead(about, mesh + 0x88, sizeof about);  // its lists: LODs, joints, bone boxes
    AcquireSRWLockExclusive(&g_fpMeshLock);
    const FpHeadSet* s = FpSetOf(skel);
    uint64_t key = FpMix(s->mark, about, sizeof about); key = FpMix(key, &mesh, 8); key = FpMix(key, &skel, 8); key = FpMix(key, &bone, 4); const bool everything = g_fpHide == 1; key = FpMix(key, &everything, 1);
    bool head = false, neck = false;
    auto it = g_fpMeshHead->find(key);
    if (it != g_fpMeshHead->end()) { head = it->second == 1; neck = it->second == 2; }
    else {
        std::vector<char> use(s->n, 0); std::string what, names;
        if (bone >= 0 && bone < s->n) { use[bone] = 1; what = "fixed "; }
        FpMeshJoints(mesh, 0, use, what);
        int all = 0, in = 0, nearby = 0;
        for (int i = 0; i < s->n; ++i) if (use[i]) { ++all; in += s->in[i]; nearby += s->near_[i]; if (all <= 5) names += " " + (s->name[i].empty() ? std::to_string(i) : s->name[i]); }
        head = in > 0 && nearby == all;
        if (everything && !head && in > 0 && nearby > in && all <= 14) head = true;  // a raised hood: on the head, the neck and the shoulders
        // The oxygen mask's visor: glass on the neck bones alone. From inside it makes everything dark, and in other colours for each eye. The mask's hood stays.
        int throat = 0; for (int i = 0; i < s->n; ++i) if (use[i] && (s->in[i] || s->name[i].find("_Neck") != std::string::npos)) ++throat;
        neck = !head && all && throat == all;
        if (g_fpMeshHead->size() > 4096) g_fpMeshHead->clear();
        (*g_fpMeshHead)[key] = head ? 1 : neck ? 2 : 0;
        if (fresh) *fresh = true;
        if (text) { char t[80]; sprintf_s(t, "%d bones, %d of the head, %d head or neck:", all, in, nearby); *text = what + " | " + t + names + (head ? "  HEAD, hidden" : neck ? "  neck only" : ""); }
    }
    ReleaseSRWLockExclusive(&g_fpMeshLock);
    // Asked every time: the materials of a mesh can come later than the mesh.
    int why = 0; const bool keep = g_fpVisor && !everything, glass = neck && !keep && FpAllGlass(mesh, 0, &why);
    if (neck && !keep && !glass) { static struct { uint8_t* m; int w; } told[8] = {}; static int k = 0; bool had = false; for (auto& t : told) had = had || (t.m == mesh && t.w == why); if (!had && k < 24) { told[k++ & 7] = {mesh, why}; Log("FPB   neck part, mesh %p: no glass (%d)", mesh, why); } }
    if (glass) { head = true; static uint8_t* said[8] = {}; static int k = 0; if (std::find(said, said + 8, mesh) == said + 8) { said[k++ & 7] = mesh; Log("FPB   the mask's visor, mesh %p: hidden", mesh); } }
    return head;
}
// The skeleton a skinned model stands on.
static uint8_t* FpSkelOf(uint8_t* smr) {
    int flip = 0; uint8_t* skel = nullptr;
    return FpRead(&flip, smr + 0x260, 4) && FpRead(&skel, smr + 0x180 + (flip & 1) * 0x70 + 0x20, 8) ? skel : nullptr;
}
static std::atomic<int> g_fpPartLogs{0};
static std::atomic<uint64_t> g_fpBodyOff{0};  // lab bodyoff: parts of Sam's body model by number, off as well
static int FpHideHeadParts(uint8_t* mr, uint8_t* rep, FpHidden& h, const char* who) {
    uint8_t* skel = FpSkelOf(mr);
    int i = 0; const uint64_t off = *who == 'S' ? g_fpBodyOff.load() : 0;
    return FpHideParts(mr, rep, h, [&](uint8_t* p) {
        bool fresh = false; std::string t;
        const bool head = FpIsHeadPart(p, skel, &fresh, &t);
        if (fresh && ++g_fpPartLogs < 400) Log("FPB   %s part %d: %s", who, i, t.c_str());
        const bool lab = i < 64 && (off >> i & 1); ++i;
        return head || lab;
    }, uint8_t(g_fpHeadMask.load()));
}
static std::atomic<uint8_t*> g_fpSmrType{nullptr};
// The game draws cloth from the outside only. The side is chosen per technique of a material: shading group +0x20 the render effect,
// that one's technique sets (+0x28 count, +0x30 list, 0x60 each), their techniques (+0 count, +8 list, 0xb0 each): +0 state word,
// bits 11 and 12 the cull mode (0 off), +0x38 the kind (25 = shadow map, left alone). Pipelines are made from it when a part is set up.
struct FpSides { int one = 0, both = 0; };
static FpSides FpMaterialSides(uint8_t* mesh, int groups, bool open, size_t at = 0x100) {
    FpSides r; uint8_t** list = nullptr;
    if (groups < 1 || groups > 64 || !FpRead(&list, mesh + at, 8) || !list) return r;
    for (int g = 0; g < groups; ++g) {
        uint8_t* sg = nullptr, *fx = nullptr, *sets = nullptr; int ns = 0;
        if (!FpRead(&sg, list + g, 8) || !sg || !FpRead(&fx, sg + 0x20, 8) || !fx || !FpRead(&ns, fx + 0x28, 4) || !FpRead(&sets, fx + 0x30, 8) || ns < 1 || ns > 8) continue;
        for (int i = 0; i < ns; ++i) {
            uint8_t* t = nullptr; int nt = 0;
            if (!FpRead(&nt, sets + i * 0x60, 4) || !FpRead(&t, sets + i * 0x60 + 8, 8) || nt < 1 || nt > 64) continue;
            for (int k = 0; k < nt; ++k) {
                uint8_t* x = t + k * 0xb0; uint16_t state = 0; int kind = -1;
                if (!FpRead(&state, x, 2) || !FpRead(&kind, x + 0x38, 4) || kind < 0 || kind > (g_fpLeftSides ? 25 : 24)) continue;
                if (open && (state & 0x1800)) { state &= uint16_t(~0x1800); *reinterpret_cast<volatile uint16_t*>(x) = state; ++r.both; ++r.one; }
                else if (state & 0x1800) ++r.one; else ++r.both;
            }
        }
    }
    return r;
}
// For the log: how the materials of a (level of detail) mesh are drawn now.
static FpSides FpSidesOf(uint8_t* mesh, int depth = 0, bool open = false) {
    FpSides r; uint8_t* vt = nullptr, *list = nullptr; int n = 0;
    if (!mesh || depth > 4 || !FpRead(&vt, mesh, 8)) return r;
    const uintptr_t kind = uintptr_t(vt - g_base);
    if (kind == 0x3bbc630 || kind == 0x3bbc868) {
        const bool lod = kind == 0x3bbc630; const size_t at = lod ? 0x88 : 0x80, step = lod ? 0x10 : 8;
        if (!FpRead(&n, mesh + at, 4) || !FpRead(&list, mesh + at + 8, 8) || n < 0 || n > 64) return r;
        for (int i = 0; i < n; ++i) { uint8_t* m = nullptr; if (FpRead(&m, list + i * step, 8)) { const FpSides s = FpSidesOf(m, depth + 1, open); r.one += s.one; r.both += s.both; } }
    } else if ((kind == 0x3c11e80 || kind == 0x3c112b8) && FpRead(&n, mesh + 0xf8, 4)) r = FpMaterialSides(mesh, n, open);
    return r;
}
// Left-handed: the magazine on the gun hangs on it and never comes by itself. Entity +0xb8 its model, +0x60, +0x2d8, +0x28 the mesh (found 12-31).
static void FpMagOpen(uint8_t* e) {
    static uint8_t* was = nullptr; if (!g_fpLeftSides || !e || e == was) return;
    static const int way[3][5] = {{0xb8, 0x60, 0x2d8, 0x28, 0}, {0x70, 0x60, 0x250, 0x30, 0}, {0x180, 0x3f0, 0x80, 0, 0}};  // the loose one; by the gun it belongs to; its hard mesh
    for (int w = 0; w < 3; ++w) {
        uint8_t* p = e, *vt = nullptr; bool ok = true; for (int k = 0; ok && way[w][k]; ++k) ok = FpRead(&p, p + way[w][k], 8) && p;
        if (!ok || !FpRead(&vt, p, 8)) continue; if (w == 0) was = e;
        int n = 0; const uintptr_t kind = uintptr_t(vt) - uintptr_t(g_base); const FpSides s = kind == 0x3bbce58 ? FpRead(&n, p + 0x88, 4) ? FpMaterialSides(p, n, true, 0xa0) : FpSides{} : FpSidesOf(p, 0, true);
        static int says = 0; if (says++ < 60) Log("FPB left-handed: magazine %p way %d, mesh %p class %llx, %d steps opened of %d", e, w, p, (unsigned long long)kind, s.one, s.both);
    }
}
// Left-handed: the drawn things that become their mirror image are from here on drawn from both sides, every level of detail of them.
static void FpMirrorOpen(uint8_t* mr) {
    if (!g_fpLeftSides) return;
    static std::unordered_map<uint8_t*, char> done; static SRWLOCK lock = SRWLOCK_INIT; static int says = 0;
    int n = 0; uint8_t** list = nullptr, *ptr[24]; if (!FpRead(&n, mr + 0x60, 4) || !FpRead(&list, mr + 0x68, 8) || n <= 0 || n > 24 || !FpRead(ptr, list, size_t(n) * 8)) return;
    for (int i = 0; i < n; ++i) {
        uint8_t* q = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(ptr[i]) & ~uintptr_t(3)), *mesh = nullptr; if (!q || !FpRead(&mesh, q + 0xe0, 8) || !mesh) continue;
        AcquireSRWLockExclusive(&lock); const bool fresh = done.emplace(mesh, 1).second; ReleaseSRWLockExclusive(&lock); if (!fresh) continue;
        const FpSides s = FpSidesOf(mesh, 0, true); if (says++ < 60) Log("FPB left-handed: mirrored thing %p part %d, mesh %p, %d steps opened of %d", mr, i, mesh, s.one, s.both + (s.one > s.both ? s.one - s.both : 0));
    }
}
// A raised hood: one small mesh on the head, the neck and the body (Sam's hangs on spine, neck, head and shoulders). Names are not
// known yet at this point, so by the bones' numbers, which are the same for everyone on this skeleton: other people's hoods get it too.
static std::unordered_map<uint8_t*, FpSides> g_fpOpened; static SRWLOCK g_fpOpenedLock = SRWLOCK_INIT;  // lab
static std::unordered_map<uint8_t*, uint8_t*> g_fpHardOf;  // lab: effect -> the mesh it came with, under g_fpOpenedLock
static void FpHardOpen(uint8_t* mesh) {
    int n = 0; if (!g_fpLeftSides || !FpRead(&n, mesh + 0x88, 4)) return;
    const FpSides s = FpMaterialSides(mesh, n, true, 0xa0);
    uint8_t* vt = nullptr, **list = nullptr; FpRead(&vt, mesh, 8);
    static std::atomic<int> all{0}; const int c = ++all; if (c <= 8 || c % 1000 == 0) Log("FPB left-handed: hard mesh %d %p class %llx, %d materials, %d steps opened of %d", c, mesh, (unsigned long long)(vt - g_base), n, s.one, s.both);
    if (n < 1 || n > 64 || !FpRead(&list, mesh + 0xa0, 8) || !list) return;
    AcquireSRWLockExclusive(&g_fpOpenedLock);
    for (int i = 0; i < n; ++i) { uint8_t* sg = nullptr, *fx = nullptr; if (FpRead(&sg, list + i, 8) && sg && FpRead(&fx, sg + 0x20, 8) && fx) g_fpHardOf[fx] = mesh; }
    ReleaseSRWLockExclusive(&g_fpOpenedLock);
}
static void FpHoodInside(uint8_t* mesh, int groups) {
    uint8_t* vt = nullptr, *box = nullptr; int nb = 0, ni = 0;
    if (!(g_fpInside || g_fpLeftSides) || !mesh || !FpRead(&vt, mesh, 8)) return;
    const uintptr_t kind = uintptr_t(vt - g_base);
    if (kind != 0x3c11e80 && kind != 0x3c112b8) return;
    if (g_fpLeftSides) { const FpSides s = FpMaterialSides(mesh, groups, true); AcquireSRWLockExclusive(&g_fpOpenedLock); g_fpOpened[mesh] = s; ReleaseSRWLockExclusive(&g_fpOpenedLock); static std::atomic<int> n{0}, none{0}; const int c = ++n; if (s.both == 0 && none++ < 30) Log("FPB left-handed: mesh %p, %d materials, NOTHING to open", mesh, groups); if (c < 10 || c % 500 == 0) Log("FPB left-handed: %d meshes seen, %d of them without anything to open", c, none.load()); return; }
    if (FpRead(&box, mesh + 0xa0, 8) && box) { FpRead(&nb, box + 0x20, 4); FpRead(&ni, box + 0x30, 4); }
    std::vector<char> use(ni > nb && ni <= 1024 ? size_t(ni) : size_t(1024), 0); std::string what;
    FpMeshJoints(mesh, 0, use, what);
    int all = 0, body = 0;
    for (size_t i = 0; i < use.size(); ++i) if (use[i]) { ++all; body += int(i) < kFpNeck1; }
    if (use.size() <= size_t(kFpHead) || !use[kFpHead] || !(use[kFpNeck1] || use[kFpNeck2]) || !body || all > 14) return;
    const FpSides s = FpMaterialSides(mesh, groups, true);
    static std::atomic<int> logs{0};
    if (++logs <= 60) Log("FPB hood mesh %p (%d bones, %d materials): %d of %d drawing steps were outside only, now both sides", mesh, all, groups, s.one, s.both + (s.one > s.both ? s.one - s.both : 0));
}
// Which of Sam's own parts the game draws, whenever that changes (the hood goes up and down this way), with all bones they hang on.
static void FpPartsDrawn(uint8_t* smr) {
    static uint8_t* seen[96] = {}; static uint8_t on[96] = {}; static int had = 0, logs = 0;
    int n = 0; uint8_t** list = nullptr, *ptr[96];
    if (logs >= 150 || !FpRead(&n, smr + 0x60, 4) || !FpRead(&list, smr + 0x68, 8) || n <= 0 || n > 96 || !FpRead(ptr, list, size_t(n) * 8)) return;
    uint8_t* skel = FpSkelOf(smr);
    for (int i = 0; i < n; ++i) {
        uint8_t* p = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(ptr[i]) & ~uintptr_t(3)); uint8_t b = 0;
        if (!FpRead(&b, p + 0x10c, 1)) continue;
        b = b != 0;
        if (i < had && seen[i] == p && on[i] == b) continue;
        const bool first = i >= had && !b;  // at the start only what is drawn
        seen[i] = p; on[i] = b;
        uint8_t* mesh = nullptr;
        if (first || !skel || !FpRead(&mesh, p + 0xe0, 8) || !mesh || ++logs > 150) continue;
        AcquireSRWLockExclusive(&g_fpMeshLock);
        const FpHeadSet* s = FpSetOf(skel); std::vector<char> use(s->n, 0); std::string what, names;
        FpMeshJoints(mesh, 0, use, what);
        for (int k = 0; k < s->n; ++k) if (use[k] && names.size() < 700) names += " " + s->name[k];
        ReleaseSRWLockExclusive(&g_fpMeshLock);
        const FpSides sd = FpSidesOf(mesh);
        Log("FPB Sam part %d now %s (drawing steps: %d outside only, %d both sides):%s", i, b ? "DRAWN" : "off", sd.one, sd.both, names.c_str());
    }
    had = n;
}
// lab bodydump: of each of Sam's parts the meshes, with their bone boxes and per drawing step kind:state
static std::atomic<bool> g_fpBodyDump{false};
static void FpDumpMesh(uint8_t* mesh, int depth, std::string& l) {
    uint8_t* vt = nullptr, *list = nullptr; int n = 0; char t[160]; if (!mesh || depth > 4 || !FpRead(&vt, mesh, 8)) return;
    const uintptr_t kind = uintptr_t(vt - g_base);
    if (kind == 0x3bbc630 || kind == 0x3bbc868) { const bool lod = kind == 0x3bbc630; const size_t at = lod ? 0x88 : 0x80, step = lod ? 0x10 : 8; if (!FpRead(&n, mesh + at, 4) || !FpRead(&list, mesh + at + 8, 8) || n < 0 || n > 64) return; l += lod ? " LOD(" : " MULTI("; for (int i = 0; i < n; ++i) { uint8_t* m = nullptr; if (FpRead(&m, list + i * step, 8)) FpDumpMesh(m, depth + 1, l); } l += ")"; return; }
    uint8_t* box = nullptr, *bs = nullptr; int nb = 0; float lo[3] = {9, 9, 9}, hi[3] = {-9, -9, -9};
    if (FpRead(&box, mesh + 0xa0, 8) && box && FpRead(&nb, box + 0x20, 4) && FpRead(&bs, box + 0x28, 8)) for (int i = 0; i < nb && i < 64; ++i) { float v[8]; if (FpRead(v, bs + i * 32, 32) && v[0] <= v[4]) for (int k = 0; k < 3; ++k) { lo[k] = std::min(lo[k], v[k]); hi[k] = std::max(hi[k], v[k + 4]); } }
    sprintf_s(t, " [%p box %.3f %.3f %.3f to %.3f %.3f %.3f", mesh, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]); l += t;
    if (!FpRead(&n, mesh + 0xf8, 4) || !FpRead(&list, mesh + 0x100, 8) || n < 1 || n > 64) { l += "]"; return; }
    uint8_t** gl = reinterpret_cast<uint8_t**>(list);
    for (int g = 0; g < n; ++g) for (int off : {0}) {
        uint8_t* sg = nullptr, *fx = nullptr, *sets = nullptr; int ns = 0;
        if (!FpRead(&sg, gl + g, 8) || !sg || !FpRead(&fx, sg + 0x20, 8) || !fx || !FpRead(&ns, fx + 0x28, 4) || !FpRead(&sets, fx + 0x30, 8) || ns < 1 || ns > 8) continue;
        uint8_t raw[0x28] = {}; FpRead(raw, fx + 0x38 + off, 0x20); l += " | fx"; for (int k = 0; k < 0x20; ++k) { if (k % 4 == 0) l += " "; sprintf_s(t, "%02x", raw[k]); l += t; }
        for (int i = 0; i < ns; ++i) { uint8_t* q = nullptr; int nt = 0; if (!FpRead(&nt, sets + i * 0x60, 4) || !FpRead(&q, sets + i * 0x60 + 8, 8) || nt < 1 || nt > 64) continue;
            for (int k = 0; k < nt; ++k) { uint64_t st = 0; int kd = -1; FpRead(&st, q + k * 0xb0, 8); FpRead(&kd, q + k * 0xb0 + 0x38, 4); sprintf_s(t, " %d:%llx", kd, (unsigned long long)st); l += t; } }
    }
    l += "]";
}
static void FpBodyParts(uint8_t* smr, uint8_t* rep) {
    if (g_fpBodyDump.exchange(false)) { int n = 0; uint8_t** list = nullptr, *ptr[96]; if (FpRead(&n, smr + 0x60, 4) && FpRead(&list, smr + 0x68, 8) && n > 0 && n <= 96 && FpRead(ptr, list, size_t(n) * 8)) for (int i = 0; i < n; ++i) { uint8_t* p = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(ptr[i]) & ~uintptr_t(3)), *mesh = nullptr; std::string l; if (FpRead(&mesh, p + 0xe0, 8)) FpDumpMesh(mesh, 0, l); for (size_t a = 0; a < l.size(); a += 900) Log("FPB DUMP part %d drawn %d:%s", i, p[0x10c], l.substr(a, 900).c_str()); } }
    if (g_fpOn) FpPartsDrawn(smr);
    static uint8_t* hidIn = nullptr; static FpHidden was; static int listed = -1, lists = 0;
    if (!(g_fpOn && g_fpHide)) { if (hidIn == smr) FpShowParts(smr, rep, was); hidIn = nullptr; was.n = 0; return; }
    if (!g_fpSkelOk) return;
    { static int with = -1; if (with != g_fpHide) { if (with >= 0 && hidIn == smr) FpShowParts(smr, rep, was); with = g_fpHide; } }
    { static uint64_t with = 0; const uint64_t now = g_fpBodyOff.load() ^ (g_fpVisor ? 1ull << 63 : 0); if (with != now) { if (hidIn == smr) FpShowParts(smr, rep, was); with = now; } }
    const int hid = FpHideHeadParts(smr, rep, was, "Sam");
    g_fpSmrType = *reinterpret_cast<uint8_t**>(smr);  // from here on the head bone's name is known: other models can be judged
    int n = 0; FpRead(&n, smr + 0x60, 4);
    if ((n != listed) && lists < 8) { listed = n; ++lists; Log("FPB Sam's body model: %d drawn parts, %d of them in the head and hidden", n, hid); }
    if (hid) hidIn = smr;
}
static void (*g_fpAfterBlend)(uint8_t* smr) = nullptr;  // fp_mag.inc: the drum in the hand
// After the game's blend of a skinned model.
static void FpSkin(uint8_t* smr) {
    uint8_t* rep = g_fpRep.load(std::memory_order_relaxed);
    if (g_fpAfterBlend) g_fpAfterBlend(smr);
    const int left = g_fpLeft.load();
    if (!rep || !(FpWanted() || left) || *reinterpret_cast<uint8_t**>(smr + 0x28) != rep) return;
    int flip = 0; uint8_t* rec[10] = {};
    double at[3]; float rot[9];
    if (!FpRead(&flip, smr + 0x260, 4) || !FpRead(rec, smr + 0x180 + (flip & 1) * 0x70, sizeof rec) || !FpRead(at, smr + 0x88, 24) || !FpRead(rot, smr + 0xa0, 36)) return;
    uint8_t* skel = rec[4], *bones = rec[6], *mats = rec[8];
    const size_t n = bones && rec[7] > bones ? size_t(rec[7] - bones) / 0x30 : 0;
    if (!skel || n < 100 || n > 1024 || !mats || size_t(rec[9] - mats) != n * 64) return;  // only the body itself, not a small model on the same entity
    AcquireSRWLockExclusive(&g_fpSkinLock);
    if (skel != g_fpSkel) { FpSkeleton(skel, n, bones); FpArmsFind(skel, n); }
    // The game blended nothing new since the last time: go on from its own bones.
    static struct { uint8_t* mats = nullptr; std::vector<uint8_t> own, put; } whole[2]; auto& wh = whole[flip & 1];
    if (wh.mats == mats && wh.put.size() == n * 64) for (size_t i = 0; i < n; ++i) if (!memcmp(mats + i * 64, wh.put.data() + i * 64, 64)) memcpy(mats + i * 64, wh.own.data() + i * 64, 64);
    wh.mats = nullptr;
    if (g_fpOn || left) wh.own.assign(mats, mats + n * 64);
    const float* game = reinterpret_cast<const float*>(g_fpOn || left ? wh.own.data() : mats);  // the game's own pose
    float B[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, segB[5][9], segFrom[5][3] = {}, segTo[5][3] = {};  // world: the chest's turn; each part's
    const float by = g_fpSkelOk && g_fpSeg.size() == n ? FpTwistBy(std::atan2(rot[4], rot[3])) : 0.0f;
    if (by != 0) {  // hips and legs stay, each spine joint turns a share more and carries what hangs on it
        float back[9], bm[5][9], t[9], to[5][3]; for (int r = 0; r < 3; ++r) for (int k = 0; k < 3; ++k) back[r * 3 + k] = rot[k * 3 + r];
        const auto old = [&](int g) { return game + g_fpSpine[g] * 16 + 12; };
        for (int g = 0; g < 5; ++g) {
            const float c = std::cos(by * kFpShare[g]), s = std::sin(by * kFpShare[g]), b[9] = {c, s, 0, -s, c, 0, 0, 0, 1};
            memcpy(segB[g], b, 36); fparm::Mul(rot, b, t); fparm::Mul(t, back, bm[g]);
            if (g == 0) memcpy(to[0], old(0), 12);
            else { float v[3]; for (int k = 0; k < 3; ++k) v[k] = old(g)[k] - old(g - 1)[k]; fparm::Turn(v, bm[g - 1], v); for (int k = 0; k < 3; ++k) to[g][k] = to[g - 1][k] + v[k]; }
            fparm::Turn(old(g), rot, segFrom[g]); fparm::Turn(to[g], rot, segTo[g]);
        }
        memcpy(B, segB[4], 36);
        float* m = reinterpret_cast<float*>(mats);
        for (size_t i = 0; i < n; ++i) {
            const int g = g_fpSeg[i]; if (g == 0) continue;
            float* x = m + i * 16, v[3]; for (int r = 0; r < 3; ++r) fparm::Turn(x + r * 4, bm[g], x + r * 4);
            for (int k = 0; k < 3; ++k) v[k] = x[12 + k] - old(g)[k];
            fparm::Turn(v, bm[g], v); for (int k = 0; k < 3; ++k) x[12 + k] = to[g][k] + v[k];
        }
        ++c_fpTurned;
    }
    if (g_fpSkelOk) FpArms(mats, n, at, rot, flip, B, game, by != 0);
    if (g_fpSkelOk) FpBodyJoints(mats, n, at, rot, by != 0 ? segB[3] : B, segFrom[3], segTo[3], game, by != 0);
    if (g_fpSkelOk && g_fpHips >= 0 && g_fpHips < int(n)) {
        static FpLean lean; static double last = 0; const float* nk = game + kFpNeck1 * 16 + 12, *hp = game + g_fpHips * 16 + 12;
        const double t = Now(); g_fpTip = lean.Step(nk[0] - hp[0], nk[2] - hp[2], float(std::clamp(t - last, 0.0, 0.1))); last = t; g_fpTipAt = t;
    }
    float h[16];
    if (g_fpSkelOk && FpRead(h, mats + kFpHead * 64, 64)) {
        // Still the turned head from last time (the game blended nothing new)? Then go on from Sam's own.
        static struct { uint8_t* mats; float own[16], put[16]; std::vector<uint8_t> all; } kept[2];
        auto& kp = kept[flip & 1];
        if (kp.mats == mats && !memcmp(h, kp.put, 64) && kp.all.size() == g_fpMoveBones.size() * 64) {
            for (size_t i = 0; i < g_fpMoveBones.size(); ++i) memcpy(mats + g_fpMoveBones[i].bone * 64, kp.all.data() + i * 64, 64);
            memcpy(h, kp.own, 64);
        }
        kp.mats = nullptr;
        FpHeadNow v{};
        v.t = Now(); float gh[3]; memcpy(gh, by != 0 ? game + kFpHead * 16 + 12 : h + 12, 12);
        for (int k = 0; k < 3; ++k) { v.view[k] = rot[k] * h[12] + rot[3 + k] * h[13] + rot[6 + k] * h[14]; v.off[k] = rot[k] * gh[0] + rot[3 + k] * gh[1] + rot[6 + k] * gh[2]; v.at[k] = at[k] + v.off[k]; }
        if (left == 1) FpMirV(rot, v.view);  // the view goes where the head is seen
        v.yaw = std::atan2(rot[4], rot[3]);  // the model's forward is its y
        AcquireSRWLockExclusive(&g_fpHeadLock); g_fpHead = v; ReleaseSRWLockExclusive(&g_fpHeadLock);
        if (FpFollows()) {
            kp.all.resize(g_fpMoveBones.size() * 64);
            for (size_t i = 0; i < g_fpMoveBones.size(); ++i) memcpy(kp.all.data() + i * 64, mats + g_fpMoveBones[i].bone * 64, 64);
            memcpy(kp.own, h, 64);
            FpPutHead(mats, h, rot, v.view, v.off, B);
            memcpy(kp.put, mats + kFpHead * 64, 64);
            if (memcmp(kp.put, kp.own, 64)) kp.mats = mats;
        }
    }
    if (left) {  // his mirror image: the model's x is his side
        FpMirror m; memcpy(m.at, at, 24); memcpy(m.n, rot, 12); m.t = Now(); AcquireSRWLockExclusive(&g_fpHeadLock); g_fpMirror = m; ReleaseSRWLockExclusive(&g_fpHeadLock);
        if (left != 3) { float* x = reinterpret_cast<float*>(mats); for (size_t i = 0; i < n * 4; ++i) x[i * 4] = -x[i * 4]; }
    }
    if (g_fpOn || left) { wh.put.assign(mats, mats + n * 64); wh.mats = mats; }
    ReleaseSRWLockExclusive(&g_fpSkinLock);
    FpBodyParts(smr, rep);
}
// Face, hair, glasses and hats are models of their own, placed exactly on the head joint. A model seen there is remembered and stays
// hidden while it is near the head: at a run its place and Sam's may be one frame apart.
struct FpPiece { uint8_t* mr; FpHidden was; bool root, lens = false; };  // root: stands at Sam's feet, only its head parts go
//  // was: only touched by the model's own update
static FpPiece g_fpPiece[48];
static SRWLOCK g_fpPieceLock = SRWLOCK_INIT;
// Words in bone names. Headwear is what the third choice of the menu row leaves visible.
static bool FpHasWord(const std::string& s, std::initializer_list<const char*> words) {
    std::string l = s; for (char& c : l) c = char(tolower(static_cast<unsigned char>(c)));
    for (const char* w : words) if (l.find(w) != std::string::npos) return true;
    return false;
}
static uint8_t* FpSmrType() { return g_fpSmrType.load(); }
static std::string FpBonesOf(uint8_t* mr) {  // for the log
    uint8_t* skel = nullptr, *vt = nullptr;
    if (!FpRead(&vt, mr, 8) || !vt || vt != g_fpSmrType.load() || !(skel = FpSkelOf(mr))) return " (no bones)";
    std::string l; AcquireSRWLockExclusive(&g_fpMeshLock);
    for (const std::string& n : FpSetOf(skel)->name) if (l.size() < 90) l += " " + n;
    ReleaseSRWLockExclusive(&g_fpMeshLock); return l;
}
// A model on the head joint: hats, but also glasses and masks, told by the names of its bones. Its skeleton is listed once in the log.
// Glasses without a word for it in their bones ("Ludens Mask"): told by their shape. Every box of the meshes lies flat (its frame is 7 cm high, the lowest
// hat 16 cm) and one part, the lenses, is wholly in front of the face. Boxes are in the bones' space: side, ahead, up from the head joint (measured 12-30).
static int FpPartBoxes(uint8_t* p, float (*out)[6], int room) {  // the filled bone boxes of a part's (first) mesh, -1: unknown
    uint8_t *mesh = nullptr, *vt = nullptr, *box = nullptr, *bs = nullptr; int nb = 0, k = 0;
    FpRead(&mesh, p + 0xe0, 8);
    for (int d = 0; d < 3 && mesh && FpRead(&vt, mesh, 8); ++d) { const uintptr_t kind = uintptr_t(vt - g_base); if (kind != 0x3bbc630 && kind != 0x3bbc868) break; uint8_t* l = nullptr; if (!FpRead(&l, mesh + (kind == 0x3bbc630 ? 0x90 : 0x88), 8) || !FpRead(&mesh, l, 8)) mesh = nullptr; }
    if (!mesh || uintptr_t(vt - g_base) != 0x3c112b8 || !FpRead(&box, mesh + 0xa0, 8) || !box || !FpRead(&nb, box + 0x20, 4) || !FpRead(&bs, box + 0x28, 8)) return -1;
    for (int i = 0; i < nb && i < 16 && k < room; ++i) { float v[8]; if (!FpRead(v, bs + i * 32, 32)) return -1; if (v[0] <= v[4]) { memcpy(out[k], v, 12); memcpy(out[k++] + 3, v + 4, 12); } }
    return k;
}
// The lenses: one flat box as wide as the face. The frame has the arms or is deep, the nose pads are narrow.
static bool FpIsLens(uint8_t* p) { float b[4][6]; return FpPartBoxes(p, b, 4) == 1 && b[0][3] - b[0][0] > 0.09f && b[0][4] - b[0][1] < 0.03f; }
static bool FpGlassShape(uint8_t* mr) {
    int n = 0; uint8_t** list = nullptr, *ptr[16];
    if (!FpRead(&n, mr + 0x60, 4) || !FpRead(&list, mr + 0x68, 8) || n <= 0 || n > 16 || !FpRead(ptr, list, size_t(n) * 8)) return false;
    bool front = false; int seen = 0;
    for (int i = 0; i < n; ++i) {
        float b[8][6]; const int k = FpPartBoxes(reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(ptr[i]) & ~uintptr_t(3)), b, 8); if (k < 0) return false;
        for (int j = 0; j < k; ++j) { ++seen; if (!(b[j][5] - b[j][2] < 0.09f)) return false; front = front || b[j][1] > 0.06f; }
    }
    return seen && front;
}
static int FpPieceKind(uint8_t* mr) {  // 1 headwear, 2 glasses, 3 the Ludens pair, 0 neither
    static std::unordered_map<uint8_t*, std::pair<uint64_t, int>>* seen = nullptr;
    uint8_t* skel = *reinterpret_cast<uint8_t**>(mr) == g_fpSmrType.load() ? FpSkelOf(mr) : nullptr;
    if (!skel) return 1;
    AcquireSRWLockExclusive(&g_fpMeshLock);
    if (!seen) seen = new std::unordered_map<uint8_t*, std::pair<uint64_t, int>>;
    const uint64_t mark = FpSkelMark(skel);
    auto it = seen->find(skel);
    if (it == seen->end() || it->second.first != mark) {
        std::string l; for (const std::string& n : FpSetOf(skel)->name) if (l.size() < 200) l += " " + n;
        int hat = !FpHasWord(l, {"hair", "glass", "goggle", "mask", "eye", "beard"}) ? 1 : FpHasWord(l, {"glass", "goggle"}) && !FpHasWord(l, {"hair", "mask", "beard"}) ? 2 : 0;
        if (hat == 1 && FpGlassShape(mr)) hat = 3;
        Log("FPB model on the head with bones%s: %s", l.c_str(), hat == 1 ? "headwear" : hat ? "glasses" : "not headwear");
        it = seen->insert_or_assign(skel, std::make_pair(mark, hat)).first;
    }
    const int hat = it->second.second;
    ReleaseSRWLockExclusive(&g_fpMeshLock);
    return hat;
}
static bool FpPieceIsHat(uint8_t* mr) { return FpPieceKind(mr) == 1; }
static void FpGlassPutOn(uint8_t* mr, uint8_t* rep) {  // lab glassshow: a pair he does not wear
    static uint8_t* one = nullptr; static int was = 0; if (was != g_fpGlassForce) { was = g_fpGlassForce; one = nullptr; } if (!was || (one && one != mr) || !FpHideReady()) return; one = mr;
    int n = 0; uint8_t** list = nullptr, *ptr[16]; if (!FpRead(&n, mr + 0x60, 4) || !FpRead(&list, mr + 0x68, 8) || n <= 0 || n > 16 || !FpRead(ptr, list, size_t(n) * 8)) return;
    for (int i = 0; i < n; ++i) { uint8_t* p = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(ptr[i]) & ~uintptr_t(3)); if (p[0x10c] != 255) { p[0x1a8] = p[0x10d] = 255; g_fpPart(p, true); _InterlockedOr(reinterpret_cast<volatile long*>(rep + 0x1a4), 0x1000000); } }
}
// After the game's placing of any model.
static void FpModelPut(uint8_t* mr) {
    static std::atomic<int> known{0};
    FpHang hang;
    if (g_fpOn) {  // only what is near Sam is looked up
        const FpHeadNow n = FpHeadGet(); double p[3], q = 0; memcpy(p, mr + 0x88, 24); for (int k = 0; k < 3; ++k) q += (p[k] - n.at[k]) * (p[k] - n.at[k]);
        if (q < 9.0) hang = FpHangOf(mr);
    }
    if (hang.odr && FpOdrModel(mr, hang.odr)) return;
    if (FpPodModel(mr, hang) || FpHandModel(mr, hang)) return;
    const bool along = g_fpOn && g_fpWith && hang.joint < 0 && FpAlong(mr, hang);
    const bool offHead = hang.joint >= 0 && !(hang.joint >= kFpNeck1 && hang.joint <= kFpHead + 3);
    const bool want = g_fpOn && g_fpHide;
    FpHat* moved = FpHatOf(mr, false);
    if (!want && known.load(std::memory_order_relaxed) == 0 && !moved && !along) return;
    const FpPlace given = FpHatPlace(mr, moved);
    const double* at = given.p;
    const FpHeadNow h = FpHeadGet();
    const double now = Now();
    double d = 0;
    for (int k = 0; k < 3; ++k) { const double x = at[k] - h.at[k]; d += x * x; }
    uint8_t* rep = *reinterpret_cast<uint8_t**>(mr + 0x28);
    if (!rep || rep == g_fpRep.load()) { if (moved) FpHatFollow(mr, moved, false); return; }
    double feet = 1e9;
    if (want) {
        double sam[3]; bool shown;
        if (FpSamPos(sam, &shown)) { feet = 0; for (int k = 0; k < 3; ++k) { const double x = at[k] - sam[k]; feet += x * x; } double e = 0; for (int k = 0; k < 3; ++k) { const double x = at[k] - sam[k] - h.off[k]; e += x * x; } d = std::min(d, e); }
    }
    if (offHead) d = 1e9;
    const int kind = want && g_fpHide == 2 && d < 0.4 * 0.4 && feet > 0.03 * 0.03 ? FpPieceKind(mr) : 0;
    const int glass = kind >= 2 && g_fpGlasses && g_fpHat ? kind : 0; const bool hat = kind == 1 || glass, clear = glass && g_fpGlasses == 2;
    if (glass && g_fpGlassForce) FpGlassPutOn(mr, rep);
    if (g_fpGlassTrace > 0 && mr == g_fpGlassMr.load() && !glass) Log("GLASS not taken: want %d, kind %d, %.1f cm from the head, %.1f from the feet, joint %d, move had %d", int(want), kind, std::sqrt(d) * 100, std::sqrt(feet) * 100, hang.joint, moved ? 1 : 0);
    if (!hat && along && FpAlongPut(mr, moved)) {}
    else if (moved || (hat && d < 0.05 * 0.05 && now - h.t < 0.5)) FpHatFollow(mr, moved, hat, glass);
    if (hat) d = clear ? 0 : 1e9;  // stays visible, or comes back; of clear glasses only the lenses go
    AcquireSRWLockExclusive(&g_fpPieceLock);
    FpPiece* mine = nullptr, *room = nullptr;
    for (FpPiece& p : g_fpPiece) { if (p.mr == mr) { mine = &p; break; } if (!room && !p.mr) room = &p; }
    bool hide = false, show = false;
    if (want && !mine && room && feet < 0.03 * 0.03 && *reinterpret_cast<uint8_t**>(mr) == g_fpSmrType.load()) {
        room->mr = mr; room->was = FpHidden{}; room->root = true; room->lens = false; mine = room; ++known; Log("FPB another model at Sam's feet: %p", mr);
    }
    if (mine && !mine->root && mine->lens != clear) d = 1e9;  // another choice: first everything back
    if (mine && mine->root) d = want && feet < 0.6 * 0.6 ? 0.1 : 1e9;  // stays while it is with Sam
    static thread_local FpHidden back;
    if (want && now - h.t < 0.5 && d < 0.05 * 0.05) {
        if (!mine && room) { room->mr = mr; room->was = FpHidden{}; room->root = false; room->lens = clear; mine = room; ++known; Log("FPB piece on the head found: %p, %.1f cm from the joint", mr, std::sqrt(d) * 100); }
        hide = mine != nullptr;
    } else if (mine) { if (want && d < 0.4 * 0.4) hide = true; else { back = mine->was; mine->mr = nullptr; mine = nullptr; --known; show = true; } }
    ReleaseSRWLockExclusive(&g_fpPieceLock);
    if (show) FpShowParts(mr, rep, back);
    if (hide && mine->root) FpHideHeadParts(mr, rep, mine->was, "feet model");
    else if (hide) FpHideParts(mr, rep, mine->was, [clear](uint8_t* p) { return !clear || FpIsLens(p); }, uint8_t(g_fpHeadMask.load()));
}


// ---- the face. It is no ModelRep: the game draws it (with eyes, brows, lashes, hair cards) through components of their own, which
// FP3 to FP5 never touched. Read from the exe:
//   DSFacialRigComponentRep and its relatives (DSCoverModelComponentRepBase, IDSCoverAndAnimModelComponentRepBase): +0x28 owner,
//     +0x30 count and +0x38 list of models, model +0x128 count and +0x130 slots of 0xc0, slot +0xa0 mesh instance, +0xb0 its drawn value
//   FacialAnimationComponentRep: +0x28 owner, +0x58 mesh instance
//   HairModelComponentRep: +0x28 owner, +0xc88 drawn (2) or not (0), written by every update
// exe+0x1d914d0(instance, value) is the switch the game's own code uses (exe+0x22c3b50, 0x2440d21): instance +0xc asked, +0x10 applied.
enum FpFaceKind { kFpRig, kFpFace, kFpHair, kFpCover, kFpCoverAnim };
static const char* const kFpKindName[] = {"face rig", "face", "hair", "cover model", "cover and animated model"};
using FpMeshFn = void(__fastcall*)(uint8_t* inst, int value);
struct FpFaceObj { uint8_t* obj; uint64_t shown; int kind, n; struct { uint8_t* inst; int val; } was[64]; };
static FpFaceObj g_fpFaceObj[32];
static SRWLOCK g_fpFaceLock = SRWLOCK_INIT;
static std::atomic<uint32_t> c_fpFaceOff{0}, c_fpFaceLeft{0};
// The mesh instances of a component; value is what it is drawn with now, applied what the renderer has.
struct FpInst { uint8_t* inst; int asked, applied; uint8_t* res, *model; };
// What a mesh is: 0 not of the head, 1 face or hair, 2 headwear. The component (+0x20 of the live object) lists per model (+0x58, 0x20
// each: +0 count, +8 list) its ArtPartsSubModelResources: +0x28 mesh, +0x88 skeleton, +0xd0 extra resource, +0xd8 kind (1 cover, 2 cover
// and animated). For kind 2 the extra resource names the region at +0x40: 0 face, 1 hair, 2 to 5 cloth, 6 and 7 toes, 8 dummy. The others
// are judged by the bones the mesh hangs on, in their own skeleton by name or in Sam's by the live model's list (+0x140, one per bone).
static int FpWhatIs(uint8_t* res, uint8_t* model, bool drawn) {
    static std::unordered_map<uint8_t*, std::pair<uint64_t, int>>* seen = nullptr;
    if (!res || !g_fpSkelOk) return 0;
    uint8_t* sams = g_fpSkel;
    AcquireSRWLockExclusive(&g_fpMeshLock);
    if (!seen) seen = new std::unordered_map<uint8_t*, std::pair<uint64_t, int>>;
    uint8_t* of[3] = {}; int sort = 0; FpRead(&of[0], res + 0x28, 8); FpRead(&of[1], res + 0x88, 8); FpRead(&of[2], res + 0xd0, 8); FpRead(&sort, res + 0xd8, 4);
    const uint64_t mark = FpMix(FpMix(FpSkelMark(of[1]), of, sizeof of), &sort, 4);
    auto it = seen->find(res);
    if (it == seen->end() || it->second.first != mark) {
        uint8_t* mesh = nullptr, *skel = nullptr, *extra = nullptr; int kind = 0, region = -1, what = 0;
        FpRead(&mesh, res + 0x28, 8); FpRead(&skel, res + 0x88, 8); FpRead(&extra, res + 0xd0, 8); FpRead(&kind, res + 0xd8, 4);
        if (kind == 2 && extra) FpRead(&region, extra + 0x40, 4);
        const FpHeadSet* body = FpSetOf(sams);
        const FpHeadSet* own = skel ? FpSetOf(skel) : body;
        std::vector<char> use(own->n, 0); std::string text, names;
        FpMeshJoints(mesh, 0, use, text);
        std::vector<int> map(own->n, -1); uint8_t* list = nullptr;
        if (skel && own->n && !(FpRead(&list, model + 0x140, 8) && FpRead(map.data(), list, size_t(own->n) * 4))) map.assign(own->n, -1);
        int all = 0, in = 0, nearby = 0;
        for (int i = 0; i < own->n; ++i) if (use[i]) {
            const int b = map[i] >= 0 && map[i] < body->n ? map[i] : -1;
            ++all; in += own->in[i] || (b >= 0 && body->in[b]); nearby += own->near_[i] || (b >= 0 && body->near_[b]);
            if (names.size() < 900) { names += " " + own->name[i]; if (b >= 0) names += "=" + body->name[b]; }
        }
        bool head = in > 0 && nearby == all;
        int anchor = -1; FpRead(&anchor, model + 0x160, 4);
        if (anchor >= 0 && anchor < body->n && body->in[anchor]) head = true;  // seen 2026-12-28: hair and hoods 31, the inflatable collar 29, suit parts others
        if (region == 0 || region == 1) what = 1;
        else if (region >= 6) what = 0;
        else if (head) what = region >= 2 || FpHasWord(names, {"hood", "hat_", "_hat", "_cap", "helm"}) ? 2 : 1;
        static const char* const kRegion[] = {"face", "hair", "cloth", "cloth B", "cloth C", "cloth D", "left toes", "right toes", "dummy"};
        static int lines = 0;
        if (++lines < 300) Log("FPB   mesh %p kind %d region %s%s: %s | %d bones, %d of the head, %d head or neck, anchor %d:%s -> %s", res, kind, region >= 0 && region < 9 ? kRegion[region] : "-", drawn ? " drawn" : "", text.c_str(), all, in, nearby, anchor,
            names.c_str(), what == 0 ? "stays" : what == 1 ? "FACE OR HAIR" : "HEADWEAR");
        it = seen->insert_or_assign(res, std::make_pair(mark, what)).first;
    }
    const int what = it->second.second;
    ReleaseSRWLockExclusive(&g_fpMeshLock);
    return what;
}
static int FpInstances(uint8_t* o, int kind, FpInst* out, int room) {
    int k = 0;
    auto add = [&](uint8_t* i, uint8_t* res = nullptr, uint8_t* model = nullptr) { int v[2]; if (i && k < room && FpRead(v, i + 0xc, 8)) out[k++] = {i, v[0], v[1], res, model}; };
    uint8_t* p = nullptr;
    if (kind == kFpFace) { if (FpRead(&p, o + 0x58, 8)) add(p); return k; }
    int n = 0; uint8_t** list = nullptr;
    if (!FpRead(&n, o + 0x30, 4) || !FpRead(&list, o + 0x38, 8) || n <= 0 || n > 16) return 0;
    uint8_t* comp = nullptr, *per = nullptr; int listed = 0;
    if (FpRead(&comp, o + 0x20, 8) && comp && FpRead(&listed, comp + 0x50, 4)) FpRead(&per, comp + 0x58, 8);
    for (int i = 0; i < n; ++i) {
        int m = 0, rn = 0; uint8_t* model = nullptr, *slots = nullptr, **res = nullptr;
        if (per && i < listed && !(FpRead(&rn, per + i * 0x20, 4) && FpRead(&res, per + i * 0x20 + 8, 8))) rn = 0;
        if (!FpRead(&model, list + i, 8) || !model || !FpRead(&m, model + 0x128, 4) || !FpRead(&slots, model + 0x130, 8) || m <= 0 || m > 64) continue;
        for (int j = 0; j < m; ++j) if (FpRead(&p, slots + j * 0xc0 + 0xa0, 8)) { uint8_t* r = nullptr; if (res && j < rn) FpRead(&r, res + j, 8); add(p, r, model); }
    }
    return k;
}
// After the component's own update, on the same thread.
static void FpFaceTick(uint8_t* o, int kind) {
    static std::atomic<int> known{0};
    static std::atomic<uint8_t*> told[48]; static std::atomic<int> tells{0};
    const bool want = g_fpOn && g_fpHide;
    if (!want && known.load(std::memory_order_relaxed) == 0) return;
    uint8_t* rep = nullptr; double at[3], sam[3]; bool shown;
    if (!FpRead(&rep, o + 0x28, 8) || !rep || !FpRead(at, rep + 0xa0, 24)) return;
    const FpHeadNow h = FpHeadGet();
    double head = 1e9, feet = 1e9;
    if (want && Now() - h.t < 0.5) {
        double a = 0, b = 0, c = 0; const bool ok = FpSamPos(sam, &shown);
        for (int k = 0; k < 3; ++k) { const double x = at[k] - h.at[k], y = ok ? at[k] - sam[k] - h.off[k] : 1e4, z = ok ? at[k] - sam[k] : 1e4; a += x * x; b += y * y; c += z * z; }
        head = std::sqrt(std::min(a, b)); feet = std::sqrt(c);
    }
    const bool own = kind <= kFpHair;  // face and hair may hang on Sam himself; cover models there are his suit
    const bool sams = rep == g_fpRep.load();
    const bool in = want && (head < 0.05 || sams || (own && feet < 0.03));  // covers on Sam: looked at mesh by mesh below
    const bool stay = want && (head < 0.4 || sams || (own && feet < 0.6));
    if (want && (in || head < 0.5 || feet < 0.5)) {  // each one near Sam once in the log
        bool seen = false; for (auto& t : told) seen = seen || t.load() == o;
        const int k = seen ? 48 : tells++;
        if (k < 48) {
            told[k] = o; FpInst v[64]; const int n = kind == kFpHair ? 0 : FpInstances(o, kind, v, 64); int on = 0; for (int i = 0; i < n; ++i) on += v[i].applied != 0;
            Log("FPB %s %p%s: %.1f cm from the head joint, %.1f cm from Sam's place, %d meshes, %d drawn%s", kFpKindName[kind], o, sams ? " on Sam himself" : "", head * 100, feet * 100, n, on, !in ? "" : own ? ", HIDDEN" : ", its head meshes hidden");
        }
    }
    AcquireSRWLockExclusive(&g_fpFaceLock);
    FpFaceObj* mine = nullptr, *room = nullptr;
    for (FpFaceObj& e : g_fpFaceObj) { if (e.obj == o) { mine = &e; break; } if (!room && !e.obj) room = &e; }
    if (!mine && in && room) { room->obj = o; room->kind = kind; room->n = 0; room->shown = ~0ull; mine = room; ++known; }
    static thread_local FpFaceObj back; bool show = false;
    if (mine && !stay) { back = *mine; mine->obj = nullptr; mine = nullptr; --known; show = true; }
    ReleaseSRWLockExclusive(&g_fpFaceLock);
    if (!mine && !show) return;
    if (kind == kFpHair) {  // the game writes this anew at every update, so nothing has to be put back
        if (mine) { const uint32_t off = 0; if (*reinterpret_cast<uint32_t*>(o + 0xc88)) memcpy(o + 0xc88, &off, 4); ++c_fpFaceOff; }
        return;
    }
    const FpMeshFn sw = reinterpret_cast<FpMeshFn>(g_sigs[S_FPMESH].at);
    if (!sw) return;
    FpInst v[64]; const int n = FpInstances(o, kind, v, 64), to = g_fpHeadMask; bool changed = false;
    if (mine) {
        uint64_t shown_ = 0; static std::atomic<int> says{0};
        for (int i = 0; i < n; ++i) {
            int what = own ? 1 : FpWhatIs(v[i].res, v[i].model, v[i].applied != 0);
            if (!own && !what && !sams) what = 2;  // all of a component that was found on the head joint itself
            if (!what || (what == 2 && g_fpHide == 2)) {
                if (v[i].asked && i < 64) shown_ |= 1ull << i;
                for (int k = 0; k < mine->n; ++k) if (mine->was[k].inst == v[i].inst) {  // hidden before the setting changed
                    if (v[i].asked == to) { sw(v[i].inst, mine->was[k].val); changed = true; }
                    mine->was[k] = mine->was[--mine->n]; break;
                }
                continue;
            }
            ++c_fpFaceOff;
            if (v[i].asked && v[i].asked != to) { static std::atomic<int> n_{0}; if (n_++ < 80) Log("FPB the game wants to show a mesh that is hidden as face or hair: %p (%s %p)", v[i].res, kFpKindName[kind], o); }
            if (!v[i].asked || v[i].asked == to) { if (v[i].applied != v[i].asked) ++c_fpFaceLeft; continue; }
            int k = 0; while (k < mine->n && mine->was[k].inst != v[i].inst) ++k;
            if (k == 64) k = mine->n = 0;  // many rebuilt meshes since: only the present ones matter
            if (k == mine->n) ++mine->n;
            mine->was[k].inst = v[i].inst; mine->was[k].val = v[i].asked;
            sw(v[i].inst, to); changed = true;
        }
        if (!own && mine->shown != shown_) {  // which of a cover's meshes are left in the picture, when that changes
            if (says++ < 60) { std::string l; for (int i = 0; i < n; ++i) if (shown_ >> i & 1) { char t[24]; sprintf_s(t, " %p", v[i].res); l += t; } Log("FPB %s %p still shows:%s", kFpKindName[kind], o, l.c_str()); }
            mine->shown = shown_;
        }
    } else for (int i = 0; i < n; ++i) for (int k = 0; k < back.n; ++k) if (back.was[k].inst == v[i].inst && (!v[i].asked || v[i].asked == to)) { sw(v[i].inst, back.was[k].val); changed = true; break; }
    if (changed) _InterlockedOr(reinterpret_cast<volatile long*>(rep + 0x1a4), 0x1000000);  // as the game does after its own call
}

// FP66: a page with a stage far from Sam (garage, cargo): its front is where the player faced when it opened, not where he once recentred. Seen in the
// user's log 12-30: he stood turned 88 degrees at the terminal, so the garage's truck was beside him and he saw a bare wall.
static struct { bool on = false; float yaw = 0, x = 0, z = 0; } g_fpStage;
static FpTorso g_fpTorso66;  // the player's body in the room, also while the game's camera is used
static void FpStageTick(bool page, bool scene, float dt) {
    float yaw, x, z; static bool wasScene = false; const bool was = g_fpStage.on && scene == wasScene; wasScene = scene;
    if (g_poseValid) { const V3 f = QRot(g_pose[0], {0, 0, -1}); if (f.x * f.x + f.z * f.z > 0.04f) g_fpTorso66.Step(std::atan2(f.x, -f.z), dt); } else g_fpTorso66.have = false;
    if (scene) {  // a scene is a film: its front is where the player's body is turned when it starts. A little beside the middle it stays there.
        if (!was) g_fpStage.on = false;
        if (!was && g_poseValid && g_fpTorso66.have) { g_fpStage.on = std::fabs(g_fpTorso66.yaw) > 0.45f; g_fpStage.yaw = -g_fpTorso66.yaw; g_fpStage.x = (g_pose[0].px + g_pose[1].px) * 0.5f; g_fpStage.z = (g_pose[0].pz + g_pose[1].pz) * 0.5f; static int n = 0; if (g_fpStage.on && n++ < 60) Log("FPB a scene starts while you face %.0f degrees from the middle: its front goes there", g_fpStage.yaw * 57.2958f); }
        return;
    }
    g_fpStage.on = page && g_poseValid; if (!g_fpStage.on) return;
    if (g_heldLook && XrHeldFacing(&yaw, &x, &z)) { g_fpStage.yaw = yaw; g_fpStage.x = x; g_fpStage.z = z; }
    else if (!was) { const V3 f = QRot(g_pose[0], {0, 0, -1}); g_fpStage.yaw = std::atan2(-f.x, -f.z); g_fpStage.x = (g_pose[0].px + g_pose[1].px) * 0.5f; g_fpStage.z = (g_pose[0].pz + g_pose[1].pz) * 0.5f; }
    static int says = 0; if (!was && says++ < 60) Log("FPB a page away from Sam: its front is %.0f degrees from the middle, where you look", g_fpStage.yaw * 57.2958f);
}
static void FpStageTurn(XrEyePose& p) { if (g_fpStage.on) FpFaceFrom(g_fpStage.yaw, g_fpStage.x, g_fpStage.z, &p.qx, &p.px); }
// Once per frame with the game's camera; decides whether the view is in Sam's head and where.
static void FpViewTick(const double* pos, const float* R, const float* F, const float* U) {
    const double now = Now();
    const double dt = g_fpLast > 0 ? now - g_fpLast : 0;
    g_fpLast = now;
    double sam[3] = {}; bool shown = false;
    double dist = 0;
    const char* why = nullptr;
    uint8_t* const veh = g_fpVehicles ? g_fpVehicle.load() : nullptr;
    float vehYaw = 0, vx_[9]; bool ride = false; const bool hang = g_fpVehicles && g_fpAttached.load();
    if (veh) {  // its shown place when it has one: that is the one in the picture
        uint8_t* vr = nullptr;
        ride = (FpRead(&vr, veh + 0x60, 8) && vr && FpRead(vx_, vr + 0xb8, 36)) || FpRead(vx_, veh + 0xe0, 36);
        ride = ride && std::isfinite(vx_[3]) && std::isfinite(vx_[4]) && vx_[3] * vx_[3] + vx_[4] * vx_[4] > 1e-3f;
        if (ride) vehYaw = std::atan2(vx_[4], vx_[3]);
    }
    static bool notRoom = false; if (!g_pivotOn) notRoom = false; else if (g_fpGunKind.load() || g_fpAction.load() == 9 || g_fpAction.load() == 19) notRoom = true;  // FP73: a ladder held far down turned the camera in place too; in the room his hands are empty
    static double rodeAt = -100; if (ride) rodeAt = now;  // FP69: just out of a truck the game's camera stands still as in a room
    { const int l_ = g_pCap60 && *g_pCap60 && !g_fpTerm ? 0 : g_fpLeftOn.load(); static int says_ = 0; if (g_fpLeft.exchange(l_) != l_ && says_++ < 40) Log("FPB left-handed: Sam mirrored %d (chosen %d)", l_, g_fpLeftOn.load()); }
    if (!FpWanted()) why = "third person chosen";
    else if (g_pCap60 && *g_pCap60 && !g_fpTerm) why = "cutscene";
    else if (g_heldMenuOn && !g_heldLook) why = "menu";
    else if (!FpSamPos(sam, &shown)) why = "Sam not found";
    else if (g_fpParent.load() && !ride && !hang) why = "Sam is attached to something (vehicle)";
    else {
        const double dx = pos[0] - sam[0], dy = pos[1] - sam[1], dz = pos[2] - sam[2] - 1.5;
        dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        // FP90: the slow zoom-outs while Sam walks on (user's log 01-01: 12 m and more away for 39 s, no cutscene flag). A page with a stage of its own far away is no such shot.
        const bool far_ = dist > (ride || hang ? std::max(30.0, g_fpFarAt) : g_fpFarAt), stay = far_ && !g_fpShots && !g_heldLook && !g_heldMenuOn && !g_fpMenu && !g_fpTerm && dist < 400;
        { static bool was_ = false; static int says = 0; if (stay != was_ && (stay || !far_) && says++ < 100) Log("FPB the game's camera %s (%.1f m from Sam's head), first person stays", stay ? "goes far away" : "is back", dist); was_ = stay; }
        if (far_ && !stay) why = "game camera is far from Sam"; else if (stay) {}
        // At his head the game shows its own look-around view: the picture stays the mod's. Turning in place away from him: a room's fixed camera.
        else if (g_pivotOn && !notRoom && !ride && !(now - rodeAt < 12 && g_fpAction.load() == 1) && dist > 0.9 && g_fpAction.load() != 5 && (now - g_fpRoomSeen.load() > 0.5 || now - g_fpRoomBack.load() < 0.3)) why = "camera turns in place (private room)";
        else { static bool near_ = false; static int says = 0; const bool is = !ride && dist < 0.4; if (is != near_ && says++ < 60) Log("FPB the game's own look-around camera %s, first person stays", is ? "on" : "off"); near_ = is; }
    }
    // Heading from forward and up together, as in EyeCam: right also when the camera looks straight down.
    float hx = F[0] * U[2] - U[0] * F[2], hy = F[1] * U[2] - U[1] * F[2];
    if (hx * hx + hy * hy < 1e-6f) { hx = F[0]; hy = F[1]; }
    const float gameYaw = std::atan2(hy, hx);
    const float hand = (hy * R[0] - hx * R[1]) < 0 ? -1.0f : 1.0f;
    const float gamePitch = std::asin(std::clamp(F[2], -1.0f, 1.0f));

    const bool scene_ = g_pCap60 && *g_pCap60 && !g_fpTerm && FpWanted(); FpStageTick(why && !scene_ && FpWanted() && (g_heldLook || dist > 12.0), scene_, float(dt));
    static float leftYaw = 0; static double leftAt = -100;  // FP64: where the player looked from when a terminal took the view
    if (why) {
        if (g_fpOn && (g_fpMenu || (g_pCap60 && *g_pCap60))) { leftYaw = g_fpT.viewYaw; leftAt = now; }
        if (g_fpBadSince == 0) g_fpBadSince = now;
        // Near walls the game camera may pass close to Sam for a moment: wait a little there, leave at once for the rest.
        const bool wait = g_fpOn && dist > 0 && now - g_fpBadSince < 0.3;
        if (!wait) {
            if (g_fpOn) Log("FPB view back to the game's camera: %s (camera %.2f m from Sam's head)", why, dist);
            else if (why != g_fpWhy && FpWanted()) Log("FPB waiting: %s (camera %.2f m from Sam's head)", why, dist);
            g_fpOn = false; g_fpWhy = why; g_fpSince = 0; g_fpViewAt = 0;
            g_fpPadOffset = 0.0f; g_fpPadCorr = 0.0f; g_fpPadPitch = 0.0f; g_fpTurnBy = 0.0f;
            if (g_fpHudAim) { g_fpHudAim = false; ApplyPanels(); }
            return;
        }
    } else g_fpBadSince = 0;
    if (!g_fpOn) {
        if (g_fpSince == 0) g_fpSince = now;
        if (now - g_fpSince < 0.35 && !g_fpTerm && !g_fpMenu) return;
        g_fpOn = true; g_fpWhy = ""; g_fpZ = sam[2]; g_fpLogAt = 0; g_fpHeadUsed = false;
        g_fpT.Reset(gameYaw, gamePitch); if (g_fpMenu ? leftAt > 0 : g_fpTerm && now - leftAt < 6) g_fpT.viewYaw = g_fpT.gazeYaw = leftYaw; g_fpNeck.have = false; g_fpBody = FpBody{}; g_fpSpeed = 0; g_fpRideT = FpRide{}; g_fpTilt = FpTilt{}; g_fpHadVeh = false; g_fpTwist = FpTwist{}; g_fpSwing = FpSwing{};
        memcpy(g_fpEye, sam, 24); g_fpEye[2] += 1.5;
        Log("FPB view in Sam's head: Sam %.2f %.2f %.2f (%s pose), game camera %.2f m away, %.2f m above Sam's feet, hand %.0f", sam[0], sam[1], sam[2], shown ? "shown" : "entity", dist, pos[2] - sam[2], hand);
    }
    // The headset: where it looks and where it is, in the view's own space (x right, y up, z back).
    static float gx = 0, gz = -1, last[3] = {};
    float headPitch = 0;
    if (g_poseValid) {
        const XrEyePose& a = g_pose[0], &b = g_pose[1];
        const V3 f = QRot(a, {0, 0, -1});
        const float px = (a.px + b.px) * 0.5f, py = (a.py + b.py) * 0.5f, pz = (a.pz + b.pz) * 0.5f, len = std::sqrt(f.x * f.x + f.z * f.z);
        if (len > 0.2f) { gx = f.x / len; gz = f.z / len; }
        headPitch = std::asin(std::clamp(f.y, -1.0f, 1.0f));
        const float jx = px - last[0], jy = py - last[1], jz = pz - last[2];
        if (jx * jx + jy * jy + jz * jz > 0.35f * 0.35f) g_fpNeck.have = false;  // recentred
        last[0] = px; last[1] = py; last[2] = pz;
        g_fpNeck.Step(px, py, pz, gx, gz, float(dt));
    } else { gx = 0; gz = -1; g_fpNeck = FpNeck{}; }
    FpInput in;
    in.dt = float(dt); in.gameYaw = gameYaw; in.gamePitch = gamePitch; in.hand = hand;
    in.headRight = std::atan2(gx, -gz); in.headPitch = headPitch;
    in.padFresh = GetTickCount64() - g_fpPadAt.load() < 500;
    const uint32_t bits = g_fpPadBits.load();
    in.rx = g_fpPadRx.load(); in.aim = (bits & 1) != 0; in.wheel = (bits & 2) != 0;
    if (g_heldLook) { in.wheel = true; g_fpT.Rest(); }  // FP65: the map swings the game's camera down by itself, the steering took that for an inverted stick and aimed at the ground ever after
    if (VrPad v; in.aim && XrPad(&v) && v.gripOnly) in.aim = false;  // Sam's hand holds on to something
    if (ride) { in.ride = true; in.aim = false; in.padFresh = true; if (GetTickCount64() - g_fpPadAt.load() >= 500) in.rx = 0; }  // the left trigger is the brake here
    const FpHeadNow seat = FpHeadGet(); float swing = 0;
    {   // from the last frame's twist, before the view moves
        const bool ok = g_fpSwingOn && g_fpWith && !ride && !hang && in.padFresh && !in.aim && !in.wheel && g_fpSpeed > 0.25f;
        const float c = g_fpSwing.Step(g_fpTwist.Apart(), ride || hang ? 0.0f : g_fpPadL.load(), g_fpPadDir.load(), ok, float(dt));
        static bool was_ = false; static int n = 0; static float a0 = 0; if (g_fpSwing.latched != was_) { was_ = g_fpSwing.latched; if (was_) a0 = g_fpT.viewYaw; else if (n++ < 80) Log("FPB the view came round by %.0f degrees while walking backwards", FpWrap(g_fpT.viewYaw - a0) * 57.2958f); }
        static bool fol_ = false; static int m = 0; if (g_fpSwing.follow != fol_) { fol_ = g_fpSwing.follow; if (m++ < 200) Log("FPB view %s: Sam's front %.0f degrees from where you look, stick %.0f, turned %.0f so far", fol_ ? "starts to come round" : "stops coming round", g_fpTwist.Apart() * 57.2958f, g_fpPadDir.load() * 57.2958f, g_fpSwing.swung * 57.2958f); }
        swing = c;
    }
    const bool wasRide = g_fpRideT.on, wasSettled = g_fpRideT.settled;
    // FP69: getting in a truck ends in a small scene, and for a moment Sam has no head. The eyes went to standing height, over the roof, where the roof hid
    // him, so the game never worked his body out again until it moved. There the eyes stay at the seat (0.7 to 0.8 m in every log) and ahead is the truck's front.
    const bool blind = ride && g_fpTruck.load() && now - seat.t > 0.25;
    { static bool was_ = false; static int n = 0; if (blind != was_ && n++ < 60) Log("FPB in the truck: %s", blind ? "Sam's head is not worked out, the eyes stay at the seat" : "Sam's head is back"); was_ = blind; }
    in.carry = g_fpRideT.Step(ride, vehYaw, blind ? vehYaw : seat.yaw, blind || now - seat.t < 0.5, g_fpT.viewYaw, std::fabs(in.rx) > 0.3f, float(dt)) + swing;
    {   // FP68: ladder, rope, zipline, private room: once to Sam's front (seen in the user's log 12-30: in the room he sat with his back to the view)
        static FpFront front; static FpRound round_; static int was_ = -1; static bool cut = false; const int act = g_fpAction.load(); static double late = -9;
        const bool room_ = act == 26 || act == 27;
        if (act != was_) { was_ = act; round_ = FpRound{}; if (room_ || act == 19 || act == 9 || act == 13) { late = now; cut = room_; } else { late = -9; front.on = false; } }
        if (late > 0 && !ride && now - seat.t < 0.2) {
            late = -9; front.Start(g_fpT.gazeYaw); static int n = 0;
            if (n++ < 100) Log("FPB view to Sam's front (%s): he faces %.0f, you looked at %.0f", room_ ? "private room" : act == 19 ? "ladder" : act == 9 ? "rope" : "zipline", seat.yaw * 57.2958f, g_fpT.gazeYaw * 57.2958f);
        }
        if (act == 9 && !ride && !front.on && late < 0 && now - seat.t < 0.2 && round_.Step(seat.yaw, g_fpT.gazeYaw, g_fpPadL.load(), float(dt))) { front.Start(g_fpT.gazeYaw); cut = false; static int m = 0; if (m++ < 100) Log("FPB view to Sam's front (he turned round on the rope): he faces %.0f, you looked at %.0f", seat.yaw * 57.2958f, g_fpT.gazeYaw * 57.2958f); }
        in.carry += front.Step(seat.yaw, cut, std::fabs(in.rx) > 0.3f, float(dt));
    }
    if (g_fpSnap && !ride && !in.wheel && !in.aim) {
        static bool ready = true; const float r = std::fabs(in.rx);
        if (r <= 0.3f) ready = true; else if (ready && r >= 0.5f) { ready = false; in.carry -= in.hand * (in.rx > 0 ? 1.0f : -1.0f) * g_fpSnap / 57.2958f; }
        in.rx = 0;
    }
    if (ride != wasRide) { Log("FPB first person %s a vehicle: it faces %.0f, Sam %.0f, the view %.0f degrees", ride ? "in" : "out of", vehYaw * 57.2958f, seat.yaw * 57.2958f, g_fpT.viewYaw * 57.2958f); if (!ride) { g_fpZ = sam[2]; g_fpBody = FpBody{}; } }
    if (ride && !wasSettled && g_fpRideT.settled) Log("FPB seated: Sam faces %.0f degrees from the vehicle's front, head %.2f %.2f %.2f from his place, the view comes round from %.0f", FpWrap(seat.yaw - vehYaw) * 57.2958f, seat.off[0], seat.off[1], seat.off[2], g_fpT.viewYaw * 57.2958f);
    g_fpTilt.Step(ride, vx_ + 3, vx_ + 6, g_fpTiltMode, g_fpRideT.settled, float(dt));
    float hudX = 0, hudY = 0, aimUp = headPitch;
    if (in.aim) {  // the game shoots at what its own camera looks at: point it at the spot the player aims at, 15 m away
        double o[3] = {g_fpEye[0], g_fpEye[1], g_fpEye[2]};
        float to = g_fpT.gazeYaw;
        XrEyePose hp{};
        if (g_fpHandAim && g_poseValid && FpAimHand(&hp)) {
            const V3 f = QRot(hp, {0, 0, -1}), u = QRot(hp, {0, 1, 0}); const float ff[3] = {f.x, f.y, f.z}, uu[3] = {u.x, u.y, u.z};
            if (FpPoint(ff, uu, &in.pointRight, &in.pointPitch)) {
                in.byHand = true; aimUp = in.pointPitch;
                to = FpWrap(g_fpT.viewYaw - hand * in.pointRight);
                const float x = hp.px - g_fpNeck.ox, y = hp.py - g_fpNeck.oy, z = hp.pz - g_fpNeck.oz, c = std::cos(g_fpT.viewYaw), s = std::sin(g_fpT.viewYaw);
                if (x * x + y * y + z * z < 4.0f) { o[0] += hand * s * x - c * z; o[1] += -hand * c * x - s * z; o[2] += y; }
                // the HUD's middle, with the game's dot, on the spot the hand points at
                XrEyePose back = g_pose[0]; back.qx = -back.qx; back.qy = -back.qy; back.qz = -back.qz;
                const V3 v = QRot(back, {hp.px + f.x * 15 - last[0], hp.py + f.y * 15 - last[1], hp.pz + f.z * 15 - last[2]});
                if (v.z < -2.0f) { const float d = g_set.hudDist / 100.0f; hudX = std::clamp(-v.x / v.z, -1.5f, 1.5f) * d; hudY = std::clamp(-v.y / v.z, -1.5f, 1.5f) * d; }
            }
        }
        const float cp = std::cos(aimUp) * 15.0f;
        const double end[3] = {o[0] + std::cos(to) * cp, o[1] + std::sin(to) * cp, o[2] + std::sin(aimUp) * 15.0};
        const double tx = end[0] - pos[0], ty = end[1] - pos[1], tz = end[2] - pos[2];
        in.aimYaw = FpWrap(float(std::atan2(ty, tx)) - to);
        in.aimPitch = float(std::atan2(tz, std::sqrt(tx * tx + ty * ty))) - aimUp;
        if (std::fabs(in.aimYaw) > 0.6f) in.aimYaw = 0;
        if (std::fabs(in.aimPitch) > 0.6f) in.aimPitch = 0;
        if (in.byHand && g_fpHandBeam) {  // from the gun, as it is seen, to the same spot
            double from[3]; float ga[9]; if (FpGunNow(from, ga)) FpWithHand(from); else memcpy(from, o, 24);
            { const auto rig = FpRigSeen(); if (now - rig.at < 0.1) memcpy(from, rig.p, 24); }
            const double far_[3] = {from[0] + end[0] - o[0], from[1] + end[1] - o[1], from[2] + end[2] - o[2]};  // along the barrel, as the shot goes
            FpHandBeam(from, far_);
        }
    }
    static bool wasByHand = false;
    if (in.byHand != wasByHand) { wasByHand = in.byHand; if (in.byHand) { static int n = 0; if (n++ < 60) Log("FPB aiming with the right hand: it points %.0f degrees right and %.0f up of the view, the head %.0f and %.0f", in.pointRight * 57.2958f, in.pointPitch * 57.2958f, in.headRight * 57.2958f, headPitch * 57.2958f); } }
    if (in.aim != g_fpHudAim) {  // the aiming dot is in the middle of the HUD: keep that in front of the eyes while aiming
        g_fpHudAim = in.aim;
        if (in.aim && g_set.hudMode != 2) XrSetHud(1, g_set.hudSize / 100.0f, 0.0f, 0.0f, g_set.hudDist / 100.0f, true, g_set.hudX / 100.0f, g_set.hudY / 100.0f); else ApplyPanels();
    }
    static bool hudOff = false;  // away from the middle
    if (in.aim && g_set.hudMode != 2 && (in.byHand || hudOff)) XrSetHud(1, g_set.hudSize / 100.0f, hudX, hudY, g_set.hudDist / 100.0f, true, g_set.hudX / 100.0f, g_set.hudY / 100.0f);
    hudOff = in.aim && in.byHand;
    g_fpT.turnSpeed = g_fpTurnDeg * kFpPi / 180.0f;
    const int flips = g_fpT.yaw.flips + g_fpT.pitch.flips * 16;
    if (!g_fpSteer) g_fpT.yaw.off = g_fpT.pitch.off = true;
    g_fpT.Step(in);
    if (g_fpT.yaw.flips + g_fpT.pitch.flips * 16 != flips) Log("FPB the game camera turned the other way: steering sign now sideways %.0f%s, up/down %.0f%s", g_fpT.yaw.sign, g_fpT.yaw.off ? " (given up)" : "", g_fpT.pitch.sign, g_fpT.pitch.off ? " (given up)" : "");
    {  // how well the aim held, once per pull of the left trigger
        static int n = 0, good = 0, bad = 0, logs = 0; static float worst = 0, fast = 0, before = 0, lastE = 0; static double t0 = 0;
        if (in.aim) {
            const float ey = FpWrap(g_fpT.aimAt + in.aimYaw - gameYaw) * std::cos(aimUp), ep = std::clamp(aimUp + in.aimPitch, -1.0f, 1.0f) - gamePitch, e = std::sqrt(ey * ey + ep * ep) * 57.2958f;
            if (n == 0) { t0 = now; for (auto& q : c_fpBeam) q = 0; } else if (dt > 0.004) fast = std::max(fast, std::fabs(FpWrap(gameYaw - before)) / float(dt) * 57.2958f);
            if (now - t0 > 0.4) { good += e < 2; bad += e > 10; worst = std::max(worst, e); }
            ++n; before = gameYaw; lastE = e;
        } else if (n) {
            if (n > 40 && logs++ < 200) Log("FPB aimed %.1f s: within 2 degrees %d%%, more than 10 off %d%%, worst %.0f, at the end %.1f, game camera turned up to %.0f degrees a second", now - t0, good * 100 / n, bad * 100 / n, worst, lastE, fast);
            static int lasers = 0;
            if (n > 20 && lasers++ < 200) Log("FPB laser while aiming, %d frames: %u updates, %u switched on by the game, %u in the picture, %u drawn by the mod", n, c_fpBeam[0].load(), c_fpBeam[1].load(), c_fpBeam[2].load(), c_fpBeam[3].load());
            n = good = bad = 0; worst = fast = 0;
        }
    }
    const FpHeadNow head = FpHeadGet();
    const bool useHead = now - head.t < 0.5 && head.off[2] > 0.1f && head.off[2] < 2.2f && std::fabs(head.off[0]) < 1.5f && std::fabs(head.off[1]) < 1.5f;
    // Standing still and looking aside: Sam turns.
    static double was[3] = {}, movedAt = 0;
    static float climbs = 0; static double climbAt = -9; if (dt > 0.001) { const float vz = float(std::clamp((sam[2] - was[2]) / dt, -9.0, 9.0)); climbs += (vz - climbs) * 0.1f; }
    if (dt > 0.001) { const double vx = (sam[0] - was[0]) / dt, vy = (sam[1] - was[1]) / dt; g_fpSpeed += (float(std::min(std::sqrt(vx * vx + vy * vy), 20.0)) - g_fpSpeed) * 0.2f; }
    memcpy(was, sam, 24);
    const bool moves = g_fpPadL.load() > 0.15f;
    if (moves) movedAt = now;
    const bool wasTurning = g_fpBody.turning, gaveUp = g_fpBody.gaveUp;
    const bool may = !ride && !hang && !g_heldLook && g_fpBodyTurn && in.padFresh && !in.aim && !in.wheel && bits == 0 && useHead && head.off[2] > 1.25f && now - movedAt > 0.4 && g_fpSpeed < 0.3f;
    const float turn = g_fpBody.Step(head.yaw, g_fpT.gazeYaw, float(dt), may, moves);
    static int turnLogs = 0;
    if (turnLogs < 60 && (g_fpBody.turning != wasTurning || g_fpBody.gaveUp != gaveUp)) { ++turnLogs; Log("FPB body %s: faces %.0f, looking at %.0f degrees", g_fpBody.turning ? "starts to turn" : g_fpBody.gaveUp ? "did not turn, left alone until you walk" : "turn ends", head.yaw * 57.2958f, g_fpT.gazeYaw * 57.2958f); }
    g_fpTurnBy = turn;
    {   // the drawn body under the player; on ladders and ropes, in vehicles and lying down it stays as the game has it
        if (std::fabs(climbs) > 0.3f && g_fpSpeed < 0.35f) climbAt = now;
        const int does = g_fpAction.load(); const bool with = g_fpWith && !ride && !hang && does != 8 && does != 9 && does != 19 && useHead && head.off[2] > 0.75f && now - climbAt > 1.5;
        // FP69: the upper body half way between the look and the shoulders the hands show
        XrEyePose q_[2]; float eye_[3] = {last[0], last[1], last[2]}, hand_[2][3]; const bool two = g_fpChestOn && g_poseValid && XrHandReal(0, &q_[0], true) && XrHandReal(1, &q_[1], true); static float lean = 0;
        for (int h = 0; h < 2 && two; ++h) { hand_[h][0] = q_[h].px; hand_[h][1] = q_[h].py; hand_[h][2] = q_[h].pz; }
        if (two) g_fpChest.Step(g_fpSize, eye_, in.headRight, hand_, float(dt)); else g_fpChest.have = false;
        lean += ((two ? -hand * FpWrap(g_fpChest.yaw - in.headRight) : 0.0f) - lean) * (1.0f - std::exp(-float(std::clamp(dt, 0.0, 0.1)) / 0.08f));
        XrSetBody(two ? g_fpChest.yaw : in.headRight, g_fpSize.drop, g_poseValid);
        static double saidAt = 0; static int says69 = 0; if (two && now - saidAt > 10 && says69++ < 300) { saidAt = now; Log("FPB shoulders: you look %.0f, your shoulders %.0f, the drawn chest %.0f (degrees in the room), Sam's legs %.0f from the look", in.headRight * 57.2958f, g_fpChest.raw * 57.2958f, g_fpChest.yaw * 57.2958f, FpWrap(head.yaw - g_fpT.gazeYaw) * 57.2958f); }
        if (!g_heldLook) g_fpTwist.Step(head.yaw, g_fpT.gazeYaw, float(dt), with, two ? in.aim ? 0.35f : 0.09f : in.aim ? 0.9f : moves || g_fpSpeed > 0.4f ? 0.35f : 0.6f, lean);
        AcquireSRWLockExclusive(&g_fpHeadLock); g_fpTwistWant.at = g_fpTwist.at; g_fpTwistWant.w = g_fpTwist.Weight(); g_fpTwistWant.t = now; ReleaseSRWLockExclusive(&g_fpHeadLock);
    }
    g_fpPadOffset = hand * FpWrap(hand * g_fpT.offset - (ride ? 0.0f : g_fpSwing.swung));  // he keeps his course while the view comes round
    g_fpPadSam = hand * FpWrap(head.yaw - gameYaw);
    g_fpPadCorr = g_fpT.yaw.corr;
    g_fpPadPitch = g_fpT.pitch.corr;
    g_fpViewAt = ride ? 0 : GetTickCount64();  // 0: the game gets the sticks as they are

    const float c = std::cos(g_fpT.viewYaw), s = std::sin(g_fpT.viewYaw), cg = std::cos(g_fpT.gazeYaw), sg = std::sin(g_fpT.gazeYaw);
    float ax[9] = {hand * s, -hand * c, 0, c, s, 0, 0, 0, 1};
    if (g_fpTilt.on) for (int k = 0; k < 9; k += 3) g_fpTilt.Apply(ax + k);
    memcpy(g_fpAx, ax, sizeof ax);
    // Height eased a little (stones and steps), at once for a real change of place.
    if (ride || hang || std::fabs(sam[2] - g_fpZ) > 1.0) g_fpZ = sam[2];
    else g_fpZ += (sam[2] - g_fpZ) * (1.0 - std::exp(-std::clamp(dt, 0.0, 0.1) / 0.03));
    const double fwd = g_fpFwd / 100.0;
    const double want[3] = {useHead ? head.view[0] : 0.0, useHead ? head.view[1] : 0.0, useHead ? head.view[2] + g_fpUp / 100.0 : blind ? 0.77 + g_fpUp / 100.0 : g_fpHeight / 100.0};
    if (ride && g_fpHadVeh && g_fpHeadUsed) {  // the eased place goes along with the vehicle's turn and slope at once
        double in_[3], out_[3];
        for (int i = 0; i < 3; ++i) in_[i] = g_fpWasVeh[i * 3] * g_fpOffS[0] + g_fpWasVeh[i * 3 + 1] * g_fpOffS[1] + g_fpWasVeh[i * 3 + 2] * g_fpOffS[2];
        for (int k = 0; k < 3; ++k) out_[k] = vx_[k] * in_[0] + vx_[3 + k] * in_[1] + vx_[6 + k] * in_[2];
        const double a = out_[0] * out_[0] + out_[1] * out_[1] + out_[2] * out_[2], b = g_fpOffS[0] * g_fpOffS[0] + g_fpOffS[1] * g_fpOffS[1] + g_fpOffS[2] * g_fpOffS[2];
        if (std::fabs(a - b) < 0.02 * b) memcpy(g_fpOffS, out_, 24);
    }
    g_fpHadVeh = ride; if (ride) memcpy(g_fpWasVeh, vx_, 36);
    const double ease = g_fpHeadUsed || useHead ? kFpHeadEase[g_fpBob] : 0.3;
    if (useHead && !g_fpHeadUsed) { g_fpHeadUsed = true; memcpy(g_fpOffS, want, 24); Log("FPB view follows the head joint: %.2f %.2f %.2f from Sam's place", head.off[0], head.off[1], head.off[2]); }
    else if (!g_fpHeadUsed) memcpy(g_fpOffS, want, 24);
    else {
        const float side = float(std::sqrt((want[0] - g_fpOffS[0]) * (want[0] - g_fpOffS[0]) + (want[1] - g_fpOffS[1]) * (want[1] - g_fpOffS[1])));
        for (int k = 0; k < 3; ++k) g_fpOffS[k] += (want[k] - g_fpOffS[k]) * FpEaseBy(g_fpBob, ride, useHead, k < 2 ? side : float(want[2] - g_fpOffS[2]), ease, dt);
    }
    // The eyes sit in front of the neck on the side the player looks to, as on a real head.
    g_fpEye[0] = sam[0] + g_fpOffS[0] + cg * fwd; g_fpEye[1] = sam[1] + g_fpOffS[1] + sg * fwd; g_fpEye[2] = g_fpZ + g_fpOffS[2];
    {  // the same for the hat and hood: the headset's middle and directions, back to where the head joint would be
        FpHeadWant w{};
        const float hood = (g_fpHoodBack + std::max(0, 12 - g_fpHoodBack) * g_fpOdrAct) / 100.0f;
        const float x = g_poseValid ? last[0] - g_fpNeck.ox : 0, y = g_poseValid ? last[1] - g_fpNeck.oy : 0, z = g_poseValid ? last[2] - g_fpNeck.oz : 0;
        const V3 f = g_poseValid ? QRot(g_pose[0], {0, 0, -1}) : V3{0, 0, -1}, u = g_poseValid ? QRot(g_pose[0], {0, 1, 0}) : V3{0, 1, 0};
        for (int k = 0; k < 3; ++k) {
            auto world = [&](float a, float b, float c_) { return ax[k] * a + ax[6 + k] * b - ax[3 + k] * c_; };
            w.f[k] = world(f.x, f.y, f.z); w.u[k] = world(u.x, u.y, u.z);
            w.eye[k] = float(g_fpEye[k] - sam[k]) + world(x, y, z);
            w.off[k] = float(g_fpEye[k] - sam[k]) + world(x, y, z) - w.f[k] * (float(fwd) + hood) - w.u[k] * (g_fpUp / 100.0f - hood * 0.5f);
        }
        { float eye[3]; for (int k = 0; k < 3; ++k) eye[k] = float(g_fpEye[k] - sam[k]) + ax[k] * x + ax[6 + k] * y - ax[3 + k] * z; FpOdrTick(eye, g_fpT.gazeYaw, hand, float(dt)); }
        w.t = now; memcpy(w.joint, g_fpOffS, 24); w.dt = float(dt); w.bob = std::clamp(g_fpBob, 0, 2); w.follows = useHead && g_fpHeadUsed && !ride && !hang;
        {
            static float wasYaw = 0; const float step = FpWrap(g_fpT.viewYaw - wasYaw); wasYaw = g_fpT.viewYaw;
            w.step = g_fpTilt.on || std::fabs(step) > 0.2f ? 0 : step; w.pose = g_poseValid; memcpy(w.ax, ax, sizeof ax);
            w.neck[0] = g_fpNeck.ox; w.neck[1] = g_fpNeck.oy; w.neck[2] = g_fpNeck.oz; w.fwd = float(fwd); w.hood = hood; w.up = g_fpUp / 100.0f;
            w.rest[0] = float(cg * fwd); w.rest[1] = float(sg * fwd); w.rest[2] = 0; for (int k = 0; k < 3; ++k) w.base[k] = float(g_fpEye[k] - sam[k]) - w.rest[k];
        }
        AcquireSRWLockExclusive(&g_fpHeadLock);
        if (g_fpFreshHave && now - g_fpWant.t < 0.25) {
            auto apart = [&](const float* v) { return int(std::acos(std::clamp(v[0] * w.f[0] + v[1] * w.f[1] + v[2] * w.f[2], -1.0f, 1.0f)) * 5729.58f); };
            const int a = apart(g_fpFreshF), b = apart(g_fpWant.f); if (a > g_fpOffNow) g_fpOffNow = a; if (b > g_fpOffOld) g_fpOffOld = b;
            if (now - g_fpGlassT < 0.25) { const int g_ = apart(g_fpGlassF); ++g_fpGlassN; if (g_ > g_fpOffGlass) g_fpOffGlass = g_; if (g_ > a + 20) ++g_fpGlassLate; }
        }
        if (now - g_fpPutT < 0.1 && w.follows) { float q = 0; for (int k = 0; k < 3; ++k) q += (g_fpPutEye[k] - w.eye[k]) * (g_fpPutEye[k] - w.eye[k]); const int g_ = int(std::sqrt(q) * 10000); if (g_ > g_fpEyeGap) g_fpEyeGap = g_; if (g_ > 50) ++g_fpEyeGapN; if (g_fpGlassTrace > 0) Log("GLASS view: the eyes %.2f cm from where they were taken to be", g_ / 100.0); }
        g_fpWant = w; ReleaseSRWLockExclusive(&g_fpHeadLock);
    }
    {   // Sam's hands: the headset's space to the world as for the view, seen from Sam's place
        static float aimW = 0;
        FpHandsWant w{}; XrEyePose gp{}, hp{};
        {   // FP61: what is found here is drawn a frame later: the hands as they will be then
            static const int on_ = IniInt(L"FirstPerson", L"HandAhead", 100); static float frame = 0.012f; if (dt > 0.004 && dt < 0.05) frame += (float(dt) - frame) * 0.05f;
            g_xrHandAhead = int64_t(std::min(frame, 0.030f) * float(std::clamp(on_, 0, 200)) * 1e7f);
        }
        if (g_poseValid) g_fpTorso.Step(in.headRight, float(dt)); else g_fpTorso.have = false;
        bool atBar[2] = {}, seat[2] = {}; int plate = 0; const bool lefty = g_fpLeft == 1; FpMirror mir_; { AcquireSRWLockShared(&g_fpHeadLock); mir_ = g_fpMirror; ReleaseSRWLockShared(&g_fpHeadLock); }
        XrSetLefty(lefty);
        for (int h = 0; h < 2 && g_fpArms && !hang && g_poseValid; ++h) {
            static bool back[2] = {}; static double backAt[2] = {};
            if (!XrHand(h, &gp, true, true)) { w.back[h] = back[h] && now - backAt[h] < 0.7; continue; }  // the headset does not see behind the player: a short gap does not count
            w.back[h] = back[h] = FpLowBack(gp.px - last[0], gp.py - last[1], gp.pz - last[2], g_fpTorso.yaw, back[h]); backAt[h] = now;
            float x[3], y[3], z[3], p[3];
            auto world = [&](V3 v, float* o) { for (int k = 0; k < 3; ++k) o[k] = ax[k] * v.x + ax[6 + k] * v.y - ax[3 + k] * v.z; };
            world(QRot(gp, {1, 0, 0}), x); world(QRot(gp, {0, 1, 0}), y); world(QRot(gp, {0, 0, 1}), z);
            world({gp.px - g_fpNeck.ox, gp.py - g_fpNeck.oy, gp.pz - g_fpNeck.oz}, p);
            {
                static bool over[2] = {}; const V3 l = QRot(g_pose[0], {0, 0, -1}); float look[3], dir[3], eye[3];
                world(l, look); world({last[0] - g_fpNeck.ox, last[1] - g_fpNeck.oy, last[2] - g_fpNeck.oz}, eye);
                XrEyePose ap{}; if (XrHand(h, &ap, false, true)) world(QRot(ap, {0, 0, -1}), dir); else for (int k = 0; k < 3; ++k) dir[k] = -z[k];
                for (int k = 0; k < 3; ++k) { w.palm[h][k] = g_fpEye[k] + p[k]; w.point[h][k] = dir[k]; eye[k] = p[k] - eye[k]; }
                w.over[h] = over[h] = FpOverShoulder(eye, look, over[h]);
            }
            for (int k = 0; k < 3; ++k) p[k] += float(g_fpEye[k] - sam[k]);
            FpArmFromGrip(lefty ? 1 - h : h, x, y, z, p, g_fpHandBack / 100.0f, g_fpHandOut / 100.0f, w.off[h], w.fingers[h], w.thumb[h]);
            w.on[h] = !(XrStrapHeld() >> h & 1);  // FP69: on the backpack's strap the game's own hand is drawn, it holds it
            if (h == 1 && !ride) {  // FP67: of the things that can be used here, the one the hand is held out to (seen from the eye)
                double e[3], n = 0; for (int k = 0; k < 3; ++k) { e[k] = w.palm[1][k] - g_fpEye[k]; n += e[k] * e[k]; } n = std::sqrt(n);
                const FpRoomThing* best = nullptr; double top = 0.90; static FpRoomThing now_; static int was = 0;  // within 26 degrees
                AcquireSRWLockShared(&g_fpRoomLock);
                if (n > 0.25) for (const auto& q : g_fpRoomThings) if (now - q.t < 0.25) { double d[3], m = 0, s = 0; for (int k = 0; k < 3; ++k) { d[k] = q.p[k] - g_fpEye[k]; m += d[k] * d[k]; s += d[k] * e[k]; } s /= std::sqrt(m) * n + 1e-9; if (s > top) { top = s; best = &q; } }
                if (best) now_ = *best;
                ReleaseSRWLockShared(&g_fpRoomLock);
                if (best) { g_fpRoomFunc = now_.func; g_fpRoomAt = now; }
                const int is = best ? now_.func : 0; if (is != was) { static int says = 0; if (is && says++ < 200) Log("FPB hand held out to the thing with function %d, %.0f degrees beside it, %.1f m away", is, std::acos(std::min(top, 1.0)) * 57.2958, std::sqrt((now_.p[0] - g_fpEye[0]) * (now_.p[0] - g_fpEye[0]) + (now_.p[1] - g_fpEye[1]) * (now_.p[1] - g_fpEye[1]))); was = is; }
            }
            if (h == 1 && !ride) {  // FP66: the open right hand laid on a terminal, as Sam does it (his wrist: 0.43 m ahead of him, 1.11 m up). Only where the game offers the
                // terminal, and only a hand that came there: one that was in the place already must leave it first.
                static bool in_ = false, came = false; float r[3], l[3]; world({gp.px - last[0], 0, gp.pz - last[2]}, r); world(QRot(g_pose[0], {0, 0, -1}), l);
                const float far_ = std::sqrt(r[0] * r[0] + r[1] * r[1]), ln = std::sqrt(l[0] * l[0] + l[1] * l[1]), m_ = in_ ? 0.05f : 0.0f;
                // FP67: the same for everything else with an Access prompt (a carrier, a structure), at any height a hand gets to, the palm down or against it;
                // and on the platform of the elevator to a private room, low down.
                const bool front = ln < 0.3f || (r[0] * l[0] + r[1] * l[1]) > 0.5f * far_ * ln, term = now - g_fpTermAt.load() < 0.3, floor_ = now - g_fpAskAt[2].load() < 0.3; const float push = ln < 0.3f ? 0.0f : -(x[0] * l[0] + x[1] * l[1]) / ln;
                static int laid = 0; static double laidAt = 0;
                const int kind = laid ? laid : term ? 1 : floor_ ? 3 : now - g_fpAskAt[0].load() < 0.3 ? 2 : 0; const double age = now - laidAt;
                const bool offered = kind && (!laid || (laid == 1 ? age < 3.5 : laid == 3 && age < 2.5 ? true : now - g_fpAskAt[laid == 3 ? 2 : 0].load() < 0.6));  // a terminal's offer goes away as soon as Sam starts, his button must stay down
                const bool there = kind == 3 ? p[2] < 0.42f + m_ && far_ < 0.95f && x[2] > (in_ ? 0.3f : 0.5f)
                    : kind == 2 ? far_ > 0.38f - m_ && far_ < 1.0f && front && p[2] > 0.30f - m_ && p[2] < 1.55f + m_ && std::max(x[2], push) > (in_ ? 0.4f : 0.6f)
                    : far_ > 0.40f - m_ && far_ < 0.90f && front && p[2] > 0.95f - m_ && p[2] < 1.30f + m_ && x[2] > (in_ ? 0.3f : 0.5f);
                if (!offered) came = false; else if (!there) came = true;
                in_ = there; plate = offered && there && came && !g_fpTerm ? kind : 0; if (plate && !laid) laidAt = now; laid = plate;
            }
            if (!ride && now - g_fpAskAt[1].load() < 0.3) {  // FP67: a hand held out to the vehicle: closing it there gets on
                // Stretched out ahead, not just closed at his side: that is how he keeps his balance.
                float r[3], l[3]; world({gp.px - last[0], 0, gp.pz - last[2]}, r); world(QRot(g_pose[0], {0, 0, -1}), l);
                const float far_ = std::sqrt(r[0] * r[0] + r[1] * r[1]), ln = std::sqrt(l[0] * l[0] + l[1] * l[1]), ahead = ln < 0.3f ? far_ : (r[0] * l[0] + r[1] * l[1]) / ln;
                seat[h] = ahead > 0.42f && far_ < 1.1f && p[2] > 0.55f && p[2] < 1.70f;
            }
            if (ride) {  // FP66: his hands are free in a vehicle; one that closes at the handlebar or wheel, where the game's own hand is, holds on to it
                FpHandNow own = FpHandGet(h); if (lefty) FpMirV(mir_.n, own.off); float d = 0; for (int k = 0; k < 3; ++k) d += (own.off[k] - w.off[h][k]) * (own.off[k] - w.off[h][k]);
                atBar[h] = now - own.t < 0.25 && d < 0.25f * 0.25f; w.over[h] = w.back[h] = back[h] = false; w.on[h] = !XrBarHeld(h);
                static bool held_[2] = {}; static int says = 0; if (held_[h] == w.on[h]) { held_[h] = !w.on[h]; if (says++ < 200) Log("FPB %s hand %s the handlebar or wheel, %.0f cm from it", h ? "right" : "left", held_[h] ? "takes" : "lets go of", std::sqrt(d) * 100); }
                continue;
            }
            if (h == 1 && FpAimHand(&hp)) {  // with a weapon in it: the game's own hold, turned from where the game aims to where the hand points
                float f[3], u[3], g[3], b0[9], b1[9]; const float up[3] = {0, 0, 1};
                world(QRot(hp, {0, 0, -1}), f); world(QRot(hp, {0, 1, 0}), u);
                const FpHandNow own = FpHandGet(1);
                for (int k = 0; k < 3; ++k) g[k] = float(pos[k] + F[k] * 17.0 - sam[k] - own.off[k]);
                // FP57: Sam's own hold does not point the barrel where the game's camera aims (12-29: 20 degrees beside it, both guns, by how he stands).
                // So the barrel itself is turned to where the hand points. Its place beside the camera's direction is eased: recoil and sway stay to be seen.
                static float bar[6] = {}; static double barAt = 0, saidAt = 0; double gp[3]; float ga[9]; bool ok = fparm::Axes(g, up, b0);
                if (ok && FpGunNow(gp, ga) && fparm::Dot(ga + 3, b0) > 0.5f) {
                    const float e = now - barAt > 0.3 ? 1.0f : 1.0f - std::exp(-float(std::clamp(dt, 0.0, 0.1)) / 0.12f); barAt = now;
                    for (int i = 0; i < 6; ++i) bar[i] += (fparm::Dot(ga + (i < 3 ? 3 : 6), b0 + (i % 3) * 3) - bar[i]) * e;
                    float y[3], z[3]; fparm::Turn(bar, b0, y); fparm::Turn(bar + 3, b0, z); ok = fparm::Axes(y, z, b0);
                    if (in.aim && now - saidAt > 5) { saidAt = now; Log("FPB barrel: %.0f degrees beside where the game aims, turned to the hand", std::acos(std::clamp(bar[0], -1.0f, 1.0f)) * 57.2958f); }
                }
                const bool to_ = fparm::Axes(f, u, b1); if (to_) { memcpy(w.bar, b1, 36); w.barOk = true; memcpy(w.barF, f, 12); memcpy(w.barU, u, 12); memcpy(w.bar0, b0, 36); }
                if (ok && to_) fparm::MulT(b0, b1, w.aim); else aimW = 0;
            }
        }
        XrSetBars(ride && g_fpArms && g_poseValid, atBar[0], atBar[1]); XrSetTouch(plate); XrSetSeat(seat[0], seat[1]); XrSetRoom(now - g_fpRoomAt.load() < 0.2 ? g_fpRoomFunc.load() : 0);
        const bool aims = w.on[1] && !ride && now - g_fpHeldAt[1].load() < 0.5 && ((in.aim && in.byHand) || (w.barOk && (g_fpGunOut.load() || (g_fpGunKind.load() & 255) == 0x36)));  // 0x36: the sticky gun, it counts no rounds
        aimW = std::clamp(aimW + (aims ? 1.0f : -1.0f) * float(dt) * 6.0f, 0.0f, 1.0f);
        w.aimW = w.on[1] ? aimW * aimW * (3 - 2 * aimW) : 0.0f;
        w.t = now; w.aimed = in.aim; memcpy(w.eye, g_fpEye, 24);
        { const V3 f = g_poseValid ? QRot(g_pose[0], {0, 0, -1}) : V3{0, 0, -1}; for (int k = 0; k < 3; ++k) w.look[k] = ax[k] * f.x + ax[6 + k] * f.y - ax[3 + k] * f.z; }
        AcquireSRWLockExclusive(&g_fpHeadLock); g_fpHandsWant = w; ReleaseSRWLockExclusive(&g_fpHeadLock);
        float c[4][3], cuff[3], grown = 0;
        if (g_heldLook && g_poseValid && XrMenuPanel(c, cuff, &grown)) {  // FP64: the light from the wrist to the menu
            const auto world = [&](const float* v, double* o) { const float x = v[0] - g_fpNeck.ox, y = v[1] - g_fpNeck.oy, z = v[2] - g_fpNeck.oz; for (int k = 0; k < 3; ++k) o[k] = g_fpEye[k] + ax[k] * x + ax[6 + k] * y - ax[3 + k] * z; };
            double from[3], to[4][3]; world(cuff, from); for (int i = 0; i < 4; ++i) world(c[i], to[i]); FpMenuLight(from, to, grown);
        }
    }
    { static bool was_ = false; static int n = 0; if (hang != was_) { was_ = hang; if (n++ < 60) Log("FPB first person %s a zipline (or something else Sam hangs on)", hang ? "on" : "off"); } }
    static double apart = 0;  // the body as drawn against the place the view is taken from
    if (ride && useHead) { double d = 0; for (int k = 0; k < 3; ++k) { const double x = head.at[k] - sam[k] - head.off[k]; d += x * x; } apart = std::max(apart, std::sqrt(d));
        static double till = 0, at = 0; static int n = 0; if (XrFunc() & 12) till = now + 2.0;
        if (now < till && now - at > 0.09 && n < 400) { at = now; ++n; Log("RIDE %s%s, %.1f m/s, height %.2f, slope %.0f, %.1f cm apart", XrFunc() & 4 ? "boost" : "", XrFunc() & 8 ? "jump" : "", double(g_fpSpeed), sam[2], g_fpTilt.pitch * 57.2958f, std::sqrt(d) * 100); } }
    if (now - g_fpLogAt > 5.0) {
        if (ride) { Log("FPB riding: %.1f m/s, vehicle faces %.0f, Sam %.0f, view %.0f, body and view at most %.1f cm apart, slope %.0f lean %.0f degrees, head %.2f above his place", double(g_fpSpeed), vehYaw * 57.2958f, seat.yaw * 57.2958f, g_fpT.viewYaw * 57.2958f, apart * 100, g_fpTilt.pitch * 57.2958f, g_fpTilt.roll * 57.2958f, head.off[2]); apart = 0; }
        g_fpLogAt = now;
        if (g_fpArms) {
            float gap[2] = {-1, -1}; AcquireSRWLockShared(&g_fpHeadLock);
            for (int h = 0; h < 2; ++h) if (g_fpHands[h].moved && g_fpHandsWant.on[h]) { float d = 0; for (int k = 0; k < 3; ++k) d += (g_fpHands[h].to[k] - g_fpHandsWant.off[h][k]) * (g_fpHands[h].to[k] - g_fpHandsWant.off[h][k]); gap[h] = std::sqrt(d) * 100; }
            ReleaseSRWLockShared(&g_fpHeadLock);
            if (const uint32_t gn = c_fpGunN.exchange(0)) Log("FPB gun: drawn %.2f degrees from where the hand points, at most %.2f, that hand was %.0f ms old, %u times", c_fpGunOff.exchange(0) / 100.0 / gn, c_fpGunMax.exchange(0) / 100.0, c_fpGunAge.exchange(0) / 10.0 / gn, gn);
            Log("FPB arms: %u moves, left %.0f%% %.1f cm off your hand, right %.0f%% %.1f cm (-1: the game's), pieces moved %u (%u of them with the arm of the frame before), things without a model %u, aiming hold %.1f", c_fpArms.exchange(0), g_fpArmW[0] * 100, gap[0], g_fpArmW[1] * 100, gap[1], c_fpHeldMoves.exchange(0), c_fpHeldLate.exchange(0), c_fpRepMoves.exchange(0), g_fpHandsWant.aimW);
        }
        Log("FPB body: legs %.0f, chest %.0f, you look %.0f; turned %u times, %u things carried along, tipping %.0f degrees", head.yaw * 57.2958f, FpWrap(head.yaw + FpWrap(g_fpTwist.at - head.yaw) * g_fpTwist.Weight()) * 57.2958f, g_fpT.gazeYaw * 57.2958f, c_fpTurned.exchange(0), c_fpAlong.exchange(0), g_fpTip.load() * 57.2958f);
        FpHeadMove mv;
        if (FpMoveGet(mv)) Log("FPB hat and hood: turned %.0f degrees and moved %.0f cm from Sam's own head, %u times the hood, %u the hats (%d of them); placed up to %.1f degrees off your look, a frame ago it was %.1f off; glasses up to %.1f off, %d of %d times later than the head", mv.deg, std::sqrt((mv.to[0] - mv.from[0]) * (mv.to[0] - mv.from[0]) + (mv.to[1] - mv.from[1]) * (mv.to[1] - mv.from[1]) + (mv.to[2] - mv.from[2]) * (mv.to[2] - mv.from[2])) * 100, c_fpHoods.exchange(0), c_fpHats.exchange(0), g_fpHatN.load(), g_fpOffNow.exchange(0) / 100.0f, g_fpOffOld.exchange(0) / 100.0f, g_fpOffGlass.exchange(0) / 100.0f, g_fpGlassLate.exchange(0), g_fpGlassN.exchange(0));
        if (g_fpHide == 2 && g_fpHat) Log("FPB glasses, hat, hood: placed up to %.1f cm from your eyes' place, %d frames more than half a cm", g_fpEyeGap.exchange(0) / 100.0, g_fpEyeGapN.exchange(0));
        if (!FpMoveGet(mv) && g_fpHide == 2 && g_fpHat) Log("FPB hat and hood: not following (no fresh head)");
        Log("FPB Sam %.2f %.2f %.2f, speed %.1f, faces %.0f | game camera %.2f m away, heading %.1f up %.1f, view %.1f, looking %.1f up %.1f, off by %.1f deg, steer %.2f %.2f%s | sticks %.2f %.2f bits %u turn %.3f pad %s (%u reads changed) | head %.2f %.2f %.2f %s, eased %.2f, your head off centre %.2f %.2f %.2f | parts hidden %u, still drawn %u, face and hair %u, still drawn %u", sam[0], sam[1], sam[2], g_fpSpeed, head.yaw * 57.2958f, dist,
            gameYaw * 57.2958f, gamePitch * 57.2958f, g_fpT.viewYaw * 57.2958f, g_fpT.gazeYaw * 57.2958f, headPitch * 57.2958f, g_fpT.offset * 57.2958f, g_fpT.yaw.corr, g_fpT.pitch.corr, in.aim ? " AIM" : "", g_fpPadL.load(), in.rx, bits, turn, in.padFresh ? "read" : "NOT READ", c_fpPad.load(),
            head.off[0], head.off[1], head.off[2], useHead ? "followed" : "NOT FOLLOWED", g_fpOffS[2], last[0] - g_fpNeck.ox, last[1] - g_fpNeck.oy, last[2] - g_fpNeck.oz, c_fpHid.exchange(0), c_fpStillDrawn.exchange(0), c_fpFaceOff.exchange(0), c_fpFaceLeft.exchange(0));
    }
    FpDumpTick(now);
}
// Puts the view into a copy of the game's camera block, before the head pose goes on top.
static void FpApply(uint8_t* copy) {
    if (!g_fpOn) return;
    memcpy(copy, g_fpEye, 24);
    memcpy(copy + 0x18, g_fpAx, 36);
    float* e = reinterpret_cast<float*>(copy + 0x40);
    const float n = g_fpNear / 100.0f;
    if (e[0] > 1e-5f && n > 0) { const float k = n / e[0]; e[0] = n; for (int i = 2; i < 6; ++i) e[i] *= k; }
}

// ---- the pad: x right, y up, -1..1. Notes the player's sticks and changes what the game gets. False: nothing to change.
static bool FpPad(bool blocked, bool trigger, bool dpad, float& lx, float& ly, float& rx, float& ry) {
    if (g_heldLook) { g_fpPadL = 0; g_fpPadRx = 0; g_fpPadBits = 0; g_fpPadAt = GetTickCount64(); return false; }  // FP65: the menu's, as they are
    g_fpPadL = blocked ? 0.0f : std::sqrt(lx * lx + ly * ly); if (lx * lx + ly * ly > 0.02f) g_fpPadDir = std::atan2(lx, ly);
    g_fpPadRx = blocked ? 0.0f : rx;
    g_fpPadBits = blocked ? 0u : (trigger ? 1u : 0u) | (dpad ? 2u : 0u);
    g_fpPadAt = GetTickCount64();
    if (blocked || GetTickCount64() - g_fpViewAt.load() > 250) return false;
    const float off = g_fpPadOffset.load(), corr = g_fpPadCorr.load();
    bool changed = false;
    int way = 0; bool raw = false;
    if (XrClimb(&way, &raw)) { lx = 0; ly = float(way); if (!raw && way) FpRotateStick(g_fpPadSam.load(), lx, ly); changed = true; }  // a hand holds a ladder or rope
    else if (std::fabs(off) > 0.005f && lx * lx + ly * ly > 0.0064f) { FpRotateStick(off, lx, ly); changed = true; }
    if (dpad) { if (changed) ++c_fpPad; return changed; }  // a wheel is open: the right stick picks from it, all of it is the player's (FP37 took up and down away)
    if (corr != 0) { rx = std::clamp(rx + corr, -1.0f, 1.0f); changed = true; }
    const float up = g_fpPadPitch.load();  // up and down come from the head only
    if (ry != up && (up != 0 || std::fabs(ry) > 0.05f)) { ry = up; changed = true; }
    if (changed) ++c_fpPad;
    return changed;
}
// XINPUT_GAMEPAD words after the packet number: buttons, triggers, LX, LY, RX, RY.
static void FpPadXInput(void* state, bool blocked) {
    WORD* w = static_cast<WORD*>(state);
    auto in = [](WORD v) { return std::max(short(v) / 32767.0f, -1.0f); };
    auto out = [](float v) { return WORD(short(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f))); };
    float lx = in(w[4]), ly = in(w[5]), rx = in(w[6]), ry = in(w[7]);
    if (!FpPad(blocked, (w[3] & 0xFF) > 60, (w[2] & 0x0F) != 0, lx, ly, rx, ry)) return;
    w[4] = out(lx); w[5] = out(ly); w[6] = out(rx); w[7] = out(ry);
}

// ---- measurements for the next step (Sam's head bone, hands): the skeleton data of every model within 1.6 m of Sam, written to
// <game folder>\dsvr_fp four times (3, 13, 23 and 33 seconds in Sam's head).
struct FpBlob { char name[64]; std::vector<uint8_t> d; };
static SRWLOCK g_fpDumpLock = SRWLOCK_INIT;
static std::vector<FpBlob>* g_fpBlobs = nullptr;
static std::atomic<int> g_fpDumping{0};
static uint8_t* g_fpDumpSeen[24];
static int g_fpDumpN = 0, g_fpDumpDone = 4;  // 4: no recording (FP1b)
static double g_fpDumpT0 = 0, g_fpDumpStart = 0;
static DWORD WINAPI FpDumpWrite(void* p) {
    std::vector<FpBlob>* v = static_cast<std::vector<FpBlob>*>(p);
    const std::wstring dir = g_dir + L"dsvr_fp";
    CreateDirectoryW(dir.c_str(), nullptr);
    size_t total = 0;
    for (const FpBlob& b : *v) {
        wchar_t f[MAX_PATH];
        swprintf_s(f, L"%s\\%hs.bin", dir.c_str(), b.name);
        if (FILE* o = _wfopen(f, L"wb")) { fwrite(b.d.data(), 1, b.d.size(), o); fclose(o); total += b.d.size(); }
    }
    Log("FPB skeleton data written: %zu files, %zu bytes", v->size(), total);
    delete v;
    return 0;
}
static void FpDumpTick(double now) {
    if (g_fpDumpDone >= 4) return;
    if (!g_fpDumping.load()) {
        if (g_fpDumpT0 == 0) g_fpDumpT0 = now;
        if (now - g_fpDumpT0 < 3.0 + 10.0 * g_fpDumpDone) return;
        AcquireSRWLockExclusive(&g_fpDumpLock);
        g_fpBlobs = new std::vector<FpBlob>; g_fpDumpN = 0; g_fpDumpStart = now;
        ReleaseSRWLockExclusive(&g_fpDumpLock);
        g_fpDumping = 1;
    } else if (now - g_fpDumpStart > 0.1) {
        g_fpDumping = 0;
        AcquireSRWLockExclusive(&g_fpDumpLock);
        std::vector<FpBlob>* v = g_fpBlobs; g_fpBlobs = nullptr;
        ReleaseSRWLockExclusive(&g_fpDumpLock);
        ++g_fpDumpDone;
        if (HANDLE t = CreateThread(nullptr, 0, FpDumpWrite, v, 0, nullptr)) CloseHandle(t); else delete v;
    }
}
static void FpBlobAdd(const char* name, const uint8_t* at, size_t n) {  // under the lock
    FpBlob b; strcpy_s(b.name, name); b.d.resize(n);
    if (at && FpRead(b.d.data(), at, n)) g_fpBlobs->push_back(std::move(b));
}
// From the skinned model blend hook, after the game's own work.
static void FpDumpModel(uint8_t* smr) {
    uint8_t* rep = nullptr, *anim = nullptr;
    double at[3], sam[3]; bool shown;
    if (!FpRead((&rep), smr + 0x28, 8) || !rep || !FpRead((at), rep + 0xa0, 24) || !FpSamPos(sam, &shown)) return;
    const double dx = at[0] - sam[0], dy = at[1] - sam[1], dz = at[2] - sam[2];
    if (!(dx * dx + dy * dy + dz * dz < 1.6 * 1.6)) return;
    FpRead((&anim), smr + 0x20, 8);
    AcquireSRWLockExclusive(&g_fpDumpLock);
    bool take = g_fpBlobs && g_fpDumpN < 24;
    for (int i = 0; take && i < g_fpDumpN; ++i) if (g_fpDumpSeen[i] == smr) take = false;
    if (take) {
        const int i = g_fpDumpN++;
        g_fpDumpSeen[i] = smr;
        char n[64];
        int flip = 0; uint8_t* rec[2] = {};
        FpRead((&flip), smr + 0x260, 4);
        FpRead((rec), smr + 0x180 + (flip & 1) * 0x70 + 0x30, 16);
        const size_t bytes = rec[0] && rec[1] > rec[0] ? size_t(rec[1] - rec[0]) : 0;
        const bool good = bytes && bytes % 0x30 == 0 && bytes <= 0x30 * 2048;
        uint8_t* vt = nullptr, *avt = nullptr;
        FpRead((&vt), smr, 8);
        if (anim) FpRead((&avt), anim, 8);
        Log("FPB model %d of dump %d: %p type exe+0x%llx, rep %p%s, %.2f %.2f %.2f from Sam, %zu bones, anim %p type exe+0x%llx", i, g_fpDumpDone, smr, (unsigned long long)(vt - g_base), rep,
            rep == g_fpRep.load() ? " = SAM" : "", dx, dy, dz, good ? bytes / 0x30 : 0, anim, avt ? (unsigned long long)(avt - g_base) : 0ull);
        if (good) { sprintf_s(n, "d%d_m%02d_bones", g_fpDumpDone, i); FpBlobAdd(n, rec[0], bytes); }
        if (g_fpDumpDone == 0) {  // the objects themselves and what they point at, once
            uint8_t* objs[2] = {smr, anim};
            for (int k = 0; k < 2; ++k) {
                if (!objs[k]) continue;
                sprintf_s(n, "d0_m%02d_%s_%llx", i, k ? "anim" : "smr", (unsigned long long)reinterpret_cast<uintptr_t>(objs[k]));
                FpBlobAdd(n, objs[k], 0x300);
                if (rep != g_fpRep.load()) continue;
                uint8_t* ptrs[0x60] = {};
                if (!FpRead((ptrs), objs[k], sizeof ptrs)) continue;
                for (int q = 0; q < 0x60; ++q) {
                    const uintptr_t v = reinterpret_cast<uintptr_t>(ptrs[q]);
                    if (v < 0x10000 || v > 0x7fffffffffffull || (v & 7)) continue;
                    sprintf_s(n, "d0_m%02d_%s_at%03x_%llx", i, k ? "anim" : "smr", q * 8, (unsigned long long)v);
                    FpBlobAdd(n, ptrs[q], 0x400);
                }
            }
        }
    }
    ReleaseSRWLockExclusive(&g_fpDumpLock);
}
static void FpKinds(uint8_t* mr) {  // for the log: what the drawn parts of a model are made of
    int n = 0; uint8_t** list = nullptr, *ptr[24]; if (!FpRead(&n, mr + 0x60, 4) || !FpRead(&list, mr + 0x68, 8) || n <= 0 || n > 24 || !FpRead(ptr, list, size_t(n) * 8)) { Log("FPB   parts %d", n); return; }
    static std::vector<uint8_t*> dumped;
    for (int i = 0; i < n; ++i) {
        uint8_t* p = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(ptr[i]) & ~uintptr_t(3)), *mesh = nullptr, *vt = nullptr; uint8_t b = 0; FpRead(&b, p + 0x10c, 1); if (!FpRead(&mesh, p + 0xe0, 8) || !mesh) continue;
        std::string l; char x[64];
        for (int d = 0; d < 4 && mesh && FpRead(&vt, mesh, 8); ++d) { const uintptr_t kind = uintptr_t(vt - g_base); sprintf_s(x, " %llx", (unsigned long long)kind); l += x; if (kind != 0x3bbc630 && kind != 0x3bbc868) break; uint8_t* q = nullptr; if (!FpRead(&q, mesh + (kind == 0x3bbc630 ? 0x90 : 0x88), 8) || !FpRead(&mesh, q, 8)) mesh = nullptr; }
        const FpSides s = FpSidesOf(mesh);
        AcquireSRWLockShared(&g_fpOpenedLock); const auto op = g_fpOpened.find(mesh); const bool was = op != g_fpOpened.end(); const FpSides o = was ? op->second : FpSides{}; ReleaseSRWLockShared(&g_fpOpenedLock);
        uint8_t** gl = nullptr, *sg = nullptr, *fx = nullptr; if (mesh && FpRead(&gl, mesh + 0x100, 8) && gl) { FpRead(&sg, gl, 8); if (sg) FpRead(&fx, sg + 0x20, 8); }
        uint8_t* hard = nullptr; { AcquireSRWLockShared(&g_fpOpenedLock); const auto it = g_fpHardOf.find(fx); if (it != g_fpHardOf.end()) hard = it->second; ReleaseSRWLockShared(&g_fpOpenedLock); }
        Log("FPB   part %d %s: mesh%s, outside only %d, both %d, set up %s %d/%d fx %p%s", i, b ? "drawn" : "off", l.c_str(), s.one, s.both, was ? "SEEN" : hard ? "HARD" : "NEVER SEEN", o.one, o.both, fx, hard == mesh && hard ? " (the same mesh)" : "");
        static std::atomic<int> hd{0}; float hv[72]; if (hard && hd++ < 5 && FpRead(hv, hard, sizeof hv)) for (int r = 0; r < 72; r += 8) { std::string z; for (int k = 0; k < 8; ++k) { uint32_t u; memcpy(&u, hv + r + k, 4); if (std::fabs(hv[r + k]) > 1e-4f && std::fabs(hv[r + k]) < 1e4f) sprintf_s(x, " %.3f", hv[r + k]); else sprintf_s(x, " %x", u); z += x; } Log("FPB     hard +%03x%s", r * 4, z.c_str()); }
        if (mesh && vt && uintptr_t(vt - g_base) != 0x3c112b8 && std::find(dumped.begin(), dumped.end(), vt) == dumped.end() && dumped.size() < 4) {
            dumped.push_back(vt); float v[80]; if (FpRead(v, mesh, sizeof v)) for (int r = 0; r < 80; r += 8) { l.clear(); for (int k = 0; k < 8; ++k) { uint32_t u; memcpy(&u, v + r + k, 4); if (std::fabs(v[r + k]) > 1e-4f && std::fabs(v[r + k]) < 1e4f) sprintf_s(x, " %.3f", v[r + k]); else sprintf_s(x, " %x", u); l += x; } Log("FPB     +%03x%s", r * 4, l.c_str()); }
        }
    }
}
// FP76: after everything else was done to a model's place: what hangs on Sam becomes its mirror image too.
static void FpModel(uint8_t* mr) {
    const int left = g_fpLeft.load(); FpPlace before; if (left) memcpy(&before, mr + 0x88, 60);
    FpModelPut(mr);
    if (!left || left == 2) return;
    AcquireSRWLockShared(&g_fpHeadLock); const FpMirror m = g_fpMirror; ReleaseSRWLockShared(&g_fpHeadLock);
    if (Now() - m.t > 0.25 || *reinterpret_cast<uint8_t**>(mr + 0x28) == g_fpRep.load()) return;
    double p[3], q = 0; memcpy(p, mr + 0x88, 24); for (int k = 0; k < 3; ++k) q += (p[k] - m.at[k]) * (p[k] - m.at[k]); if (!(q < 16)) return;
    const FpHang hang = FpHangOf(mr); if (hang.joint < 0 && !hang.on) return;
    FpHat* h = FpHatOf(mr, true); if (!h) return;
    const FpPlace given = FpHatPlace(mr, h);  // the game's; what FpModelPut made of it is there now
    FpPlace now, to; memcpy(&now, mr + 0x88, 60); to = now;
    if (h->mirrored && !memcmp(&now, &h->mine, 60) && !memcmp(&now, &before, 60)) return;  // nothing new since the last time
    float s = 0; for (int k = 0; k < 3; ++k) s += float(now.p[k] - m.at[k]) * m.n[k];
    for (int k = 0; k < 3; ++k) to.p[k] = now.p[k] - 2 * s * m.n[k];
    for (int r = 0; r < 3; ++r) { const float d = now.a[r * 3] * m.n[0] + now.a[r * 3 + 1] * m.n[1] + now.a[r * 3 + 2] * m.n[2]; for (int k = 0; k < 3; ++k) to.a[r * 3 + k] = now.a[r * 3 + k] - 2 * d * m.n[k]; }
    FpHatPut(mr, to, true); FpRepPut(mr, h, given, to); h->mine = to; h->mirrored = true; FpMirrorOpen(mr);
    static std::atomic<uint8_t*> said[64]; static std::atomic<int> says{0}; for (auto& x : said) if (x.load() == mr) return;
    const int i = says++; if (i < 200) { said[i & 63] = mr; Log("FPB mirrored: %p on joint %d%s%s, %.2f m from his middle, bones%s", mr, hang.joint, hang.weapon ? ", weapon" : "", hang.on ? ", on him" : "", s, FpBonesOf(mr).c_str()); FpKinds(mr); }
}

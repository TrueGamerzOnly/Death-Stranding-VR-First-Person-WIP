// FP70: the scanner (Odradek) on Sam's left shoulder. The game turns its head at the nearest BT; drawn on a turned chest it must keep that
// direction, and while it works it can come round to where the player sees it. Only numbers here, so that it can be tested.
// All places are world directions from Sam's place; side is 1 when the world's yaw grows to the left.
#pragma once
#include <algorithm>
#include <cmath>
struct FpOdr {
    static constexpr float kPi = 3.14159265f, kNear = 0.44f, kUnder = 0.10f, kOver = 0.02f;
    float act = 0, w = 0, turn = 0, add[3] = {}, eye[3] = {};  // act: it works (0 folded), w: how far it is in view
    bool works = false;
    static float Wrap(float a) { while (a > kPi) a -= 2 * kPi; while (a < -kPi) a += 2 * kPi; return a; }
    // body: its head as it stands on the turned chest; arm: where its arm starts; most: at most this far left of the look (radians).
    void Step(const float* body, const float* arm, const float* eyeAt, float gaze, float side, bool inView, float most, float dt) {
        const float up = body[2] - arm[2];
        works = works ? up > 0.08f : up > 0.18f;  // folded it hangs 8 cm below the arm's start, working it stands 35 cm above
        dt = std::clamp(dt, 0.0f, 0.1f);
        const float k = 1.0f - std::exp(-dt / 0.15f), f = 1.0f - std::exp(-dt / 0.06f);
        act += ((works ? 1.0f : 0.0f) - act) * k; w += ((works && inView ? 1.0f : 0.0f) - w) * k;
        for (int i = 0; i < 3; ++i) eye[i] = eyeAt[i];
        const float x = body[0] - eye[0], y = body[1] - eye[1], z = body[2] - eye[2], r = std::sqrt(x * x + y * y);
        if (r < 0.02f) return;
        float left = side * Wrap(std::atan2(y, x) - gaze);
        if (left < -1.9f) left += 2 * kPi;  // behind the player: it comes round over the left shoulder, never over the right one
        const float goal = std::min(left, most), at = gaze + side * goal, out = std::max(r, kNear) - r;
        const float wantTurn = side * (goal - left), want[3] = {std::cos(at) * out, std::sin(at) * out, std::clamp(z, -kUnder, kOver) - z};
        if (w < 0.02f) { turn = wantTurn; for (int i = 0; i < 3; ++i) add[i] = want[i]; return; }
        turn += (wantTurn - turn) * f;
        for (int i = 0; i < 3; ++i) add[i] += (want[i] - add[i]) * f;
    }
    float Turned() const { return turn * w; }
    // A place on the turned chest to where it is drawn.
    void Place(const float* p, float* o) const {
        const float c = std::cos(Turned()), s = std::sin(Turned()), x = p[0] - eye[0], y = p[1] - eye[1];
        const float q[3] = {eye[0] + c * x - s * y + add[0] * w, eye[1] + s * x + c * y + add[1] * w, p[2] + add[2] * w};
        for (int i = 0; i < 3; ++i) o[i] = q[i];
    }
};

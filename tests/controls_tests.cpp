#include "camera.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

// Script the device state at display rate. Keep raylib's real orthographic
// projection and unprojection, with a fixed viewport and no window or GPU.
namespace devices {
constexpr int width=1600, height=900;
struct Frame {
    std::set<int> keys, taps, mouseDown, clicks, buttons, buttonTaps;
    std::array<float,6> axis{0,0,0,0,-1,-1};
    Vector2 mouse{width*.5f,height*.5f}, delta{};
    bool connected{}, parallel{};
};
Frame frame;
bool keyDown(int k) { return frame.keys.contains(k)||frame.taps.contains(k); }
bool keyPressed(int k) { return frame.taps.contains(k); }
bool mouseDown(int b) { return frame.mouseDown.contains(b); }
bool mousePressed(int b) { return frame.clicks.contains(b); }
Vector2 pointer() { return frame.mouse; }
Vector2 motion() { return frame.delta; }
bool connected(int i) { return i==0 && frame.connected; }
bool buttonPressed(int i,int b) { return connected(i) && frame.buttonTaps.contains(b); }
bool buttonDown(int i,int b) { return buttonPressed(i,b)||(connected(i)&&frame.buttons.contains(b)); }
float axis(int i,int a) { return connected(i) ? frame.axis.at(a) : 0.f; }
Ray ray(Vector2 point,Camera3D camera) {
    if (frame.parallel) return {camera.position,{1,0,0}};
    return GetScreenToWorldRayEx(point,camera,width,height);
}
} // namespace devices

#define IsKeyDown devices::keyDown
#define IsKeyPressed devices::keyPressed
#define IsMouseButtonDown devices::mouseDown
#define IsMouseButtonPressed devices::mousePressed
#define GetMousePosition devices::pointer
#define GetMouseDelta devices::motion
#define IsGamepadAvailable devices::connected
#define IsGamepadButtonPressed devices::buttonPressed
#define IsGamepadButtonDown devices::buttonDown
#define GetGamepadAxisMovement devices::axis
#define GetScreenToWorldRay devices::ray
#include "presentation.hpp"
#undef IsKeyDown
#undef IsKeyPressed
#undef IsMouseButtonDown
#undef IsMouseButtonPressed
#undef GetMousePosition
#undef GetMouseDelta
#undef IsGamepadAvailable
#undef IsGamepadButtonPressed
#undef IsGamepadButtonDown
#undef GetGamepadAxisMovement
#undef GetScreenToWorldRay

namespace {
using namespace ml;
using devices::frame;
int checks{};
#define CHECK(test) do { ++checks; if (!(test)) { std::fprintf(stderr, \
    "controls_tests.cpp(%d) %s\n", __LINE__, #test); std::exit(1); } } while (false)

constexpr float diagonal=.70710678f;
constexpr Vec2 north{-diagonal,-diagonal}, east{diagonal,-diagonal};
bool near(Vec2 v,Vec2 expected) { return dist(v,expected)<.00025f; }
bool quiet(Input x) {
    return !x.attack && !x.interact && !x.cast && !x.dash && !x.cycle && x.choice==-1 && x.element==-1;
}

struct Rig {
    Player p{};
    Controls controls;
    Camera3D camera{};
    Rig() {
        frame={};
        p.active=true; p.pos={41,37}; p.yaw=1.27f;
        // The look-ahead camera is deliberately not centred on the player.
        camera.target={41.45f,.62f,36.81f};
        camera.position=camera.target+Vector3Normalize({diagonal,1.07f,diagonal})*46.f;
        camera.up={0,1,0}; camera.projection=CAMERA_ORTHOGRAPHIC; camera.fovy=12.55f;
        pointAt({3,0});
    }
    void pointAt(Vec2 offset) {
        frame.mouse=GetWorldToScreenEx({p.pos.x+offset.x,.52f,p.pos.z+offset.z},
                                      camera,devices::width,devices::height);
    }
    void poll() { controls.poll(p,camera); }
    Input tick() {
        poll();
        const auto x=controls.take();
        controls.finishFrame();
        return x;
    }
};

void keyboardAndAim() {
    Rig r;
    const auto move=[&](std::set<int> keys,Vec2 expected) {
        frame.keys=keys;
        const auto x=r.tick();
        CHECK(near(x.move,expected));
        CHECK(lengthSq(x.move)<=1.00001f);
        CHECK(near(dir(x.aim),Vec2{1,0}));
        CHECK(quiet(x));
    };
    move({KEY_W},north); move({KEY_D},east);
    move({KEY_S},-north); move({KEY_A},-east);
    move({KEY_W,KEY_D},{0,-1}); move({KEY_W,KEY_A},{-1,0});
    move({KEY_S,KEY_D},{1,0}); move({KEY_S,KEY_A},{0,1});
    move({KEY_A,KEY_D,KEY_S,KEY_W},{});
    // Rotate the camera and tighten the zoom to catch a hard-coded 45Â° mapping.
    r.camera.position=r.camera.target+Vector3{0,27,36};
    r.camera.fovy=5.5f;
    r.pointAt({3,0});
    move({KEY_W},{0,-1}); move({KEY_D},{1,0});
    frame.keys.clear();
    for (Vec2 target : {Vec2{1,2},Vec2{-2,1},Vec2{-1,-2},Vec2{2,-1}}) {
        r.pointAt(target);
        CHECK(near(dir(r.tick().aim),normalized(target)));
    }
    // Hovering over the actor or a parallel ray keeps the last usable aim.
    r.pointAt({.03f,0});
    CHECK(near(dir(r.tick().aim),normalized({2,-1})));
    frame.parallel=true;
    CHECK(near(dir(r.tick().aim),normalized({2,-1})));
}

void bufferedFrames() {
    Rig r;
    // Four 240 Hz displays feed one 60 Hz tick. No finishFrame on displays
    // without a tick, matching the runtime accumulator in main.cpp.
    frame.taps={KEY_SPACE,KEY_Q,KEY_ONE};
    frame.keys={KEY_E,KEY_W};
    frame.clicks={MOUSE_BUTTON_RIGHT,MOUSE_BUTTON_LEFT};
    r.poll();
    frame.taps={KEY_KP_3}; frame.keys.clear(); frame.clicks.clear();
    r.poll();
    frame.taps.clear(); r.poll();
    frame.keys={KEY_A}; r.pointAt({0,-2}); r.poll();
    Input first=r.controls.take();
    CHECK(first.dash && first.cycle && first.cast && first.attack && first.interact);
    CHECK(first.element==2 && first.choice==-1);
    CHECK(near(first.move,-east) && near(dir(first.aim),Vec2{0,-1}));
    r.controls.finishFrame();
    CHECK(quiet(r.tick()));

    // A slow display can feed three simulation ticks. Holds persist until the
    // last tick while edges and a queued UI choice are each consumed once.
    frame.keys={KEY_W,KEY_E}; frame.taps={KEY_Q,KEY_SPACE,KEY_TWO,KEY_G};
    frame.mouseDown={MOUSE_BUTTON_LEFT}; frame.clicks={MOUSE_BUTTON_RIGHT};
    r.controls.choose(2); r.poll();
    for (int i=0;i<3;i++) {
        const auto x=r.controls.take();
        CHECK(near(x.move,north) && x.attack && x.interact);
        CHECK(x.dash==(i==0) && x.cast==(i==0) && x.cycle==(i==0));
        CHECK(x.callRoute==(i==0));
        CHECK(x.choice==(i==0?2:-1) && x.element==(i==0?1:-1));
    }
    r.controls.finishFrame();
    frame.keys={KEY_SPACE,KEY_Q,KEY_G}; frame.mouseDown={MOUSE_BUTTON_RIGHT};
    frame.taps.clear(); frame.clicks.clear();
    {auto held=r.tick();CHECK(quiet(held) && !held.callRoute);}
    frame={};frame.connected=true;frame.buttonTaps={GAMEPAD_BUTTON_LEFT_THUMB};
    {auto ping=r.tick();CHECK(ping.callRoute && !ping.interact && r.controls.usingPad());}
    frame.buttonTaps.clear();CHECK(!r.tick().callRoute);
    for (int i=0;i<3;i++) {
        frame={}; frame.taps={KEY_ONE+i}; CHECK(r.tick().element==i);
        frame.taps={KEY_KP_1+i}; CHECK(r.tick().element==i);
    }
}

void firstPadAction() {
    // No stick motion before the first tap. An old cursor must not steer
    // a Y cast or an RB dash when changing from mouse to controller.
    struct Binding { int button; bool Input::*action; int element; };
    constexpr Binding bindings[]{
        {GAMEPAD_BUTTON_RIGHT_FACE_LEFT, &Input::attack, -1},
        {GAMEPAD_BUTTON_RIGHT_FACE_UP, &Input::cast, -1},
        {GAMEPAD_BUTTON_RIGHT_FACE_DOWN, &Input::dash, -1},
        {GAMEPAD_BUTTON_RIGHT_TRIGGER_1, &Input::dash, -1},
        {GAMEPAD_BUTTON_RIGHT_FACE_RIGHT, &Input::interact, -1},
        {GAMEPAD_BUTTON_LEFT_TRIGGER_1, &Input::cycle, -1},
        {GAMEPAD_BUTTON_LEFT_FACE_LEFT, nullptr, 0},
        {GAMEPAD_BUTTON_LEFT_FACE_UP, nullptr, 1},
        {GAMEPAD_BUTTON_LEFT_FACE_RIGHT, nullptr, 2},
    };
    for (const auto& binding : bindings) {
        Rig r;
        frame.connected=true; r.pointAt({-3,0});
        CHECK(near(dir(r.tick().aim),Vec2{-1,0}) && !r.controls.usingPad());
        frame.buttonTaps={binding.button};
        const auto x=r.tick();
        CHECK(r.controls.usingPad() && near(dir(x.aim),dir(r.p.yaw)));
        CHECK(x.element==binding.element);
        if (binding.action) CHECK(x.*binding.action);
        frame.buttonTaps.clear();
        CHECK(quiet(r.tick()));
    }
}

void sticksAndButtons() {
    Rig r;
    frame.connected=true;
    frame.axis[GAMEPAD_AXIS_LEFT_X]=.18f;
    frame.axis[GAMEPAD_AXIS_RIGHT_Y]=-.2f;
    const auto drift=r.tick();
    CHECK(!r.controls.usingPad() && quiet(drift) && near(drift.move,{}));
    CHECK(near(dir(drift.aim),Vec2{1,0}));

    frame.axis[GAMEPAD_AXIS_LEFT_X]=.62f;
    frame.axis[GAMEPAD_AXIS_RIGHT_Y]=-.91f;
    const auto strafe=r.tick();
    CHECK(r.controls.usingPad() && near(strafe.move,east*.54f));
    CHECK(near(dir(strafe.aim),north));
    frame.axis[GAMEPAD_AXIS_LEFT_X]=1;
    frame.axis[GAMEPAD_AXIS_LEFT_Y]=1;
    frame.axis[GAMEPAD_AXIS_RIGHT_Y]=0;
    const auto diagonalStep=r.tick();
    CHECK(near(diagonalStep.move,Vec2{1,0}) && near(dir(diagonalStep.aim),Vec2{1,0}));
    frame.axis[GAMEPAD_AXIS_LEFT_X]=frame.axis[GAMEPAD_AXIS_LEFT_Y]=0;
    CHECK(near(dir(r.tick().aim),dir(r.p.yaw)));

    frame.buttonTaps={GAMEPAD_BUTTON_RIGHT_FACE_UP,GAMEPAD_BUTTON_RIGHT_FACE_DOWN,
                      GAMEPAD_BUTTON_LEFT_TRIGGER_1};
    frame.buttons={GAMEPAD_BUTTON_RIGHT_FACE_RIGHT,GAMEPAD_BUTTON_RIGHT_FACE_LEFT};
    const auto all=r.tick();
    CHECK(all.attack && all.interact && all.dash && all.cast && all.cycle);
    frame.buttonTaps.clear();
    const auto held=r.tick();
    CHECK(held.attack && held.interact && !held.cast && !held.dash && !held.cycle);
    frame.buttons.clear(); frame.buttonTaps={GAMEPAD_BUTTON_RIGHT_TRIGGER_1};
    CHECK(r.tick().dash);
    frame.buttonTaps.clear(); frame.axis[GAMEPAD_AXIS_RIGHT_TRIGGER]=.83f;
    CHECK(r.tick().attack && r.tick().attack);
    frame.axis[GAMEPAD_AXIS_RIGHT_TRIGGER]=-1;
    CHECK(quiet(r.tick()));

    // Intentional mouse motion or keyboard movement wins over a live stick.
    frame.axis[GAMEPAD_AXIS_LEFT_X]=.83f;
    frame.delta={1,0}; r.tick(); CHECK(r.controls.usingPad());
    frame.delta={0,3}; r.pointAt({-2,0});
    const auto mouse=r.tick();
    CHECK(!r.controls.usingPad() && near(dir(mouse.aim),Vec2{-1,0}));
    frame.delta={}; frame.keys={KEY_W};
    CHECK(near(r.tick().move,north) && !r.controls.usingPad());
    frame.keys.clear(); r.tick(); CHECK(r.controls.usingPad());
    frame.connected=false;
    const auto unplug=r.tick();
    CHECK(!r.controls.usingPad() && near(unplug.move,{}) && quiet(unplug));
}

void pauseAndTrigger() {
    Rig r;
    frame.connected=true;
    auto& trigger=frame.axis[GAMEPAD_AXIS_LEFT_TRIGGER];
    trigger=.10f; CHECK(!r.tick().cast);
    trigger=.76f; r.poll(); r.poll();
    CHECK(r.controls.take().cast && !r.controls.take().cast);
    r.controls.finishFrame();
    CHECK(!r.tick().cast);
    trigger=-1; CHECK(!r.tick().cast);
    trigger=.81f; CHECK(r.tick().cast);

    // Pause or focus loss cancels unconsumed commands. Sampling the current
    // trigger while captured prevents a held trigger from firing on resume.
    frame.keys={KEY_W,KEY_E}; frame.taps={KEY_SPACE,KEY_Q,KEY_THREE};
    frame.clicks={MOUSE_BUTTON_LEFT,MOUSE_BUTTON_RIGHT}; r.controls.choose(1); r.poll();
    r.controls.clear();
    const auto blank=r.controls.take();
    CHECK(quiet(blank) && near(blank.move,{}) && blank.aim==0);
    frame.keys.clear(); frame.taps.clear(); frame.clicks.clear();
    trigger=-1; r.controls.clear();
    trigger=.95f; r.controls.clear(); r.controls.clear();
    CHECK(quiet(r.tick()));
    trigger=-1; CHECK(quiet(r.tick()));
    trigger=.95f; CHECK(r.tick().cast);
    CHECK(quiet(r.tick()));
}
} // namespace

int main() {
    keyboardAndAim();
    bufferedFrames();
    firstPadAction();
    sticksAndButtons();
    pauseAndTrigger();
    std::printf("Passed %d headless controls checks.\n",checks);
    return 0;
}

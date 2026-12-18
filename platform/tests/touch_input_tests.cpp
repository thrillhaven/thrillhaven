#include "finger_sequence.h"
#include "handoff.h"
#include "mobile_hooks.h"
#include "platform.h"
#include "platform/interfacelib.h"
#include "platform/samsutils.h"
#include "touch/touch_input.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

using tpw::test::FingerStep;
constexpr auto Down = SDL_EVENT_FINGER_DOWN;
constexpr auto Move = SDL_EVENT_FINGER_MOTION;
constexpr auto Up = SDL_EVENT_FINGER_UP;
constexpr auto Cancel = SDL_EVENT_FINGER_CANCELED;
SDL_Window* window = nullptr;
int passed = 0;
int failed = 0;

void Check(bool ok, const char* name) {
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    ok ? ++passed : ++failed;
}

struct Recorder : SamsUtilities::UGamework {
    std::vector<std::string> log;
    std::vector<std::string> buttonCells;
    std::vector<std::pair<float, float>> cameraAxes;
    std::string pointerCell = "previous";
    std::string processedCell = "previous";
    int pass = 0;
    int releaseAt = 0;
    int capture = 0;
    int blockedLeaves = 0;
    bool pointer = false;
    bool releaseLongPress = false;
    bool cancelDuringDrag = false;
    bool loseFocusAfterHover = false;
    Recorder() : UGamework(0) {}

    static std::string At(const SamsUtilities::UEvent& event) {
        const auto point = event.GetPosition();
        int32_t x = 0, y = 0;
        tpw::WindowOrigin(x, y);
        return std::to_string(point.x - x) + "," + std::to_string(point.y - y);
    }
    void HandleMouseMoved(const SamsUtilities::UEvent& event) override {
        pointer = true;
        pointerCell = At(event);
        log.push_back("move " + pointerCell);
    }
    void HandleMouseDown(const SamsUtilities::UEvent& event, SamsUtilities::MouseButton button) override {
        capture = 1;
        releaseAt = 0;
        buttonCells.push_back(processedCell);
        log.push_back("down " + std::to_string(button) + " " + At(event));
    }
    void HandleMouseUp(const SamsUtilities::UEvent& event, SamsUtilities::MouseButton button) override {
        releaseAt = pass + 2;
        buttonCells.push_back(processedCell);
        log.push_back("up " + std::to_string(button) + " " + At(event));
    }
    void HandleMouseWheel(const SamsUtilities::UEvent& event, int32_t delta) override {
        log.push_back("wheel " + std::to_string(delta) + " " + At(event));
    }
    void HandleTyping(char, char, uint32_t, bool down) override {
        log.push_back(down ? "key down" : "key up");
    }
    bool Process() override {
        ++pass;
        float panX, panY;
        tpw::mobile::CameraAxes(panX, panY);
        cameraAxes.emplace_back(panX, panY);
        processedCell = pointerCell;
        if (pass == releaseAt) capture = 0;
        if (pass == 1) {
            if (releaseLongPress) {
                Check(tpw::test::PushFingerSequence(SDL_GetWindowID(window), SDL_GetTicksNS(),
                                                   {{Up, 1, .25f, .25f, 0}}), "inject stationary lift");
            }
            if (loseFocusAfterHover) {
                SDL_Event loss{};
                loss.type = SDL_EVENT_WINDOW_FOCUS_LOST;
                loss.window.windowID = SDL_GetWindowID(window);
                Check(SDL_PushEvent(&loss), "inject focus loss before the press");
            }
        }
        if (pass == 2 && cancelDuringDrag)
            Check(tpw::test::PushFingerSequence(SDL_GetWindowID(window), SDL_GetTicksNS(),
                                               {{Cancel, 1, 0, 0, 0}}), "inject cancel after the press");
        return true;
    }
    void Leave() {
        if (!pointer) return;
        if (capture) {
            ++blockedLeaves;
            return;
        }
        pointer = false;
        log.push_back("leave " + std::to_string(pass));
    }
};

Recorder* active = nullptr;
void Run(Recorder& game, int passes = 8) {
    active = &game;
    tpw::config().maxFrames = tpw::CurrentPass() + passes - 1;
    game.Run();
    active = nullptr;
}

void Expect(const Recorder& game, const char* name, const std::vector<std::string>& expected) {
    Check(game.log == expected, name);
    if (game.log == expected) return;
    for (const auto& line : expected) std::printf("  expected %s\n", line.c_str());
    for (const auto& line : game.log) std::printf("  got      %s\n", line.c_str());
}

bool Queue(std::initializer_list<FingerStep> steps, Uint64 base = SDL_GetTicksNS()) {
    return tpw::test::PushFingerSequence(SDL_GetWindowID(window), base, steps);
}

void Sequence(const char* name, std::initializer_list<FingerStep> steps, const std::vector<std::string>& expected) {
    Recorder game;
    Check(Queue(steps), "enqueue finger sequence");
    Run(game);
    Expect(game, name, expected);
}

void QueueMouse(SDL_MouseID id) {
    const SDL_WindowID win = SDL_GetWindowID(window);
    SDL_Event motion{};
    motion.type = SDL_EVENT_MOUSE_MOTION;
    motion.motion.windowID = win;
    motion.motion.which = id;
    motion.motion.x = 100;
    motion.motion.y = 60;
    Check(SDL_PushEvent(&motion), "enqueue mouse motion");
    SDL_Event button{};
    button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    button.button.windowID = win;
    button.button.which = id;
    button.button.button = SDL_BUTTON_LEFT;
    button.button.down = true;
    button.button.x = 100;
    button.button.y = 60;
    Check(SDL_PushEvent(&button), "enqueue mouse down");
    button.type = SDL_EVENT_MOUSE_BUTTON_UP;
    button.button.down = false;
    Check(SDL_PushEvent(&button), "enqueue mouse up");
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.windowID = win;
    wheel.wheel.which = id;
    wheel.wheel.y = 1;
    wheel.wheel.integer_y = 1;
    Check(SDL_PushEvent(&wheel), "enqueue mouse wheel");
}

} // namespace

int main(int argc, char** argv) {
    Check(tpw::touch::ConfigureGameTouch(true), "set the game hint before video initialization");
    Check(!SDL_GetHintBoolean(SDL_HINT_TOUCH_MOUSE_EVENTS, true), "SDL touch-to-mouse synthesis is disabled");
    tpw::SetGameWindowMadeHook([](SDL_Window* made) { window = made; });
    tpw::config().background = true;
    tpw::config().edition = "stp";
    tpw::config().fit = true;
    const Rect bounds{0, 0, 480, 640};
    const unsigned char title[] = {0};
    if (!NewCWindow(nullptr, &bounds, title, false, 0, nullptr, false, 0)) {
        std::fprintf(stderr, "Could not create a game window: %s\n", SDL_GetError());
        return 1;
    }
    Check(SDL_SetWindowSize(window, 400, 240) && SDL_SyncWindow(window), "set a letterboxed 400x240 point window");
    int width = 0, height = 0, pixelWidth = 0, pixelHeight = 0;
    SDL_GetWindowSize(window, &width, &height);
    SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight);
    const float density = SDL_GetWindowPixelDensity(window);
    std::printf("Window %dx%d points, %dx%d pixels, density %.2f\n", width, height, pixelWidth, pixelHeight, density);
    Check(width == 400 && height == 240 && tpw::FitActive(), "real fitted game window");
    if (argc == 2 && std::string(argv[1]) == "--require-hidpi") Check(density > 1, "non-1.0 pixel density");
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    tpw::gPortPointerLeft = [] { active->Leave(); };
    // Touch clicks must keep their own meaning even with a free-camera drag hook installed.
    tpw::gPortDragStart = [](int, uint16_t) { Check(false, "unexpected Free camera drag takeover"); return 0; };

    Sequence("silent finger-down", {{Down, 1, .25f, .25f, 0}}, {});
    {
        Recorder tap;
        Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .26f, .25f, 35}}), "enqueue jittered tap");
        Run(tap);
        Expect(tap, "tap at press point with fitted scaling and deferred leave",
               {"move 120,120", "down 0 120,120", "up 0 120,120", "leave 4"});
        Check(tap.buttonCells == std::vector<std::string>{"120,120", "120,120"},
              "tap presses and releases on the cell computed by Process");
        Check(tap.blockedLeaves == 1, "pointer leave retried after game capture clears");
    }
    {
        Recorder drag;
        Check(Queue({{Down, 1, .25f, .25f, 0}, {Move, 1, .375f, .25f, 30},
                     {Up, 1, .5f, .25f, 60}}), "enqueue drag");
        Run(drag);
        Expect(drag, "drag begins at press point and delivers the last motion before release",
               {"move 120,120", "down 0 120,120", "move 220,120", "move 320,120", "up 0 320,120", "leave 4"});
        Check(drag.buttonCells == std::vector<std::string>{"120,120", "320,120"},
              "drag presses on the initial cell and releases on the final cell");
    }
    Sequence("hold drag uses the same LMB phases",
             {{Down, 1, .25f, .25f, 0}, {Move, 1, .375f, .25f, 370}, {Up, 1, .375f, .25f, 400}},
             {"move 120,120", "down 0 120,120", "move 220,120", "up 0 220,120", "leave 4"});
    Sequence("double tap delivers two complete LMB pairs at their press points",
             {{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 40},
              {Down, 2, .265625f, .25f, 140}, {Up, 2, .265625f, .25f, 190}},
             {"move 120,120", "down 0 120,120", "up 0 120,120",
              "move 132,120", "down 0 132,120", "up 0 132,120", "leave 6"});
    {
        Recorder hold;
        hold.releaseLongPress = true;
        Check(Queue({{Down, 1, .25f, .25f, 0}}), "enqueue stationary long press");
        SDL_Delay(460);
        Run(hold);
        Expect(hold, "stationary long press polls, hovers, then leaves", {"move 120,120", "leave 2"});
    }
    Sequence("two-finger tap is a stationary RMB pair at the centroid",
             {{Down, 1, .25f, .25f, 0}, {Down, 2, .75f, .25f, 10},
              {Up, 1, .25f, .25f, 50}, {Up, 2, .75f, .25f, 70}},
             {"move 320,120", "down 1 320,120", "up 1 320,120", "leave 4"});
    {   // hit slop (platform/touch/slop.h) reaches the tap through gTapSnap: left taps only, the original point otherwise
        int asked = 0;
        tpw::touch::gTapSnap = [&](float& x, float& y) {
            ++asked;
            if (x > 150) return false;   // the tap at x 100 is a near miss of a control at window point 200, 60
            x = 200;
            y = 60;
            return true;
        };
        Sequence("a tap that misses snaps to the control beside it",
                 {{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}},
                 {"move 320,120", "down 0 320,120", "up 0 320,120", "leave 4"});
        Check(asked == 1, "the snap is asked once for a tap");
        Sequence("a tap the snap leaves alone stays at its press point",
                 {{Down, 1, .75f, .25f, 0}, {Up, 1, .75f, .25f, 35}},
                 {"move 520,120", "down 0 520,120", "up 0 520,120", "leave 4"});
        asked = 0;
        Sequence("the snap is never asked for a two-finger tap",
                 {{Down, 1, .25f, .25f, 0}, {Down, 2, .75f, .25f, 10}, {Up, 1, .25f, .25f, 50}, {Up, 2, .75f, .25f, 70}},
                 {"move 320,120", "down 1 320,120", "up 1 320,120", "leave 4"});
        Check(asked == 0, "no snap for the right-click cancel");
        Sequence("a drag is not snapped",
                 {{Down, 1, .25f, .25f, 0}, {Move, 1, .375f, .25f, 30}, {Up, 1, .5f, .25f, 60}},
                 {"move 120,120", "down 0 120,120", "move 220,120", "move 320,120", "up 0 320,120", "leave 4"});
        Check(asked == 0, "no snap for a drag");
        tpw::touch::gTapSnap = nullptr;
    }
    Sequence("pinch expands through two wheel steps, then contracts one",
             {{Down, 1, .25f, .25f, 0}, {Down, 2, .75f, .25f, 10}, {Move, 2, .8125f, .25f, 30},
              {Move, 2, .75f, .25f, 50}, {Up, 1, .25f, .25f, 70}, {Up, 2, .75f, .25f, 80}},
             {"move 345,120", "wheel 1 345,120", "wheel 1 345,120",
              "move 320,120", "wheel -1 320,120", "leave 1"});
    {
        Recorder pan;
        Check(Queue({{Down, 1, .25f, .25f, 0}, {Down, 2, .75f, .25f, 10},
                     {Move, 1, .25f, .375f, 40}, {Move, 2, .75f, .375f, 60}, {Up, 1, .25f, .375f, 70},
                     {Move, 2, .75f, .5f, 80}, {Up, 2, .75f, .5f, 90}}), "enqueue pan");
        Run(pan);
        Expect(pan, "pan never presses a mouse button or moves the world cursor", {});
        Check(pan.cameraAxes.size() == 8 && pan.cameraAxes.front().first == 0.0f &&
              pan.cameraAxes.front().second < 0.0f && pan.cameraAxes.front().second >= -1.0f &&
              pan.cameraAxes[1] == std::pair{0.0f, 0.0f},
              "downward two-finger pan pushes the camera up and stops after lift");
    }
    {
        Recorder pan;
        Check(Queue({{Down, 1, .25f, .25f, 0}, {Down, 2, .75f, .25f, 10},
                     {Move, 1, .275f, .25f, 400}, {Up, 1, .275f, .25f, 410},
                     {Up, 2, .75f, .25f, 420}}), "enqueue short two-finger hold pan");
        Run(pan);
        Expect(pan, "short hold pan cannot send a right-click cancel", {});
        Check(pan.cameraAxes.size() == 8 && pan.cameraAxes.front().first < 0.0f &&
              pan.cameraAxes.front().second == 0.0f && pan.cameraAxes[1] == std::pair{0.0f, 0.0f},
              "short hold pan goes through the camera axes");
    }
    {
        Recorder drag;
        drag.cancelDuringDrag = true;
        Check(Queue({{Down, 1, .25f, .25f, 0}, {Move, 1, .375f, .25f, 1}}), "enqueue held drag");
        Run(drag);
        Expect(drag, "cancel releases a held drag and clears hover",
               {"move 120,120", "down 0 120,120", "move 220,120", "up 0 220,120", "leave 4"});
    }
    {
        Recorder lost;
        lost.loseFocusAfterHover = true;
        Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}}), "enqueue tap before focus loss");
        Run(lost);
        Expect(lost, "focus loss cancels a deferred tap before pressing", {"move 120,120", "leave 2"});
    }
    tpw::gPortDragStart = nullptr;
    {
        Recorder mouse;
        QueueMouse(SDL_TOUCH_MOUSEID);
        Run(mouse);
        Expect(mouse, "drop every SDL_TOUCH_MOUSEID mouse event", {});
    }
    {
        Recorder mixed;
        Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}}), "enqueue touch before mouse and keyboard");
        QueueMouse(1);
        SDL_Event key{};
        key.type = SDL_EVENT_KEY_DOWN;
        key.key.scancode = SDL_SCANCODE_B;
        Check(SDL_PushEvent(&key), "enqueue keyboard down");
        key.type = SDL_EVENT_KEY_UP;
        Check(SDL_PushEvent(&key), "enqueue keyboard up");
        Run(mixed);
        Expect(mixed, "real mouse reclaims input and cancels the still-deferred tap",
               {"move 120,120", "down 0 120,120", "up 0 120,120", "wheel 1 0,0", "key down", "key up"});
    }
    {
        Recorder off;
        Check(tpw::touch::ConfigureGameTouch(false), "turn off finger handling");
        Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}}), "enqueue fingers with touch off");
        Run(off);
        Expect(off, "setting off ignores SDL fingers", {});
        Recorder legacy;
        QueueMouse(SDL_TOUCH_MOUSEID);
        Run(legacy);
        Expect(legacy, "setting off preserves the original SDL mouse path",
               {"move 120,120", "down 0 120,120", "up 0 120,120", "wheel 1 0,0"});
    }
    SDL_Quit();
    std::printf("touch input: %d passed, %d failed\n", passed, failed);
    return failed != 0;
}

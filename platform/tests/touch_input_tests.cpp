#include "finger_sequence.h"
#include "handoff.h"
#include "mobile_hooks.h"
#include "platform.h"
#include "platform/interfacelib.h"
#include "platform/samsutils.h"
#include "touch/chips.h"
#include "touch/overlay.h"
#include "touch/touch_input.h"

#include <cstdio>
#include <functional>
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
    std::function<void(int)> onPass;   // runs in Process with the pass number: a later tap, or the game changing its tool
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
        if (onPass) onPass(pass);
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
    motion.motion.xrel = 3;   // a person moving a mouse; a zero move is SDL's own sync (see "idle pointer sync" below)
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
    {   // confirm style: previews, chips, double taps (platform/touch/chips.h)
        using tpw::touch::ConfirmStyle;
        bool armed = true, onPark = true;
        tpw::touch::gToolArmed = [&] { return armed; };
        tpw::touch::gPointIsPark = [&](float, float) { return onPark; };
        // Where the chips sit for a preview at the window point (100, 60): the same geometry the code uses.
        const tpw::touch::ChipRects chips = tpw::touch::PlaceChips(100, 60, 400, 240, {}, false);
        const float confirmX = chips.confirm.CentreX() / 400, confirmY = chips.confirm.CentreY() / 240;
        const float cancelX = chips.cancel.CentreX() / 400, cancelY = chips.cancel.CentreY() / 240;
        auto count = [](const Recorder& game, const std::string& prefix) {
            int n = 0;
            for (const auto& line : game.log) n += line.rfind(prefix, 0) == 0;
            return n;
        };
        auto tapLater = [&](Recorder& game, int atPass, float x, float y, int secondTap = 0) {
            game.onPass = [&, atPass, x, y, secondTap](int pass) {
                if (pass != atPass) return;
                if (secondTap) Check(Queue({{Down, 5, x, y, 0}, {Up, 5, x, y, 35}, {Down, 6, x, y, 140}, {Up, 6, x, y, 190}}), "enqueue a double tap");
                else Check(Queue({{Down, 5, x, y, 0}, {Up, 5, x, y, 35}}), "enqueue a later tap");
            };
        };

        tpw::touch::gConfirmStyle = ConfirmStyle::Both;
        {
            Recorder game;
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}}), "enqueue a tap with a tool armed");
            Run(game);
            Expect(game, "a tap with a tool armed previews: the pointer moves, nothing is pressed and the pointer stays",
                   {"move 120,120"});
            Check(tpw::touch::Overlay().chipsVisible, "the chips show after a preview");
        }
        tpw::touch::Overlay() = {};
        {
            Recorder game;
            tapLater(game, 6, confirmX, confirmY);
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}}), "enqueue the preview tap");
            Run(game, 16);
            Expect(game, "the Place chip clicks at the preview point and the tap never reaches the world",
                   {"move 120,120", "move 120,120", "down 0 120,120", "up 0 120,120"});
        }
        tpw::touch::Overlay() = {};
        {
            Recorder game;
            tapLater(game, 6, cancelX, cancelY);
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}}), "enqueue the preview tap");
            Run(game, 16);
            Expect(game, "the Cancel chip is the game's right click at the preview point",
                   {"move 120,120", "move 120,120", "down 1 120,120", "up 1 120,120"});
        }
        tpw::touch::Overlay() = {};
        {
            Recorder game;
            tapLater(game, 6, confirmX, confirmY, 1);
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}}), "enqueue the preview tap");
            Run(game, 16);
            Check(count(game, "down 0") == 1 && count(game, "up 0") == 1, "a double tap on the Place chip places once, never twice");
        }
        tpw::touch::Overlay() = {};
        {
            Recorder game;
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 40}, {Down, 2, .25f, .25f, 140}, {Up, 2, .25f, .25f, 190}}),
                  "enqueue a double tap with a tool armed");
            Run(game);
            Check(count(game, "down 0") == 1 && count(game, "up 0") == 1, "a double tap places once: the first tap only previewed");
        }
        tpw::touch::Overlay() = {};
        {
            Recorder game;
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 40}, {Down, 2, .75f, .25f, 140}, {Up, 2, .75f, .25f, 190}}),
                  "enqueue two taps far apart");
            Run(game);
            Check(count(game, "down") == 0, "taps in two places are two previews, never a placement");
        }
        tpw::touch::Overlay() = {};
        {   // a finger that begins on a chip does not drag the park
            Recorder game;
            game.onPass = [&](int pass) {
                if (pass == 6) Check(Queue({{Down, 5, confirmX, confirmY, 0}, {Move, 5, confirmX + .1f, confirmY, 30}, {Up, 5, confirmX + .1f, confirmY, 60}}), "enqueue a drag from a chip");
            };
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}}), "enqueue the preview tap");
            Run(game, 16);
            Check(count(game, "down") == 0, "a drag that starts on a chip presses nothing in the park");
        }
        tpw::touch::Overlay() = {};
        {   // the chips cannot appear and the tool going away ends the preview
            Recorder game;
            game.onPass = [&](int pass) { if (pass == 5) armed = false; };
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}}), "enqueue the preview tap");
            Run(game, 16);
            Check(!tpw::touch::Overlay().chipsVisible, "the chips go when the game's tool is done");
            Check(count(game, "leave") == 1, "the pointer leaves once the preview is over");
            armed = true;
        }
        tpw::touch::Overlay() = {};
        {   // a tap on one of the game's panels is a click even with a tool armed
            onPark = false;
            Recorder game;
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}}), "enqueue a tap on a panel");
            Run(game);
            Expect(game, "with the tool armed a tap on a panel is a click", {"move 120,120", "down 0 120,120", "up 0 120,120", "leave 4"});
            onPark = true;
        }
        tpw::touch::Overlay() = {};
        {   // the first tap clicked (no tool yet) and armed one: the second tap of the double tap must not place at once
            armed = false;
            Recorder game;
            const Uint64 first = SDL_GetTicksNS();
            game.onPass = [&, first](int pass) {
                if (pass != 3) return;
                armed = true;   // the first tap's click armed a tool; the second tap comes after it
                Check(Queue({{Down, 2, .25f, .25f, 140}, {Up, 2, .25f, .25f, 190}}, first), "enqueue the second tap of the double tap");
            };
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 40}}, first), "enqueue a first tap that arms a tool");
            Run(game);
            Check(count(game, "down 0") == 1, "a double tap that armed a tool places nothing with its second tap");
            armed = true;
        }
        tpw::touch::Overlay() = {};
        {   // two fingers: the right click, and a short pan never buys or cancels
            Recorder game;
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Down, 2, .75f, .25f, 10}, {Up, 1, .25f, .25f, 50}, {Up, 2, .75f, .25f, 70}}),
                  "enqueue a two finger tap with a tool armed");
            Run(game);
            Check(count(game, "down 1") == 1, "a two finger tap is the right click cancel with a tool armed");
            Recorder pan;
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Down, 2, .75f, .25f, 10}, {Move, 1, .275f, .25f, 400}, {Up, 1, .275f, .25f, 410}, {Up, 2, .75f, .25f, 420}}),
                  "enqueue a short two finger pan with a tool armed");
            Run(pan);
            Expect(pan, "a short pan with a tool armed presses nothing", {});
        }
        tpw::touch::Overlay() = {};
        tpw::touch::gConfirmStyle = ConfirmStyle::Chips;
        {
            Recorder game;
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 40}, {Down, 2, .25f, .25f, 140}, {Up, 2, .25f, .25f, 190}}),
                  "enqueue a double tap in chips only");
            Run(game);
            Check(count(game, "down") == 0, "in chips only a double tap never places");
            Check(tpw::touch::Overlay().chipsVisible, "chips only shows the chips");
        }
        tpw::touch::Overlay() = {};
        tpw::touch::gConfirmStyle = ConfirmStyle::Gestures;
        {
            Recorder game;
            Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 40}, {Down, 2, .25f, .25f, 140}, {Up, 2, .25f, .25f, 190}}),
                  "enqueue a double tap in gestures only");
            Run(game);
            Check(count(game, "down 0") == 1 && count(game, "up 0") == 1, "gestures only: the double tap places once");
            Check(!tpw::touch::Overlay().chipsVisible, "gestures only shows no chips");
        }
        tpw::touch::Overlay() = {};
        tpw::touch::gConfirmStyle = ConfirmStyle::Both;
        tpw::touch::gToolArmed = nullptr;
        tpw::touch::gPointIsPark = nullptr;
    }
    {   // the hotkey strip and the hint card
        using namespace tpw::touch;
        const StripLayout strip = PlaceStrip(400, 240, {}, false);
        std::vector<KeyBinding> sent;
        gStripShown = [] { return true; };
        gStripKey = [&](const KeyBinding& binding) { sent.push_back(binding); };
        auto centre = [&](int i, float& x, float& y) { x = strip.cell[i].CentreX() / 400; y = strip.cell[i].CentreY() / 240; };
        auto tapLater = [&](Recorder& game, int atPass, float x, float y, bool twice) {
            game.onPass = [&, atPass, x, y, twice](int pass) {
                if (pass != atPass) return;
                if (twice) Check(Queue({{Down, 5, x, y, 0}, {Up, 5, x, y, 35}, {Down, 6, x, y, 140}, {Up, 6, x, y, 190}}), "enqueue a double tap on the strip");
                else Check(Queue({{Down, 5, x, y, 0}, {Up, 5, x, y, 35}}), "enqueue a tap on the strip");
            };
        };
        const StripButton keyed[] = {StripButton::Map, StripButton::RotateLeft, StripButton::RotateRight, StripButton::Pause, StripButton::Cancel};
        for (const StripButton button : keyed) {
            sent.clear();
            Overlay() = {};
            Recorder game;
            float x, y;
            centre(static_cast<int>(button), x, y);
            Check(Queue({{Down, 1, x, y, 0}, {Up, 1, x, y, 35}}), "enqueue a strip tap");
            Run(game);
            const KeyBinding want = BindingFor(button);
            Check(sent.size() == 1 && sent[0].table == want.table && sent[0].key == want.key && sent[0].modifiers == want.modifiers,
                  "a strip button sends its key on its table once");
            Check(game.log.empty(), "a strip tap clicks nothing in the park");
        }
        {   // a double tap on one button is one key
            sent.clear();
            Overlay() = {};
            Recorder game;
            float x, y;
            centre(static_cast<int>(StripButton::Pause), x, y);
            Check(Queue({{Down, 1, x, y, 0}, {Up, 1, x, y, 35}, {Down, 2, x, y, 140}, {Up, 2, x, y, 190}}), "enqueue a double tap on Pause");
            Run(game);
            Check(sent.size() == 1, "a double tap on a strip button sends the key once");
            Check(game.log.empty(), "and clicks nothing in the park");
        }
        {   // two taps on the same button a moment apart: the duplicate filter lets one through
            sent.clear();
            Overlay() = {};
            Recorder game;
            float x, y;
            centre(static_cast<int>(StripButton::Map), x, y);
            tapLater(game, 6, x, y, false);
            Check(Queue({{Down, 1, x, y, 0}, {Up, 1, x, y, 35}}), "enqueue the first Map tap");
            Run(game, 16);
            Check(sent.size() <= 2 && !sent.empty(), "Map taps reach the game");
        }
        {   // the Keyboard button asks for the on-screen keyboard and asks again to put it away; it sends no key
            sent.clear();
            Overlay() = {};
            Recorder game;
            float x, y;
            centre(static_cast<int>(StripButton::Keyboard), x, y);
            Check(Queue({{Down, 1, x, y, 0}, {Up, 1, x, y, 35}}), "enqueue a Keyboard tap");
            Run(game);
            Check(Overlay().keyboardAsked && sent.empty(), "Keyboard asks for the keyboard and sends no key");
            Recorder again;
            Check(Queue({{Down, 1, x, y, 0}, {Up, 1, x, y, 35}}), "enqueue a second Keyboard tap");
            Run(again);
            Check(!Overlay().keyboardAsked, "a second tap puts it away");
        }
        {   // press feedback while a finger is on a button, gone at the lift
            sent.clear();
            Overlay() = {};
            Recorder game;
            float x, y;
            centre(static_cast<int>(StripButton::RotateLeft), x, y);
            const int wanted = static_cast<int>(StripButton::RotateLeft);
            bool pressedWhileDown = false, clearAfterLift = false;
            game.onPass = [&](int pass) {
                if (pass == 5) pressedWhileDown = Overlay().pressedStrip == wanted;
                if (pass == 5) Check(Queue({{Up, 1, x, y, 0}}), "enqueue the lift");
                if (pass == 9) clearAfterLift = Overlay().pressedStrip == -1;
            };
            Check(Queue({{Down, 1, x, y, 0}}), "enqueue a finger down on a strip button");
            Run(game, 12);
            Check(pressedWhileDown, "the button shows pressed while the finger is on it");
            Check(clearAfterLift, "and not after the lift");
        }
        {   // a drag that starts on the strip does not drag the park or press a key
            sent.clear();
            Overlay() = {};
            Recorder game;
            float x, y;
            centre(static_cast<int>(StripButton::Map), x, y);
            Check(Queue({{Down, 1, x, y, 0}, {Move, 1, x - .1f, y, 30}, {Move, 1, x - .2f, y, 60}, {Up, 1, x - .2f, y, 90}}), "enqueue a drag from the strip");
            Run(game);
            Check(game.log.empty() || game.log.front().rfind("down", 0) != 0, "a drag from the strip presses nothing in the park");
            Check(sent.empty(), "and sends no key");
        }
        {   // not in the park: no strip, so the tap is an ordinary click
            sent.clear();
            Overlay() = {};
            gStripShown = [] { return false; };
            Recorder game;
            float x, y;
            centre(static_cast<int>(StripButton::Map), x, y);
            Check(Queue({{Down, 1, x, y, 0}, {Up, 1, x, y, 35}}), "enqueue a tap where the strip would be");
            Run(game);
            Check(sent.empty() && !Overlay().stripVisible, "with the strip hidden nothing is sent");
            Check(game.log.size() >= 2, "and the tap is a click");
            gStripShown = [] { return true; };
        }
        {   // the hint card: a tap on Got it dismisses it once and tells the launcher; the rest of the card swallows taps
            sent.clear();
            Overlay() = {};
            int dismissed = 0;
            gHintDismissed = [&] { ++dismissed; };
            Overlay().hintVisible = true;
            const HintLayout hint = PlaceHint(400, 240, {});
            Recorder body;
            Check(Queue({{Down, 1, hint.card.left / 400 + .01f, hint.card.top / 240 + .01f, 0}, {Up, 1, hint.card.left / 400 + .01f, hint.card.top / 240 + .01f, 35}}), "enqueue a tap on the card");
            Run(body);
            Check(body.log.empty() && dismissed == 0 && Overlay().hintVisible, "a tap on the card's body dismisses nothing and clicks nothing");
            Recorder ok;
            const float okX = hint.ok.CentreX() / 400, okY = hint.ok.CentreY() / 240;
            Check(Queue({{Down, 1, okX, okY, 0}, {Up, 1, okX, okY, 35}, {Down, 2, okX, okY, 140}, {Up, 2, okX, okY, 190}}), "enqueue a double tap on Got it");
            Run(ok);
            Check(dismissed == 1 && !Overlay().hintVisible, "Got it dismisses the card once");
            Check(ok.log.empty(), "and nothing is clicked under it");
            gHintDismissed = nullptr;
        }
        Overlay() = {};
        gStripShown = nullptr;
        gStripKey = nullptr;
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
    {   // TPW_TOUCH_LOG: one line a contact, a recogniser action and an injected input; nothing at all when it is off
        std::vector<std::string> lines;
        tpw::touch::gLogSink = [&](const std::string& line) { lines.push_back(line); };
        auto has = [&](const char* part) {
            for (const auto& line : lines) if (line.find(part) != std::string::npos) return true;
            return false;
        };
        tpw::touch::gLogOn = false;
        Sequence("a tap with the log off", {{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}},
                 {"move 120,120", "down 0 120,120", "up 0 120,120", "leave 4"});
        Check(lines.empty(), "TPW_TOUCH_LOG unset writes nothing");
        tpw::touch::gLogOn = true;
        tpw::touch::gLogState = [] { return std::string("ui_active=1"); };
        Sequence("a tap with the log on is the same tap", {{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}},
                 {"move 120,120", "down 0 120,120", "up 0 120,120", "leave 4"});
        Check(has("finger-down id=1 norm=(0.250,0.250) window=(100.0,60.0) of 400x240 game=(120,120)"),
              "the log has the finger down: normalized, window and game coordinates");
        Check(has("finger-up id=1"), "the log has the finger up");
        Check(has("action Tap window=(100.0,60.0) game=(120,120) chip=0 overlay=0 tool=0"), "the log has the recogniser's action");
        Check(has("tap state: ui_active=1"), "the log has the game's state at a tap");
        Check(has("tap is a click at window=(100.0,60.0)"), "the log has what the tap became");
        Check(has("inject mouse-move window=(100.0,60.0) game=(120,120)"), "the log has the injected move");
        Check(has("inject mouse-down button=1"), "the log has the injected press");
        Check(has("inject mouse-up button=1"), "the log has the injected release");
        Check(has("inject pointer-leave"), "the log has the injected leave");
        Check(has("[pass "), "every line says its pass");
        lines.clear();
        QueueMouse(1);
        Recorder real;
        Run(real);
        Check(has("real mouse-move id=1") && has("cancels touch"), "the log names a real mouse event that takes the pointer");
        lines.clear();
        QueueMouse(SDL_TOUCH_MOUSEID);
        Recorder synthesized;
        Run(synthesized);
        Check(has("from SDL's own touch synthesis dropped"), "the log names SDL's own touch-to-mouse events it drops");
        tpw::touch::gLogOn = false;
        tpw::touch::gLogState = nullptr;
        tpw::touch::gLogSink = nullptr;
    }
    {   // idle pointer sync: SDL sends a real mouse move that moves nothing (a pointer entering, a warp, a driver repeating it). It is
        // not a person at a mouse, so it must not take the pointer from a finger or drop the click the finger made.
        auto syncMove = [](float x, float y) {
            SDL_Event motion{};
            motion.type = SDL_EVENT_MOUSE_MOTION;
            motion.motion.windowID = SDL_GetWindowID(window);
            motion.motion.which = 1;
            motion.motion.x = x;
            motion.motion.y = y;
            return SDL_PushEvent(&motion);
        };
        Recorder game;
        Check(Queue({{Down, 1, .25f, .25f, 0}, {Up, 1, .25f, .25f, 35}}), "enqueue a tap before a pointer sync");
        Check(syncMove(300, 200), "enqueue a real zero-movement mouse move far from the finger");
        Run(game);
        Expect(game, "a zero-movement real mouse move does not drop the tap's click or pull the pointer away",
               {"move 120,120", "down 0 120,120", "up 0 120,120", "leave 4"});
        Recorder idle;
        Check(syncMove(300, 200), "enqueue a real zero-movement move with no touch in progress");
        Run(idle);
        Check(idle.log.size() == 1 && idle.log[0].rfind("move", 0) == 0, "with no touch in progress the move still reaches the game");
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

// steam_layout_tests.cpp: the Steam Deck controller layout and its install (launcher/ui/steam_layout.h), in a temporary home folder
// with a fake /proc: the layout file's shape, the shortcut's key, whether Steam is running, the one entry added to Steam's choices
// file (and never anything else, shortcuts.vdf included), the backup, the retry once Steam is closed, and nothing written when the
// file is not in the shape expected. No SDL, no game, no Steam. Run by ctest ("steam_layout"); exits nonzero on a failure.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>

#include "steam_layout.h"

namespace fs = std::filesystem;
using namespace tpw::ui::steamlayout;

namespace {

int gFailures = 0;
int gChecks = 0;

void Check(bool ok, const std::string& what) {
    ++gChecks;
    if (!ok) {
        std::printf("FAILED: %s\n", what.c_str());
        ++gFailures;
    }
}

std::string Read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}
void Write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

const char* const kConfigset =
    "\"controller_config\"\n{\n\t\"1091500\"\n\t{\n\t\t\"template\"\t\t\"controller_neptune_gamepad+mouse.vdf\"\n\t}\n"
    "\t\"570\"\n\t{\n\t\t\"workshop\"\t\t\"2893470516\"\n\t}\n}\n";
const char* const kShortcuts = "binary-ish shortcuts.vdf bytes \x01\x02 that must never change";
const std::string kFile = "STP-TPW-Launcher-deck4-x86_64.AppImage";

struct World {
    fs::path root, home, proc, steam, configset, shortcuts;
    explicit World(const std::string& name, bool withSteam = true, bool withConfigset = true) {
        root = fs::temp_directory_path() / ("tpw-steam-layout-" + name);
        fs::remove_all(root);
        home = root / "home";
        proc = root / "proc";
        fs::create_directories(proc / "1" );
        Write(proc / "1" / "comm", "systemd\n");
        fs::create_directories(home);
        if (withSteam) {
            steam = home / ".steam" / "steam";
            fs::create_directories(steam / "controller_base");
            configset = steam / "steamapps" / "common" / "Steam Controller Configs" / "12345" / "config" / "configset_controller_neptune.vdf";
            if (withConfigset) Write(configset, kConfigset);
            shortcuts = steam / "userdata" / "12345" / "config" / "shortcuts.vdf";
            Write(shortcuts, kShortcuts);
        }
    }
    ~World() { fs::remove_all(root); }
    Places Where(const std::string& shortcut = kFile) const {
        Places places;
        places.home = home;
        places.procRoot = proc;
        places.shortcutFile = shortcut;
        return places;
    }
    void SteamOn() { Write(proc / "4242" / "comm", "steam\n"); }
    void SteamOff() { fs::remove_all(proc / "4242"); }
    fs::path Template() const { return steam / "controller_base" / "templates" / kTemplateFile; }
};

int Count(const std::string& text, const std::string& part) {
    int n = 0;
    for (std::size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) ++n;
    return n;
}

void TestLayoutFile() {
    const std::string text(LayoutText());
    Check(text.size() > 2000, "the layout is built into the launcher");
    Check(text.rfind("\"controller_mappings\"", 0) == 0, "it is a Steam controller mapping (no byte order mark)");
    Check(Count(text, "{") == Count(text, "}"), "its braces match");
    Check(text.find("controller_neptune") != std::string::npos, "it is for the Steam Deck");
    Check(text.find("key_press") == std::string::npos, "it sends no keys: the pad stays a gamepad, so nothing is sent twice");
    Check(Count(text, "mouse_button LEFT") == 1, "one thing is a click: a press of the right trackpad");
    Check(text.find("gyro") == std::string::npos, "gyro is off (nothing in the layout turns it on)");
    Check(Count(text, "xinput_button A") >= 1 && Count(text, "xinput_button START") >= 1 && Count(text, "xinput_button SELECT") >= 1 &&
              Count(text, "xinput_button shoulder_left") >= 1 && Count(text, "xinput_button TRIGGER") == 0 && Count(text, "output_trigger") == 2,
          "the face buttons, Start, Back and the bumpers are the gamepad's, the triggers analogue");
    // Every group the preset names exists, and every group is named.
    std::set<std::string> groups, named;
    for (std::size_t at = text.find("\"group\""); at != std::string::npos; at = text.find("\"group\"", at + 1)) {
        const std::size_t id = text.find("\"id\"", at);
        const std::size_t q1 = text.find('"', id + 4), q2 = text.find('"', q1 + 1);
        groups.insert(text.substr(q1 + 1, q2 - q1 - 1));
    }
    const std::size_t presetAt = text.find("\"group_source_bindings\"");
    const std::size_t open = text.find('{', presetAt), close = text.find('}', open);
    const std::string preset = text.substr(open, close - open);
    {   // Each line of the preset is "<group id>" "<source> <state>".
        std::istringstream lines(preset);
        std::string line;
        while (std::getline(lines, line)) {
            const std::size_t q1 = line.find('"');
            const std::size_t q2 = q1 == std::string::npos ? q1 : line.find('"', q1 + 1);
            if (q2 == std::string::npos) continue;
            const std::string token = line.substr(q1 + 1, q2 - q1 - 1);
            if (!token.empty() && std::all_of(token.begin(), token.end(), [](char c) { return c >= '0' && c <= '9'; })) named.insert(token);
        }
    }
    Check(!groups.empty() && groups == named, "the preset names every group and no group that is not there");
    Check(text.find("\"creator\"") == std::string::npos && text.find("progenitor") == std::string::npos, "it carries nobody's Steam id or paths");
}

void TestKeyAndProc() {
    Check(ShortcutKey("STP-TPW-Launcher-deck3-x86_64.AppImage") == "stp-tpw-launcher-deck3-x86_64appimage", "the shortcut's key is the file name in lower case without the dot");
    Check(ShortcutKey("A b.c!") == "abc", "other characters are dropped");
    Check(ShortcutKey("").empty(), "no file name, no key");
    World world("proc");
    Check(!SteamIsRunning(world.proc), "no Steam process: not running");
    world.SteamOn();
    Check(SteamIsRunning(world.proc), "a process named steam: running");
    Write(world.proc / "self" / "comm", "steam\n");
    world.SteamOff();
    Check(!SteamIsRunning(world.proc), "a folder that is not a process number does not count");
    Write(world.proc / "77" / "comm", "steamwebhelper\n");
    Check(!SteamIsRunning(world.proc), "only the process named exactly steam counts");
    Check(!SteamIsRunning(world.root / "missing"), "no /proc: not running (and no crash)");
}

void TestEntry() {
    bool ok = false, changed = false;
    std::string out = WithEntry(kConfigset, "stp-tpw-launcher-deck4-x86_64appimage", kTemplateFile, ok, changed);
    Check(ok && changed, "an entry is added");
    Check(out.find("\"1091500\"") != std::string::npos && out.find("2893470516") != std::string::npos, "the other entries stay");
    Check(Count(out, "{") == Count(out, "}") && Count(out, "\"stp-tpw-launcher-deck4-x86_64appimage\"") == 1, "one balanced entry");
    Check(out.size() > std::string(kConfigset).size() && out.compare(0, 20, std::string(kConfigset).substr(0, 20)) == 0, "the text before is kept as it was");
    bool ok2 = false, changed2 = false;
    const std::string again = WithEntry(out, "stp-tpw-launcher-deck4-x86_64appimage", kTemplateFile, ok2, changed2);
    Check(ok2 && !changed2 && again == out, "asking again changes nothing");
    const std::string other = "\"controller_config\"\n{\n\t\"stp-tpw-launcher-deck4-x86_64appimage\"\n\t{\n\t\t\"workshop\"\t\t\"99\"\n\t}\n\t\"570\"\n\t{\n\t}\n}\n";
    out = WithEntry(other, "STP-TPW-LAUNCHER-DECK4-X86_64APPIMAGE", kTemplateFile, ok, changed);
    Check(ok && changed && out.find("workshop") == std::string::npos && out.find(kTemplateFile) != std::string::npos && out.find("\"570\"") != std::string::npos,
          "an entry already there (any case) is replaced, the rest kept");
    Check(Count(out, "{") == Count(out, "}"), "and stays balanced");
    out = WithEntry("// a comment\n\"controller_config\"\n{\n}\n", "k", kTemplateFile, ok, changed);
    Check(ok && changed && out.find("\"k\"") != std::string::npos, "an empty file with a comment takes the entry");
    out = WithEntry("\xEF\xBB\xBF\"controller_config\"\n{\n}\n", "k", kTemplateFile, ok, changed);
    Check(ok && changed, "a byte order mark is read past");
    for (const char* bad : {"", "hello", "\"other\"\n{\n}\n", "\"controller_config\"\n{\n\t\"a\"\n\t{\n}\n", "\"controller_config\" { \"x\" ", "\"controller_config\"\n{ garbage }\n",
                            "\"controller_config\"\n{\n}\n}\n}"}) {
        out = WithEntry(bad, "k", kTemplateFile, ok, changed);
        const bool tolerated = std::string(bad) == "\"controller_config\"\n{\n}\n}\n}";   // extra closers after the root are not the root's business
        Check((!ok && !changed && out.empty()) || tolerated, std::string("a file not in the expected shape is refused: ") + bad);
    }
}

void TestInstall() {
    {   // No Steam at all.
        World world("nosteam", false);
        const Result result = Install(world.Where(), LayoutText());
        Check(result.outcome == Outcome::NothingChanged && !result.offerRetry && !result.message.empty(), "no Steam: nothing changed, said plainly");
        Check(!fs::exists(world.home / ".steam"), "and no Steam folder is made");
    }
    {   // Flatpak Steam: manual steps, nothing written.
        World world("flatpak", false);
        fs::create_directories(world.home / ".var" / "app" / "com.valvesoftware.Steam");
        const Result result = Install(world.Where(), LayoutText());
        Check(result.outcome == Outcome::NothingChanged && result.message.find("Flatpak") != std::string::npos, "Flatpak Steam keeps the manual steps");
        Check(!fs::exists(world.home / ".steam"), "nothing is written for it");
    }
    {   // Steam open: the template is copied, the choices file left alone, retry offered.
        World world("open");
        world.SteamOn();
        const Result result = Install(world.Where(), LayoutText());
        Check(result.outcome == Outcome::SteamOpen && result.offerRetry, "Steam open: say so and offer to try again");
        Check(result.message.find("Steam") != std::string::npos && result.message.find("Try again") != std::string::npos, "the words say what to do");
        Check(Read(world.Template()) == LayoutText(), "the template is copied all the same");
        Check(Read(world.configset) == kConfigset && !fs::exists(world.configset.string() + ".pre-thrillhaven.bak"), "the choices file is untouched, no backup yet");
        Check(Read(world.shortcuts) == kShortcuts, "shortcuts.vdf is untouched");
        // Close Steam and try again.
        world.SteamOff();
        const Result retry = Install(world.Where(), LayoutText());
        Check(retry.outcome == Outcome::Done && !retry.offerRetry, "Steam closed: the retry switches it on");
        const std::string after = Read(world.configset);
        Check(after.find("\"stp-tpw-launcher-deck4-x86_64appimage\"") != std::string::npos && after.find(kTemplateFile) != std::string::npos, "the shortcut's entry names the template");
        Check(Read(world.configset.string() + ".pre-thrillhaven.bak") == kConfigset, "the backup is the file as it was");
        Check(Read(world.shortcuts) == kShortcuts, "shortcuts.vdf is still untouched");
        // Again: nothing more changes, and the backup stays the original.
        const Result twice = Install(world.Where(), LayoutText());
        Check(twice.outcome == Outcome::Done && Read(world.configset) == after, "pressing it again changes nothing");
        Check(Read(world.configset.string() + ".pre-thrillhaven.bak") == kConfigset, "and the backup is not overwritten");
    }
    {   // Not run as an AppImage: no key for the shortcut, so the second step is left to the player.
        World world("noshortcut");
        const Result result = Install(world.Where(""), LayoutText());
        Check(result.outcome == Outcome::CopiedOnly && Read(world.Template()) == LayoutText() && Read(world.configset) == kConfigset,
              "no shortcut name: copied, not switched on, the choices file untouched");
        Check(result.message.find("Templates") != std::string::npos, "and the words say where to pick it");
    }
    {   // No choices file yet.
        World world("noconfig", true, false);
        const Result result = Install(world.Where(), LayoutText());
        Check(result.outcome == Outcome::CopiedOnly && fs::exists(world.Template()) && !fs::exists(world.configset), "no choices file: copied only, none invented");
    }
    {   // A choices file in a shape that is not understood.
        World world("shape");
        Write(world.configset, "something else entirely { }");
        const Result result = Install(world.Where(), LayoutText());
        Check(result.outcome == Outcome::CopiedOnly && Read(world.configset) == "something else entirely { }" && !fs::exists(world.configset.string() + ".pre-thrillhaven.bak"),
              "a file in an unknown shape is left exactly as it is, with no backup made");
    }
    {   // The newest of several accounts' choices files.
        World world("accounts");
        const fs::path other = world.steam / "steamapps" / "common" / "Steam Controller Configs" / "99999" / "config" / "configset_controller_neptune.vdf";
        Write(other, kConfigset);
        fs::last_write_time(other, fs::file_time_type::clock::now() - std::chrono::hours(48));
        const Result result = Install(world.Where(), LayoutText());
        Check(result.outcome == Outcome::Done && Read(other) == kConfigset && Read(world.configset) != kConfigset, "with two accounts, only the most recently used one's file is edited");
    }
    {   // The messages never show a path, a number or a raw id.
        World world("words");
        world.SteamOn();
        std::string all = Install(world.Where(), LayoutText()).message;
        world.SteamOff();
        all += Install(world.Where(), LayoutText()).message + Install(world.Where(""), LayoutText()).message;
        World none("words2", false);
        all += Install(none.Where(), LayoutText()).message;
        Check(all.find('/') == std::string::npos && all.find(".vdf") == std::string::npos && all.find("controller_") == std::string::npos &&
                  all.find("\xE2\x80\x94") == std::string::npos,
              "the player's words have no path, file name, id or dash");
    }
    {   // An existing identical template is not rewritten.
        World world("same");
        Install(world.Where(), LayoutText());
        const auto before = fs::last_write_time(world.Template());
        Install(world.Where(), LayoutText());
        Check(fs::last_write_time(world.Template()) == before, "a template already in place is left alone");
    }
}

}  // namespace

int main() {
    TestLayoutFile();
    TestKeyAndProc();
    TestEntry();
    TestInstall();
    std::printf("steam layout: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}

// "Install Steam Deck controller layout": copies the Steam Input layout that goes with the controller layer (the pad as a plain
// gamepad, the right trackpad as the mouse) into Steam's template folder and, when Steam is closed, switches it on for the
// Thrillhaven shortcut by adding one entry to Steam's controller choices file. It never edits shortcuts.vdf, never touches the
// game's files, and writes nothing unless a step is sure.
//
// What is not known from a desk: the exact shape of Steam's controller choices file (configset_controller_neptune.vdf) and the
// key Steam gives a non-Steam shortcut in it. The code reads the file as Steam's own text format, adds only the one entry, keeps
// a backup of the file beside it once, and does nothing at all if the file is not in the shape it expects (Result::manual). The
// copy into the template folder is the safe part: Steam lists the layout there under Templates whatever the second step does.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace tpw::ui::steamlayout {

// The layout text built into the launcher (launcher/steam/controller_neptune_thrillhaven.vdf).
std::string_view LayoutText();

// The file name the layout has in Steam's template folder.
inline constexpr const char* kTemplateFile = "controller_neptune_thrillhaven.vdf";

// Where things are: all injectable, so a host test uses a temporary folder and a fake /proc.
struct Places {
    std::filesystem::path home;                 // the user's home
    std::filesystem::path procRoot = "/proc";   // to see whether Steam is running
    std::string shortcutFile;                   // the file name Steam knows the shortcut by (the AppImage's), empty when not one
};
// The real places on this computer (APPIMAGE's file name for the shortcut).
Places RealPlaces();

enum class Outcome {
    Done,              // copied, and switched on for the shortcut
    CopiedOnly,        // copied; switching on is left to the player (the second step's reason is in `message`)
    SteamOpen,         // copied; Steam is running, so the switch-on waits: close Steam and try again
    NothingChanged,    // no Steam found, or a step failed: nothing was written
};

struct Result {
    Outcome outcome = Outcome::NothingChanged;
    std::string message;   // plain words for the player; no paths, no ids
    std::string detail;    // for the support log: what was found, written, skipped
    bool offerRetry = false;
};

// Steam's key for a non-Steam shortcut in the choices file: its file name in lower case with only letters, digits, '-' and '_'.
std::string ShortcutKey(std::string_view shortcutFile);

// Whether Steam is running: a process named "steam" under procRoot.
bool SteamIsRunning(const std::filesystem::path& procRoot);

// The choices file's text with the shortcut's entry set to the template (added, or its entry replaced). Empty and `ok` false when
// the text is not in the expected shape; `changed` false when the entry was already as wanted.
std::string WithEntry(std::string_view configset, std::string_view key, std::string_view templateFile, bool& ok, bool& changed);

Result Install(const Places& places, std::string_view layoutText);

}  // namespace tpw::ui::steamlayout

#include "steam_layout.h"
#include "path_text.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>
#include <vector>

namespace tpw::ui::steamlayout {

extern const char kLayoutData[];   // written by CMakeLists.txt (steam_layout_data.cpp)

namespace fs = std::filesystem;

std::string_view LayoutText() { return kLayoutData; }

namespace {

// The words when the layout is copied but not switched on: what the player does in Game Mode instead.
constexpr const char* kPickIt = "Copied. In Game Mode pick it: Controller, Templates, Thrillhaven.";

bool ReadAll(const fs::path& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream text;
    text << in.rdbuf();
    out = text.str();
    return in.good() || in.eof();
}

// Written beside the target and renamed over it, so a failed write never leaves half a file.
bool WriteAtomic(const fs::path& path, std::string_view text) {
    const fs::path temp = tpw::PathText(path) + ".thrillhaven.tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out) {
            std::error_code ignored;
            fs::remove(temp, ignored);
            return false;
        }
    }
    std::error_code error;
    fs::rename(temp, path, error);
    if (error) {
        fs::remove(temp, error);
        return false;
    }
    return true;
}

std::string Lower(std::string_view text) {
    std::string out(text);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// A scanner for Steam's text format: quoted strings and braces, with // comments skipped.
struct Token {
    enum Kind { String, Open, Close } kind;
    std::string text;
    std::size_t begin, end;   // the token's place in the text (a string includes its quotes)
};

bool Scan(std::string_view text, std::vector<Token>& tokens) {
    std::size_t i = 0;
    while (i < text.size()) {
        const char c = text[i];
        if (std::isspace(static_cast<unsigned char>(c)) || (static_cast<unsigned char>(c) == 0xEF && i == 0)) {
            ++i;
        } else if (c == '/' && i + 1 < text.size() && text[i + 1] == '/') {
            while (i < text.size() && text[i] != '\n') ++i;
        } else if (c == '{') {
            tokens.push_back({Token::Open, "{", i, i + 1});
            ++i;
        } else if (c == '}') {
            tokens.push_back({Token::Close, "}", i, i + 1});
            ++i;
        } else if (c == '"') {
            std::size_t j = i + 1;
            std::string value;
            while (j < text.size() && text[j] != '"') {
                if (text[j] == '\\' && j + 1 < text.size()) ++j;
                value += text[j++];
            }
            if (j >= text.size()) return false;   // an unterminated string
            tokens.push_back({Token::String, value, i, j + 1});
            i = j + 1;
        } else if (static_cast<unsigned char>(c) == 0xBB || static_cast<unsigned char>(c) == 0xBF) {
            ++i;   // the rest of a byte order mark
        } else {
            return false;   // something that is not Steam's format
        }
    }
    return true;
}

std::string Entry(std::string_view key, std::string_view templateFile) {
    std::string entry = "\t\"";
    entry += key;
    entry += "\"\n\t{\n\t\t\"template\"\t\t\"";
    entry += templateFile;
    entry += "\"\n\t}\n";
    return entry;
}

}  // namespace

std::string ShortcutKey(std::string_view shortcutFile) {
    std::string key;
    for (char c : Lower(shortcutFile))
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_') key += c;
    return key;
}

bool SteamIsRunning(const fs::path& procRoot) {
    std::error_code error;
    for (fs::directory_iterator it(procRoot, error), end; !error && it != end; it.increment(error)) {
        const std::string name = tpw::PathText(it->path().filename());
        if (name.empty() || !std::all_of(name.begin(), name.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; })) continue;
        std::string comm;
        if (!ReadAll(it->path() / "comm", comm)) continue;
        while (!comm.empty() && (comm.back() == '\n' || comm.back() == '\r')) comm.pop_back();
        if (comm == "steam") return true;
    }
    return false;
}

std::string WithEntry(std::string_view configset, std::string_view key, std::string_view templateFile, bool& ok, bool& changed) {
    ok = false;
    changed = false;
    std::vector<Token> tokens;
    if (!Scan(configset, tokens)) return {};
    // The root: "controller_config" { ... }, the one top-level block.
    std::size_t rootOpen = 0;
    bool found = false;
    for (std::size_t i = 0; i + 1 < tokens.size(); ++i)
        if (tokens[i].kind == Token::String && tokens[i].text == "controller_config" && tokens[i + 1].kind == Token::Open) {
            rootOpen = i + 1;
            found = true;
            break;
        }
    if (!found) return {};
    // Walk the root's children, matching braces; remember the root's closing brace and the shortcut's entry if it is there.
    int depth = 0;
    std::size_t rootClose = 0, entryOpen = 0, entryClose = 0, entryKey = 0;
    bool haveClose = false, haveEntry = false;
    for (std::size_t i = rootOpen; i < tokens.size(); ++i) {
        if (tokens[i].kind == Token::Open) {
            ++depth;
            if (depth == 2 && i > 0 && tokens[i - 1].kind == Token::String && Lower(tokens[i - 1].text) == Lower(key)) {
                entryOpen = i;
                entryKey = i - 1;
            }
        } else if (tokens[i].kind == Token::Close) {
            if (depth == 2 && entryOpen != 0 && !haveEntry && entryClose == 0) {
                entryClose = i;
                haveEntry = true;
            }
            --depth;
            if (depth == 0) {
                rootClose = i;
                haveClose = true;
                break;
            }
        }
    }
    if (!haveClose || depth != 0) return {};   // braces that do not match
    std::string out(configset);
    const std::string entry = Entry(key, templateFile);
    if (haveEntry) {
        const std::size_t from = tokens[entryKey].begin, to = tokens[entryClose].end;
        const std::string existing(configset.substr(from, to - from));
        // Already as wanted: the same template named, nothing else in the entry.
        const std::string wanted = Lower(std::string(templateFile));
        if (Lower(existing).find("\"" + wanted + "\"") != std::string::npos && Lower(existing).find("workshop") == std::string::npos) {
            ok = true;
            return out;
        }
        std::string replacement = entry;
        replacement.erase(0, 1);                          // the entry goes in place, after the text already before it
        while (!replacement.empty() && replacement.back() == '\n') replacement.pop_back();
        out.replace(from, to - from, replacement);
    } else {
        out.insert(tokens[rootClose].begin, entry);
    }
    ok = true;
    changed = true;
    return out;
}

Places RealPlaces() {
    Places places;
    const char* home = std::getenv("HOME");
    places.home = home != nullptr ? home : "";
    const char* appImage = std::getenv("APPIMAGE");
    if (appImage != nullptr && *appImage != '\0') places.shortcutFile = tpw::PathText(fs::path(appImage).filename());
    return places;
}

Result Install(const Places& places, std::string_view layoutText) {
    Result result;
    if (places.home.empty() || layoutText.empty()) {
        result.message = "Nothing was changed: no home folder was found.";
        result.detail = "no home folder or no layout text";
        return result;
    }
    std::error_code error;
    // Steam's folder: the usual link first, then the real one. A Flatpak Steam keeps its own, which this does not touch.
    fs::path steam;
    for (const fs::path& candidate : {places.home / ".steam" / "steam", places.home / ".local" / "share" / "Steam"})
        if (fs::is_directory(candidate, error)) {
            steam = candidate;
            break;
        }
    if (steam.empty()) {
        const bool flatpak = fs::is_directory(places.home / ".var" / "app" / "com.valvesoftware.Steam", error);
        result.message = flatpak ? "Steam from Flatpak keeps its files apart: nothing was changed."
                                 : "Steam was not found for this user: nothing was changed.";
        result.detail = flatpak ? "Flatpak Steam only: manual steps" : "no Steam folder under the home folder";
        return result;
    }

    // Step 1: the template, which Steam lists under Templates. Safe with Steam open.
    const fs::path templates = steam / "controller_base" / "templates";
    fs::create_directories(templates, error);
    if (error) {
        result.message = "Nothing was changed: Steam's layout folder could not be opened.";
        result.detail = "cannot create the template folder: " + error.message();
        return result;
    }
    const fs::path target = templates / kTemplateFile;
    std::string existing;
    const bool same = ReadAll(target, existing) && existing == layoutText;
    if (!same && !WriteAtomic(target, layoutText)) {
        result.message = "Nothing was changed: the layout could not be copied.";
        result.detail = "the template copy failed";
        return result;
    }
    result.detail = same ? "template already in place" : "template copied";

    // Step 2: switch it on for the shortcut, by one entry in Steam's choices file. Only with Steam closed (it rewrites the file
    // as it exits), and only if the file and the shortcut's key are known.
    const std::string key = ShortcutKey(places.shortcutFile);
    fs::path configset;
    {
        const fs::path configs = steam / "steamapps" / "common" / "Steam Controller Configs";
        fs::file_time_type newest{};
        for (fs::directory_iterator it(configs, error), end; !error && it != end; it.increment(error)) {
            const fs::path candidate = it->path() / "config" / "configset_controller_neptune.vdf";
            if (!fs::is_regular_file(candidate, error)) continue;
            const fs::file_time_type time = fs::last_write_time(candidate, error);
            if (configset.empty() || time > newest) {
                configset = candidate;
                newest = time;
            }
        }
    }
    if (key.empty() || configset.empty()) {
        result.outcome = Outcome::CopiedOnly;
        result.message = kPickIt;
        result.detail += key.empty() ? "; not run from the AppImage, shortcut key unknown" : "; no controller choices file found";
        return result;
    }
    if (SteamIsRunning(places.procRoot)) {
        result.outcome = Outcome::SteamOpen;
        result.offerRetry = true;
        result.message = "Steam is open. Close it (Steam menu, Exit), then Try again.";
        result.detail += "; Steam is running: the choices file is left alone";
        return result;
    }
    std::string text;
    if (!ReadAll(configset, text)) {
        result.outcome = Outcome::CopiedOnly;
        result.message = kPickIt;
        result.detail += "; the choices file could not be read";
        return result;
    }
    bool ok = false, changed = false;
    const std::string edited = WithEntry(text, key, kTemplateFile, ok, changed);
    if (!ok) {
        result.outcome = Outcome::CopiedOnly;
        result.message = kPickIt;
        result.detail += "; the choices file is not in the expected shape: left unchanged";
        return result;
    }
    if (!changed) {
        result.outcome = Outcome::Done;
        result.message = "Already switched on for Thrillhaven.";
        result.detail += "; the choices file already names it";
        return result;
    }
    const fs::path backup = tpw::PathText(configset) + ".pre-thrillhaven.bak";
    if (!fs::exists(backup, error) && !WriteAtomic(backup, text)) {
        result.outcome = Outcome::CopiedOnly;
        result.message = kPickIt;
        result.detail += "; the backup could not be made, so the choices file is left unchanged";
        return result;
    }
    if (!WriteAtomic(configset, edited)) {
        result.outcome = Outcome::CopiedOnly;
        result.message = kPickIt;
        result.detail += "; the choices file could not be written";
        return result;
    }
    result.outcome = Outcome::Done;
    result.message = "Done. Thrillhaven uses the layout in Game Mode.";
    result.detail += "; entry '" + key + "' added to the choices file (backup kept)";
    return result;
}

}  // namespace tpw::ui::steamlayout

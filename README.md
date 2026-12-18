# Thrillhaven

Thrillhaven is a free, unofficial way to play Theme Park World (Sim Theme Park in the US, 1999) and, with optional extras, SimCoaster (2001) on a Steam Deck, a Linux PC, a Mac with Apple Silicon or a Windows PC. It adds touch controls, controller support, a frame rate setting and bigger message text. You bring your own disc: Thrillhaven contains no game files.

Beta 1 (version 0.1.0). Expect rough edges. Bug reports are welcome.

**Built on tpw-port.** Thrillhaven is a fork of [tpw-port](https://github.com/ThemeParkWorldDecomp/tpw-port), the community project that put the original game on today's computers. The launcher, the disc import, the platform layer, the mods and the Gold, PlayStation and SimCoaster content are the work of the tpw-port, tpw-mods and tpw-decomp contributors. The game logic comes from [tpw-decomp](https://github.com/ThemeParkWorldDecomp/tpw-decomp). We added the touch controls, the controller layer, the frame rate settings and the message text size, and adapted parts of mario910's Android touch work for desktop. Thank you to everyone who made them.

- Download: [github.com/thrillhaven/thrillhaven/releases](https://github.com/thrillhaven/thrillhaven/releases)
- Website and install guide: [thrillhaven.github.io](https://thrillhaven.github.io)
- Report a problem: [github.com/thrillhaven/thrillhaven/issues](https://github.com/thrillhaven/thrillhaven/issues)

![Theme Park World running in widescreen](docs/screenshots/hero-lost-kingdom.jpg)

## Where it runs

| System | Beta 1 |
| --- | --- |
| Steam Deck | Built for it: touch controls, a Steam controller layout and a button that adds it to Steam. We have not checked this build on Deck hardware. |
| Linux PC (x86-64, OpenGL or Vulkan) | The Beta 1 AppImage on the Releases page. |
| Mac (Apple Silicon, macOS 11 or later) | The code has Mac support (full screen with the camera notch, Cmd keys, an app bundle), and you can build it yourself. There is no Mac download in Beta 1, and we have not tested the Thrillhaven changes on a Mac. |
| Windows 10 and 11, 64-bit | The code has Windows support (`build.cmd`, `install.ps1`), and you can build it yourself. There is no Windows download in Beta 1, and we have not tested the Thrillhaven changes on Windows. The controller layer is only built with `-DTPW_BUILD_CONTROLLER=ON`. Touch controls are for Linux and Mac builds. |

Touch controls and the controller layer are compiled in only when you build with `-DTPW_BUILD_TOUCH=ON` (Linux and Mac; it brings the controller layer too). Release builds are made with it on. A build without it plays as the original game does.

## Quick start

1. Open the [Releases page](https://github.com/thrillhaven/thrillhaven/releases) and download the Beta 1 AppImage, `STP-TPW-Launcher-0.1.0-x86_64.AppImage`.
2. Make it executable (`chmod +x`, or tick Is executable in the file's Properties) and open it. It needs glibc 2.35 or newer (Ubuntu 22.04, Debian 12, Fedora 36 or newer) and FUSE.
3. Drop your own disc on the launcher, wait for the check, then press Play.

The [install guide](https://thrillhaven.github.io/install.html) walks through the Steam Deck step by step. On a Mac or Windows PC, build from source (see [Building](#building)).

Your games, saves and settings live in the data folder, listed under [What you need](#what-you-need). To update, download the new file from the Releases page.

## The launcher

Drop your own game files on the launcher, check them, then press Play. Settings and Mods sit next to About.

![The launcher's home screen, with Play for each edition](docs/launcher/launcher-home.png)

![The Settings box](docs/launcher/launcher-settings.png)

![The Mods box](docs/launcher/launcher-mods.png)

## What you need

- A Steam Deck, or a computer with Linux (x86-64, OpenGL or Vulkan), macOS 11+ on Apple Silicon (building needs `xcode-select --install`), or 64-bit Windows 10/11.
- 2.5 GB free.
- Your own disc:

| Disc | Gives |
| --- | --- |
| US Mac CD | Sim Theme Park |
| + European PC CD (2000 or later pressing) | Theme Park World |
| US Windows CD 2.0 | Sim Theme Park |
| European Windows CD | Theme Park World |
| US Windows CD 1.0 | Patch to 2.0 on Windows, then drop the installed folder with the CD |
| + PC Gold bonus CD | 18 Gold rides, 17 updated ones |

No other patches. A Gold park needs the Gold Edition switch on. The PlayStation discs, the PlayStation 2 discs and your SimCoaster disc add the extras listed under [Mods](#mods). SimCoaster's worlds need Theme Park World's files too.

Data folder (files, saves, logs):

- Mac: `~/Library/Application Support/STP-TPW Launcher`
- Windows: `%APPDATA%\STP-TPW Launcher`
- Linux and Steam Deck: `~/.local/share/STP-TPW Launcher`
- Flatpak: `~/.var/app/io.github.ThemeParkWorldDecomp.Launcher/data/STP-TPW Launcher`

`make clean` and `build.cmd clean` never touch it. Log: `logs/launcher.log`. About / Game Data: Show logs, Export logs. Windows has no console: use `build\tpw_launcher.exe 2> log.txt`.

## Mods

Optional extras. Click Mods in the launcher, next to Settings. All are off by default, and all off is the original game. A park saved with a mod needs it on to load.

### Bonus content from your own discs

![PlayStation rides in a park](docs/screenshots/ps1-rides-1.jpg)

![More PlayStation rides](docs/screenshots/ps1-rides-2.jpg)

![A PlayStation ride up close](docs/screenshots/ps1-rides-3.jpg)

**PlayStation rides.** The seven rides only the PlayStation had, plus its Tower as Halloween scenery. Converted from your own USA, European or Japanese PlayStation disc. Turn on PlayStation rides and drop the disc on the launcher.

![Arabian Nights](docs/screenshots/tpi-arabian-nights.jpg)

![Polar Zone](docs/screenshots/tpi-polar-zone.jpg)

![Land of Invention](docs/screenshots/tpi-land-of-invention.jpg)

**SimCoaster worlds.** Three worlds from SimCoaster (also sold as Theme Park Inc, 2001): Arabian Nights, Polar Zone and Land of Invention, with their own rides, shops and scenery. A second ring of islands (Tab or right click) opens at 5, 3 and 1 golden keys. Converted from your own SimCoaster disc or install. Turn on SimCoaster/TPI - New Worlds, Rides and Sprites and drop it on the launcher. The Bonus Disk (Extra Value Pack) adds two more rides and some ready-made coasters.

**PS2 Guest Models (3D).** Draws the park's children, staff and entertainers as the PlayStation 2 edition's 3D models, converted from your own PlayStation 2 disc (US, European or Japanese). Display only: parks play and save as before.

**Entertainers' second acts.** Eight entertainer costumes perform the second act their sprite files hold.

### Gameplay

| Mod | What it does |
| --- | --- |
| Enable strikes | Staff can go on strike in an open park. |
| Patrolling staff can cross bridges | Patrols cross footbridges. |
| Better land buying | Land can be bought across rivers, lakes and rocks inside the park's grounds. |

Every mod works on US, European and Gold. Each mod's own notes are in the [mods/](mods/) folder.

## Playing

1. Open the launcher (`themepark` after a script install; built by hand: `build/tpw_launcher`).
2. Drop your disc on the window: Mac CD, PC CD, or a zip, 7-Zip, RAR or disc image of either. Split archive: drop all parts, or the first.
3. Wait for the check. Press Play.

The buttons are at the top: Mods, Settings, and About / Game Data, which shows what your discs unlocked and holds Show logs, Export logs and Licenses.

Changed files are rechecked at each start.

### Settings

| Setting | Default | On means |
| --- | --- | --- |
| Skip the intro films | Off | Straight to the lobby. |
| Back to the launcher after playing | Off | The launcher reopens when the game quits. |
| Full screen | On | Off plays in a window. Cmd+Ctrl+F (Mac) or Alt+Enter switches. |
| Fill Around Camera (Mac) | Off | Full screen fills a MacBook's whole screen at its own shape, the sides of the camera notch included; the notch hides a strip at the top centre. The green button then only zooms the window: Cmd+Ctrl+F or the Esc menu's button switch full screen. Off keeps full screen below the notch. |
| Renderer (Linux) | OpenGL | Vulkan: the port's own renderer. |
| Smooth wheel zoom | Off | The wheel eases toward the pointer. |
| Zoom out further | Off | The camera goes further out. |
| Free camera | Off | Tilt, zoom and fly anywhere: Q E turn, Z X tilt, Page Up/Down zoom, Tab flies, Home resets. On a trackpad a two-finger swipe zooms as in the original and turns sideways, and a pinch zooms. Its own settings show under it (Two-finger swipe: Zooms and rotates, the default, or Moves the camera). |
| Gamepad (under Free camera) | On | A gamepad moves the free camera: left stick moves (flying: flies), right stick turns and tilts (looks), right and left triggers zoom in and out (rise and sink), LB and RB turn, Y (triangle) flies, View (Share, Select) resets. |
| Several keys at once | Off | Walk and turn at once, as on the PC. |
| W A S D move the camera | Off | W A S D scroll and walk (Z Q S D on AZERTY). A and S no longer open All items and All staff. |
| Varied sounds | On | Sounds vary, as on the PC. Off is the Mac's way. |
| Stereo panning | Off | Sounds pan with the camera. |
| Show Ride Badges | On | GOLD and PS1 badges on build-menu icons. |
| Hide lightning flash | Off | Lightning bolts no longer flash the whole screen (Halloween World on the world selection screen). The bolt and its thunder stay. |
| Interface size | 100% | 85% or 70% shows more park. |
| Message text size | Normal (Large on the Steam Deck and other small screens) | Large draws the text of messages and tooltips 1.4 times bigger; it changes nothing else. launcher.ini: `notification_text_scale=normal` or `large`. |
| Language | The edition's own | Text and advisor voice, from your discs' languages and any translation you drop on the launcher (see [Your own translation](#your-own-translation)). |
| Game options | The game's own | The game's Options panel (Config.tcf, gms.dat). Greyed while playing. |
| Graphics | Default | Eight low/med/high.sam settings. Default follows Graphics quality. |
| Draw distance (under Graphics) | Farther | How far rides and camcorder walks draw. Original is the original game's distance, Farther half as far again, Whole world the whole park and land with fog only at the edge. |
| Frame rate limit | Display | Display (a frame each refresh of your screen), Max (no limit, vsync off, may tear), or 90, 60, 45, 40 or 30 frames a second. A limit above your screen's refresh rate is held to the refresh rate. launcher.ini: `frame_rate_limit` (`display`, `maximum` or a number of 30 or more). |
| Show frame rate | Off | A small counter of the frames shown a second in the top left corner, also written to the log. launcher.ini: `show_frame_rate=1`. |
| Smooth motion | Off | Experimental. Guests and staff walk on every frame drawn, without the small stop after each of their steps at 60 frames a second and more. Drawing only: the game's pace and outcomes are the same. launcher.ini: `smooth_motion=1`; the environment's `TPW_SMOOTH_MOTION=1` or `0` overrides it. |
| Steady simulation | Automatic | Keeps park outcomes the same at any frame rate: the ride effects and scripts read the time of the game's own step, not of the frame. Automatic turns it on only when this port sets another pace than your screen's refresh (a frame rate limit below the refresh rate, the small-screen default limit, or Smooth motion), and leaves plain play as it was. On and Off force it. A change applies at the next start. launcher.ini: `sim_tick_clock` (`auto`, `on` or `off`); the environment's `TPW_SIM_TICK_CLOCK=1` or `0` overrides it. |
| Check for updates | On | At start, reads the online server's address from GitHub. Beta 1 does not look for new versions. |
| Online server | Empty | Automatic, or type an address. |

Check again rehashes every file.

### Touch controls, controller and Steam Deck

- **Touch controls** (Linux and Mac builds made with `-DTPW_BUILD_TOUCH=ON`). Tap, drag and pinch in the park; two fingers pan the camera. Settings has Touch controls (turn On to use them), Touch button size (Standard, Large, Larger) and Touch confirm (a placement can show a preview with Place and Cancel buttons first). A hotkey strip and a keyboard button cover the keys a touch screen lacks.
- **Controller.** The controller layer lets a gamepad play the game and snaps the pointer to buttons. With Free camera on, a gamepad also moves the camera (see the Settings table). On Windows, build with `-DTPW_BUILD_CONTROLLER=ON` to get the layer. We have run the controller layer's own tests, not tried it with real pads on every system.
- **Steam Deck.** Settings has Install Steam Deck controller layout, which adds a Steam Input layout that turns the Deck's controls into a mouse and keyboard, and Add to Steam. We have not confirmed the layout on a Deck. Set Screen resolution to 1280 x 800 on the Deck: the default size ran far slower in an earlier test build.

### Frame rate and message text

- **Frame rate limit.** Display (a frame for every refresh of your screen), Max (no limit, vsync off), or 90, 60, 45, 40 or 30 frames a second. Show frame rate puts a small counter in the corner. The game's own pace does not change at any setting.
- **Message text size.** Normal or Large. Large makes messages and tooltips 1.4 times bigger and changes nothing else. It starts on Large on the Steam Deck and other small screens.

### Online

Online play uses a revived server, set under Online server in Settings (Automatic by default). Mail and postcards do not work yet. The 1999 game sends passwords unencrypted, so use a new one.

### Keys

| Action | Mac | Windows and Linux |
|---|---|---|
| Help bar on/off | Cmd/Ctrl+H | Ctrl+H |
| Menu / cancel | Esc | Esc |
| Hide control panel | F3 | F3 |
| Open park | Cmd/Ctrl+O | Ctrl+O |
| Close park | Cmd/Ctrl+C | Ctrl+C |
| Buy attractions | B | B |
| Hire staff | H | H |
| Park information | I | I |
| All attractions | A | A |
| All staff | S | S |
| All visitors | V | V |
| Finances | F | F |
| Loans | L | L |
| Training budgets | T | T |
| Entry price | G | G |
| Research | R | R |
| Map | Space | Space |
| Staff locator | Cmd/Ctrl+S | Ctrl+S |
| Visitor locator | Cmd/Ctrl+V | Ctrl+V |
| Postcard | Cmd/Ctrl+P | Ctrl+P |
| Camcorder | C | C |
| Rotate camera | Left / Right | Left / Right |
| Scroll left / right | Numpad 4 / 6 | Numpad 4 / 6 |
| Scroll up / down | Numpad 8 / 2 | Numpad 8 / 2 |
| Zoom in / out | Up / Down | Up / Down |
| Back to the gates | Home or Numpad 5 | Home or Numpad 5 |
| Turn object clockwise | , (comma) | , (comma) |
| Turn object anticlockwise | . (period) | . (period) |
| Build several | Hold Cmd/Ctrl | Hold Ctrl |
| Copy an object | Cmd+click | Ctrl+click |
| Delete track section | Backspace | Backspace |
| Clear land | F7 or Delete (fn+Delete on a laptop) | Delete |
| Delete path tile | Backspace | Backspace |
| Speed up time | Numpad + | Numpad + |
| Slow down time | Numpad - | Numpad - |
| Normal speed | Numpad * | Numpad * |
| Pause | P | P |
| Advisor | F1 | F1 |
| Chat hide / show | F4 | F4 |
| Chat focus | Tab, Enter or / | Tab, Enter or / |
| Send chat | Return or Enter | Enter |
| Full screen | Option+Return | Alt+Enter |
| Quit | Cmd+Q (port) | Alt+F4 (Linux also Super+Q, port) |

### Asking the internet

Beta 1 does not look for new versions: download them from the [Releases page](https://github.com/thrillhaven/thrillhaven/releases). At start the launcher reads one small file on GitHub that holds the online server's address, and sends nothing about you. Turn Check for updates off in Settings to stop that. The game never needs the internet to play.

### Uninstalling

An AppImage installs nothing: delete the file. A Flatpak: `flatpak uninstall io.github.ThemeParkWorldDecomp.Launcher`.

If you installed with the script from a source folder, type `themepark uninstall` in a new PowerShell or Terminal window. It removes the install folder, the `themepark` command and the Start menu, Applications or menu entry, and asks first (add `-Yes` on Windows, `--yes` on macOS / Linux, to skip that). Your games, saves and settings stay in the data folder, where a new install finds them. To delete them too, add `-All` (Windows) or `--all`: it asks a second time. Add `-Dir FOLDER` / `--dir FOLDER` for an install in another folder.

### Edited settings files

- `.sam` files live in `assets/us/Theme Park Data` and `assets/eur/Theme Park Data`. Edit freely: they are kept.
- A Customized settings badge lists them. Restore original puts the disc's copy back.
- A line the game can't read is put back from the original. The list says Repaired.

### Missing files?

- Each card shows its state. Green: every file is there. Orange: Ready to play, with gaps. Red: an essential file is missing, no Play yet.
- What's missing lists each file and what it changes. Essential stops Play. Optional doesn't.
- Drop more discs any time. Each drop fills what it can.
- Missing or damaged intro film: the game skips it. The others still play.
- No intro films at all: Skip the intro films stays on.
- Damaged film: drag in a good copy of either Windows CD.
- Older pressing: a European PC CD from 2000 or later.
- First release: patch to 2.0 on Windows.
- Damaged `.sam` file: repaired line by line from your own copy of the original, kept from your disc or install. Your readable edits stay. With no kept copy the file is left as it is, and the log says so.
- No original game file is built into the launcher. Settings never replace a disc.

## Asset packs

- A zip of replacement files at their game paths, e.g. `data/init/640/Splash_American.tga`.
- Put it in `packs` in the data folder, or pass `--packs DIR`. Later names win.
- Allowed: `.tga`, `.wct`, `.ani`, `.cur`, `.sf2`, `.sdt` with `.map`, `.ttf`, `.bf4`, `.mov`. No `.sam`.
- A translation too: its language folder's `.str`, `.txt`, `.md2` and `.dat` files (`data/Language/English/` for the
  European edition, `American` for the US one), the speech's `lips.wad` and `.lip` files, and `data/ui.wad`. Keep
  Settings' Language on the edition's own: a language chosen there comes before a pack.
- Ignored: zips starting with a dot, packs over 8 GB. The log says why.
- Use the game's formats (uncompressed TGA). Replace all three logo folders (`640`, `800`, `1024`). A new
  `welcome.tga` must be at least as wide as `legal.tga`.
- A broken file can crash the game.

### Your own translation

- Drop its zip, 7z or RAR archive, or its folder, on the launcher. It is checked, kept apart from the game files and
  offered in Settings' Language, so you can switch back any time. An installer (`.exe`) is never run: unpack it first
  (7-Zip or The Unarchiver opens most), then drop the files it holds.
- Inside: the text tables (`UITEXT.str` at least) and fonts (`.bf4`), found by their contents wherever they are: in
  `data/Language/English/` (or `American`) as in the game folder, in `American` and `English` folders on their own, in
  a folder of any name, or at the top of the zip. Either edition can use it. Also taken, with a `data` folder: speech
  (`data/global/speech/`, `data/levels/<world>/speech/`), `data/Init/` pictures and `data/ui.wad`. A folder around
  `data` is fine.
- `data/ui.wad` replaces every interface picture, the words drawn in them included. Leave it out unless yours are
  redrawn.
- Fonts can be redrawn or the edition's own. Letters beyond English need every text font redrawn with them; the
  date and cash fonts can stay the edition's own.
- The game draws each byte of the text with the font's letter of that number, and the US and European editions number
  their letters one apart. A table taken from the other edition than the fonts, or a letter a font draws as nothing,
  is said when the translation is added (the file, the lines, the letter). A letter past a font's last one, or so many
  drawn as nothing that the text would not show, refuses it.
- `MBToUni.dat` and `UniToMB.dat` from the other edition than the fonts are replaced by the fonts' edition's own, so the
  names the game writes itself (the park's, the rides') show right. This is said when the translation is added.
- Dropping a changed version replaces the one kept. The same one again changes nothing.
- Its name: a known release by its files (the Russian Project's, 2000); else its language read from its own letters,
  when they leave no doubt, for a translation drawn over the Latin-1 letters in a Windows code page's order: Russian,
  Ukrainian, Belarusian or Bulgarian (Cyrillic, 1251), Polish, Czech, Hungarian or Romanian (Central European, 1250),
  Greek (1253) or Turkish (1254); else the launcher asks you once, suggesting the name of the zip or folder. It is
  shown as "<language> (Unofficial)".
- English text is the game's own, from another pressing (the US 1.0 and 1.1 discs, the older European one), never a
  translation: it is neither added nor asked about, and its files count for the edition as any disc's do. A drop of
  text tables that are no translation (English, or the game's own files) says so.


## Building

Needs CMake 3.20+, a C++17 compiler and Python 3. The game logic and the mods are two submodules, so clone with `--recurse-submodules`.

    git clone --recurse-submodules https://github.com/thrillhaven/thrillhaven.git
    cd thrillhaven
    cmake -S . -B build -DTPW_BUILD_TOUCH=ON
    cmake --build build -j8 --target tpw_launcher

- `-DTPW_BUILD_TOUCH=ON` builds the touch controls and the controller layer (Linux and Mac). `-DTPW_BUILD_CONTROLLER=ON` builds the controller layer alone, which is the way to get it on Windows.
- `make` takes BUILD=, CMAKE=, JOBS=. `make clean` deletes build/.
- `-DTPW_MOVIES=OFF`: no films.
- Local-folder clone: `git -c protocol.file.allow=always submodule update --init`.
- Tests: `ctest --test-dir build`. Headless: `SDL_AUDIO_DRIVER=dummy`, `xvfb-run`.

### Windows

- `.\build.cmd` fetches pinned tools, or uses yours: clang 23.1.3+ (llvm-mingw), CMake 3.20+, Ninja 1.10+, Python 3.10+.
- `.\build.cmd TOOLS=fetch` always fetches. `.\build.cmd test` runs the tests. `BUILD=<folder>` picks the folder. Logs: build\logs\.
- For the controller layer, pass `-DTPW_BUILD_CONTROLLER=ON` to cmake. Platform tests need `-DTPW_LIBCLANG=<path>`.
- By hand, with llvm-mingw in C:\llvm-mingw (PowerShell):

      git -c core.autocrlf=false clone --recurse-submodules https://github.com/thrillhaven/thrillhaven.git
      cd thrillhaven
      $env:PATH = "C:\llvm-mingw\bin;$env:PATH"
      cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DTPW_BUILD_CONTROLLER=ON
      cmake --build build --target tpw_launcher
      build\tpw_launcher.exe

### Mac

CMake and `xcode-select --install`, then the commands above. Cmd+Ctrl+F switches full screen.

### Linux

Tested on Ubuntu 24.04 (GCC 13.3, clang 18.1) and Arch (KDE, Wayland, NVIDIA). You need GCC 13 or clang 18+, CMake 3.20+, Ninja, Python 3 and SDL's dev packages.

Debian and Ubuntu:

Debian and Ubuntu:

    sudo apt install build-essential cmake ninja-build python3 git \
        libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxkbcommon-dev \
        libwayland-dev wayland-protocols libdecor-0-dev libegl1-mesa-dev libgl1-mesa-dev libdrm-dev libgbm-dev \
        libasound2-dev libpulse-dev libpipewire-0.3-dev libdbus-1-dev libudev-dev libibus-1.0-dev

Fedora:

    sudo dnf install gcc gcc-c++ libstdc++-static make cmake ninja-build python3 git \
        libX11-devel libXext-devel libXrandr-devel libXcursor-devel libXi-devel libXfixes-devel libXScrnSaver-devel \
        libxkbcommon-devel wayland-devel wayland-protocols-devel libdecor-devel mesa-libEGL-devel mesa-libGL-devel \
        libdrm-devel mesa-libgbm-devel alsa-lib-devel pulseaudio-libs-devel pipewire-devel dbus-devel systemd-devel \
        ibus-devel

Arch (run `sudo pacman -Syu` first):

    sudo pacman -S --needed gcc make cmake ninja python git pkgconf libx11 libxext libxrandr libxcursor libxi \
        libxfixes libxss libxkbcommon wayland wayland-protocols libdecor libglvnd mesa libdrm alsa-lib libpulse \
        libpipewire dbus systemd-libs libibus


Then:

    git clone --recurse-submodules https://github.com/thrillhaven/thrillhaven.git
    cd thrillhaven
    cmake -S . -B build -G Ninja -DTPW_BUILD_TOUCH=ON
    cmake --build build --target tpw_launcher
    build/tpw_launcher

- `--renderer vulkan` falls back to OpenGL without a Vulkan device. No Vulkan package needed to build. After a shader change, run `devtools/vulkan_shaders.sh`.
- `-DTPW_STATIC_RUNTIME=OFF` uses the system C++ runtime.
- Flatpak bundle: `sh devtools/flatpak.sh`. AppImage: `sh devtools/appimage.sh` (x86-64).
- Platform tests need libclang (libclang-18-dev, or `-DTPW_LIBCLANG=<path>`).

### Where the code is

- [tpw-decomp](https://github.com/ThemeParkWorldDecomp/tpw-decomp) submodule: the translated game, bugs included.
- launcher/: the launcher. launcher/net/ is the only internet code.
- platform/: Mac and Windows shims on SDL3 and OpenGL, the touch and controller layer, and platform/vulkan/, the Linux Vulkan renderer.
- overrides/: the port's fixes, listed in [FIXES.md](FIXES.md).
- mods/: the [tpw-mods](https://github.com/ThemeParkWorldDecomp/tpw-mods) submodule. `-DTPW_MODS_DIR=<folder>` points elsewhere.

### Game data from the command line

    python3 devtools/import_originals.py --from ORIGINALS --to extracted
    build/tpw_launcher --game "extracted/disc-hfs/Theme Park Data"

- Takes the US Mac CD image, optionally the European PC ISO and the Bonus Stuff zip. Ends with "CHECK OK".
- `--find` lists finds. `--check extracted` rechecks. `--whole-disc` adds the CD's extras.
- `tpw_launcher --play us` (eur, us-pc, eur-pc) skips the window. `--no-preload` stops read-ahead. `--help` lists all.

### Widescreen and resolution

- Fills the screen at its shape (4:3, 16:10, 16:9). No bars.
- `--windowed`: a window. `--background`: behind other windows.
- Animations keep pace at any frame rate.
- Options panel, Screen resolution: change size and shape while playing.
- `--resolution 2048x1536`: the original's largest 4:3 size. `--aspect 4:3`: the original layout.

## Reporting a problem

Open an issue at [github.com/thrillhaven/thrillhaven/issues](https://github.com/thrillhaven/thrillhaven/issues) with:

1. The launcher version (`tpw_launcher --version`).
2. Your system, and which disc you imported.
3. The log: About / Game Data, Export logs. It holds no user names.
4. What you did. For touch or frame rate problems, add your Touch controls, Touch confirm and Frame rate limit settings.

Please do not attach or link game files.

## Contributing

[CONTRIBUTING.md](CONTRIBUTING.md) describes how changes to this code base are made. It comes from tpw-port, and some of its wording still names that project. Changes to the translated game belong in tpw-decomp and changes to the mods in tpw-mods. The test: does a park play the same with the change on and off?

## Thanks

Thrillhaven stands on [tpw-port](https://github.com/ThemeParkWorldDecomp/tpw-port), [tpw-mods](https://github.com/ThemeParkWorldDecomp/tpw-mods) and [tpw-decomp](https://github.com/ThemeParkWorldDecomp/tpw-decomp), and on their contributors. samueleagle91 (spamaerie) made the Windows build. slappyhead first ran it on an Intel Mac. mario910's Android work is the base of the desktop touch controls.

See also: [CHANGELOG.md](CHANGELOG.md), [FIXES.md](FIXES.md).

## License

Thrillhaven is a free fan project, not affiliated with or endorsed by Electronic Arts. PlayStation and PlayStation 2 are trademarks of Sony Interactive Entertainment Inc., used only to identify discs. The games and their content belong to their owners.

The code in this repository (the launcher, the platform layer, the port's fixes in overrides/, the tools, the tests, the installers and the build scripts) is free software under the GNU General Public License, version 3 or (at your option) any later version (GPL-3.0-or-later). The full text is [LICENSE](LICENSE), and the [legal page](https://thrillhaven.github.io/legal.html) says which parts it covers. It does not cover the translated game in the tpw-decomp submodule, a translation of the original Mac program: no licence is offered for it. It does not cover the games' files either, which belong to their rights holders. None of the game's files are in this repository: you use your own copy. The mods in the mods/ submodule are GPL-3.0-or-later too ([tpw-mods](https://github.com/ThemeParkWorldDecomp/tpw-mods)).

Bundled, each under its own license:

- FFmpeg 9.0.2, LGPL 2.1+ (third_party/ffmpeg/COPYING.LGPLv2.1, NOTE.md). Built from source, so you can rebuild it.
- SDL3 3.4.20, zlib 1.3.2 (zlib License), libjpeg 6b (IJG License). This software is based in part on the work of the
  Independent JPEG Group.
- libarchive 3.8.11 (BSD 2-Clause, tpw-decomp/third_party/libarchive/COPYING).
- liblzma, XZ Utils 5.8.4 (0BSD, tpw-decomp/third_party/xz/COPYING.0BSD).
- Fredoka and Nunito fonts (OFL 1.1, third_party/fonts). stb_truetype, stb_rect_pack (MIT or public domain).

The launcher shows each of these licences in full: About / Game Data, Licenses.

libarchive's licence, as its COPYING gives it (each of its files names its own authors):

```
Copyright (c) 2003-2018 <author(s)>
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:
1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer
   in this position and unchanged.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR(S) ``AS IS'' AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
IN NO EVENT SHALL THE AUTHOR(S) BE LIABLE FOR ANY DIRECT, INDIRECT,
INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

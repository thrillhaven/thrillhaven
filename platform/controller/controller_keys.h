// The controller layer's launcher.ini keys, ranges and the words the Settings box shows for them. Header only and free of SDL,
// so the launcher's Settings box and the game's loader (controller_map.cpp) read the same list and cannot drift apart.
#pragma once

#include <cstddef>

namespace tpw::controller {

inline constexpr const char* kEnabledKey = "controller";                 // "0" off; absent or "1" on
inline constexpr const char* kPointerSpeedKey = "controller_pointer_speed";
inline constexpr const char* kDeadZoneKey = "controller_dead_zone";
inline constexpr const char* kTriggersKey = "controller_triggers";       // "0" the triggers do nothing; absent or "1" they click
inline constexpr const char* kButtonKeys[4] = {"controller_button_a", "controller_button_b", "controller_button_x",
                                               "controller_button_y"};
inline constexpr const char* kGuideSeenKey = "controller_hint_seen";     // "1" once the player has dismissed the button guide
inline constexpr const char* kSnapKey = "controller_snap";               // "0" the pointer does not snap to buttons; absent or "1" it does
inline constexpr const char* kSnapStrengthKey = "controller_snap_strength";   // "low", "medium" (absent) or "high"

inline constexpr int kPointerSpeedMin = 1, kPointerSpeedMax = 10, kPointerSpeedDefault = 5;
inline constexpr int kDeadZoneMin = 5, kDeadZoneMax = 40, kDeadZoneDefault = 15;   // percent of the stick's travel

// What A, B, X and Y can be set to: the value launcher.ini keeps, and the word the Settings box shows. The first four are the
// defaults for A, B, X and Y, in that order.
inline constexpr const char* kButtonChoiceValues[] = {"click", "cancel", "map", "keyboard", "menu", "pause"};
inline constexpr const char* kButtonChoiceWords[] = {"Click", "Cancel", "Map", "Keyboard", "Menu", "Pause"};
inline constexpr std::size_t kButtonChoiceCount = sizeof kButtonChoiceValues / sizeof kButtonChoiceValues[0];
inline constexpr const char* kButtonNames[4] = {"A", "B", "X", "Y"};

// How strongly the pointer snaps to buttons (the Settings box's "Snap strength"): the value launcher.ini keeps and the word shown.
enum class SnapStrength { Low, Medium, High };
inline constexpr const char* kSnapStrengthValues[] = {"low", "medium", "high"};
inline constexpr const char* kSnapStrengthWords[] = {"Low", "Medium", "High"};
inline constexpr int kSnapStrengthCount = 3;
inline constexpr SnapStrength kSnapStrengthDefault = SnapStrength::Medium;

}  // namespace tpw::controller

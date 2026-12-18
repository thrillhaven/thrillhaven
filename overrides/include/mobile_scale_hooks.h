// mobile_scale_hooks.h: the table desktop touch fills to turn the enlarged interface on (mobile_hooks.h reads it).
// Only types and one pointer, so the file that fills it can include the Android interface scale's own header.
#pragma once
#include <cstdint>
class InterfaceWindow;
namespace tpw::mobile {
struct DesktopScaleHooks {
    void (*fitMenu)();
    void (*prepare)(const InterfaceWindow* parent, const int16_t* script);
    void (*update)();
};
// null: the interface is as the original's (the default, and always while Touch controls is off)
inline const DesktopScaleHooks* gDesktopScaleHooks = nullptr;
}  // namespace tpw::mobile

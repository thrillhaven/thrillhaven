// mobile_hooks.h: the game's calls to the port's phone and tablet support (platform/android/ in tpw-port). On Android they
// are platform/android/interface_scale.h and mobile_controls.h. Desktop touch shares the camera axes and, with Touch
// controls on and an interface size of 115 or 125 percent, the same interface scale (platform/touch/desktop_interface_scale.cpp).
#pragma once
// TPW_PORT_FIX androiduiscale tpw::mobile::kEnlargedInterface/FitInterfaceForMenu/PrepareInterfaceForBuild/UpdateInterfaceScale | Mac: no such header | Port: on Android the park's interface can be enlarged (platform/android/interface_scale.cpp), and with the launcher's Touch controls on and an interface size of 115 or 125 percent so can a desktop's; otherwise kEnlargedInterface is false and the calls do nothing | Why: on a phone, or a touch screen's small panel, the park's buttons and text must be large enough to touch and read; contributed by mario910 (tpw-port PR #135)
#include <cstdint>
#ifdef __ANDROID__
#include "android/interface_scale.h"
#else
#include "mobile_scale_hooks.h"
#endif
class InterfaceWindow;
namespace tpw::mobile {
#ifdef __ANDROID__
inline constexpr bool kEnlargedInterface = true;
#else
// Reads as a bool that is false until desktop touch turns the enlarged interface on (EnableDesktopInterfaceScale).
struct EnlargedInterfaceFlag {
    operator bool() const { return gDesktopScaleHooks != nullptr; }
};
inline constexpr EnlargedInterfaceFlag kEnlargedInterface{};
inline void FitInterfaceForMenu() { if (gDesktopScaleHooks != nullptr) gDesktopScaleHooks->fitMenu(); }
inline void PrepareInterfaceForBuild(const InterfaceWindow* parent, const int16_t* script) {
    if (gDesktopScaleHooks != nullptr) gDesktopScaleHooks->prepare(parent, script);
}
inline void UpdateInterfaceScale() { if (gDesktopScaleHooks != nullptr) gDesktopScaleHooks->update(); }
#endif
}  // namespace tpw::mobile
// TPW_PORT_FIX androidcamera tpw::mobile::CameraAxes | Mac: no such header | Port: Android provides the right stick and touch camera control, and desktop touch supplies two-finger pan through the same axes | Why: touch devices need a camera control alongside the camera keys; Android contribution by mario910 (tpw-port PR #135)
#ifdef __ANDROID__
#include "android/mobile_controls.h"
#else
namespace tpw::mobile {
inline float gDesktopPanX = 0.0f, gDesktopPanY = 0.0f;
inline void SetDesktopCameraAxes(float x, float y) { gDesktopPanX = x; gDesktopPanY = y; }
inline void CameraAxes(float& x, float& y) { x = gDesktopPanX; y = gDesktopPanY; }
}  // namespace tpw::mobile
#endif

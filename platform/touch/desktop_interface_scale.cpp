#include "desktop_interface_scale.h"

#include <cstring>

#include "android/interface_scale.h"
#include "mobile_scale_hooks.h"

namespace tpw::touch {

namespace {
const mobile::DesktopScaleHooks kHooks = {&mobile::FitInterfaceForMenu, &mobile::PrepareInterfaceForBuild,
                                          &mobile::UpdateInterfaceScale};
}  // namespace

int EnableDesktopInterfaceScale(bool touchOn, const char* setting) {
    const int percent = touchOn && setting != nullptr ? (std::strcmp(setting, "115") == 0 ? 115 : std::strcmp(setting, "125") == 0 ? 125 : 100) : 100;
    if (percent == 100) {
        mobile::gDesktopScaleHooks = nullptr;
        return 100;
    }
    mobile::SetInterfaceScale(percent);
    mobile::gDesktopScaleHooks = &kHooks;
    return percent;
}

}  // namespace tpw::touch

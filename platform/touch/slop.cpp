#include "slop.h"

#include <algorithm>
#include <cmath>

namespace tpw::touch {

float DistanceToBox(const Box& box, float x, float y) {
    const float dx = std::max({box.left - x, 0.0f, x - box.right});
    const float dy = std::max({box.top - y, 0.0f, y - box.bottom});
    return std::sqrt(dx * dx + dy * dy);
}

SlopResult ResolveSlop(const std::vector<Target>& targets, int owner, float x, float y, float slop) {
    SlopResult result;
    result.x = x;
    result.y = y;
    if (owner == kNoOwner || !(slop > 0.0f)) return result;
    const Target* best = nullptr;
    float bestDistance = 0.0f;
    float rivalDistance = 0.0f;   // the nearest control that is a different action from the best one
    bool rival = false;
    for (const Target& target : targets) {
        if (target.owner != owner || target.box.Width() <= 0.0f || target.box.Height() <= 0.0f) continue;
        if (target.box.Contains(x, y)) return result;   // a hit: no snapping at all
        const float distance = DistanceToBox(target.box, x, y);
        if (distance > slop) continue;
        if (best == nullptr || distance < bestDistance) {
            if (best != nullptr && best->id != target.id) {
                rival = true;
                rivalDistance = bestDistance;
            }
            best = &target;
            bestDistance = distance;
        } else if (target.id != best->id && (!rival || distance < rivalDistance)) {
            rival = true;
            rivalDistance = distance;
        }
    }
    if (best == nullptr) return result;
    if (rival && rivalDistance - bestDistance < 0.5f) return result;   // two actions equally near: do not guess
    result.snapped = true;
    result.x = best->box.CentreX();
    result.y = best->box.CentreY();
    result.targetId = best->id;
    return result;
}

}  // namespace tpw::touch

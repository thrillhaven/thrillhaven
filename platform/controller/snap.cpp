#include "snap.h"

#include <algorithm>
#include <cmath>

namespace tpw::controller {

namespace {

float Length(Vec2 v) { return std::sqrt(v.x * v.x + v.y * v.y); }

bool Same(const SnapTarget& a, const SnapTarget& b) { return a.owner == b.owner && a.id == b.id; }

float Area(const touch::Box& box) { return box.Width() * box.Height(); }

// Cosine of the angle between the heading and the way from the pointer to the target's centre; 0 when either has no direction.
float Cosine(Vec2 heading, Vec2 pointer, const touch::Box& box) {
    const Vec2 toward{box.CentreX() - pointer.x, box.CentreY() - pointer.y};
    const float length = Length(toward), headingLength = Length(heading);
    if (length < 0.001f || headingLength < 0.001f) return 0.0f;
    return (toward.x * heading.x + toward.y * heading.y) / (length * headingLength);
}

struct Scored {
    const SnapTarget* target;
    float distance;
    float score;
};

}  // namespace

float AttractRadius(SnapStrength strength) {
    switch (strength) {
    case SnapStrength::Low: return kSnapRadiusLow;
    case SnapStrength::High: return kSnapRadiusHigh;
    default: return kSnapRadiusMedium;
    }
}

float StickSlowdown(SnapStrength strength) {
    switch (strength) {
    case SnapStrength::Low: return kSnapSlowLow;
    case SnapStrength::High: return kSnapSlowHigh;
    default: return kSnapSlowMedium;
    }
}

const char* BlockWords(SnapBlock block) {
    switch (block) {
    case SnapBlock::ToolArmed: return "tool armed";
    case SnapBlock::ButtonHeld: return "button held";
    case SnapBlock::Captured: return "pointer captured";
    case SnapBlock::Typing: return "typing";
    default: return "";
    }
}

bool PickTarget(const std::vector<SnapTarget>& targets, Vec2 pointer, Vec2 heading, float radius, SnapTarget& chosen) {
    std::vector<Scored> candidates;
    for (const SnapTarget& target : targets) {
        if (target.box.Width() <= 0.0f || target.box.Height() <= 0.0f) continue;
        bool duplicate = false;
        for (const Scored& have : candidates) duplicate = duplicate || Same(*have.target, target);
        if (duplicate) continue;
        const float distance = touch::DistanceToBox(target.box, pointer.x, pointer.y);
        if (distance > radius) continue;
        candidates.push_back({&target, distance, distance - kSnapHeadingWeight * radius * Cosine(heading, pointer, target.box)});
    }
    if (candidates.empty()) return false;
    // Pointer on controls: the smallest one it is on (a button inside a list), two of the same size are a guess.
    std::vector<Scored> inside;
    for (const Scored& item : candidates)
        if (item.distance == 0.0f) inside.push_back(item);
    if (!inside.empty()) {
        std::sort(inside.begin(), inside.end(), [](const Scored& a, const Scored& b) { return Area(a.target->box) < Area(b.target->box); });
        if (inside.size() > 1 && Area(inside[1].target->box) - Area(inside[0].target->box) < kSnapTiePoints) return false;
        chosen = *inside[0].target;
        return true;
    }
    std::sort(candidates.begin(), candidates.end(), [](const Scored& a, const Scored& b) { return a.score < b.score; });
    if (candidates.size() > 1 && candidates[1].score - candidates[0].score < kSnapTiePoints) return false;
    chosen = *candidates[0].target;
    return true;
}

SnapDecision ChooseSnap(const std::vector<SnapTarget>& targets, Vec2 pointer, Vec2 push, const SnapState& previous,
                        SnapStrength strength, SnapBlock block) {
    SnapDecision decision;
    decision.state = previous;
    const float magnitude = Length(push);
    decision.state.pushing = magnitude > 0.0f;
    if (magnitude > 0.0f) decision.state.heading = {push.x / magnitude, push.y / magnitude};
    const float radius = AttractRadius(strength);

    if (block != SnapBlock::None) {
        if (previous.snapped) {
            decision.state.snapped = false;
            decision.event = SnapEvent::Cleared;
            decision.why = BlockWords(block);
        }
        return decision;
    }
    if (previous.snapped) {
        const SnapTarget* current = nullptr;   // the same control, wherever it is now (a window can move)
        for (const SnapTarget& target : targets)
            if (Same(target, previous.target)) current = &target;
        if (current == nullptr) {
            decision.state.snapped = false;
            decision.event = SnapEvent::Released;
            decision.why = "target gone";
            return decision;
        }
        decision.state.target = *current;
        if (magnitude > kSnapReleasePush) {
            decision.state.snapped = false;
            decision.event = SnapEvent::Released;
            decision.why = "pushed on";
        } else if (touch::DistanceToBox(current->box, pointer.x, pointer.y) > radius * 0.5f) {
            decision.state.snapped = false;
            decision.event = SnapEvent::Released;
            decision.why = "moved away";
        }
        return decision;
    }
    // Not on a target: settle when the stick has just come back to rest.
    if (previous.pushing && magnitude == 0.0f) {
        SnapTarget chosen;
        if (PickTarget(targets, pointer, previous.heading, radius, chosen)) {
            decision.state.snapped = true;
            decision.state.target = chosen;
            decision.event = SnapEvent::Settled;
            decision.glide = true;
            decision.to = {chosen.box.CentreX(), chosen.box.CentreY()};
        }
    }
    return decision;
}

float StickSpeedFactor(const SnapState& state, Vec2 push, SnapStrength strength) {
    if (!state.snapped || Length(push) > kSnapReleasePush) return 1.0f;
    return StickSlowdown(strength);
}

Vec2 GlidePoint(Vec2 from, Vec2 to, std::uint32_t elapsedMs, std::uint32_t durationMs) {
    if (durationMs == 0 || elapsedMs >= durationMs) return to;
    const float t = static_cast<float>(elapsedMs) / static_cast<float>(durationMs);
    const float eased = t * t * (3.0f - 2.0f * t);
    return {from.x + (to.x - from.x) * eased, from.y + (to.y - from.y) * eased};
}

std::vector<SnapTarget> OnScreen(const std::vector<SnapTarget>& targets, float width, float height) {
    std::vector<SnapTarget> kept;
    for (const SnapTarget& target : targets) {
        const float x = target.box.CentreX(), y = target.box.CentreY();
        if (x >= 0.0f && x < width && y >= 0.0f && y < height) kept.push_back(target);
    }
    return kept;
}

const char* DirectionWords(Direction direction) {
    switch (direction) {
    case Direction::Up: return "up";
    case Direction::Down: return "down";
    case Direction::Left: return "left";
    default: return "right";
    }
}

int StepFocus(const std::vector<SnapTarget>& targets, Vec2 pointer, const SnapTarget* current, Direction direction) {
    // Where the step starts: the control the pointer is on, else the pointer itself.
    SnapTarget onIt;
    if (current == nullptr) {
        float smallest = 0.0f;
        bool have = false;
        for (const SnapTarget& target : targets) {
            if (target.box.Width() <= 0.0f || target.box.Height() <= 0.0f || touch::DistanceToBox(target.box, pointer.x, pointer.y) != 0.0f) continue;
            if (!have || Area(target.box) < smallest) {
                smallest = Area(target.box);
                onIt = target;
                have = true;
            }
        }
        if (have) current = &onIt;
    }
    const Vec2 from = current != nullptr ? Vec2{current->box.CentreX(), current->box.CentreY()} : pointer;
    int bestCone = -1, bestSide = -1;
    float coneScore = 0.0f, sideScore = 0.0f;
    for (std::size_t i = 0; i < targets.size(); ++i) {
        const SnapTarget& target = targets[i];
        if (target.box.Width() <= 0.0f || target.box.Height() <= 0.0f) continue;
        if (current != nullptr && Same(*current, target)) continue;
        const float dx = target.box.CentreX() - from.x, dy = target.box.CentreY() - from.y;
        float along = 0.0f, across = 0.0f;
        switch (direction) {
        case Direction::Right: along = dx; across = std::fabs(dy); break;
        case Direction::Left: along = -dx; across = std::fabs(dy); break;
        case Direction::Down: along = dy; across = std::fabs(dx); break;
        case Direction::Up: along = -dy; across = std::fabs(dx); break;
        }
        if (along <= 0.0f) continue;
        const float score = along + 2.0f * across;
        if (across <= along) {
            if (bestCone < 0 || score < coneScore) {
                bestCone = static_cast<int>(i);
                coneScore = score;
            }
        } else if (bestSide < 0 || score < sideScore) {
            bestSide = static_cast<int>(i);
            sideScore = score;
        }
    }
    return bestCone >= 0 ? bestCone : bestSide;
}

std::vector<SnapTarget> FindTabRow(const std::vector<SnapTarget>& panel) {
    constexpr int kButtonKind = 2;
    constexpr float kSameTop = 2.0f, kSameHeight = 0.15f;
    std::vector<SnapTarget> best;
    float bestTop = 0.0f;
    for (const SnapTarget& anchor : panel) {
        if (anchor.kind != kButtonKind || anchor.box.Width() <= 0.0f || anchor.box.Height() <= 0.0f) continue;
        std::vector<SnapTarget> row;
        for (const SnapTarget& other : panel) {
            if (other.kind != kButtonKind || other.box.Width() <= 0.0f) continue;
            if (std::fabs(other.box.top - anchor.box.top) > kSameTop) continue;
            if (std::fabs(other.box.Height() - anchor.box.Height()) > std::max(kSameTop, kSameHeight * anchor.box.Height())) continue;
            row.push_back(other);
        }
        std::sort(row.begin(), row.end(), [](const SnapTarget& a, const SnapTarget& b) { return a.box.left < b.box.left; });
        std::vector<SnapTarget> side;   // side by side: a button that overlaps the one before it is not another tab
        for (const SnapTarget& item : row)
            if (side.empty() || item.box.left >= side.back().box.right - 1.0f) side.push_back(item);
        if (side.size() < 3) continue;
        if (best.empty() || anchor.box.top < bestTop - kSameTop) {
            best = side;
            bestTop = anchor.box.top;
        }
    }
    return best;
}

int CurrentTab(const std::vector<SnapTarget>& row, int rememberedId, Vec2 pointer) {
    int chosen = -1, count = 0;
    for (std::size_t i = 0; i < row.size(); ++i)
        if (row[i].selected) {
            chosen = static_cast<int>(i);
            ++count;
        }
    if (count == 1) return chosen;
    for (std::size_t i = 0; i < row.size(); ++i)
        if (rememberedId >= 0 && row[i].id == rememberedId) return static_cast<int>(i);
    for (std::size_t i = 0; i < row.size(); ++i)
        if (touch::DistanceToBox(row[i].box, pointer.x, pointer.y) == 0.0f) return static_cast<int>(i);
    return 0;
}

int StepTab(int rowSize, int current, int step) {
    const int next = current + step;
    return next < 0 || next >= rowSize ? -1 : next;
}

}  // namespace tpw::controller

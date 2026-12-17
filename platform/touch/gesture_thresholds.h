#pragma once

#include "gesture.h"

namespace tpw::touch::thresholds {

// Maximum excursion in points for a stationary contact.
inline constexpr float deadZonePoints = 8;
// Exclusive maximum duration of a single tap.
inline constexpr TimeMs tapMaxMs = 250;
// Maximum time between consecutive tap lifts.
inline constexpr TimeMs doubleTapMs = 350;
// Maximum distance in points between double-tap press locations.
inline constexpr float doubleTapRadiusPoints = 24;
// Minimum stationary time for the polled long press.
inline constexpr TimeMs longPressMs = 450;
// Minimum stationary time before movement becomes a hold-drag.
inline constexpr TimeMs holdDragMs = 350;
// Exclusive maximum time from the first press to the last lift of a two-finger tap.
inline constexpr TimeMs twoFingerTapMaxMs = 250;
// Minimum centroid displacement in points to begin a two-finger pan.
inline constexpr float panStartPoints = 8;
// Fractional span change per pinch step, relative to the previous step.
inline constexpr float pinchStepFraction = .06f;
// Minimum absolute angular excursion in degrees to begin a twist.
inline constexpr float twistStartDegrees = 15;
// Minimum usable span in points for pinch ratios and twist angles.
inline constexpr float minSpanPoints = 1;

} // namespace tpw::touch::thresholds

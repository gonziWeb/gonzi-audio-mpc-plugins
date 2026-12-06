// Monolith: what BYOD's circuit models expect from JUCE / chowdsp_utils, reduced to the few pieces they use.
// Included by the BYOD files in this folder in place of their precompiled header <pch.h>.
// Our own code: MIT. The BYOD files next to it are GPL-3.0 (see LICENSE-GPL3).
#pragma once

#include <algorithm>
#include <cmath>

#include "../chowdsp_wdf/chowdsp_wdf.h"

namespace wdft = chowdsp::wdft;

// BYOD uses math_approx::wright_omega<3, 3>; chowdsp_wdf's own fourth-order approximation is used instead.
struct OmegaProvider
{
    template <typename T>
    static T omega (T x) { return chowdsp::Omega::omega4 (x); }
};

#define JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(x)

template <typename T>
inline T jmax (T a, T b) { return a > b ? a : b; }
template <typename T>
inline T jlimit (T lo, T hi, T v) { return v < lo ? lo : (v > hi ? hi : v); }

// juce::SmoothedValue, linear ramp only
namespace ValueSmoothingTypes { struct Linear {}; struct Multiplicative {}; }
template <typename T, typename Kind = ValueSmoothingTypes::Linear>
class SmoothedValue
{
public:
    void reset (double sampleRate, double seconds) { steps_ = std::max (1, (int) (sampleRate * seconds)); left_ = 0; cur_ = target_; }
    void setCurrentAndTargetValue (T v) { cur_ = target_ = v; left_ = 0; }
    void setTargetValue (T v)
    {
        if (v == target_) return;
        target_ = v; left_ = steps_; step_ = (target_ - cur_) / (T) steps_;
    }
    T getTargetValue() const { return target_; }
    bool isSmoothing() const { return left_ > 0; }
    T getNextValue()
    {
        if (left_ <= 0) return target_;
        if (--left_ == 0) cur_ = target_; else cur_ += step_;
        return cur_;
    }
private:
    T cur_ {}, target_ {}, step_ {};
    int steps_ = 1, left_ = 0;
};

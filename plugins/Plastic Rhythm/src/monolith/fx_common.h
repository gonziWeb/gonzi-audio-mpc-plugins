// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Gonzi Audio
//
// Monolith 1.0: shared pieces of the built-in models (fx_pedals.h, fx_amp.h, fx_cab.h, fx_time.h).
//   Os2x          2x oversampling (half-band FIR, polyphase): the clipping circuits run at twice the
//                 host rate so that their harmonics do not fold back as inharmonic hiss
//   Tilt / shelves small helpers built on the SDK's biquads
//   tempoDivision the Sync choices of the delays and modulations
//
// Everything here is allocation free after prepare() and safe on the audio thread.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

#include "dsp/biquad.h"
#include "dsp/math.h"
#include "dsp/onepole.h"

namespace fx {

constexpr float kPi = 3.14159265358979f;
constexpr int kMaxBlock = 512;                 // Monolith processes at most this many frames at a time

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float expMap(float t, float lo, float hi) { return lo * std::pow(hi / lo, clampf(t, 0.0f, 1.0f)); }
inline float dbToLin(float db) { return std::pow(10.0f, db * 0.05f); }

// ---------------------------------------------------------------------------------------------
// 2x oversampler. A 31-tap half-band low-pass (Kaiser window, beta 8): every other tap is zero, so
// each direction costs 16 multiplies a host sample plus the centre tap. Latency 7.5 host samples each way (15 in all), not reported:
// a guitar chain this short is felt as nothing.
// ---------------------------------------------------------------------------------------------
class Os2x
{
public:
    static constexpr int kTaps = 31, kHalf = 15, kEven = 16;
    Os2x()
    {
        static float coef[kTaps];
        static bool made = false;
        if (!made)                               // the same numbers for every instance; computing them twice is harmless
        {
            double sum = 0.0, h[kTaps];
            for (int i = 0; i < kTaps; ++i)
            {
                const double n = i - kHalf;
                const double sinc = n == 0 ? 0.5 : std::sin(0.5 * 3.14159265358979 * n) / (3.14159265358979 * n);
                const double r = n / kHalf;
                h[i] = sinc * besselI0(8.0 * std::sqrt(std::max(0.0, 1.0 - r * r))) / besselI0(8.0);
                sum += h[i];
            }
            for (int i = 0; i < kTaps; ++i) coef[i] = (float)(h[i] / sum);
            made = true;
        }
        for (int k = 0; k < kEven; ++k) c_[k] = coef[2 * k];      // taps 0, 2, ..., 30 (the odd ones are 0, except the centre)
        centre_ = coef[kHalf];
        reset();
    }
    void reset() { std::memset(up_, 0, sizeof(up_)); std::memset(dnA_, 0, sizeof(dnA_)); std::memset(dnB_, 0, sizeof(dnB_)); upW_ = dnW_ = 0; }

    // one host sample in -> two oversampled samples out (o0 then o1)
    inline void up(float x, float& o0, float& o1)
    {
        upW_ = (upW_ + 1) & (kBuf - 1);
        up_[upW_] = x; up_[upW_ + kBuf] = x;
        const float* cur = up_ + upW_ + kBuf;                     // cur[0] = x[n], cur[-k] = x[n-k]
        float acc = 0.0f;
        for (int k = 0; k < kEven; ++k) acc += c_[k] * cur[-k];
        o0 = 2.0f * acc;
        o1 = 2.0f * centre_ * cur[-7];
    }
    // two oversampled samples in -> one host sample out
    inline float down(float a, float b)
    {
        dnW_ = (dnW_ + 1) & (kBuf - 1);
        dnA_[dnW_] = a; dnA_[dnW_ + kBuf] = a;
        dnB_[dnW_] = b; dnB_[dnW_ + kBuf] = b;
        const float* ca = dnA_ + dnW_ + kBuf;
        float acc = 0.0f;
        for (int k = 0; k < kEven; ++k) acc += c_[k] * ca[-k];
        return acc + centre_ * dnB_[dnW_ + kBuf - 8];
    }

private:
    static double besselI0(double x)
    {
        double s = 1.0, t = 1.0;
        for (int k = 1; k < 30; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
        return s;
    }
    static constexpr int kBuf = 32;
    float c_[kEven] = {}, centre_ = 0.5f;
    float up_[2 * kBuf] = {}, dnA_[2 * kBuf] = {}, dnB_[2 * kBuf] = {};
    int upW_ = 0, dnW_ = 0;
};

// ---------------------------------------------------------------------------------------------
// Sync: Off, then note values. Returns the period in seconds of the division at `bpm`, or 0 for Off.
// The knob is continuous (a float parameter); it is read as one of kSyncSteps positions.
// ---------------------------------------------------------------------------------------------
constexpr int kSyncSteps = 10;
inline const char* syncName(int i)
{
    static const char* n[kSyncSteps] = { "Off", "1/1", "1/2", "1/4 .", "1/4", "1/4 T", "1/8 .", "1/8", "1/8 T", "1/16" };
    return n[std::max(0, std::min(kSyncSteps - 1, i))];
}
inline int syncIndex(float k01) { return std::max(0, std::min(kSyncSteps - 1, (int)std::lround(k01 * (kSyncSteps - 1)))); }
inline float syncBeats(int i)
{
    static const float b[kSyncSteps] = { 0.0f, 4.0f, 2.0f, 1.5f, 1.0f, 2.0f / 3.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.25f };
    return b[std::max(0, std::min(kSyncSteps - 1, i))];
}
inline float syncSeconds(float k01, double bpm)
{
    const int i = syncIndex(k01);
    if (i == 0 || bpm < 20.0) return 0.0f;
    return syncBeats(i) * 60.0f / (float)bpm;
}

// Biquad helpers -------------------------------------------------------------------------------
inline mpc::dsp::BiquadCoeffs peakEq(double sr, float hz, float q, float db) { return mpc::dsp::BiquadCoeffs::peak(sr, std::min(hz, 0.45f * (float)sr), q, db); }
inline mpc::dsp::BiquadCoeffs lowShelf(double sr, float hz, float db) { return mpc::dsp::BiquadCoeffs::lowShelf(sr, std::min(hz, 0.45f * (float)sr), 0.7071f, db); }
inline mpc::dsp::BiquadCoeffs highShelf(double sr, float hz, float db) { return mpc::dsp::BiquadCoeffs::highShelf(sr, std::min(hz, 0.45f * (float)sr), 0.7071f, db); }
inline mpc::dsp::BiquadCoeffs lowPass(double sr, float hz, float q = 0.7071f) { return mpc::dsp::BiquadCoeffs::lowpass(sr, std::min(hz, 0.45f * (float)sr), q); }
inline mpc::dsp::BiquadCoeffs highPass(double sr, float hz, float q = 0.7071f) { return mpc::dsp::BiquadCoeffs::highpass(sr, std::min(hz, 0.45f * (float)sr), q); }

// One-pole low-pass whose cutoff can be set cheaply (no exp): a = 1 - e^(-2 pi f / sr), approximated.
inline float onePoleA(float hz, double sr)
{
    const float x = 2.0f * kPi * std::min(hz, 0.45f * (float)sr) / (float)sr;
    return x / (1.0f + x);                       // within a few percent of the exact value below 0.2 sr
}

// Envelope follower (peak, attack / release in ms).
struct Envelope
{
    float att = 0.01f, rel = 0.001f, v = 0.0f;
    void set(float attackMs, float releaseMs, double sr) { att = mpc::dsp::onePoleCoeff(attackMs, sr); rel = mpc::dsp::onePoleCoeff(releaseMs, sr); }
    inline float process(float x) { const float a = std::fabs(x); v += (a > v ? att : rel) * (a - v); return v; }
    void reset() { v = 0.0f; }
};

} // namespace fx

// SPDX-License-Identifier: GPL-3.0-or-later
// fx_paren.h - Monolith 1.9: "Brackets", a model of the PedalPCB Parentheses Fuzz (2020 edition), itself a build of
// the EarthQuaker Devices x Sunn O))) Life Pedal: an octave-up fuzz, a RAT-style LM308 distortion, a MOSFET boost.
// Made from the PedalPCB build document's schematic and parts list (sent by the user). Gonzi Audio.
// The distortion stage reuses BYOD's RAT wave digital filter (byod/MouseDriveWDF.h, GPL-3.0, Chowdhury DSP): the
// Parentheses has the same parts there (C8 22n, R16 1M, R17 1k, C10 1n, R21 47R + C13 2u2, R20 560R + C9 4u7,
// distortion pot with C14 100p, C16 4u7 + R22 1k into the diodes). The rest is ours.
//
// Signal flow (component names from the schematic)
//   Q1 PF5102 input buffer (unity).
//   Octave: C3 100n into Q2 2N5089 (common emitter, R7 22k / R8 2k2: gain -10, cut off 2 V above its idle point,
//     saturated 6 V below), Q3 2N5087 phase splitter (R9 10k / R10 10k: an in-phase and an inverted copy, both
//     limited to 1.4 V of positive swing), C4 / C5 100n into two germanium diodes D1 / D2 joined at Q4's base (a
//     full-wave rectifier: the higher of the two copies, less a germanium drop), Q4 emitter follower, C7.
//   OCTAVE pot (B50K) blends the dry signal (C6) with the octave (C7) into the distortion.
//   Distortion: BYOD's RAT WDF, with the clipping selector as the root: none (the op-amp then clips at its rails),
//     1N4148 against 1N4148 + red LED (asymmetric), two 1N4148 (the RAT), two germanium.
//   FILTER (A100K + 1k5 into 3n3): the RAT filter, done by DrivePedal's kToneRat. AMPLITUDE: the block's Level.
//   Boost (Q6 BS170 common source, R30 10k drain, R31 470R source, R28 470k drain-to-gate and R29 470k gate-to-
//     ground: the gate sits at half the drain voltage, which self-biases the stage near mid-supply; C21 1u / R27 1k
//     in, C22 10u out, BOOST pot A100K as its volume): solved every sample (square law + triode region), gain about
//     21 (R30 / R31) with the MOSFET's own clipping; fully left the boost is off (its footswitch).
#pragma once

#include <cmath>

#include "byod/byod_compat.h"
#include "fx_common.h"

namespace fx {

namespace wdft_ = chowdsp::wdft;

// ---- the clipping selector as a WDF root: diodes from the node to ground, solved by Newton-Raphson
template <typename T, typename Next>
class ClipSelectRoot final : public wdft_::RootWDF
{
public:
    explicit ClipSelectRoot(Next& n) : next(n) { n.connectToParent(this); calcImpedance(); }
    // 0: none, 1: 1N4148 (+) / 1N4148 + red LED (-), 2: 1N4148 pair, 3: germanium pair
    void setMode(int m)
    {
        mode = m;
        const T vt = (T) 25.85e-3;
        switch (m)
        {
            case 1:  isP = (T) 2.52e-9; nvtP = (T) 1.75 * vt; isN = (T) 2.1e-14; nvtN = (T) 3.75 * vt; break; // LED in series
            case 2:  isP = isN = (T) 2.52e-9; nvtP = nvtN = (T) 1.75 * vt; break;
            case 3:  isP = isN = (T) 1.3e-7; nvtP = nvtN = (T) 1.3 * vt; break;                              // about 0.3 V at 1 mA
            default: break;
        }
    }
    inline void calcImpedance() override { R = next.wdf.R; }
    inline void incident(T x) noexcept { wdf.a = x; }
    inline T reflected() noexcept
    {
        if (mode == 0) { v = wdf.a; wdf.b = wdf.a; return wdf.b; }   // open: no current, the node follows
        // node: (a - v) / R = i(v), with i(v) = IsP (e^(v/nVtP) - 1) - IsN (e^(-v/nVtN) - 1)
        // start from the last answer kept inside the diodes' range; damped steps, so a sudden attack cannot throw the
        // exponentials far out (it did: one-sample spikes at each pick)
        T x = std::fmax((T) -2.5, std::fmin((T) 2.5, v));
        for (int it = 0; it < 6; ++it)
        {
            const T ep = std::exp(std::fmin(x / nvtP, (T) 40)), en = std::exp(std::fmin(-x / nvtN, (T) 40));
            const T i = isP * (ep - 1) - isN * (en - 1);
            const T di = isP * ep / nvtP + isN * en / nvtN;
            const T f = (wdf.a - x) / R - i;
            const T df = -(T) 1 / R - di;
            const T step = std::fmax((T) -0.12, std::fmin((T) 0.12, f / df));
            x -= step;
        }
        v = x;
        wdf.b = (T) 2 * v - wdf.a;
        return wdf.b;
    }
    wdft_::WDFMembers<T> wdf;
    T v = 0;

private:
    Next& next;
    int mode = 2;
    T R = 1, isP = (T) 2.52e-9, isN = (T) 2.52e-9, nvtP = (T) 0.045, nvtN = (T) 0.045;
};

// ---- the distortion: BYOD's MouseDriveWDF (RAT), with the selector in place of its diode pair
struct ParenRatWDF
{
    void prepare(double sampleRate)
    {
        Vin_C1.prepare((float) sampleRate);
        C2.prepare((float) sampleRate);
        Rd_C4.prepare((float) sampleRate);
        R4_C5.prepare((float) sampleRate);
        R5_C6.prepare((float) sampleRate);
        R6_C7.prepare((float) sampleRate);
        R2.setVoltage(4.5f);
    }
    inline float process(float x) noexcept
    {
        Vin_C1.setVoltage(x);
        root.incident(Sd.reflected());
        const float y = root.v;
        Sd.incident(root.reflected());
        return y;
    }
    wdft_::CapacitiveVoltageSourceT<float> Vin_C1 { 22.0e-9f };
    wdft_::ResistiveVoltageSourceT<float> R2 { 1.0e6f };
    wdft_::WDFParallelT<float, decltype(Vin_C1), decltype(R2)> P1 { Vin_C1, R2 };
    wdft_::ResistorT<float> R3 { 1.0e3f };
    wdft_::WDFSeriesT<float, decltype(P1), decltype(R3)> S2 { P1, R3 };
    wdft_::CapacitorT<float> C2 { 1.0e-9f };
    wdft_::WDFParallelT<float, decltype(S2), decltype(C2)> Pa { S2, C2 };
    wdft_::ResistorCapacitorSeriesT<float> R4_C5 { 47.0f, 2.2e-6f };
    wdft_::ResistorCapacitorSeriesT<float> R5_C6 { 560.0f, 4.7e-6f };
    wdft_::WDFParallelT<float, decltype(R4_C5), decltype(R5_C6)> Pb { R4_C5, R5_C6 };
    static constexpr float Rdistortion = 100.0e3f;
    wdft_::ResistorCapacitorParallelT<float> Rd_C4 { 0.5f * Rdistortion, 100.0e-12f };
    struct ImpedanceCalc
    {
        template <typename RType>
        static float calcImpedance (RType& R)
        {
            constexpr float Ag = 100.0f; // op-amp gain
            constexpr float Ri = 10.0e6f; // op-amp input impedance
            constexpr float Ro = 1.0e-1f; // op-amp output impedance

            const auto [Ra, Rb, Rc] = R.getPortImpedances();
            const auto Rd = -(((Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri)) * Ro) / (Ra * Rb + Ra * Rc + Rb * Rc + Rb * Ri + Ag * Rb * Ri + Rc * Ri - (Ra + Rb + Ri) * Ro));

            R.setSMatrixData ({ { (Ra * Rd * (Rb + Rc - Ro) + Rc * Ri * Ro + Rb * (Rc + Ri) * Ro) / ((Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri)) * Ro), (Ra * (-(Rc * Rd) + (Rc + Rd) * Ro)) / ((Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri)) * Ro), (Ra * Rb * (Rd - Ro)) / ((Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri)) * Ro), -((Ra * Rb) / (Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri))) },
                                { (-(Rb * Rd * (Rc + Ag * Ri)) + Rb * (Rc + Rd) * Ro) / ((Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri)) * Ro), -((Rc * Rd * (Ra + Ri) + (Ra * (Rb - Rd) - Rd * Ri + Rb * (Rc + Ri)) * Ro) / ((Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri)) * Ro)), (Rb * (Ra + Ri) * (Rd - Ro)) / ((Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri)) * Ro), -((Rb * (Ra + Ri)) / (Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri))) },
                                { -((Rc * (Ag * Rd * Ri + Rb * (-Rd + Ro))) / ((Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri)) * Ro)), (Rc * Rd * (Ra + Ri + Ag * Ri) - Rc * (Ra + Ri) * Ro) / ((Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri)) * Ro), (Rc * Rd * (Ra + Rb + Ri) + Rb * (Ra + Ri) * Ro) / ((Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri)) * Ro), -((Rc * (Ra + Rb + Ri)) / (Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri))) },
                                { (Rd * (Ag * (Rb + Rc) * Ri - Rb * Ro)) / ((Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri)) * Ro), -((Rd * (Ag * Rc * Ri + (Ra + Ri) * Ro)) / ((Ra * (Rb + Rc) + Rc * Ri + Rb * (Rc + Ri)) * Ro)), -((Rd + Ro) / Ro), 0 } });

            return Rd;
        }
    };
    wdft_::RtypeAdaptor<float, 3, ImpedanceCalc, decltype(Pa), decltype(Pb), decltype(Rd_C4)> R { Pa, Pb, Rd_C4 };
    wdft_::ResistorCapacitorSeriesT<float> R6_C7 { 1.0e3f, 4.7e-6f };
    wdft_::WDFSeriesT<float, decltype(R), decltype(R6_C7)> Sd { R, R6_C7 };
    ClipSelectRoot<float, decltype(Sd)> root { Sd };
};

// ---- octave, distortion and boost
class Parentheses
{
public:
    void prepare(double sr2)
    {
        sr2_ = sr2;
        rat_.prepare(sr2);
        hpOct_ = std::exp(-6.2831853f * 37.0f / (float) sr2);     // C3 into 470k || 47k
        hpDio_ = std::exp(-6.2831853f * 16.0f / (float) sr2);     // C4 / C5 into the 100k bias resistors
        hpOut_ = std::exp(-6.2831853f * 3.0f / (float) sr2);      // C7 into the blend pot
        biasA_ = 1.0f - std::exp(-1.0f / (0.235f * (float) sr2)); // 470k || 470k with 1 uF
        outA_ = 1.0f - std::exp(-6.2831853f * 0.16f / (float) sr2); // 10 uF into 100k
        reset();
        settleBoost();
        clip_ = -1; set(0.5f, 0.0f, 2);   // pots at a known place before the host's rest pass (an unset rheostat let the caps run away)
    }
    void reset() { n1x_ = n1y_ = 0.0f; o1x_ = o1y_ = e1x_ = e1y_ = c1x_ = c1y_ = r1x_ = r1y_ = 0.0f; }
    void set(float distortion, float octave, int clip)
    {
        // A100K rheostat (audio taper) for the distortion pot
        const float rd = 1.0f + Rdist() * (std::pow(10.0f, distortion) - 1.0f) / 9.0f;
        if (rd != lastRd_) { lastRd_ = rd; rat_.Rd_C4.setResistanceValue(rd); }
        if (clip != clip_) { clip_ = clip; rat_.root.setMode(clip); }
        oct_ = octave;   // B50K: linear blend
    }
    static float Rdist() { return ParenRatWDF::Rdistortion; }

    // one sample at 2x: buffer -> octave blend -> RAT stage; returns the voltage after the clipping selector
    inline float process(float x)
    {
        float in = x;
        if (oct_ > 0.0f)
        {
            // Q2: gain -10 from its idle point, cut off 2 V up, saturated 6 V down (soft knees)
            const float u = hp(o1x_, o1y_, x, hpOct_);
            float y = -10.0f * u;
            y = y > 0.0f ? 2.0f * std::tanh(y * 0.5f) : -6.0f * std::tanh(-y / 6.0f);
            // Q3: in-phase and inverted copies, both limited where y passes 1.4 V
            const float yl = y > 0.0f ? 1.4f * std::tanh(y / 1.4f) : y;
            const float e = hp(e1x_, e1y_, yl, hpDio_), c = hp(c1x_, c1y_, -yl, hpDio_);
            // D1 / D2 into Q4's base: the higher copy, with the germanium knee (log-sum-exp, 34 mV)
            const float m = std::fmax(e, c), d = std::fabs(e - c);
            const float r = m + 0.034f * std::log1p(std::exp(-d / 0.034f));
            const float octv = hp(r1x_, r1y_, r, hpOut_);
            in = x * (1.0f - oct_) + octv * oct_;
        }
        float v = rat_.process(in);
        if (clip_ == 0)
        {
            // no diodes: C16 leaves the node without a DC path, so take the model's offset off before the LM308's rails
            v = hp(n1x_, n1y_, v, hpOut_);
            v = 3.6f * std::tanh(v / 3.6f);
        }
        // the switch changes the level a lot on the pedal (13 dB from none to germanium); keep a little of it
        static const float kModeGain[4] = { 0.355f, 0.56f, 1.0f, 1.41f };   // -9, -5, 0, +3 dB
        return v * kModeGain[clip_ < 0 ? 2 : clip_];
    }

    // the MOSFET boost: Vg (volts, around its 4.5 V bias) -> drain voltage, solved for the drain current
    inline float boost(float x)
    {
        constexpr float VCC = 9.0f, RD = 10.0e3f, RS = 470.0f, VTH = 2.0f, K = 0.12f;
        const float vg = vgDc_ + x;                           // C21 couples the signal onto the self-bias
        float id = idPrev_;
        for (int it = 0; it < 6; ++it)
        {
            const float vs = id * RS, vd = VCC - id * RD;
            const float vgs = vg - vs, vds = std::fmax(vd - vs, 0.0f), vov = vgs - VTH;
            float f, dfd;   // drain current from the device, and its derivative against id
            if (vov <= 0.0f) { f = 0.0f; dfd = 0.0f; }
            else if (vds >= vov) { f = 0.5f * K * vov * vov; dfd = -K * vov * RS; }                   // saturation
            else { f = K * (vov * vds - 0.5f * vds * vds); dfd = K * (-RS * vds + (vov - vds) * (-RD - RS)); } // triode
            const float g = id - f, dg = 1.0f - dfd;
            id = std::fmin(std::fmax(id - g / dg, 0.0f), VCC / (RD + RS));
        }
        idPrev_ = id;
        const float vd = VCC - id * RD;
        vgDc_ += biasA_ * (0.5f * vd - vgDc_);               // R28 / R29 with C21: the gate follows half the drain, slowly
        boostDc_ += outA_ * (vd - boostDc_);                 // C22 into the pot: the output coupling
        return vd - boostDc_;
    }
    // idle point of the boost (prepare time)
    void settleBoost()
    {
        vgDc_ = 2.0f; idPrev_ = 0.0f;
        const float a = biasA_, o = outA_;
        biasA_ = 0.05f; outA_ = 0.05f;
        for (int i = 0; i < 4000; ++i) boost(0.0f);
        biasA_ = a; outA_ = o;
    }

private:
    static inline float hp(float& x1, float& y1, float x, float a) { const float y = a * (y1 + x - x1); x1 = x; y1 = y; return y; }
    double sr2_ = 88200.0;
    ParenRatWDF rat_;
    float hpOct_ = 1.0f, hpDio_ = 1.0f, hpOut_ = 1.0f;
    float o1x_ = 0, o1y_ = 0, e1x_ = 0, e1y_ = 0, c1x_ = 0, c1y_ = 0, r1x_ = 0, r1y_ = 0;
    float oct_ = 0.5f, lastRd_ = -1.0f, idPrev_ = 0.0f, boostDc_ = 0.0f, vgDc_ = 2.0f, biasA_ = 1e-4f, outA_ = 1e-5f;
    int clip_ = -1;
    float n1x_ = 0.0f, n1y_ = 0.0f;
};

} // namespace fx

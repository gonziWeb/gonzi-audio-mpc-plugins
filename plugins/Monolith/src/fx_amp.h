// SPDX-License-Identifier: GPL-3.0-or-later (since 1.6: Tube12AX7 is rewritten from Guitarix, GPL-2.0-or-later; the rest is our own)
// Copyright (C) 2026 Gonzi Audio
//
// Monolith 1.0: the amp models (type "Amp").
//
// One engine, a recipe per amp (our own simplified circuits in the spirit of famous amps; README.md
// says which amp inspired which name):
//
//   in -> coupling low cut -> bright cap (treble lift that fades as Gain goes up)
//      -> [2x oversampled:]
//         preamp: up to four triode stages (1.6: a 12AX7 transfer curve, Koren's triode model with grid current,
//                 as Guitarix computes its tube tables, plus cathode-bias shift; each inverting, each followed by
//                 its coupling low cut and its Miller-capacitance low-pass); the Gain knob is the volume
//                 pot after the first stage, as in the real amps; the tone stack sits after the stage
//                 the recipe says (Fender: after the first, Marshall: after the cathode follower)
//         tone stack: the Fender / Marshall "FMV" passive network, computed from its real component
//                 values (Yeh & Smith's transfer function, checked against a circuit solve), or a
//                 Baxandall-style active EQ for the amps that use one
//         power amp: push-pull soft clipping driven by Master, with sag (the supply drooping on loud
//                 notes: the amp compresses and blooms)
//      -> presence (treble shelf) and depth (low resonance), the negative feedback's two controls
//      -> output transformer band limits -> level trim
//
// Knobs (0..1): Gain, Bass, Mid, Treble, Presence, Master, Depth, Sag.

#pragma once

#include "fx_common.h"

namespace fx {

// ---------------------------------------------------------------------------------------------
// 1.6: the 12AX7 transfer curve. Plate voltage against input voltage for a common-cathode stage (B+ 250 V, plate
// resistor 100k, grid stopper 68k with grid current), from Norman Koren's triode model with the 12AX7 constants
// (mu 100, ex 1.4, kg1 1060, kp 600, kvb 300). The method and constants are Guitarix's (tools/tube_transfer.py,
// GPL-2.0-or-later, (c) Hermann Meyer, James Warden, Andreas Degert, Pete Shorthose), rewritten in C++ and computed
// once at start-up instead of shipping their table.
// ---------------------------------------------------------------------------------------------
struct Tube12AX7
{
    static constexpr int kN = 2001;
    static constexpr double kVmin = -5.0, kVmax = 5.0, kVb = 250.0, kRp = 100e3, kRi = 68e3;
    float vp[kN];
    float vp0 = 0.0f, gain0 = 1.0f;           // plate voltage and small-signal gain (-dVp/dVi) at the bias point
    static constexpr float kBias = -1.5f;     // grid bias of the stages (cathode resistor about 1.5k)
    static constexpr float kSwing = 1.5f;     // volts of grid swing for a unit of the engine's signal: 1 = grid at 0 V

    static double ipk(double vgk, double vpk)
    {
        const double mu = 100.0, kx = 1.4, kg1 = 1060.0, kp = 600.0, kvb = 300.0;
        const double e1 = vpk / kp * std::log(1.0 + std::exp(kp * (1.0 / mu + vgk / std::sqrt(kvb + vpk * vpk))));
        return e1 > 0.0 ? 2.0 * std::pow(e1, kx) / kg1 : 0.0;
    }
    static double igk(double vgk) { return std::exp(7.75 * vgk - 10.3); }
    static double plate(double vi)
    {
        // grid: vi = vgk + Ri * Igk(vgk)
        double vg = std::min(vi, 0.5);
        for (int it = 0; it < 60; ++it)
        {
            const double f = vi - vg - kRi * igk(vg), df = -1.0 - kRi * 7.75 * igk(vg);
            const double step = f / df;
            vg -= step;
            if (std::fabs(step) < 1e-9) break;
        }
        // plate: vp + Rp * Ip(vg, vp) = B+
        double vp = kVb * 0.5;
        for (int it = 0; it < 80; ++it)
        {
            const double h = 1e-3;
            const double f = vp + kRp * ipk(vg, vp) - kVb;
            const double df = 1.0 + kRp * (ipk(vg, vp + h) - ipk(vg, vp - h)) / (2.0 * h);
            double step = f / df;
            if (vp - step < 0.5) step = (vp - 0.5) * 0.5;
            vp -= step;
            if (std::fabs(step) < 1e-7) break;
        }
        return vp;
    }
    Tube12AX7()
    {
        for (int i = 0; i < kN; ++i) vp[i] = (float)plate(kVmin + (kVmax - kVmin) * i / (kN - 1));
        vp0 = at(kBias);
        gain0 = (at(kBias - 0.01f) - at(kBias + 0.01f)) / 0.02f;
    }
    inline float at(float vi) const
    {
        float x = (vi - (float)kVmin) * ((kN - 1) / (float)(kVmax - kVmin));
        x = clampf(x, 0.0f, (float)(kN - 2));
        const int i = (int)x;
        const float f = x - (float)i;
        return vp[i] + f * (vp[i + 1] - vp[i]);
    }
    static const Tube12AX7& get() { static const Tube12AX7 t; return t; }
};

enum StackType { kStackFmv = 0, kStackBax };

struct AmpModel
{
    const char* name;
    StackType stack;
    double R1, R2, R3, R4, C1, C2, C3;   // FMV: treble pot, bass pot, mid pot, slope resistor, caps (farads)
    float baxMidHz;                       // Baxandall: the mid control's centre
    int stages;                           // preamp triode stages (1..4)
    float stageDb[4];                     // gain of each stage into the next clipper
    int volAfter, stackAfter;             // the volume pot and the tone stack follow these stages (1-based)
    float hpHz, lpHz;                     // interstage coupling low cut and Miller low-pass
    float brightDb;                       // bright cap at low gain
    float powerLoDb, powerHiDb;           // power-amp drive at Master 0 and 1
    float sagMax;                         // how far the supply can droop
    bool nfb;                             // negative feedback: Presence / Depth work; without it (class A, no NFB) Presence is a "cut"
    float xfmrLo, xfmrHi;                 // output transformer band
    float trimDb;                         // level trim (the stack's loss, the stage gains): about unity at noon
};

// Order = the list on the screen; only ever append.
const AmpModel kAmps[] = {
    // name            stack      R1     R2    R3     R4     C1      C2     C3     baxMid st  stage dB            vol stk  hp     lp       brt   power dB      sag  nfb   xfmr          trim
    { "Tweed Bass",    kStackFmv, 250e3, 1e6,  25e3,  56e3,  250e-12, 20e-9, 20e-9, 0.f,   2, { 0, 34, 0, 0 },    1, 2,  20.f, 13500.f,  3.f, -10.0f, 10.0f,  0.6f, true,  50.f, 12600.f,  -28.4f },
    { "Blackface 85",kStackFmv, 250e3, 250e3,10e3,  100e3, 250e-12, 100e-9,47e-9, 0.f,   2, { -3, 30, 0, 0 },    1, 1,  25.f, 18000.f, 6.f, -14.0f, 6.0f, 0.2f, true,  45.f, 15400.f, -23.5f },
    { "Blackface 22",kStackFmv,250e3,250e3,10e3,  100e3, 250e-12, 100e-9,47e-9, 0.f,   2, { 0, 33, 0, 0 },    1, 1,  30.f, 15000.f, 6.f, -12.0f, 8.0f,  0.45f,true,  60.f, 12600.f,  -26.3f },
    { "Chime 30",  kStackFmv, 1e6,   1e6,  10e3,  100e3, 50e-12,  22e-9, 22e-9, 0.f,   2, { 0, 42, 0, 0 },    1, 2,  40.f, 16500.f, 4.f, -10.0f, 10.0f,  0.4f, false, 70.f, 14000.f, -27.7f },
    { "Plexi 100",     kStackFmv, 220e3, 1e6,  22e3,  33e3,  470e-12, 22e-9, 22e-9, 0.f,   2, { 4, 30, 0, 0 },    1, 2,  60.f, 13500.f,  6.f, -8.0f, 12.0f,  0.35f,true,  60.f, 11200.f,  -28.1f },
    { "Brit 800",       kStackFmv, 220e3, 1e6,  22e3,  33e3,  470e-12, 22e-9, 22e-9, 0.f,   3, { 6, 22, 14, 0 },   1, 3,  90.f, 12000.f,  4.f, -8.0f, 12.0f,  0.25f,true,  70.f, 11200.f,  -30.6f },
    { "Citrus Rock",   kStackBax, 0,     0,    0,     0,     0,       0,     0,     650.f, 3, { 6, 20, 12, 0 },   1, 3,  50.f, 9750.f,  0.f, -8.0f, 12.0f,  0.55f,true,  60.f, 10000.f,  -18.9f },
    { "Big Watt",       kStackBax, 0,     0,    0,     0,     0,       0,     0,     900.f, 2, { -3, 26, 0, 0 },    1, 2,  60.f, 18000.f, 0.f, -14.0f, 4.0f,  0.15f,true,  60.f, 14000.f, -10.5f },
    { "Midlands 100",    kStackFmv, 220e3, 1e6,  22e3,  47e3,  470e-12, 22e-9, 22e-9, 0.f,   2, { 6, 33, 0, 0 },    1, 2,  70.f, 11250.f,  6.f, -8.0f, 12.0f,  0.35f,true,  70.f, 10500.f,  -29.8f },
    { "Solar 100",        kStackFmv, 250e3, 1e6,  25e3,  100e3, 500e-12, 22e-9, 22e-9, 0.f,   2, { 0, 27, 0, 0 },    1, 2,  18.f, 15000.f, 2.f, -12.0f, 8.0f,  0.3f, true,  35.f, 14000.f, -24.2f },
    { "Rock Bass V4",  kStackBax, 0,     0,    0,     0,     0,       0,     0,     800.f, 2, { 0, 26, 0, 0 },    1, 2,  20.f, 9750.f,  0.f, -12.0f, 8.0f,  0.35f,true,  30.f, 10000.f,  -11.7f },
    { "Fridge Bass",    kStackBax, 0,     0,    0,     0,     0,       0,     0,     500.f, 2, { -3, 25, 0, 0 },    1, 2,  20.f, 8250.f,  0.f, -14.0f, 4.0f, 0.2f, true,  25.f, 10000.f,  -8.9f },
    { "Mega Gain",     kStackFmv, 250e3, 1e6,  25e3,  47e3,  500e-12, 22e-9, 22e-9, 0.f,   4, { 6, 21, 17, 8 },  1, 4,  110.f, 11250.f,  2.f, -8.0f, 10.0f,  0.65f,true,  70.f, 10500.f,  -34.7f },
};
constexpr int kNumAmps = (int)(sizeof(kAmps) / sizeof(AmpModel));

// Third-order IIR (transposed direct form II, double precision: the stack's poles sit very low
// relative to the oversampled rate, where float coefficients would lose the bass).
struct Iir3
{
    double b[4] = { 1, 0, 0, 0 }, a[4] = { 1, 0, 0, 0 }, z[3] = { 0, 0, 0 };
    void reset() { z[0] = z[1] = z[2] = 0.0; }
    inline float process(float xf)
    {
        const double x = xf, y = b[0] * x + z[0];
        z[0] = b[1] * x - a[1] * y + z[1];
        z[1] = b[2] * x - a[2] * y + z[2];
        z[2] = b[3] * x - a[3] * y;
        return (float)y;
    }
};

// The FMV tone stack: t = treble, m = mid, l = bass (pot positions 0..1), at sample rate fs.
inline void fmvCoeffs(const AmpModel& M, double t, double m, double l, double fs, Iir3& f)
{
    const double R1 = M.R1, R2 = M.R2, R3 = M.R3, R4 = M.R4, C1 = M.C1, C2 = M.C2, C3 = M.C3;
    const double b1 = t*C1*R1 + m*C3*R3 + l*(C1*R2 + C2*R2) + (C1*R3 + C2*R3);
    const double b2 = t*(C1*C2*R1*R4 + C1*C3*R1*R4) - m*m*(C1*C3*R3*R3 + C2*C3*R3*R3) + m*(C1*C3*R1*R3 + C1*C3*R3*R3 + C2*C3*R3*R3)
                    + l*(C1*C2*R1*R2 + C1*C2*R2*R4 + C1*C3*R2*R4) + l*m*(C1*C3*R2*R3 + C2*C3*R2*R3) + (C1*C2*R1*R3 + C1*C2*R3*R4 + C1*C3*R3*R4);
    const double b3 = l*m*(C1*C2*C3*R1*R2*R3 + C1*C2*C3*R2*R3*R4) - m*m*(C1*C2*C3*R1*R3*R3 + C1*C2*C3*R3*R3*R4) + m*(C1*C2*C3*R1*R3*R3 + C1*C2*C3*R3*R3*R4)
                    + t*C1*C2*C3*R1*R3*R4 - t*m*C1*C2*C3*R1*R3*R4 + t*l*C1*C2*C3*R1*R2*R4;
    const double a0 = 1.0;
    const double a1 = (C1*R1 + C1*R3 + C2*R3 + C2*R4 + C3*R4) + m*C3*R3 + l*(C1*R2 + C2*R2);
    const double a2 = m*(C1*C3*R1*R3 - C2*C3*R3*R4 + C1*C3*R3*R3 + C2*C3*R3*R3) + l*m*(C1*C3*R2*R3 + C2*C3*R2*R3) - m*m*(C1*C3*R3*R3 + C2*C3*R3*R3)
                    + l*(C1*C2*R2*R4 + C1*C2*R1*R2 + C1*C3*R2*R4 + C2*C3*R2*R4) + (C1*C2*R1*R4 + C1*C3*R1*R4 + C1*C2*R3*R4 + C1*C2*R1*R3 + C1*C3*R3*R4 + C2*C3*R3*R4);
    const double a3 = l*m*(C1*C2*C3*R1*R2*R3 + C1*C2*C3*R2*R3*R4) - m*m*(C1*C2*C3*R1*R3*R3 + C1*C2*C3*R3*R3*R4)
                    + m*(C1*C2*C3*R3*R3*R4 + C1*C2*C3*R1*R3*R3 - C1*C2*C3*R1*R3*R4) + l*C1*C2*C3*R1*R2*R4 + C1*C2*C3*R1*R3*R4;
    // bilinear transform, s = c (1 - z^-1) / (1 + z^-1)
    const double c = 2.0 * fs, c2 = c * c, c3 = c2 * c;
    const double B0 = b1*c + b2*c2 + b3*c3, B1 = b1*c - b2*c2 - 3*b3*c3, B2 = -b1*c - b2*c2 + 3*b3*c3, B3 = -b1*c + b2*c2 - b3*c3;
    const double A0 = a0 + a1*c + a2*c2 + a3*c3, A1 = 3*a0 + a1*c - a2*c2 - 3*a3*c3, A2 = 3*a0 - a1*c - a2*c2 + 3*a3*c3, A3 = a0 - a1*c + a2*c2 - a3*c3;
    f.b[0] = B0 / A0; f.b[1] = B1 / A0; f.b[2] = B2 / A0; f.b[3] = B3 / A0;
    f.a[0] = 1.0; f.a[1] = A1 / A0; f.a[2] = A2 / A0; f.a[3] = A3 / A0;
}

class Amp
{
public:
    void prepare(double sr)
    {
        sr_ = sr; sr2_ = 2.0 * sr;
        sagEnv_.set(8.0f, 160.0f, sr2_);
        shiftA_ = onePoleA(5.0f, sr2_);            // cathode: about 30 ms (1.5k with 22 uF)
        reset();
    }
    void reset()
    {
        os_.reset(); inHp_.reset(); bright_.reset(); stack_.reset(); bLo_.reset(); bMid_.reset(); bHi_.reset();
        pres_.reset(); depth_.reset(); xLo_.reset(); xHi_.reset(); sagEnv_.reset();
        for (int i = 0; i < 4; ++i) { hp_[i] = 0.0f; hpIn_[i] = 0.0f; lp_[i] = 0.0f; shift_[i] = 0.0f; }
        model_ = nullptr;
    }
    void set(const AmpModel* m, const float k[8])
    {
        bool same = m == model_;
        for (int i = 0; i < 8 && same; ++i) same = k[i] == k_[i];
        if (same) return;
        const bool newModel = m != model_;
        model_ = m;
        for (int i = 0; i < 8; ++i) k_[i] = k[i];
        const float gain = k[0], bass = k[1], mid = k[2], treble = k[3], presence = k[4], master = k[5], depth = k[6], sag = k[7];
        if (newModel)
        {
            inHp_.setCoeffs(highPass(sr_, m->hpHz * 0.5f, 0.6f));
            hpA_ = onePoleA(m->hpHz, sr2_);
            lpA_ = onePoleA(m->lpHz, sr2_);
            xLo_.setCoeffs(highPass(sr_, m->xfmrLo, 0.6f));
            xHi_.setCoeffs(lowPass(sr_, m->xfmrHi, 0.6f));
            for (int s = 0; s < 4; ++s) stageGain_[s] = dbToLin(m->stageDb[s]);
        }
        bright_.setCoeffs(highShelf(sr_, 2200.0f, m->brightDb * (1.0f - gain)));
        vol_ = gain * gain * 0.9f + 0.003f;                 // an audio-taper volume pot
        if (m->stack == kStackFmv)
            fmvCoeffs(*m, treble, mid, bass * bass, sr2_, stack_);
        else
        {
            bLo_.setCoeffs(lowShelf(sr2_, 110.0f, -14.0f + 28.0f * bass));
            bMid_.setCoeffs(peakEq(sr2_, m->baxMidHz, 0.7f, -12.0f + 24.0f * mid));
            bHi_.setCoeffs(highShelf(sr2_, 2800.0f, -14.0f + 28.0f * treble));
        }
        stackMakeup_ = m->stack == kStackFmv ? 4.0f : 0.5f; // the passive stack loses about 12 dB
        power_ = dbToLin(lerp(m->powerLoDb, m->powerHiDb, master));
        sagAmt_ = m->sagMax * sag * 3.0f;
        if (m->nfb)
        {
            pres_.setCoeffs(highShelf(sr_, 3800.0f, -4.0f + 12.0f * presence));
            depth_.setCoeffs(peakEq(sr_, 95.0f, 1.0f, 10.0f * depth));
        }
        else                                                // no feedback: Presence works like a "cut" control
        {
            pres_.setCoeffs(lowPass(sr_, expMap(presence, 3000.0f, 16000.0f), 0.6f));
            depth_.setCoeffs(peakEq(sr_, 110.0f, 0.8f, 6.0f * depth));
        }
        // keep the level roughly steady across Master: louder power stage, less trim
        out_ = dbToLin(m->trimDb) / (0.35f + 0.65f * std::min(1.0f, power_ * 0.6f));
    }

    void process(float* x, int n)
    {
        if (model_ == nullptr) return;
        for (int i = 0; i < n; ++i)
        {
            float v = bright_.process(inHp_.process(x[i]));
            float a, b;
            os_.up(v, a, b);
            a = runOs(a); b = runOs(b);
            v = os_.down(a, b);
            v = xHi_.process(xLo_.process(depth_.process(pres_.process(v))));
            x[i] = v * out_;
        }
    }

private:
    // one oversampled sample through the preamp, the stack and the power amp
    inline float runOs(float v)
    {
        const AmpModel& m = *model_;
        for (int s = 0; s < m.stages; ++s)
        {
            v = triode(v * stageGain_[s], s);
            // coupling capacitor (one-pole high-pass) and Miller low-pass
            hp_[s] += hpA_ * (v - hp_[s]); v = v - hp_[s];
            lp_[s] += lpA_ * (v - lp_[s]); v = -lp_[s];          // each stage inverts
            if (s + 1 == m.stackAfter) v = toneStack(v);
            if (s + 1 == m.volAfter) v *= vol_;
        }
        // power amp, with the supply sagging under load
        const float load = sagEnv_.process(v);
        const float drive = power_ / (1.0f + sagAmt_ * load);
        const float u = v * drive;
        return mpc::dsp::fastTanh(u + 0.08f * u * u / (1.0f + u * u)) * (1.0f / std::max(0.35f, std::min(1.0f, drive)));
    }
    inline float toneStack(float v)
    {
        if (model_->stack == kStackFmv) return stack_.process(v) * stackMakeup_;
        return bHi_.process(bMid_.process(bLo_.process(v))) * stackMakeup_;
    }
    // a triode stage (1.6): the 12AX7 curve around its bias point, scaled so that a small signal passes at unity
    // (the stage gains are the recipe's); grid current rounds the top early, cutoff clips the bottom later. Loud
    // notes pull the cathode bias (the cathode capacitor charges): the stage shifts colder and recovers, as amps do.
    inline float triode(float u, int s)
    {
        const Tube12AX7& t = tube_;
        const float vi = Tube12AX7::kBias + u * Tube12AX7::kSwing + shift_[s];
        const float vp = t.at(vi);
        const float y = (t.vp0 - vp) / (t.gain0 * Tube12AX7::kSwing);
        // cathode: the stage's average current above its idle value raises the cathode -> the grid sits colder
        shift_[s] += shiftA_ * (-0.25f * std::max(0.0f, y) - shift_[s]);
        return y;
    }
    const Tube12AX7& tube_ = Tube12AX7::get();
    float shift_[4] = {}, shiftA_ = 0.0003f;

    double sr_ = 44100.0, sr2_ = 88200.0;
    const AmpModel* model_ = nullptr;
    float k_[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
    float stageGain_[4] = { 1, 1, 1, 1 }, vol_ = 0.25f, stackMakeup_ = 1.0f, power_ = 1.0f, sagAmt_ = 0.0f, out_ = 1.0f;
    float hpA_ = 0.001f, lpA_ = 0.5f, hp_[4] = {}, hpIn_[4] = {}, lp_[4] = {};
    Os2x os_;
    Iir3 stack_;
    mpc::dsp::Biquad inHp_, bright_, bLo_, bMid_, bHi_, pres_, depth_, xLo_, xHi_;
    Envelope sagEnv_;
};

} // namespace fx

// SPDX-License-Identifier: GPL-3.0-or-later (since 1.6: muffToneCoefs follows BYOD, GPL-3.0; the rest of this file is our own)
// Copyright (C) 2026 Gonzi Audio
//
// Monolith 1.0: the drive pedals, the compressors and the wahs.
//
// The drive models are our own simplified circuits in the spirit of famous pedals (the names on the
// screen are evocative; README.md says which pedal inspired which). Each model is a recipe for one
// engine:
//
//   in -> low cut (Bass knob: how much low end goes into the clipping)
//      -> [2x oversampled:] gain (Drive knob) -> pre low-pass (an op-amp's feedback capacitor)
//         -> clipper (the model's diodes / transistors) -> optional second stage
//      -> tone circuit (Tone knob: the model's own network) -> level trim -> blend with the dry signal
//
//   "clean path" models (the green screamer, the gold centaur) add the clipped signal to a clean
//   copy, as their op-amp stages do: the low end stays clean and tight.
//
// Knobs (0..1): Drive / Gain, Tone, Bass, Mix; the fuzz family adds Bias (starves the transistor:
// sputter and gating).

#pragma once

#include "fx_common.h"
#include "dsp/svf.h"
#include "byod/MouseDriveWDF.h"     // BYOD's circuit models (GPL-3.0), on chowdsp_wdf (BSD-3)
#include "byod/MXRDistWDF.h"
#include "byod/TubeScreamerWDF.h"
#include "byod/ZenDriveWDF.h"
#include "byod/byod_more.h"        // Big Muff, Centaur, King of Tone (1.4)
#include "byod/TubeScreamerToneWDF.h"  // the Tube Screamer's tone circuit (1.6)
#include "fx_paren.h"                    // Brackets: the Parentheses Fuzz (1.9)

namespace fx {

// How a model clips.
enum Clip
{
    kClipSoft = 0,     // diodes in an op-amp's feedback: smooth (tanh)
    kClipHard,         // diodes to ground: a firm knee (cubic, flat above 1.5)
    kClipAsym,         // one diode against two: even harmonics
    kClipGerm,         // germanium: low, soft threshold
    kClipFuzz,         // transistor fuzz: asymmetric, bias-dependent, gates when starved
    kClipOctave,       // a rectifier after the fuzz: octave up
    kClipMosfet,       // MOSFET pair: between soft and hard
    kClipBoost,        // stays clean until the very top
    kClipTube          // a triode: asymmetric, gentle
};

// How a model's tone knob works.
enum Tone
{
    kToneLp = 0,       // treble roll-off swept by the knob
    kToneMuff,         // low-pass and high-pass blended: the knob moves a mid scoop from bassy to bright
    kToneTreble,       // treble shelf, cut to boost
    kToneFilter,       // a "filter" control: the knob opens a low-pass from dark to wide open
    kToneTilt,         // tilt around 1 kHz
    kToneScoop,        // fixed mid scoop whose depth the knob sets
    kToneChainsaw,     // two peaks, low and high (the Bass knob sets the low one, Tone the high one)
    kToneNone,         // no tone network after the clipping (the circuit has its own)
    // 1.6: the pedals' own tone circuits, from their component values
    kToneTS,           // Tube Screamer tone stage (BYOD's wave digital filter: 1k / 220n, op-amp, 20k pot, 220R / 220n...)
    kToneMuffRams,     // Big Muff Pi tone stack, Ram's Head '75 values (R8 39k, C8 10n, C9 4n, R5 22k, 100k pot)
    kToneMuffRussian,  // same stack, Russian values (R8 20k, C8 10n, C9 3.9n, R5 22k)
    kToneRat           // RAT filter: 1.5k + 100k log pot into 3.3 nF, first order (knob right = brighter)
};

// Big Muff Pi tone stack (BYOD's BigMuffTone::calcCoefs: closed-form analog transfer function, bilinear at the geometric
// mean of its two corners), mids at the stock value
inline void muffToneCoefs(float tone, float R8, float C8, float C9, float R5base, float fs, float* b, float* a)
{
    const float R5_1 = 0.35f * R5base, R5_2 = 2.0f * (R5base - R5_1), RT = 100.0e3f;
    const float R5 = R5_1 + 0.5f * R5_2;
    const float Za = tone * RT, Zb = (1.0f - tone) * RT;
    const float phi = C8 * C9 * R5 * R8;
    const float bs[] = { phi * Za, C9 * R5 * (R8 + RT), R5 + Zb };
    const float as[] = { phi * (Za + Zb), C8 * R8 * (R5 + RT) + C9 * R5 * (R8 + RT), R5 + R8 + RT };
    const float fLP = 1.0f / (6.2831853f * R8 * C8), fHP = 1.0f / (6.2831853f * R5 * C9);
    byod::bilinear<2>(b, a, bs, as, byod::computeKValue(std::sqrt(fLP * fHP), fs));
}

// Models that run a real circuit simulation in place of the gain + clipper (1.3): BYOD's wave digital filter
// models of the pedals' clipping stages, component for component (see byod/).
enum Circuit { kCircNone = 0, kCircTS, kCircRat, kCircMxr, kCircZen,
               kCircLm386x2,
               kCircMuff, kCircCentaur, kCircKot,     // 1.4, BYOD (byod/byod_more.h)
               kCircParen,                            // 1.9: the Parentheses Fuzz (fx_paren.h)
               kNumCircuits };   // our own (1.3): two LM386 stages, after a user's schematic (see LmPair below)

struct DriveModel
{
    const char* name;
    Clip clip;
    Tone tone;
    float gainLoDb, gainHiDb;     // Drive at 0 and at 1
    float hpLo, hpHi;             // input low cut at Bass = 1 (fat) and Bass = 0 (thin), Hz
    float preLpHz;                // op-amp low-pass at full gain (higher at low gain), 0 = none
    float toneLo, toneHi;         // the tone circuit's range, Hz (meaning depends on the tone type)
    int stages;                   // 1, or 2 clipping stages in series (the muffs, the bender)
    float clean;                  // amount of clean signal added after the clipper (op-amp style)
    float trimDb;                 // output level trim, set so the model sits near unity gain at noon
    float lvl0 = 0.0f, lvl1 = 0.0f; // level correction at Drive 0 and at Drive 1 (dB; none at noon): the volume stays steady over the knob's travel
    Circuit circuit = kCircNone;    // a simulated circuit replaces gain, pre low-pass and clipper
    float inDb = 0.0f;              // level into the circuit (the circuits work in volts)
};

// The overdrive family (type "Drive"). Order = the list on the screen; only ever append.
const DriveModel kOverdrives[] = {
    // name              clip         tone         gain dB       low cut Hz    preLP   tone Hz          st clean trim
    { "Green Drive",  kClipSoft,   kToneTS,     12.f, 41.f,   80.f, 720.f, 6000.f,  700.f, 7000.f,   1, 1.0f, -3.2f, 2.5f, -0.7f, kCircTS, -6.0f},
    { "Gold Horse",    kClipGerm,   kToneTreble, 0.f,  32.f,   40.f, 300.f, 9000.f,  1800.f, 0.f,     1, 1.0f, -9.2f, 4.6f, -7.2f, kCircCentaur, 0.0f },
    { "Yellow OD",       kClipAsym,   kToneLp,     10.f, 40.f,   80.f, 600.f, 6000.f,  900.f, 8000.f,   1, 0.4f, -18.5f, 10.5f, -4.5f },
    { "Blue Crunch",     kClipSoft,   kToneTilt,   4.f,  38.f,   30.f, 200.f, 9000.f,  1000.f, 0.f,     2, 0.0f, -23.7f, 15.7f, -0.1f },
    { "Fixation",       kClipMosfet, kToneLp,     10.f, 46.f,   40.f, 300.f, 7000.f,  1200.f, 10000.f, 1, 0.0f, -20.4f, 12.5f, -1.7f },
    { "Brit Blues",    kClipSoft,   kToneLp,     2.f,  30.f,   40.f, 200.f, 10000.f, 1500.f, 12000.f, 1, 0.0f, -11.9f, 11.5f, -7.5f },
    { "Glass Drive",           kClipSoft,   kToneLp,     0.f,  30.f,   30.f, 400.f, 12000.f, 2000.f, 16000.f, 1, 0.2f, -11.7f, 11.3f, -8.1f },
    { "Range Boost",     kClipGerm,   kToneFilter, 6.f,  30.f,   300.f, 1600.f, 0.f,   3000.f, 16000.f, 1, 0.0f, -9.2f, 7.8f, -5.1f },
    { "Clean Boost",     kClipBoost,  kToneTilt,   0.f,  20.f,   25.f, 120.f, 0.f,     1000.f, 0.f,     1, 0.0f, 0.0f, 0.0f, 0.0f },
    { "Valve Drive",      kClipTube,   kToneLp,     4.f,  36.f,   40.f, 250.f, 9000.f,  1200.f, 12000.f, 2, 0.0f, -23.4f, 16.1f, -0.4f },
    { "Silk Drive",      kClipSoft,   kToneLp,     0.f,  0.f,    40.f, 300.f, 0.f,     3000.f, 14000.f, 1, 0.0f, -15.4f, 17.2f, -6.8f, kCircZen, -6.0f },
    { "Royal Tone",      kClipSoft,   kToneLp,     0.f,  0.f,    30.f, 200.f, 0.f,     1500.f, 12000.f, 1, 0.0f, -10.0f, 2.4f, -1.8f, kCircKot, 0.0f },
};

// The fuzz / distortion family (type "Dist").
const DriveModel kDists[] = {
    { "Ram Fuzz",        kClipHard,   kToneMuffRams, 20.f, 48.f,   40.f, 300.f, 3000.f,  480.f, 1200.f,   2, 0.0f, -7.7f, 3.6f, -2.0f, kCircMuff, 0.0f },
    { "Green Russian",   kClipHard,   kToneMuffRussian, 20.f, 46.f,   30.f, 250.f, 2000.f,  400.f, 1600.f,   2, 0.0f, -10.3f, 3.7f, -2.0f, kCircMuff, 0.0f },
    { "Scoop Fuzz",      kClipOctave, kToneScoop,  26.f, 50.f,   60.f, 400.f, 6000.f,  800.f, 0.f,      1, 0.0f, -18.4f, 0.5f, 2.1f },
    { "Round Germanium",  kClipFuzz,   kToneLp,     16.f, 40.f,   40.f, 300.f, 0.f,     2500.f, 12000.f, 1, 0.0f, -20.0f, 5.5f, -0.8f },
    { "Round Silicon",    kClipFuzz,   kToneLp,     22.f, 48.f,   50.f, 350.f, 0.f,     3000.f, 14000.f, 1, 0.0f, -22.2f, 3.2f, 0.8f },
    { "Wall Fuzz",        kClipHard,   kToneMuff,   34.f, 62.f,   60.f, 400.f, 6000.f,  600.f, 2000.f,   2, 0.0f, -19.5f, -1.4f, 2.0f },
    { "Brit Fuzz MkII",     kClipFuzz,   kToneLp,     24.f, 50.f,   60.f, 400.f, 0.f,     2000.f, 10000.f, 2, 0.0f, -23.0f, -0.9f, 1.9f },
    { "Octave Fuzz",     kClipOctave, kToneLp,     24.f, 48.f,   100.f, 500.f, 7000.f, 1500.f, 10000.f, 1, 0.0f, -19.0f, 1.7f, 1.7f },
    { "Orange Dist",     kClipHard,   kToneMuff,   16.f, 44.f,   80.f, 400.f, 8000.f,  234.f, 1200.f,   1, 0.0f, -17.5f, 7.3f, -0.6f },
    { "Rodent",          kClipHard,   kToneRat, 14.f, 62.f,   50.f, 400.f, 7000.f,  475.f, 20000.f,  1, 0.0f, -16.9f, 22.5f, -2.8f, kCircRat, 0.0f},
    { "Plus Dist",       kClipGerm,   kToneLp,     10.f, 46.f,   60.f, 400.f, 9000.f,  2500.f, 14000.f, 1, 0.0f, -15.3f, 4.4f, -2.6f, kCircMxr, 0.0f},
    { "Swede Chainsaw",  kClipHard,   kToneChainsaw, 26.f, 54.f, 60.f, 300.f, 6000.f,  110.f, 1300.f,   2, 0.0f, -30.3f, -1.6f, 1.9f },
    { "Gold Coast",      kClipHard,   kToneNone,   0.f,  0.f,    20.f, 120.f, 0.f,     0.f, 0.f,        1, 0.0f, -36.5f, 6.3f, -0.2f, kCircLm386x2, 0.0f },
    { "Brackets",        kClipHard,   kToneRat,    0.f,  0.f,    20.f, 20.f, 0.f,      0.f, 0.f,        1, 0.0f, -11.4f, 23.7f, -0.4f, kCircParen, 0.0f },
};

constexpr int kNumOverdrives = (int)(sizeof(kOverdrives) / sizeof(DriveModel));
constexpr int kNumDists = (int)(sizeof(kDists) / sizeof(DriveModel));

// Two LM386 power amps in series, as in the classic "Acapulco Gold" type of fuzz (a schematic a user sent:
// IC1 LM386 with 10 uF between pins 1 and 8 = gain 200; C3 1 uF, R2 68k, C4 4.7 nF to ground, loaded by IC2's
// 50k input = a low-pass and a 7.5 dB loss; IC2 LM386 at its own gain of 20; C5 1 uF into the 100k volume pot).
// Our own nodal model, in volts, run at 2x: each LM386 is a gain, a bandwidth limit and an output that clips
// against its supply rails (a little earlier on the positive side), and the coupling capacitors are high-passes,
// so the asymmetric clipping shifts the bias on hard notes as in the circuit. The input's 50k load on the
// guitar's pickups is not modelled.
//   Gain = the guitar's volume into the pedal, Tone = C4 (4.7 nF at noon, 19 nF dark .. 1.2 nF bright),
//   Bias = supply voltage (9 V .. 4.5 V, the "dying battery").
struct LmPair
{
    void prepare(double sr2) { sr2_ = sr2; reset(); }
    void reset() { gbw1 = hp3x = hp3y = lp4 = 0.0f; vol = volTarget; }
    void set(float drive, float tone, float bias)
    {
        volTarget = 0.02f + 0.98f * (std::pow(10.0f, drive) - 1.0f) / 9.0f;      // audio-taper volume knob on the guitar
        const float c4 = 4.7e-9f * std::pow(4.0f, 1.0f - 2.0f * tone);
        const float rl = 50.0e3f, r2 = 68.0e3f;
        k4 = rl / (r2 + rl);                                                     // the divider's loss
        a4 = onePoleA(1.0f / (6.2831853f * (r2 * rl / (r2 + rl)) * c4), sr2_);   // C4 against R2 || 50k
        const float vs = 9.0f - 4.5f * bias;
        posHead = 0.5f * vs - 1.3f; negHead = 0.5f * vs - 0.9f;                  // output swing from the middle
    }
    static inline float rail(float v, float pos, float neg)
    {
        // a firm knee: linear, then a cubic into the rail
        const float h = v > 0.0f ? pos : neg, u = v / h;
        return std::fabs(u) >= 1.0f ? (u > 0.0f ? h : -h) : h * u * (1.5f - 0.5f * u * u) * (1.0f / 1.0f);
    }
    inline float step(float x)
    {
        vol += 0.002f * (volTarget - vol);
        float v = x * vol * 200.0f;                     // IC1, gain 200
        gbw1 += aGbw * (v - gbw1);                      // its bandwidth at that gain (about 30 kHz)
        v = rail(gbw1, posHead, negHead);
        const float y = hpA * (hp3y + v - hp3x);        // C3 into 68k + 50k: 1.35 Hz high-pass, keeps the bias shift
        hp3x = v; hp3y = y;
        lp4 += a4 * (k4 * y - lp4);                     // R2 / C4 / IC2's 50k input
        return rail(lp4 * 20.0f, posHead, negHead);     // IC2, gain 20
    }
    void init(double sr2) { aGbw = onePoleA(30000.0f, sr2); hpA = (float)std::exp(-6.2831853 * 1.35 / sr2); }
    double sr2_ = 88200.0;
    float vol = 1.0f, volTarget = 1.0f, k4 = 0.42f, a4 = 0.1f, aGbw = 0.9f, hpA = 1.0f, posHead = 3.2f, negHead = 3.6f;
    float gbw1 = 0.0f, hp3x = 0.0f, hp3y = 0.0f, lp4 = 0.0f;
};

class DrivePedal
{
public:
    void prepare(double sr) { sr_ = sr; sr2_ = 2.0 * sr; tsTone_.prepare(sr); ts_.prepare(sr2_); rat_.prepare(sr2_); muff_.prepare((float)sr2_); klon_.prepare((float)sr2_); kot_.prepare((float)sr2_); mxr_.prepare(sr2_); zen_.prepare(sr2_); lm_.init(sr2_); lm_.prepare(sr2_); paren_.prepare(sr2_); circModel_ = nullptr;
        // each circuit's output at rest (its bias voltage), taken off so switching models does not jump
        dcA_ = onePoleA(20.0f, sr2_); dcAFast_ = onePoleA(150.0f, sr2_); fadeStep_ = (float)(1.0 / (0.04 * sr2_));
        for (int c = 0; c < kNumCircuits; ++c) { float y = 0.0f; for (int i = 0; i < 2000; ++i) y = stepCircuit((Circuit)c, 0.0f); rest_[c] = y; } dc_[0].prepare(sr2_, 12.0f); dc_[1].prepare(sr2_, 12.0f); dcOut_.prepare(sr, 15.0f); env_.set(1.0f, 60.0f, sr); reset(); }
    void reset()
    {
        circModel_ = nullptr;
        os_.reset(); osB_.reset(); hp_.reset(); pre1_.reset(); pre2_.reset(); mid_.reset(); dc_[0].reset(); dc_[1].reset(); dcOut_.reset();
        t1_.reset(); t2_.reset(); t3_.reset(); env_.reset(); gate_ = 1.0f; model_ = nullptr;
    }
    // drive / tone / bass / bias / mix: 0..1. bias only matters for the fuzz clipper (Dist family).
    void set(const DriveModel* m, float drive, float tone, float bass, float bias, float mix)
    {
        const bool changed = m != model_ || drive != drive_ || tone != tone_ || bass != bass_ || bias != bias_;
        model_ = m; mix_ = mix;
        if (m->circuit == kCircParen) { boost_ = mix; mix_ = 1.0f; }   // Brackets: the Mix knob is the Boost
        if (!changed) return;
        drive_ = drive; tone_ = tone; bass_ = bass; bias_ = bias;
        gain_ = dbToLin(lerp(m->gainLoDb, m->gainHiDb, drive));
        hp_.setCoeffs(highPass(sr_, expMap(1.0f - bass, m->hpLo, m->hpHi)));
        // the op-amp's bandwidth falls as its gain rises
        const float preHz = m->preLpHz > 0.0f ? std::min(0.45f * (float)sr2_, m->preLpHz * std::pow(10.0f, 1.2f * (1.0f - drive))) : 0.0f;
        preA_ = preHz > 0.0f ? onePoleA(preHz, sr2_) : 1.0f;
        if (m->stages == 2) mid_.setCoeffs(lowPass(sr2_, m->clip == kClipFuzz ? 5000.0f : 3500.0f, 0.6f));
        stage2Gain_ = m->clip == kClipFuzz ? 4.0f : (m->clip == kClipSoft || m->clip == kClipTube ? 2.0f + 6.0f * drive : 6.0f + 20.0f * drive);
        biasV_ = m->clip == kClipFuzz ? 0.6f * bias : 0.15f * bias;
        gateThr_ = m->circuit == kCircNone && (m->clip == kClipFuzz || bias > 0.5f) ? 0.004f * bias * bias : 0.0f;
        switch (m->tone)
        {
            case kToneLp:      t1_.setCoeffs(lowPass(sr_, expMap(tone, m->toneLo, m->toneHi), 0.6f)); break;
            case kToneMuff:    t1_.setCoeffs(lowPass(sr_, m->toneLo, 0.5f)); t2_.setCoeffs(highPass(sr_, m->toneHi, 0.5f)); break;
            case kToneTreble:  t1_.setCoeffs(highShelf(sr_, m->toneLo, -12.0f + 24.0f * tone)); break;
            case kToneFilter:  t1_.setCoeffs(lowPass(sr_, expMap(tone, m->toneLo, m->toneHi), 0.7f)); break;
            case kToneTilt:    t1_.setCoeffs(lowShelf(sr_, m->toneLo, 8.0f - 16.0f * tone)); t2_.setCoeffs(highShelf(sr_, m->toneLo, -8.0f + 16.0f * tone)); break;
            case kToneScoop:   t1_.setCoeffs(peakEq(sr_, m->toneLo, 0.7f, -16.0f * tone)); break;
            case kToneNone:    break;
            case kToneTS:      tsTone_.setParams(tone); break;          // R-type matrix: only when the knob moves
            case kToneMuffRams:
            case kToneMuffRussian:
            {
                float b[3], a[3];
                const bool rams = m->tone == kToneMuffRams;
                muffToneCoefs(tone, rams ? 39.0e3f : 20.0e3f, 10.0e-9f, rams ? 4.0e-9f : 3.9e-9f, 22.0e3f, (float)sr_, b, a);
                mpc::dsp::BiquadCoeffs c; c.b0 = b[0]; c.b1 = b[1]; c.b2 = b[2]; c.a1 = a[1]; c.a2 = a[2];
                t1_.setCoeffs(c);
                break;
            }
            case kToneRat:
            {
                // filter pot (100k, audio taper, turned the other way: the knob opens the treble)
                const float pot = 100.0e3f * (std::pow(10.0f, 1.0f - tone) - 1.0f) / 9.0f;
                const float fc = 1.0f / (6.2831853f * (1.5e3f + pot) * 3.3e-9f);
                float b[2], a[2];
                const float bs[] = { 0.0f, 1.0f }, as[] = { 1.0f / (6.2831853f * fc), 1.0f };
                byod::bilinear<1>(b, a, bs, as, byod::computeKValue(std::min(fc, 0.45f * (float)sr_), (float)sr_));
                mpc::dsp::BiquadCoeffs c; c.b0 = b[0]; c.b1 = b[1]; c.b2 = 0.0f; c.a1 = a[1]; c.a2 = 0.0f;
                t1_.setCoeffs(c);
                break;
            }
            case kToneChainsaw:t1_.setCoeffs(peakEq(sr_, m->toneLo, 0.9f, 14.0f * bass)); t2_.setCoeffs(peakEq(sr_, m->toneHi, 1.1f, 16.0f * tone));
                               t3_.setCoeffs(lowPass(sr_, 6500.0f, 0.7f)); break;
        }
        if (m->tone == kToneChainsaw) hp_.setCoeffs(highPass(sr_, 80.0f));     // its Bass knob is the low peak
        // level: the trim, less a share of the gain (clipped signals stop growing), a fixed boost for the boosts
        const float corr = drive < 0.5f ? lerp(m->lvl0, 0.0f, drive * 2.0f) : lerp(0.0f, m->lvl1, (drive - 0.5f) * 2.0f);
        out_ = dbToLin(m->trimDb + corr);
        if (m->clip == kClipBoost) out_ = 1.0f;     // a boost's gain is its point
        if (m->circuit != kCircNone) setCircuit(*m);
    }

    void process(float* x, int n)
    {
        if (model_ == nullptr) return;
        const DriveModel& m = *model_;
        for (int i = 0; i < n; ++i)
        {
            const float dry = x[i];
            const float in = hp_.process(dry);
            // a starved fuzz closes on quiet notes: follow the input level
            const float lvl = env_.process(in);
            if (gateThr_ > 0.0f) { const float g = lvl > gateThr_ ? 1.0f : lvl / gateThr_; gate_ += 0.002f * (g * g - gate_); }
            float v;
            if (m.circuit != kCircNone) v = circuitSample(in);
            else
            {
                float a, b;
                os_.up(in, a, b);
                a = shape(a, m); b = shape(b, m);
                v = os_.down(a, b);
            }
            if (gateThr_ > 0.0f) v *= gate_;
            v = dcOut_.process(v);
            switch (m.tone)
            {
                case kToneMuff:     v = lerp(t1_.process(v), t2_.process(v), tone_) * 1.6f; break;
                case kToneTilt:     v = t2_.process(t1_.process(v)); break;
                case kToneChainsaw: v = t3_.process(t2_.process(t1_.process(v))); break;
                case kToneNone:     break;
                case kToneTS:       v = tsTone_.processSample(v); break;
                default:            v = t1_.process(v); break;
            }
            if (m.circuit == kCircParen)
            {
                // Q5 buffer, AMPLITUDE (fixed here; the block's Level follows), then the MOSFET boost at 2x
                v *= 0.45f;
                if (boost_ > 0.02f)
                {
                    float a, b;
                    osB_.up(v, a, b);
                    a = paren_.boost(a); b = paren_.boost(b);
                    v = osB_.down(a, b) * (0.8f * logPot(boost_));
                }
            }
            v *= out_;
            x[i] = dry + mix_ * (v - dry);
        }
    }

private:
    // ---- simulated circuits (BYOD) ----
    // Pots as the pedals' tapers: BYOD's mappings (logPot = audio taper).
    static float logPot(float x) { return (std::pow(10.0f, x) - 1.0f) / 9.0f; }
    static float iLogPot(float x) { return (std::pow(0.1f, x) - 1.0f) / -0.9f; }
    // the resistance a circuit's gain pot sets, for the circuits we drive ourselves
    float circuitR(Circuit c, float d) const
    {
        if (c == kCircRat) return 1.0f + MouseDriveWDF::Rdistortion * std::pow(d, 5.0f);
        if (c == kCircCentaur || c == kCircKot) return d;     // the pot position itself
        return 1.0f - iLogPot(iLogPot(0.5f * d + 0.5f));      // MXR: the skew BYOD gives its Distortion knob
    }
    void setCircuit(const DriveModel& m)
    {
        const bool fresh = circModel_ != &m;
        circModel_ = &m;
        if (fresh) { dcEst_ = 0.0f; fade_ = 0.0f; }
        circIn_ = dbToLin(m.inDb);
        switch (m.circuit)
        {
            case kCircTS:  ts_.setParameters(logPot(drive_), 2.64e-9f, 1.0f, fresh); break;      // 1N4148 pair
            case kCircZen: zen_.setParameters(1.0f - tone_, logPot(drive_), fresh); break;        // Tone = the Voice pot
            case kCircLm386x2: lm_.set(drive_, tone_, bias_); if (fresh) lm_.reset(); break;
            // Brackets: Gain = Distortion, Bass = Octave blend, Bias = Clipping (none / LED / 1N4148 / germanium)
            case kCircParen:   paren_.set(drive_, bass_, std::min(3, (int)(bias_ * 4.0f))); break;
            case kCircMuff: muff_.sustain = 0.4f * std::pow(5.0f, drive_); muff_.setCutoff(m.preLpHz); break;   // Gain = Sustain
            case kCircCentaur:
            case kCircKot:
            case kCircRat:
            case kCircMxr:
            {
                const float r = circuitR(m.circuit, drive_);
                if (fresh) { rCur_ = r; rLeft_ = 0; applyR(m.circuit, r); }
                else { rTarget_ = r; rLeft_ = (int)(0.025 * sr2_); rStep_ = (rTarget_ - rCur_) / (float)rLeft_; }
                break;
            }
            default: break;
        }
    }
    void applyR(Circuit c, float r)
    {
        if (c == kCircCentaur) { klon_.setGain(r); return; }
        if (c == kCircKot) { kot_.setDrive(r); return; }
        if (c == kCircRat) rat_.Rd_C4.setResistanceValue(r);
        else mxr_.ResDist_R3_C3.setResistanceValue(r * MXRDistWDF::rDistVal + MXRDistWDF::R3Val);
    }
    // a circuit's output less its bias: the resting value, then a 20 Hz tracker (reset on each model change) for what the
    // pots shift, so that a model's DC never sits in the shared filters after it and thumps when the next one is chosen
    inline float circuitStep(float x)
    {
        const float v = stepCircuit(circModel_->circuit, x) - rest_[circModel_->circuit];
        if (fade_ < 1.0f)
        {
            // just chosen: the pots jumped from their resting values; fade in over 40 ms while a fast tracker takes the shift
            fade_ = std::min(1.0f, fade_ + fadeStep_);
            dcEst_ += dcAFast_ * (v - dcEst_);
            return (v - dcEst_) * fade_ * fade_;
        }
        dcEst_ += dcA_ * (v - dcEst_);
        return v - dcEst_;
    }
    inline float stepCircuit(Circuit c, float x)
    {
        switch (c)
        {
            case kCircTS:  return ts_.step(x);
            case kCircZen: return zen_.step(x);
            case kCircLm386x2: return lm_.step(x);
            case kCircParen: return paren_.process(x);
            case kCircMuff: return muff_.process(x);
            case kCircCentaur:
                if (rLeft_ > 0) { rCur_ += rStep_; if (--rLeft_ == 0) rCur_ = rTarget_; applyR(kCircCentaur, rCur_); }
                return klon_.process(x);
            case kCircKot:
                if (rLeft_ > 0) { rCur_ += rStep_; if (--rLeft_ == 0) rCur_ = rTarget_; applyR(kCircKot, rCur_); }
                return kot_.process(x);
            case kCircRat:
                if (rLeft_ > 0) { rCur_ += rStep_; if (--rLeft_ == 0) rCur_ = rTarget_; applyR(kCircRat, rCur_); }
                return rat_.process(x);
            case kCircMxr:
                if (rLeft_ > 0) { rCur_ += rStep_; if (--rLeft_ == 0) rCur_ = rTarget_; applyR(kCircMxr, rCur_); }
                return mxr_.processSample(x);
            default: return x;
        }
    }
    // one input sample: up 2x, two circuit steps, down
    inline float circuitSample(float in)
    {
        float a, b;
        os_.up(in * circIn_, a, b);
        a = circuitStep(a); b = circuitStep(b);
        return os_.down(a, b);
    }

    // one oversampled sample through gain, pre low-pass and the clipper(s)
    inline float shape(float in, const DriveModel& m)
    {
        float v = in * gain_;
        if (preA_ < 1.0f) { pre1_.v += preA_ * (v - pre1_.v); v = pre1_.v; }
        float y = clip(v, m.clip, 0);
        if (m.stages == 2)
        {
            y = mid_.process(y) * stage2Gain_;
            y = clip(y, m.clip == kClipFuzz ? kClipFuzz : (m.clip == kClipSoft || m.clip == kClipTube ? m.clip : kClipHard), 1);
        }
        if (m.clean > 0.0f) y = y + m.clean * in * (m.clip == kClipGerm ? 1.0f + 2.0f * (1.0f - drive_) : 1.0f);
        return y;
    }
    inline float clip(float v, Clip c, int st)
    {
        switch (c)
        {
            case kClipSoft:   return mpc::dsp::fastTanh(v);
            case kClipHard:   return mpc::dsp::softClip(v);
            case kClipAsym:   return v > 0.0f ? mpc::dsp::fastTanh(v) : 1.6f * mpc::dsp::fastTanh(v * 0.625f);
            case kClipGerm:   return 0.8f * v / (1.0f + std::fabs(v));
            case kClipMosfet: { const float t = mpc::dsp::fastTanh(v); return 0.6f * t + 0.4f * mpc::dsp::softClip(v); }
            case kClipBoost:  { const float u = 0.35f * v; return (std::fabs(u) < 0.8f ? u : mpc::dsp::fastTanh(u)) / 0.35f; }
            case kClipTube:   return v > 0.0f ? mpc::dsp::fastTanh(v) : 1.3f * mpc::dsp::fastTanh(v / 1.3f) + 0.0f;
            case kClipFuzz:
            {
                // transistor: the bias moves the operating point; the negative side clips early and hard
                const float u = v - biasV_;
                const float y = u > 0.0f ? mpc::dsp::fastTanh(0.8f * u) : mpc::dsp::softClip(1.8f * u) * 0.7f;
                return dc_[st].process(y);
            }
            case kClipOctave:
            {
                const float t = mpc::dsp::softClip(v);
                return dc_[st].process(0.55f * t + 0.9f * std::fabs(t));   // full-wave rectified: the octave
            }
        }
        return v;
    }

    struct OnePole { float v = 0.0f; void reset() { v = 0.0f; } };
    double sr_ = 44100.0, sr2_ = 88200.0;
    const DriveModel* model_ = nullptr;
    float drive_ = -1.0f, tone_ = -1.0f, bass_ = -1.0f, bias_ = -1.0f, mix_ = 1.0f;
    float gain_ = 1.0f, preA_ = 1.0f, stage2Gain_ = 1.0f, biasV_ = 0.0f, gateThr_ = 0.0f, gate_ = 1.0f, out_ = 1.0f;
    Os2x os_;
    mpc::dsp::Biquad hp_, mid_, t1_, t2_, t3_;
    TubeScreamerToneWDF tsTone_;
    OnePole pre1_, pre2_;
    mpc::dsp::DCBlocker dc_[2], dcOut_;
    Envelope env_;
    TubeScreamerWDF ts_;
    MouseDriveWDF rat_;
    MXRDistWDF mxr_;
    ZenDriveWDF zen_;
    LmPair lm_;
    Parentheses paren_;
    Os2x osB_;
    float boost_ = 0.0f;
    byod::BigMuff muff_;
    byod::Centaur klon_;
    byod::KingOfTone kot_;
    const DriveModel* circModel_ = nullptr;
    float rest_[kNumCircuits] {};
    float dcEst_ = 0.0f, dcA_ = 0.0014f, dcAFast_ = 0.014f, fade_ = 1.0f, fadeStep_ = 0.0003f;    // set in prepare
    float circIn_ = 1.0f, rCur_ = 0.0f, rTarget_ = 0.0f, rStep_ = 0.0f;
    int rLeft_ = 0;
};

// ---------------------------------------------------------------------------------------------
// Compressors. Knobs: Sustain (how hard it squeezes), Attack, Tone (treble shelf after it), Mix
// (parallel: dry under the squeezed signal). Gain is made up automatically.
// ---------------------------------------------------------------------------------------------
// 1.10: circuit models. kCompOta: the CA3080 feedback compressor of the Ross / Dyna Comp family (the OTA's gain
// follows its bias current, which the rectified output steals; the OTA's input stage is a tanh). kCompJfet: the
// Orange Squeezer (a JFET as the lower arm of a divider, its gate driven by the rectified op-amp output; the JFET's
// resistance moves with the signal on it too: a little even distortion). kCompSwell: a Slow Gear-style swell (each
// new note starts silent and fades in). kCompRms: a dbx 160-style RMS detector, hard knee.
enum CompKind { kCompGeneric = 0, kCompOta, kCompJfet, kCompSwell, kCompRms };
struct CompModel { const char* name; float ratio, attLoMs, attHiMs, relMs, threshLoDb, threshHiDb, knee; bool opto; int kind = kCompGeneric; float trimDb = 0.0f; };
const CompModel kComps[] = {
    { "Squash Comp",  12.0f, 1.0f, 40.0f, 250.0f, -12.0f, -42.0f, 6.0f,  false },   // OTA pedal: heavy, slow-ish
    { "Juicer",        3.0f, 3.0f, 30.0f, 160.0f, -10.0f, -34.0f, 12.0f, false },   // FET squeezer: gentle, warm
    { "Studio VCA",    4.0f, 0.5f, 30.0f, 120.0f, -6.0f,  -36.0f, 6.0f,  false },
    { "Opto",          4.0f, 8.0f, 40.0f, 400.0f, -8.0f,  -36.0f, 10.0f, true },    // slow, program-dependent release
    { "Limiter",      30.0f, 0.2f, 5.0f,  80.0f,  -3.0f,  -24.0f, 2.0f,  false },
    // 1.10, appended. OTA / JFET: Sustain sets the loop gain (threshold fields unused). Swell: Sustain = sensitivity
    // (threshold range), Attack = fade-in time. One Sixty: Attack = the RMS window.
    { "Gray OTA",       1.0f, 2.0f,  25.0f, 700.0f, 0.0f,   0.0f,  0.0f, false, kCompOta,   0.0f },
    { "Citrus Squeeze", 1.0f, 1.0f,  12.0f, 160.0f, 0.0f,   0.0f,  0.0f, false, kCompJfet,  0.0f },
    { "Swell",          1.0f, 80.0f, 1500.0f, 40.0f, -26.0f, -56.0f, 0.0f, false, kCompSwell, 3.0f },
    { "One Sixty",      4.0f, 5.0f,  40.0f, 0.0f,  -6.0f,  -36.0f, 0.5f, false, kCompRms,   -2.5f },
};
constexpr int kNumComps = (int)(sizeof(kComps) / sizeof(CompModel));

class Compressor
{
public:
    void prepare(double sr) { sr_ = sr; reset(); }
    void reset() { env_ = 0.0f; gr_ = 1.0f; slow_ = 0.0f; tone_.reset(); model_ = nullptr; yPrev_ = 0.0f; ms_ = 0.0f; swell_ = 1.0f; armed_ = true; }
    void set(const CompModel* m, float sustain, float attack, float tone, float mix)
    {
        if (m != model_ || sustain != sus_ || attack != att_ || tone != ton_)
        {
            model_ = m; sus_ = sustain; att_ = attack; ton_ = tone;
            thr_ = lerp(m->threshLoDb, m->threshHiDb, sustain);
            attC_ = mpc::dsp::onePoleCoeff(expMap(attack, m->attLoMs, m->attHiMs), sr_);
            relC_ = mpc::dsp::onePoleCoeff(m->relMs, sr_);
            relSlow_ = mpc::dsp::onePoleCoeff(m->relMs * 6.0f, sr_);
            const float slope = 1.0f - 1.0f / m->ratio;
            makeup_ = dbToLin(std::min(14.0f, -thr_ * slope * 0.25f));
            tone_.setCoeffs(highShelf(sr_, 3000.0f, -9.0f + 18.0f * tone));
            switch (m->kind)
            {
                case kCompOta:
                    loop_ = expMap(sustain, 3.0f, 60.0f);              // how hard the rectifier steals the OTA's current
                    drive_ = 1.0f + 3.0f * sustain;                     // the input level the OTA sees (its tanh)
                    makeup_ = dbToLin(m->trimDb) * (0.85f + 0.007f * loop_);   // measured: about unity across Sustain
                    break;
                case kCompJfet:
                    loop_ = expMap(sustain, 2.0f, 30.0f);
                    makeup_ = dbToLin(m->trimDb) * (1.2f + 0.113f * loop_);
                    break;
                case kCompSwell:
                    relC_ = mpc::dsp::onePoleCoeff(m->relMs, sr_);
                    attC_ = mpc::dsp::onePoleCoeff(1.0f, sr_);
                    slowA_ = mpc::dsp::onePoleCoeff(30.0f, sr_); slowR_ = mpc::dsp::onePoleCoeff(250.0f, sr_);
                    riseC_ = mpc::dsp::onePoleCoeff(expMap(attack, m->attLoMs, m->attHiMs) * 0.4f, sr_);
                    thrLin_ = dbToLin(thr_);
                    makeup_ = dbToLin(m->trimDb);
                    break;
                case kCompRms:
                    msC_ = mpc::dsp::onePoleCoeff(expMap(attack, m->attLoMs, m->attHiMs), sr_);
                    makeup_ = dbToLin(m->trimDb + std::min(14.0f, -thr_ * slope * 0.25f));
                    break;
                default: break;
            }
        }
        mix_ = mix;
    }
    void process(float* x, int n)
    {
        if (model_ == nullptr) return;
        const float slope = 1.0f - 1.0f / model_->ratio, knee = model_->knee;
        if (model_->kind == kCompOta || model_->kind == kCompJfet || model_->kind == kCompSwell) { processCircuit(x, n); return; }
        for (int i = 0; i < n; ++i)
        {
            const float dry = x[i];
            const float a = std::fabs(dry);
            env_ += (a > env_ ? attC_ : relC_) * (a - env_);
            float level = env_;
            if (model_->kind == kCompRms) { ms_ += msC_ * (dry * dry - ms_); level = std::sqrt(ms_) * 1.414f; }
            if (model_->opto) { slow_ += (env_ > slow_ ? attC_ : relSlow_) * (env_ - slow_); level = std::max(env_ * 0.6f, slow_); }
            // gain computer in dB, soft knee; evaluated every 8 samples (log/pow are not cheap)
            if ((i & 7) == 0)
            {
                const float db = 20.0f * std::log10(level + 1e-6f);
                const float over = db - thr_;
                float red = 0.0f;
                if (over > knee * 0.5f) red = over * slope;
                else if (over > -knee * 0.5f) { const float t = over + knee * 0.5f; red = slope * t * t / (2.0f * knee); }
                target_ = dbToLin(-red);
            }
            gr_ += 0.15f * (target_ - gr_);
            float y = tone_.process(dry * gr_ * makeup_);
            x[i] = dry + mix_ * (y - dry);
        }
    }
private:
    void processCircuit(float* x, int n)
    {
        const int kind = model_->kind;
        for (int i = 0; i < n; ++i)
        {
            const float dry = x[i];
            float y;
            if (kind == kCompSwell)
            {
                // a pick attack (the fast follower jumping well above the slow one, over the threshold) restarts the fade-in,
                // as the pedal's transient detector does, even while the last note still rings
                const float a = std::fabs(dry);
                env_ += (a > env_ ? attC_ : relC_) * (a - env_);
                slow_ += (env_ > slow_ ? slowA_ : slowR_) * (env_ - slow_);
                if (armed_ && env_ > thrLin_ && env_ > 1.3f * slow_ + 1e-4f) { armed_ = false; swell_ = 0.0f; }
                else if (!armed_ && env_ < 1.02f * slow_) armed_ = true;
                swell_ += riseC_ * (1.0f - swell_);
                y = dry * swell_ * swell_ * makeup_;                  // squared: a slow start, like the pedal's
            }
            else
            {
                // feedback: the rectifier follows the output of the gain cell
                const float a = std::fabs(yPrev_);
                env_ += (a > env_ ? attC_ : relC_) * (a - env_);
                if (kind == kCompOta)
                {
                    const float g = 1.0f / (1.0f + loop_ * env_);    // bias current left to the OTA
                    yPrev_ = g * mpc::dsp::fastTanh(dry * drive_);   // the OTA's differential pair
                }
                else
                {
                    const float on = std::min(1.0f, loop_ * env_);
                    const float g = 1.0f / (1.0f + 14.0f * on * on);   // divider: series R over the JFET's falling resistance
                    yPrev_ = g * dry * (1.0f + 0.25f * (1.0f - g) * dry);   // Rds also moves with Vds: even harmonics
                }
                y = yPrev_ * makeup_;
            }
            y = tone_.process(y);
            x[i] = dry + mix_ * (y - dry);
        }
    }
    double sr_ = 44100.0; const CompModel* model_ = nullptr;
    float slowA_ = 0.001f, slowR_ = 0.0001f, loop_ = 1.0f, drive_ = 1.0f, riseC_ = 0.001f, thrLin_ = 0.05f, msC_ = 0.01f, yPrev_ = 0.0f, ms_ = 0.0f, swell_ = 1.0f;
    bool armed_ = true;
    float sus_ = -1.0f, att_ = -1.0f, ton_ = -1.0f, mix_ = 1.0f, thr_ = -20.0f, attC_ = 0.1f, relC_ = 0.01f, relSlow_ = 0.001f, makeup_ = 1.0f;
    float env_ = 0.0f, slow_ = 0.0f, gr_ = 1.0f, target_ = 1.0f;
    mpc::dsp::Biquad tone_;
};

// ---------------------------------------------------------------------------------------------
// Wahs and envelope filters. Knobs: Pedal (where the wah sits; for the auto wahs, where the sweep
// starts), Range (how far the envelope or the LFO moves it), Q, Sens (envelope sensitivity, or the
// LFO's rate), Mix. A plugin cannot read an expression pedal: the Pedal knob is meant for a Q-Link.
// ---------------------------------------------------------------------------------------------
// 1.10 (the type is shown as "Filter" now): stepped, sequenced and random filters (MS-50G's Step / Seq / Random
// filters), a 4-pole transistor ladder (the Moog filter's topology, Zavalishin's zero-delay form with a tanh at its
// input) swept by an LFO or by the playing.
enum WahMode { kWahManual = 0, kWahEnvelope, kWahLfo, kWahStep, kWahSeq, kWahRandom, kWahLadder, kWahLadderEnv };
struct WahModel { const char* name; WahMode mode; float loHz, hiHz, qLo, qHi; bool lowpass; float trimDb; };
const WahModel kWahs[] = {
    { "Classic Wah",     kWahManual,   400.0f, 2200.0f, 0.55f, 0.85f, false, -4.5f },
    { "V Wah",       kWahManual,   350.0f, 2000.0f, 0.45f, 0.75f, false, -2.7f },
    { "Auto Wah",    kWahEnvelope, 350.0f, 2400.0f, 0.55f, 0.85f, false, -5.7f },
    { "Envelope Funk",   kWahEnvelope, 250.0f, 3500.0f, 0.50f, 0.90f, true,  -1.8f },
    { "LFO Wah",     kWahLfo,      400.0f, 2200.0f, 0.55f, 0.85f, false, -5.3f },
    // 1.10, appended. Knobs on these: Freq (Pedal), Depth (Range), Reso (Q), Mix, Rate (Sens), Sync.
    { "Step Filter",   kWahStep,      250.0f, 3500.0f, 0.55f, 0.92f, true, 0.0f },
    { "Seq Filter",    kWahSeq,       200.0f, 4000.0f, 0.55f, 0.92f, true, 0.0f },
    { "Random Filter", kWahRandom,    250.0f, 3500.0f, 0.50f, 0.90f, true, 0.0f },
    { "Ladder Sweep",  kWahLadder,    120.0f, 5000.0f, 0.00f, 0.92f, true, 3.0f },
    { "Resonator",     kWahLadderEnv, 150.0f, 4000.0f, 0.30f, 0.92f, true, 0.0f },   // the ladder opened by the playing
};
constexpr int kNumWahs = (int)(sizeof(kWahs) / sizeof(WahModel));

class Wah
{
public:
    void prepare(double sr) { sr_ = sr; svf_.setSampleRate(sr); env_.set(4.0f, 120.0f, sr); reset(); }
    void reset() { svf_.reset(); env_.reset(); phase_ = 0.0f; pos_ = -1.0f; model_ = nullptr; for (float& v : lad_) v = 0.0f; step_ = 0; rnd_ = 0x1234567u; target_ = 0.5f; pS_ = -1.0f; }
    // syncHz > 0: the LFO / step rate follows the tempo (the Sync knob), else Sens sets it
    void set(const WahModel* m, float pedal, float range, float q, float sens, float mix, float syncHz = 0.0f)
    {
        model_ = m; pedal_ = pedal; range_ = range; q_ = q; sens_ = sens; mix_ = mix;
        trim_ = dbToLin(m->trimDb);
        const bool stepped = m->mode == kWahStep || m->mode == kWahSeq || m->mode == kWahRandom;
        lfoInc_ = (syncHz > 0.0f ? syncHz : (stepped ? expMap(sens, 0.5f, 16.0f) : expMap(sens, 0.1f, 8.0f))) / (float)sr_;
    }
    void process(float* x, int n)
    {
        if (model_ == nullptr) return;
        const WahModel& m = *model_;
        const float res = lerp(m.qLo, m.qHi, q_);
        for (int i = 0; i < n; ++i)
        {
            const float dry = x[i];
            const float e = env_.process(dry);
            if ((i & 15) == 0)                       // move the filter every 16 samples
            {
                float p = pedal_;
                if (m.mode == kWahEnvelope || m.mode == kWahLadderEnv) p = clampf(pedal_ + range_ * std::min(1.0f, e * expMap(sens_, 2.0f, 60.0f)), 0.0f, 1.0f);
                else if (m.mode == kWahLfo || m.mode == kWahLadder) p = clampf(pedal_ + range_ * (0.5f + 0.5f * mpc::dsp::fastSin01(phase_)) * (1.0f - pedal_), 0.0f, 1.0f);
                else if (m.mode == kWahStep || m.mode == kWahSeq || m.mode == kWahRandom)
                {
                    // a step or a random target; the step filters jump (softened over ~1.5 ms), the random one glides
                    if (pS_ < 0.0f) pS_ = target_;
                    pS_ += (m.mode == kWahRandom ? std::min(1.0f, 16.0f * lfoInc_ * 2.5f) : 0.35f) * (target_ - pS_);
                    p = clampf(pedal_ + range_ * pS_ * (1.0f - pedal_), 0.0f, 1.0f);
                }
                if (std::fabs(p - pos_) > 1e-4f)
                {
                    pos_ = p;
                    const float hz = expMap(p, m.loHz, m.hiHz);
                    if (m.mode == kWahLadder || m.mode == kWahLadderEnv)
                    {
                        const float g = std::tan(kPi * std::min(hz, 0.45f * (float)sr_) / (float)sr_);
                        ladG_ = g / (1.0f + g); ladB_ = 1.0f / (1.0f + g);
                    }
                    else svf_.set(hz, res);
                }
            }
            phase_ += lfoInc_;
            if (phase_ >= 1.0f)
            {
                phase_ -= 1.0f;
                static const float kSeq[8] = { 0.0f, 0.7f, 0.3f, 1.0f, 0.1f, 0.55f, 0.85f, 0.4f };
                if (m.mode == kWahSeq) { step_ = (step_ + 1) & 7; target_ = kSeq[step_]; }
                else { rnd_ = rnd_ * 1664525u + 1013904223u; target_ = (float)(rnd_ >> 8) * (1.0f / 16777216.0f); }
            }
            float y;
            if (m.mode == kWahLadder || m.mode == kWahLadderEnv)
            {
                // zero-delay 4-pole ladder: solve the feedback, then a tanh where the transistors overload
                const float k = 3.9f * res, G = ladG_, b = ladB_;
                const float S = G * G * G * lad_[0] * b + G * G * lad_[1] * b + G * lad_[2] * b + lad_[3] * b;
                const float G4 = G * G * G * G;
                const float y4 = (G4 * dry * (1.0f + 0.5f * k) + S) / (1.0f + k * G4);
                float u = mpc::dsp::fastTanh(dry * (1.0f + 0.5f * k) - k * y4);
                for (int st = 0; st < 4; ++st)
                {
                    const float v = (u - lad_[st]) * G;
                    const float o = v + lad_[st];
                    lad_[st] = o + v;
                    u = o;
                }
                y = u * trim_;
            }
            else
            {
                float lp, bp, hp;
                svf_.processAll(dry, lp, bp, hp);
                y = (m.lowpass ? lp + 0.5f * bp : bp * 2.2f + 0.15f * lp) * trim_;
            }
            x[i] = dry + mix_ * (y - dry);
        }
    }
private:
    double sr_ = 44100.0; const WahModel* model_ = nullptr;
    float pedal_ = 0.5f, range_ = 0.5f, q_ = 0.5f, sens_ = 0.5f, mix_ = 1.0f, trim_ = 1.0f, phase_ = 0.0f, lfoInc_ = 0.0f, pos_ = -1.0f;
    float lad_[4] = {}, ladG_ = 0.1f, ladB_ = 0.9f, target_ = 0.5f, pS_ = -1.0f;
    int step_ = 0; uint32_t rnd_ = 0x1234567u;
    mpc::dsp::SVF svf_;
    Envelope env_;
};

} // namespace fx

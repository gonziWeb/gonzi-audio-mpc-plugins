// fx_octave.h - Monolith 1.6: the Octave block. Gonzi Audio, MIT (part of the GPL-3.0 plugin).
//
// Knobs: Dry, Oct -1, Oct -2, Oct +1, Tone, Gain. Choosing a model loads its own knob settings (Monolith.cpp).
//
// Signal flow
//   octave down (all models): the input, band-limited for tracking (high-pass 70 Hz, two-pole low-pass that the Gain
//     knob tunes), drives a comparator with hysteresis scaled to the signal's envelope; each rising crossing toggles a
//     flip-flop (f/2), whose rising edges toggle a second one (f/4) - the analog divider of the classic 80s pedals.
//       "Sub Two" flips the polarity of the filtered signal with each flip-flop, so the sub keeps the guitar's own
//       shape and dynamics (the OC-2 trick, our model of it);
//       "Fat Sub" plays a square at f/2 and f/4 that follows the envelope, rounded by a low-pass (a synth-like sub).
//   octave up:
//       "Sub Two": a clean full-wave rectifier (|x|), less its DC;
//       "Octo Fuzz": the Octavia idea (our model, after the published circuit: a transistor gain stage, a phase-
//       splitting transformer into two germanium diodes as a full-wave rectifier, an output transistor stage): a soft
//       transistor clip, a rectifier with the diodes' rounded knee (sqrt(x^2 + v0^2) - v0), a second soft stage.
//       It works best on single notes above the 7th fret and with the guitar's tone knob rolled back, like the pedal.
//   Tone: a two-pole low-pass on the octave voices, 700 Hz .. 12 kHz. The non-linear parts run at 2x.
// Monophonic: chords confuse the divider (as on the real pedals).
#pragma once

#include "fx_common.h"

namespace fx {

enum OctaveVoice { kOctSubBoss = 0, kOctFatSub, kOctFuzz };
struct OctaveModel
{
    const char* name;
    OctaveVoice voice;
    float knobs[6];   // what choosing the model sets: Dry, Oct -1, Oct -2, Oct +1, Tone, Gain
    float trimDb;     // level of the octave voices
};
const OctaveModel kOctaves[] = {
    { "Sub Two",  kOctSubBoss, { 0.75f, 0.65f, 0.25f, 0.0f, 0.45f, 0.45f }, 4.0f },
    { "Fat Sub",   kOctFatSub,  { 0.7f,  0.6f,  0.0f,  0.0f, 0.3f,  0.45f }, -1.0f },
    { "Octo Fuzz", kOctFuzz,    { 0.0f,  0.0f,  0.0f,  0.85f, 0.6f, 0.6f },  -9.0f },
};
constexpr int kNumOctaves = (int)(sizeof(kOctaves) / sizeof(OctaveModel));

class Octave
{
public:
    void prepare(double sr)
    {
        sr_ = sr; sr2_ = 2.0 * sr;
        env_.set(3.0f, 90.0f, sr);
        hpTrack_.setCoeffs(highPass(sr, 70.0f));
        dcUp_.setCoeffs(highPass(sr2_, 30.0f));
        reset();
    }
    void reset()
    {
        os_.reset(); hpTrack_.reset(); lpTrack1_.reset(); lpTrack2_.reset(); dcUp_.reset(); subLp_.reset(); tone_.reset(); env_.reset();
        state_ = false; ff1_ = ff2_ = false; model_ = nullptr; lastTrack_ = -1.0f; lastTone_ = -1.0f;
    }
    void set(const OctaveModel* m, const float* k)
    {
        model_ = m;
        dry_ = k[0]; sub1_ = k[1] * k[1]; sub2_ = k[2] * k[2]; up_ = k[3] * k[3];
        const float trackHz = expMap(k[5], 1200.0f, 250.0f);     // Gain: more = a darker tracking filter, steadier on low notes
        if (trackHz != lastTrack_)
        {
            lastTrack_ = trackHz;
            lpTrack1_.setCoeffs(lowPass(sr_, trackHz, 0.6f));
            lpTrack2_.setCoeffs(lowPass(sr_, trackHz * 1.3f, 0.6f));
            subLp_.setCoeffs(lowPass(sr_, m->voice == kOctFatSub ? 420.0f : 1800.0f, 0.7f));
        }
        const float toneHz = expMap(k[4], 700.0f, 12000.0f);
        if (toneHz != lastTone_) { lastTone_ = toneHz; tone_.setCoeffs(lowPass(sr_, toneHz, 0.7f)); }
        fuzzGain_ = expMap(k[5], 2.0f, 60.0f);
        trim_ = dbToLin(m->trimDb);
    }
    void process(float* x, int n)
    {
        if (model_ == nullptr) return;
        const OctaveVoice v = model_->voice;
        for (int i = 0; i < n; ++i)
        {
            const float dry = x[i];
            const float e = env_.process(dry);

            // ---- the divider
            const float t = lpTrack2_.process(lpTrack1_.process(hpTrack_.process(dry)));
            const float hyst = 0.25f * e + 1.0e-4f;
            if (!state_ && t > hyst) { state_ = true; ff1_ = !ff1_; if (ff1_) ff2_ = !ff2_; }
            else if (state_ && t < -hyst) state_ = false;
            float sub;
            if (v == kOctFatSub)
                sub = e * 1.4f * ((ff1_ ? sub1_ : -sub1_) + (ff2_ ? sub2_ : -sub2_));
            else
                sub = 2.0f * t * ((ff1_ ? sub1_ : -sub1_) + (ff2_ ? sub2_ : -sub2_));
            sub = subLp_.process(sub);

            // ---- the octave up, at 2x
            float up = 0.0f;
            if (up_ > 0.0f)
            {
                float a, b;
                os_.up(dry, a, b);
                a = upper(a, v); b = upper(b, v);
                up = os_.down(a, b) * up_;
            }
            const float wet = tone_.process(sub + up) * trim_;
            x[i] = dry * dry_ + wet;
        }
    }

private:
    // tanh, rational approximation (exact at 0, reaches 1 at |x| = 3)
    static inline float softClip(float x) { if (x >= 3.0f) return 1.0f; if (x <= -3.0f) return -1.0f; return x * (27.0f + x * x) / (27.0f + 9.0f * x * x); }
    inline float upper(float x, OctaveVoice v)
    {
        float r;
        if (v == kOctFuzz)
        {
            const float s = softClip(x * fuzzGain_);                 // input transistor stage
            r = std::sqrt(s * s + 0.0225f) - 0.15f;                                         // germanium full-wave rectifier
            r = dcUp_.process(r);
            r = softClip(r * 3.0f) * 0.5f;                            // output stage
        }
        else
        {
            r = dcUp_.process(std::fabs(x)) * 1.6f;
        }
        return r;
    }

    double sr_ = 44100.0, sr2_ = 88200.0;
    Os2x os_;
    Envelope env_;
    mpc::dsp::Biquad hpTrack_, lpTrack1_, lpTrack2_, dcUp_, subLp_, tone_;
    const OctaveModel* model_ = nullptr;
    bool state_ = false, ff1_ = false, ff2_ = false;
    float dry_ = 1.0f, sub1_ = 0.0f, sub2_ = 0.0f, up_ = 0.0f, fuzzGain_ = 10.0f, trim_ = 1.0f;
    float lastTrack_ = -1.0f, lastTone_ = -1.0f;
};

} // namespace fx

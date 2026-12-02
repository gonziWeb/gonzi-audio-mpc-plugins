// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Gonzi Audio
//
// Monolith 1.0: modulations, delays and reverbs (types "Mod", "Delay", "Reverb").
// Mono in; the stereo models write a right channel too and say so with stereoOut().
// Rates and times can follow the MPC's tempo (the Sync knob; see fx_common.h).

#pragma once

#include "fx_common.h"
#include "dsp/delay_line.h"
#include "dsp/smoother.h"

namespace fx {

// =============================================================================================
// Modulation. Knobs: Rate, Depth, Color (feedback / the model's flavour), Mix, Sync.
// =============================================================================================
enum ModAlgo { kModChorus = 0, kModWide, kModDimension, kModFlanger, kModPhaser, kModVibe, kModTrem, kModHarmTrem, kModVibrato, kModRotary,
               kModRing, kModCrush, kModSlicer, kModDetune };   // 1.10, appended
struct ModModel { const char* name; ModAlgo algo; float rateLo, rateHi; float flavour; };
const ModModel kMods[] = {
    { "Classic Chorus", kModChorus,    0.1f, 6.0f,  0.0f },
    { "Wide Chorus",    kModWide,      0.1f, 6.0f,  0.0f },
    { "Dimension",      kModDimension, 0.1f, 2.0f,  0.0f },
    { "Sweep Flange",kModFlanger,   0.03f, 2.0f, 0.0f },   // slow, gentle
    { "Jet Flanger",    kModFlanger,   0.05f, 4.0f, 1.0f },   // more feedback, a deeper sweep
    { "Orange Phase",   kModPhaser,    0.1f, 8.0f,  0.0f },   // four stages
    { "Stone Phase",    kModPhaser,    0.1f, 8.0f,  1.0f },   // four stages, the "color" feedback on
    { "Vibe Machine",   kModVibe,      0.5f, 10.0f, 0.0f },   // photocell phaser, chorus mode (Mix) to vibrato
    { "Tremolo",        kModTrem,      0.5f, 14.0f, 0.0f },
    { "Harmonic Trem",  kModHarmTrem,  0.5f, 10.0f, 0.0f },   // lows and highs pulse in turn
    { "Vibrato",        kModVibrato,   0.5f, 12.0f, 0.0f },
    { "Rotary",         kModRotary,    0.7f, 7.0f,  0.0f },   // a rotating speaker; Rate slow -> fast, with inertia
    // 1.10 (appended: positions are saved by name since 1.3, older states use the first 12)
    { "Ring Mod",       kModRing,      30.0f, 1500.0f, 0.0f }, // Rate = carrier frequency; Color = sine -> square carrier
    { "Bit Crush",      kModCrush,     800.0f, 22050.0f, 0.0f },// Rate = sample rate kept; Depth = bits lost; Color = smoothing
    { "Slicer",         kModSlicer,    1.0f, 16.0f, 0.0f },   // a chopping gate (use Sync); Color = gate length
    { "Detune",         kModDetune,    0.1f, 1.0f,  0.0f },   // two voices a few cents up (left) and down (right); Color = spread
};
constexpr int kNumMods = (int)(sizeof(kMods) / sizeof(ModModel));

class ModFx
{
public:
    void prepare(double sr)
    {
        sr_ = sr;
        lineL_.prepare((int)(sr * 0.05) + 16); lineR_.prepare((int)(sr * 0.05) + 16);
        xover_.setCoeffs(lowPass(sr, 800.0f, 0.7071f)); xover2_.setCoeffs(lowPass(sr, 800.0f, 0.7071f));
        harmLp_.setCoeffs(lowPass(sr, 650.0f, 0.6f));
        wetLp_.setCoeffs(lowPass(sr, 7000.0f, 0.7f));
        sliceA_ = mpc::dsp::onePoleCoeff(2.0f, sr);
        reset();
    }
    void reset()
    {
        lineL_.reset(); lineR_.reset(); phase_ = 0.0f; fb_ = 0.0f; for (int i = 0; i < 6; ++i) apX_[i] = apY_[i] = 0.0f;
        depthS_ = depth_; xover_.reset(); xover2_.reset(); harmLp_.reset(); wetLp_.reset();
        hornPh_ = drumPh_ = 0.0f; hornRate_ = drumRate_ = 0.8f; model_ = nullptr; photo_ = 0.0f;
        holdPh_ = 1.0f; held_ = 0.0f; crushLp_ = 0.0f; gateS_ = 1.0f; dtPh_[0] = 0.0f; dtPh_[1] = 0.5f;
    }
    // rateHz already resolved (free knob or tempo)
    void set(const ModModel* m, float rateHz, float depth, float color, float mix)
    {
        model_ = m; rate_ = rateHz; depth_ = depth; color_ = color; mix_ = mix;
        inc_ = rateHz / (float)sr_;
    }
    bool stereoOut() const { return model_ != nullptr && (model_->algo == kModWide || model_->algo == kModDimension || model_->algo == kModRotary || model_->algo == kModDetune); }

    void process(float* L, float* R, int n)
    {
        if (model_ == nullptr) return;
        const ModModel& m = *model_;
        const float ms = 0.001f * (float)sr_;
        for (int i = 0; i < n; ++i)
        {
            const float x = L[i];
            phase_ += inc_; if (phase_ >= 1.0f) phase_ -= 1.0f;
            depthS_ += 0.002f * (depth_ - depthS_);
            const float sine = mpc::dsp::fastSin01(phase_);
            const float tri = 4.0f * std::fabs(phase_ - 0.5f) - 1.0f;      // the bucket-brigade chorus's triangle
            switch (m.algo)
            {
                case kModChorus: case kModWide:
                {
                    lineL_.write(x);
                    const float wet = wetLp_.process(lineL_.readLinear((8.0f + 6.0f * depthS_ * (0.5f + 0.5f * tri)) * ms));
                    L[i] = x + mix_ * (wet - 0.3f * color_ * x);
                    if (m.algo == kModWide)
                    {
                        float p2 = phase_ + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;
                        const float tri2 = 4.0f * std::fabs(p2 - 0.5f) - 1.0f;
                        R[i] = x + mix_ * lineL_.readLinear((8.0f + 6.0f * depthS_ * (0.5f + 0.5f * tri2)) * ms);
                    }
                    break;
                }
                case kModDimension:                         // two short voices in opposite phase, panned: width without wobble
                {
                    lineL_.write(x);
                    const float a = lineL_.readLinear((6.0f + 2.0f * depthS_ * sine) * ms), b = lineL_.readLinear((6.0f - 2.0f * depthS_ * sine) * ms);
                    L[i] = x + mix_ * 0.7f * (a - 0.4f * b);
                    R[i] = x + mix_ * 0.7f * (b - 0.4f * a);
                    break;
                }
                case kModFlanger:
                {
                    const float fbAmt = (m.flavour > 0.5f ? 0.92f : 0.6f) * color_;
                    lineL_.write(x + fbAmt * fb_);
                    const float wet = lineL_.readLinear((0.6f + (m.flavour > 0.5f ? 6.0f : 3.5f) * depthS_ * (0.5f + 0.5f * tri)) * ms);
                    fb_ = mpc::dsp::softClip(wet);
                    L[i] = x + mix_ * wet;
                    break;
                }
                case kModPhaser: case kModVibe:
                {
                    float sweep;
                    int stages = 4;
                    if (m.algo == kModVibe)                 // the lamp heats fast and cools slowly: a lopsided pulse
                    {
                        const float lamp = 0.5f + 0.5f * sine;
                        photo_ += (lamp > photo_ ? 0.02f : 0.004f) * (lamp - photo_);
                        sweep = photo_;
                    }
                    else sweep = 0.5f + 0.5f * sine;
                    float v = x + (m.algo == kModPhaser ? (m.flavour > 0.5f ? 0.75f : 0.35f) * color_ * fb_ : 0.0f);
                    for (int k = 0; k < stages; ++k)
                    {
                        // the vibe's four stages are tuned apart (different capacitors); the phaser's stages move together
                        const float base = m.algo == kModVibe ? (k == 0 ? 60.0f : (k == 1 ? 220.0f : (k == 2 ? 600.0f : 1500.0f))) : 300.0f;
                        const float hz = base * std::pow(m.algo == kModVibe ? 6.0f : 10.0f, depthS_ * (sweep - 0.5f) + (m.algo == kModVibe ? 0.0f : 0.5f));
                        const float t = fastTan(kPi * std::min(hz, 0.45f * (float)sr_) / (float)sr_);
                        const float a = (t - 1.0f) / (t + 1.0f);
                        const float y = a * v + apX_[k] - a * apY_[k];
                        apX_[k] = v; apY_[k] = y; v = y;
                    }
                    fb_ = v;
                    // the vibe: Mix sweeps from chorus (half dry) to pure vibrato
                    L[i] = m.algo == kModVibe ? lerp(0.5f * (x + v), v, mix_) : x + mix_ * v;
                    break;
                }
                case kModTrem:
                {
                    const float sh = mpc::dsp::fastTanh(sine * (1.0f + 12.0f * color_)) / mpc::dsp::fastTanh(1.0f + 12.0f * color_);
                    const float g = 1.0f - depthS_ * (0.5f - 0.5f * sh);
                    L[i] = x * (1.0f + mix_ * (g - 1.0f));
                    break;
                }
                case kModHarmTrem:
                {
                    const float lo = harmLp_.process(x), hi = x - lo;
                    const float g = 0.5f * depthS_ * sine;
                    const float y = lo * (1.0f - depthS_ * 0.5f + g) + hi * (1.0f - depthS_ * 0.5f - g) * (1.0f + color_);
                    L[i] = x + mix_ * (y - x);
                    break;
                }
                case kModVibrato:
                {
                    lineL_.write(x);
                    const float wet = lineL_.readLinear((5.0f + 4.0f * depthS_ * (color_ > 0.5f ? tri : sine)) * ms);
                    L[i] = x + mix_ * (wet - x);
                    break;
                }
                case kModRotary:
                {
                    // horn (highs) and drum (lows) spin up to the Rate at their own pace
                    const float target = rate_;
                    hornRate_ += 0.00002f * (target - hornRate_);
                    drumRate_ += 0.000006f * (target * 0.85f - drumRate_);
                    hornPh_ += hornRate_ / (float)sr_; if (hornPh_ >= 1.0f) hornPh_ -= 1.0f;
                    drumPh_ += drumRate_ / (float)sr_; if (drumPh_ >= 1.0f) drumPh_ -= 1.0f;
                    const float lo = xover_.process(x), hi = x - xover2_.process(x);
                    const float hs = mpc::dsp::fastSin01(hornPh_), hc = mpc::dsp::fastSin01(hornPh_ + 0.25f), ds = mpc::dsp::fastSin01(drumPh_);
                    lineL_.write(hi);
                    const float hL = lineL_.readLinear((1.2f + 0.5f * depthS_ * hs) * ms) * (1.0f + 0.45f * depthS_ * hc);
                    const float hR = lineL_.readLinear((1.2f - 0.5f * depthS_ * hs) * ms) * (1.0f - 0.45f * depthS_ * hc);
                    const float dL = lo * (1.0f + 0.25f * depthS_ * ds), dR = lo * (1.0f - 0.25f * depthS_ * ds);
                    L[i] = x + mix_ * ((hL + dL) - x);
                    R[i] = x + mix_ * ((hR + dR) - x);
                    break;
                }
                case kModRing:
                {
                    // the carrier: a sine that Color squares off (more sidebands, a harsher bell)
                    const float c = mpc::dsp::fastTanh(sine * (1.0f + 10.0f * color_)) / mpc::dsp::fastTanh(1.0f + 10.0f * color_);
                    const float y = x * (1.0f - depthS_ + depthS_ * c);
                    L[i] = x + mix_ * (y - x);
                    break;
                }
                case kModCrush:
                {
                    // sample-and-hold at the Rate's frequency, then fewer bits; Color rounds the steps off
                    holdPh_ += rate_ / (float)sr_;
                    if (holdPh_ >= 1.0f) { holdPh_ -= std::floor(holdPh_); held_ = x; }
                    const float steps = std::exp2(16.0f - 14.0f * depthS_);      // 16 bits .. 2 bits
                    float y = std::round(held_ * steps) / steps;
                    crushLp_ += (1.0f - 0.97f * color_) * (y - crushLp_);
                    L[i] = x + mix_ * (crushLp_ - x);
                    break;
                }
                case kModSlicer:
                {
                    // on for the first part of each cycle (Color: 15 % .. 85 %), edges softened over ~2 ms
                    const float on = phase_ < (0.15f + 0.7f * color_) ? 1.0f : 1.0f - depthS_;
                    gateS_ += sliceA_ * (on - gateS_);
                    L[i] = x + mix_ * (x * gateS_ - x);
                    break;
                }
                case kModDetune:
                {
                    // two pitch shifters (a sweeping delay read by two taps half a cycle apart, crossfaded):
                    // the left voice up, the right voice down, by up to 25 cents
                    lineL_.write(x);
                    const float cents = 2.0f + 23.0f * depthS_;
                    const float win = 0.025f * (float)sr_;                       // 25 ms window
                    const float ratio = std::exp2(cents / 1200.0f) - 1.0f;      // how fast the delay must shrink
                    const float base = (1.0f + 10.0f * color_) * ms;            // Color: a pre-delay that spreads the voices
                    float out[2];
                    for (int v = 0; v < 2; ++v)
                    {
                        dtPh_[v] += (v == 0 ? ratio : -ratio) * (1.0f / 0.025f) / (float)sr_;
                        dtPh_[v] -= std::floor(dtPh_[v]);
                        float p0 = dtPh_[v], p1 = dtPh_[v] + 0.5f; if (p1 >= 1.0f) p1 -= 1.0f;
                        // up: the delay shrinks (read 1 - phase); down: it grows
                        const float d0 = base + win * (v == 0 ? 1.0f - p0 : p0), d1 = base + win * (v == 0 ? 1.0f - p1 : p1);
                        float w0 = mpc::dsp::fastSin01(0.5f * p0), w1 = mpc::dsp::fastSin01(0.5f * p1);   // sin(pi p): 0 at the jumps
                        w0 *= w0; w1 *= w1;                                       // sin^2 + cos^2 = 1: a steady level
                        out[v] = lineL_.readLinear(d0) * w0 + lineL_.readLinear(d1) * w1;
                    }
                    L[i] = x + mix_ * (out[0] - 0.3f * x);
                    R[i] = x + mix_ * (out[1] - 0.3f * x);
                    break;
                }
            }
        }
    }
private:
    static inline float fastTan(float x) { const float x2 = x * x; return x * (1.0f + x2 * (0.3333333f + x2 * 0.1333333f)) ; }   // x < 1.2: enough for a sweep
    double sr_ = 44100.0; const ModModel* model_ = nullptr;
    mpc::dsp::DelayLine lineL_, lineR_;
    mpc::dsp::Biquad xover_, xover2_, harmLp_, wetLp_;
    float phase_ = 0.0f, inc_ = 0.0f, rate_ = 1.0f, depth_ = 0.5f, depthS_ = 0.5f, color_ = 0.0f, mix_ = 0.5f, fb_ = 0.0f, apX_[6] = {}, apY_[6] = {};
    float hornPh_ = 0.0f, drumPh_ = 0.0f, hornRate_ = 0.8f, drumRate_ = 0.8f, photo_ = 0.0f;
    float holdPh_ = 1.0f, held_ = 0.0f, crushLp_ = 0.0f, gateS_ = 1.0f, sliceA_ = 0.01f, dtPh_[2] = { 0.0f, 0.5f };
};

// =============================================================================================
// Delays. Knobs: Time (or the note value when Sync is on), Feedback, Tone, Mix, Mod (wow, flutter,
// chorus on the repeats), Sync.
// =============================================================================================
enum EchoAlgo { kEchoDigital = 0, kEchoAnalog, kEchoTape, kEchoSpace, kEchoPingPong, kEchoReverse, kEchoLofi, kEchoMod };
struct EchoModel { const char* name; EchoAlgo algo; };
const EchoModel kEchoes[] = {
    { "Digital",     kEchoDigital },
    { "Analog",      kEchoAnalog },
    { "Tape Echo",   kEchoTape },
    { "Tri-Head Echo",  kEchoSpace },     // three playback heads
    { "Ping Pong",   kEchoPingPong },
    { "Reverse",     kEchoReverse },
    { "Lo-Fi",       kEchoLofi },
    { "Mod Delay",   kEchoMod },
};
constexpr int kNumEchoes = (int)(sizeof(kEchoes) / sizeof(EchoModel));
constexpr float kEchoMaxSec = 2.0f;

class EchoFx
{
public:
    void prepare(double sr)
    {
        sr_ = sr;
        const int max = (int)(sr * (kEchoMaxSec * 1.05)) + 64;
        line_.prepare(max); lineB_.prepare(max);
        time_.setTime(150.0f, sr);
        loCut_.setCoeffs(highPass(sr, 120.0f, 0.6f));
        reset();
    }
    void reset()
    {
        line_.reset(); lineB_.reset(); lp_.reset(); lp2_.reset(); lpB_.reset(); loCut_.reset(); bp_.reset();
        time_.snap(time_.target()); wow_ = flutter_ = mph_ = 0.0f; revPos_ = 0; held_ = 0.0f; holdCount_ = 0; model_ = nullptr;
    }
    void set(const EchoModel* m, float seconds, float feedback, float tone, float mix, float mod)
    {
        if (m != model_ || tone != tone_)
        {
            const float hz = expMap(tone, 800.0f, 14000.0f);
            const float k = m->algo == kEchoAnalog ? 0.45f : (m->algo == kEchoTape || m->algo == kEchoSpace ? 0.65f : 1.0f);
            lp_.setCutoff(std::min(hz * k, 0.45f * (float)sr_), sr_); lp2_.setCutoff(std::min(hz * k * 1.3f, 0.45f * (float)sr_), sr_);
            lpB_.setCutoff(std::min(hz, 0.45f * (float)sr_), sr_);
            bp_.setCoeffs(mpc::dsp::BiquadCoeffs::bandpass(sr_, 1200.0f, 0.5f));
            tone_ = tone;
        }
        model_ = m;
        time_.setTarget(clampf(seconds * (float)sr_, 16.0f, (float)line_.maxDelay() - 64.0f));
        fb_ = 0.98f * feedback; mix_ = mix; mod_ = mod;
    }
    bool stereoOut() const { return model_ != nullptr && model_->algo == kEchoPingPong; }

    void process(float* L, float* R, int n)
    {
        if (model_ == nullptr) return;
        const EchoAlgo a = model_->algo;
        const float wowInc = 0.5f / (float)sr_, flutterInc = 6.0f / (float)sr_, mInc = 0.9f / (float)sr_;
        for (int i = 0; i < n; ++i)
        {
            const float x = L[i];
            float d = time_.process();
            if (a == kEchoTape || a == kEchoSpace || a == kEchoAnalog)
            {
                wow_ += wowInc; if (wow_ >= 1.0f) wow_ -= 1.0f;
                flutter_ += flutterInc; if (flutter_ >= 1.0f) flutter_ -= 1.0f;
                const float w = a == kEchoAnalog ? 0.3f : 1.0f;
                d *= 1.0f + mod_ * w * (0.006f * mpc::dsp::fastSin01(wow_) + 0.0012f * mpc::dsp::fastSin01(flutter_));
            }
            else if (a == kEchoMod)
            {
                mph_ += mInc; if (mph_ >= 1.0f) mph_ -= 1.0f;
                d += mod_ * 0.004f * (float)sr_ * mpc::dsp::fastSin01(mph_);
            }
            float wet;
            switch (a)
            {
                case kEchoPingPong:
                {
                    wet = lp_.process(line_.readLinear(d));
                    const float wetB = lpB_.process(lineB_.readLinear(d));
                    line_.write(x + wetB * fb_);
                    lineB_.write(wet);
                    L[i] = x + mix_ * wet; R[i] = x + mix_ * wetB;
                    continue;
                }
                case kEchoSpace:                            // heads at 1/3, 2/3 and the full time; Mod also moves the head mix
                {
                    const float h1 = line_.readLinear(d * 0.3333f), h2 = line_.readLinear(d * 0.6667f), h3 = line_.readLinear(d);
                    wet = lp_.process(0.45f * h1 + 0.35f * h2 + 0.6f * h3);
                    line_.write(x + mpc::dsp::fastTanh(1.3f * loCut_.process(wet) * fb_ * 0.8f) * 0.77f);
                    L[i] = x + mix_ * wet;
                    continue;
                }
                case kEchoReverse:                          // play each chunk of the past backwards, with a triangle fade
                {
                    const int len = std::max(64, std::min((int)d, line_.maxDelay() / 2 - 4));
                    if (++revPos_ >= len) revPos_ = 0;
                    const float fade = 1.0f - std::fabs(2.0f * (float)revPos_ / (float)len - 1.0f);
                    const float back = line_.readLinear((float)(2 * revPos_ + 1)) * fade;
                    wet = lp_.process(back);
                    line_.write(x + fb_ * 0.7f * wet);
                    L[i] = x + mix_ * 1.4f * wet;
                    continue;
                }
                default: break;
            }
            wet = lp_.process(line_.readLinear(d));
            float back = wet * fb_;
            if (a == kEchoAnalog) { wet = lp2_.process(wet); back = mpc::dsp::softClip(wet * fb_); }
            else if (a == kEchoTape) { wet = loCut_.process(wet); back = mpc::dsp::fastTanh(1.5f * wet * fb_) * (1.0f / 1.5f); }
            else if (a == kEchoLofi)                        // narrow band, 8-bit steps, half the sample rate
            {
                if (++holdCount_ >= 2) { holdCount_ = 0; held_ = std::round(bp_.process(wet) * 2.5f * 48.0f) / 48.0f; }
                wet = held_;
                back = wet * fb_;
            }
            line_.write(x + back);
            L[i] = x + mix_ * wet;
        }
    }
private:
    double sr_ = 44100.0; const EchoModel* model_ = nullptr;
    float fb_ = 0.3f, mix_ = 0.25f, mod_ = 0.0f, tone_ = -1.0f, wow_ = 0.0f, flutter_ = 0.0f, mph_ = 0.0f, held_ = 0.0f;
    int revPos_ = 0, holdCount_ = 0;
    mpc::dsp::DelayLine line_, lineB_;
    mpc::dsp::OnePoleLP lp_, lp2_, lpB_;
    mpc::dsp::Biquad loCut_, bp_;
    mpc::dsp::Smoother time_;
};

// =============================================================================================
// Reverbs: pre-delay, allpass diffusion, an 8-line feedback delay network (Householder mix,
// damping per line, two lines modulated), stereo out. Knobs: Decay, Damp, Mix, PreDelay, Low Cut,
// Mod (line movement; the shimmer's octave; the lo-fi's grit).
// =============================================================================================
enum VerbAlgo { kVerbRoom = 0, kVerbHall, kVerbCathedral, kVerbPlate, kVerbSpring, kVerbShimmer, kVerbLofi, kVerbCloud };
struct VerbModel { const char* name; VerbAlgo algo; float scale, decayMul, dampMul, diffusion; };
const VerbModel kVerbs[] = {
    { "Room",       kVerbRoom,      0.55f, 0.5f, 1.0f,  0.55f },
    { "Hall",       kVerbHall,      1.4f,  1.2f, 1.0f,  0.6f },
    { "Cathedral",  kVerbCathedral, 2.0f,  2.0f, 0.8f,  0.65f },
    { "Plate",      kVerbPlate,     0.85f, 1.0f, 0.45f, 0.72f },
    { "Spring",     kVerbSpring,    0.42f, 0.6f, 0.8f,  0.5f },
    { "Shimmer",    kVerbShimmer,   1.6f,  1.6f, 0.6f,  0.65f },
    { "Lo-Fi",      kVerbLofi,      0.9f,  0.9f, 1.0f,  0.6f },
    { "Cloud",      kVerbCloud,     2.2f,  2.4f, 0.7f,  0.7f },
};
constexpr int kNumVerbs = (int)(sizeof(kVerbs) / sizeof(VerbModel));

class VerbFx
{
public:
    static constexpr int kLines = 8, kChirp = 12;
    void prepare(double sr)
    {
        sr_ = sr;
        for (int i = 0; i < kLines; ++i) line_[i].prepare((int)std::lround(kBase[i] * 2.35 * sr / 44100.0) + 64);
        apLen_[0] = std::max(4, (int)std::lround(142 * sr / 44100.0)); apLen_[1] = std::max(4, (int)std::lround(379 * sr / 44100.0));
        ap_[0].prepare(apLen_[0] + 4); ap_[1].prepare(apLen_[1] + 4);
        pre_.prepare((int)(sr * 0.21) + 8);
        shim_.prepare((int)(sr * 0.1) + 8);
        model_ = nullptr;
        reset();
    }
    void reset()
    {
        for (int i = 0; i < kLines; ++i) { line_[i].reset(); damp_[i] = 0.0f; }
        ap_[0].reset(); ap_[1].reset(); pre_.reset(); shim_.reset();
        for (int i = 0; i < kChirp; ++i) chirpX_[i] = chirpY_[i] = 0.0f;
        loL_.reset(); loR_.reset(); hiL_.reset(); hiR_.reset(); shimFb_ = 0.0f; shimPh_ = 0.0f; modPh_ = 0.0f; crushL_ = crushR_ = 0.0f; crushN_ = 0;
        model_ = nullptr;
    }
    void set(const VerbModel* m, float decaySec, float damp01, float mix, float preMs, float lowCutHz, float mod)
    {
        if (m != model_)
        {
            model_ = m;
            for (int i = 0; i < kLines; ++i) len_[i] = std::max(8, std::min((int)std::lround(kBase[i] * m->scale * sr_ / 44100.0), line_[i].maxDelay() - 40));
            const float hi = m->algo == kVerbSpring ? 4200.0f : (m->algo == kVerbLofi ? 3000.0f : 16000.0f);
            hiL_.setCutoff(std::min(hi, 0.45f * (float)sr_), sr_); hiR_.setCutoff(std::min(hi, 0.45f * (float)sr_), sr_);
            lowCut_ = -1.0f;
        }
        if (lowCutHz != lowCut_)
        {
            lowCut_ = lowCutHz;
            const float lc = std::max(lowCutHz, m->algo == kVerbSpring ? 180.0f : (m->algo == kVerbLofi ? 300.0f : 20.0f));
            loL_.setCutoff(lc, sr_); loR_.setCutoff(lc, sr_);
        }
        const float t60 = std::max(0.1f, decaySec * m->decayMul);
        for (int i = 0; i < kLines; ++i) g_[i] = std::pow(10.0f, -3.0f * (float)len_[i] / ((float)sr_ * t60));
        dampCoef_ = 1.0f - 0.85f * damp01 * m->dampMul;
        apGain_ = m->diffusion; mix_ = mix; mod_ = mod;
        preSamples_ = std::max(1, std::min((int)(preMs * 0.001f * (float)sr_), pre_.maxDelay() - 1));
    }
    void process(const float* in, float* outL, float* outR, int n)
    {
        if (model_ == nullptr) return;
        const VerbAlgo a = model_->algo;
        const float modDepth = (a == kVerbCloud ? 24.0f : (a == kVerbShimmer || a == kVerbHall || a == kVerbCathedral ? 8.0f : 3.0f)) * (a == kVerbShimmer ? 1.0f : mod_) * (float)(sr_ / 44100.0);
        const float modInc = (a == kVerbCloud ? 0.35f : 0.8f) / (float)sr_;
        const int shimLen = (int)(0.08 * sr_);
        for (int i = 0; i < n; ++i)
        {
            const float dry = in[i];
            pre_.write(dry);
            float v = pre_.readInt(preSamples_);
            if (a == kVerbShimmer) v += mod_ * 0.6f * shimFb_;
            if (a == kVerbSpring)
                for (int k = 0; k < kChirp; ++k) { const float y = -0.62f * v + chirpX_[k] + 0.62f * chirpY_[k]; chirpX_[k] = v; chirpY_[k] = y; v = y; }
            for (int k = 0; k < 2; ++k)
            {
                const float d = ap_[k].readInt(apLen_[k]);
                const float w = v + apGain_ * d;
                ap_[k].write(w);
                v = d - apGain_ * w;
            }
            modPh_ += modInc; if (modPh_ >= 1.0f) modPh_ -= 1.0f;
            const float mA = modDepth * (1.0f + mpc::dsp::fastSin01(modPh_)), mB = modDepth * (1.0f + mpc::dsp::fastSin01(modPh_ + 0.37f));
            float o[kLines], sum = 0.0f;
            for (int k = 0; k < kLines; ++k)
            {
                const float r = k == 2 ? line_[k].readLinear((float)len_[k] + mA) : (k == 5 ? line_[k].readLinear((float)len_[k] + mB) : line_[k].readInt(len_[k]));
                damp_[k] += dampCoef_ * (r - damp_[k]);
                o[k] = damp_[k] * g_[k]; sum += o[k];
            }
            sum *= 2.0f / kLines;
            float l = 0.0f, r = 0.0f;
            for (int k = 0; k < kLines; ++k)
            {
                line_[k].write(mpc::dsp::flushDenormal(o[k] - sum + ((k & 1) ? -v : v)));
                if (k & 1) r += o[k]; else l += o[k];
            }
            l = hiL_.process(l); r = hiR_.process(r);
            l = l - lowpassState(l, true); r = r - lowpassState(r, false);
            if (a == kVerbShimmer)                          // an octave up from the tail, fed back in: two read heads sweeping a short line twice as fast
            {
                const float m = 0.5f * (l + r);
                shim_.write(m);
                shimPh_ += 1.0f; if (shimPh_ >= (float)shimLen) shimPh_ -= (float)shimLen;
                const float p1 = shimPh_, p2 = shimPh_ + 0.5f * shimLen >= shimLen ? shimPh_ - 0.5f * shimLen : shimPh_ + 0.5f * shimLen;
                const float w1 = 1.0f - std::fabs(2.0f * p1 / shimLen - 1.0f), w2 = 1.0f - w1;
                shimFb_ = w1 * shim_.readLinear((float)shimLen - p1 + 1.0f) + w2 * shim_.readLinear((float)shimLen - p2 + 1.0f);
            }
            if (a == kVerbLofi)
            {
                if (++crushN_ >= 3) { crushN_ = 0; const float q = 16.0f + 100.0f * (1.0f - mod_); crushL_ = std::round(l * q) / q; crushR_ = std::round(r * q) / q; }
                l = crushL_; r = crushR_;
            }
            outL[i] = dry + mix_ * 0.4f * l;
            outR[i] = dry + mix_ * 0.4f * r;
        }
    }
private:
    // the Low Cut: one-pole high-pass on the wet signal (written as "minus its low-pass")
    inline float lowpassState(float x, bool left) { return left ? loL_.process(x) : loR_.process(x); }
    static constexpr int kBase[kLines] = { 1117, 1361, 1559, 1789, 2011, 2269, 2503, 2741 };
    double sr_ = 44100.0; const VerbModel* model_ = nullptr;
    mpc::dsp::DelayLine line_[kLines], ap_[2], pre_, shim_;
    mpc::dsp::OnePoleLP loL_, loR_, hiL_, hiR_;
    int len_[kLines] = {}, apLen_[2] = {}, preSamples_ = 1, crushN_ = 0;
    float g_[kLines] = {}, damp_[kLines] = {}, chirpX_[kChirp] = {}, chirpY_[kChirp] = {}, dampCoef_ = 0.5f, apGain_ = 0.6f, mix_ = 0.2f, mod_ = 0.0f, lowCut_ = -1.0f;
    float shimFb_ = 0.0f, shimPh_ = 0.0f, modPh_ = 0.0f, crushL_ = 0.0f, crushR_ = 0.0f;
};

} // namespace fx

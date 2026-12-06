// More circuit models from BYOD by Chowdhury DSP (github.com/Chowdhury-DSP/BYOD, src/processors/drive, commit 1cf22b6),
// GPL-3.0, gathered into one header for Monolith 1.4:
//   - BigMuffClippingStage.cpp + the driver logic of BigMuffDrive.cpp (Big Muff Pi: transistor stage with diodes, Newton-Raphson)
//   - centaur/ PreAmpStage.h, AmpStage.h, ClippingStage.h, FeedForward2.h, SummingAmp.h, GainStageProc.cpp (Klon Centaur gain stage)
//   - king_of_tone/ KingOfToneOverdrive.h, KingOfToneClipper.h and the coefficient code of KingOfToneDrive.cpp (Analogman King of Tone)
// Monolith changes (the circuits, component values and equations are BYOD's):
//   - JUCE / chowdsp_utils containers, smoothers and filters replaced by the small plain-C++ pieces below (IirN, bilinear, one-pole
//     filters with the same pre-warping), parameter smoothing done per sample by the caller instead of per block buffers;
//   - one channel per object, one sample at a time (the caller oversamples), the "high quality" switches fixed to normal quality;
//   - the Centaur's neural mode, input buffer and output (treble / level) stage, and the King of Tone's "boost" and "both" modes are
//     not included (Monolith's own tone network and level follow these stages).
#pragma once

#include <cmath>
#include <utility>

#include "byod_compat.h"

namespace byod {

using namespace chowdsp::wdft;

// ---- small filter helpers (stand-ins for chowdsp::IIRFilter and ConformalMaps) ----

// direct form II transposed, order N; coefficients b[0..N], a[0..N] with a[0] = 1
template <int N>
struct IirN
{
    float b[N + 1] {}, a[N + 1] {}, z[N + 1] {};
    void reset() { for (auto& v : z) v = 0.0f; }
    inline float process(float x) noexcept
    {
        const float y = z[1] + x * b[0];
        for (int i = 1; i < N; ++i) z[i] = z[i + 1] + x * b[i] - y * a[i];
        z[N] = x * b[N] - y * a[N];
        return y;
    }
};

// Bilinear transform of an analog transfer function given highest power of s first (chowdsp's convention):
// s = K (1 - z^-1) / (1 + z^-1). Results are normalised to a[0] = 1.
template <int N>
inline void bilinear(float* bz, float* az, const float* bs, const float* as, float K)
{
    double B[N + 1] {}, A[N + 1] {};
    for (int k = 0; k <= N; ++k)                 // term with s^(N-k): K^(N-k) (1 - z)^(N-k) (1 + z)^k
    {
        double poly[N + 1] {};
        poly[0] = 1.0;
        int len = 1;
        for (int i = 0; i < N - k; ++i) { for (int j = len; j > 0; --j) poly[j] -= poly[j - 1]; ++len; }
        for (int i = 0; i < k; ++i) { for (int j = len; j > 0; --j) poly[j] += poly[j - 1]; ++len; }
        const double kp = std::pow((double)K, (double)(N - k));
        for (int j = 0; j <= N; ++j) { B[j] += bs[k] * kp * poly[j]; A[j] += as[k] * kp * poly[j]; }
    }
    for (int j = 0; j <= N; ++j) { bz[j] = (float)(B[j] / A[0]); az[j] = (float)(A[j] / A[0]); }
}

inline float computeKValue(float fc, float fs) { const float wc = 6.2831853f * fc; return wc / std::tan(wc / (2.0f * fs)); }

// imaginary part of the poles of a s^2 + b s + c, or 0 when they are real (chowdsp::ConformalMaps::calcPoleFreq)
inline float calcPoleFreq(float a, float b, float c)
{
    const float radicand = b * b - 4.0f * a * c;
    return radicand >= 0.0f ? 0.0f : std::sqrt(-radicand) / (2.0f * a);
}

struct FirstOrderLPF : IirN<1>
{
    void calcCoefs(float fc, float fs) { const float wc = 6.2831853f * fc; const float bs[] = { 0.0f, 1.0f }, as[] = { 1.0f / wc, 1.0f }; bilinear<1>(b, a, bs, as, computeKValue(fc, fs)); }
};
struct FirstOrderHPF : IirN<1>
{
    void calcCoefs(float fc, float fs) { const float wc = 6.2831853f * fc; const float bs[] = { 1.0f / wc, 0.0f }, as[] = { 1.0f / wc, 1.0f }; bilinear<1>(b, a, bs, as, computeKValue(fc, fs)); }
};

// =====================================================================================================
// Big Muff Pi: one clipping stage (BigMuffClippingStage.cpp)
// =====================================================================================================
namespace BigMuffMath
{
constexpr float C5 = 100.0e-9f;
constexpr float R19 = 10.0e3f;
constexpr float R20 = 100.0e3f;
constexpr float C12 = 470.0e-12f;
constexpr float G17 = 1.0f / 470.0e3f;
constexpr float Vt = 25.85e-3f;
constexpr float twoIs = 2.0f * 2.52e-9f;
constexpr float twoIs_over_Vt = twoIs / Vt;
constexpr float A = -10000.0f / 150.0f;    // BJT common-emitter amp gain
constexpr float VbiasA = 0.7f;             // bias point after input filter

inline std::pair<float, float> sinh_cosh(float x) noexcept
{
    auto B = std::exp(x);
    auto Br = 0.5f / B;
    B *= 0.5f;
    return { B - Br, B + Br };
}

template <int numIters>
inline float newton_raphson(float x, float y, float C_12_state, float G_C_12) noexcept
{
    for (int k = 0; k < numIters; ++k)
    {
        auto v_drop = y - VbiasA;
        // Monolith: the diode exponent is bounded so a huge step cannot overflow exp()
        const auto sc = sinh_cosh(std::fmax(-30.0f, std::fmin(30.0f, v_drop / Vt)));
        auto i_diodes = twoIs * sc.first;
        auto di_diodes = twoIs_over_Vt * sc.second;
        auto i_R17 = v_drop * G17;
        auto i_C12 = v_drop * G_C_12 - C_12_state;
        auto F_y = A * (x + R20 * (i_diodes + i_R17 + i_C12)) - y;
        auto dF_y = A * (R20 * (di_diodes + G17 + G_C_12)) - 1.0f;
        y -= F_y / dF_y;
    }
    return y;
}
} // namespace BigMuffMath

struct BigMuffClippingStage
{
    void prepare(float fs)
    {
        using namespace BigMuffMath;
        const float b_s[] = { C5 * R20, 0.0f };
        const float a_s[] = { C5 * (R19 + R20), 1.0f };
        bilinear<1>(inputFilter.b, inputFilter.a, b_s, a_s, 2.0f * fs);
        G_C_12 = 2.0f * C12 * fs;              // the Smoothing control at 0
        reset();
    }
    void reset() { inputFilter.reset(); y_1 = 0.0f; C_12_1 = 0.0f; }
    inline float process(float x) noexcept
    {
        const auto u_n = inputFilter.process(x);
        const float y_k = BigMuffMath::newton_raphson<2>(u_n, y_1, C_12_1, G_C_12);   // Monolith: 2 iterations (at 2x the result equals 4 to -130 dB)
        C_12_1 = 2.0f * (y_k - BigMuffMath::VbiasA) * G_C_12 - C_12_1;
        y_1 = y_k;
        return y_k;
    }
    IirN<1> inputFilter;
    float G_C_12 = 0.0f, y_1 = 0.0f, C_12_1 = 0.0f;
};

// The drive (BigMuffDrive.cpp, two stages): input low-pass ("Harmonics"), "Sustain" gain, the stages, DC blocker,
// +13 dB make-up. Sustain 0.4..2 (linear gain), Harmonics as a cut-off in Hz.
struct BigMuff
{
    void prepare(float fs) { fs_ = fs; for (auto& s : stages) s.prepare(fs); dc.calcCoefs(16.0f, fs); lpf.calcCoefs(cutoff, fs); reset(); settle(); }
    void reset() { for (auto& s : stages) s.reset(); dc.reset(); lpf.reset(); }
    void settle() { for (int i = 0; i < 10000; ++i) process(0.0f); }    // BYOD's pre-buffering: the bias points (not on the audio thread)
    void setCutoff(float hz) { if (hz != cutoff) { cutoff = hz; lpf.calcCoefs(hz, fs_); } }
    inline float process(float x) noexcept
    {
        float v = lpf.process(x) * sustain;
        v = stages[1].process(stages[0].process(v));
        return dc.process(v) * 4.4668359f;     // +13 dB; two stages: no polarity flip
    }
    BigMuffClippingStage stages[2];
    FirstOrderLPF lpf;
    FirstOrderHPF dc;
    float fs_ = 88200.0f, cutoff = 3000.0f, sustain = 1.0f;
};

// =====================================================================================================
// Klon Centaur gain stage (centaur/*.h, GainStageProc.cpp)
// =====================================================================================================
struct CentaurPreAmpWDF
{
    void prepare(float sample_rate) { C5.prepare(sample_rate); C3.prepare(sample_rate); C16.prepare(sample_rate); Vbias.setVoltage(0.0f); Vbias2.setVoltage(0.0f); }
    void setGain(float g) { Vbias.setResistanceValue(std::fmax(100.0e3f * g, 1.0f)); }
    inline float process(float sample, float& ff1) noexcept
    {
        Vin.setVoltage(sample);
        Vin.incident(I1.reflected());
        const float y = voltage<float>(Vbias) + voltage<float>(R6);
        I1.incident(Vin.reflected());
        ff1 = current<float>(Vbias2);
        return y;
    }
    ResistorT<float> R6 { 10.0e3f };
    CapacitorT<float> C5 { 68.0e-9f };
    WDFParallelT<float, decltype(R6), decltype(C5)> P1 { R6, C5 };
    ResistiveVoltageSourceT<float> Vbias;
    WDFSeriesT<float, decltype(P1), decltype(Vbias)> S1 { P1, Vbias };
    ResistiveVoltageSourceT<float> Vbias2 { 15.0e3f };
    CapacitorT<float> C16 { 1.0e-6f };
    WDFParallelT<float, decltype(Vbias2), decltype(C16)> P2 { Vbias2, C16 };
    ResistorT<float> R7 { 1.5e3f };
    WDFSeriesT<float, decltype(P2), decltype(R7)> S2 { P2, R7 };
    WDFParallelT<float, decltype(S1), decltype(S2)> P3 { S1, S2 };
    CapacitorT<float> C3 { 0.1e-6f };
    WDFSeriesT<float, decltype(P3), decltype(C3)> S3 { P3, C3 };
    PolarityInverterT<float, decltype(S3)> I1 { S3 };
    IdealVoltageSourceT<float, decltype(I1)> Vin { I1 };
};

struct CentaurAmpStage : IirN<2>
{
    float R10 = 2.0e3f, R11 = 15.0e3f, R12 = 422.0e3f, C7 = 82e-9f, C8 = 390e-12f, fs = 88200.0f;
    void setGain(float gain)
    {
        const float curR10b = (1.0f - gain) * 100000.0f + R10;
        float as[3], bs[3];
        as[0] = C7 * C8 * curR10b * R11 * R12;
        as[1] = C7 * curR10b * R11 + C8 * R12 * (curR10b + R11);
        as[2] = curR10b + R11;
        bs[0] = as[0];
        bs[1] = C7 * R11 * R12 + as[1];
        bs[2] = R12 + as[2];
        const float wc = calcPoleFreq(as[0], as[1], as[2]);
        const auto K = wc == 0.0f ? 2.0f * fs : wc / std::tan(wc / (2.0f * fs));
        bilinear<2>(b, a, bs, as, K);
    }
};

struct CentaurClippingWDF
{
    void prepare(float sample_rate) { C9.prepare(sample_rate); C10.prepare(sample_rate); Vbias.setVoltage(0.0f); }
    inline float process(float sample) noexcept
    {
        Vin.setVoltage(sample);
        D23.incident(P1.reflected());
        P1.incident(D23.reflected());
        return current<float>(C10);
    }
    ResistiveVoltageSourceT<float> Vin;
    CapacitorT<float> C9 { 1.0e-6f };
    ResistorT<float> R13 { 1000.0f };
    CapacitorT<float> C10 { 1.0e-6f };
    ResistiveVoltageSourceT<float> Vbias { 47000.0f };
    PolarityInverterT<float, decltype(Vin)> I1 { Vin };
    WDFSeriesT<float, decltype(I1), decltype(C9)> S1 { I1, C9 };
    WDFSeriesT<float, decltype(S1), decltype(R13)> S2 { S1, R13 };
    WDFSeriesT<float, decltype(C10), decltype(Vbias)> S3 { C10, Vbias };
    WDFParallelT<float, decltype(S2), decltype(S3)> P1 { S2, S3 };
    DiodePairT<float, decltype(P1)> D23 { P1, 15e-6f, 0.02585f };
};

struct CentaurFeedForward2WDF
{
    void prepare(float sample_rate) { R5_C4.prepare(sample_rate); R9_C6.prepare(sample_rate); R15_C11.prepare(sample_rate); R18_C12.prepare(sample_rate); }
    void setGain(float g)
    {
        const float top = g * 100.0e3f;
        RVTop.setResistanceValue(std::fmax(top, 1.0f));
        RVBot.setResistanceValue(std::fmax(100.0e3f - top, 1.0f));
    }
    inline float process(float x) noexcept
    {
        Vin.setVoltage(x);
        Vin.incident(I1.reflected());
        I1.incident(Vin.reflected());
        return current<float>(R16);
    }
    ResistorCapacitorSeriesT<float> R18_C12 { 12.0e3f, 27e-9f };
    ResistorT<float> R17 { 27.0e3f };
    WDFParallelT<float, decltype(R18_C12), decltype(R17)> P1 { R18_C12, R17 };
    ResistorCapacitorSeriesT<float> R15_C11 { 22.0e3f, 2.2e-9f };
    ResistorT<float> R16 { 47.0e3f };
    WDFSeriesT<float, decltype(R15_C11), decltype(R16)> S3 { R15_C11, R16 };
    WDFParallelT<float, decltype(S3), decltype(P1)> P2 { S3, P1 };
    ResistorT<float> RVTop { 50.0e3f };
    ResistorT<float> RVBot { 50.0e3f };
    WDFParallelT<float, decltype(P2), decltype(RVBot)> P3 { P2, RVBot };
    WDFSeriesT<float, decltype(P3), decltype(RVTop)> S4 { P3, RVTop };
    ResistorCapacitorSeriesT<float> R9_C6 { 1.0e3f, 390.0e-9f };
    WDFParallelT<float, decltype(S4), decltype(R9_C6)> P4 { S4, R9_C6 };
    ResistorT<float> R8 { 1.5e3f };
    WDFParallelT<float, decltype(P4), decltype(R8)> P5 { P4, R8 };
    ResistiveVoltageSourceT<float> Vbias;
    WDFSeriesT<float, decltype(P5), decltype(Vbias)> S6 { P5, Vbias };
    ResistorCapacitorParallelT<float> R5_C4 { 5.1e3f, 68e-9f };
    WDFSeriesT<float, decltype(R5_C4), decltype(S6)> S7 { R5_C4, S6 };
    PolarityInverterT<float, decltype(S7)> I1 { S7 };
    IdealVoltageSourceT<float, decltype(I1)> Vin { I1 };
};

struct CentaurSummingAmp : IirN<1>
{
    void prepare(float fs)
    {
        const float R20 = 392e3f, C13 = 820e-12f;
        const float bs[] = { 0.0f, R20 }, as[] = { C13 * R20, 1.0f };
        bilinear<1>(b, a, bs, as, 2.0f * fs);
    }
};

// GainStageProcessor::process, one sample; gain 0..1 is the Gain pot. Set the gain with setGain() (per sample while it moves).
struct Centaur
{
    void prepare(float fs)
    {
        preamp.prepare(fs); amp.fs = fs; clip.prepare(fs); ff2.prepare(fs); summing.prepare(fs);
        setGain(gain); reset(); settle();
    }
    void reset() { amp.reset(); summing.reset(); }
    void settle() { for (int i = 0; i < 10000; ++i) process(0.0f); }
    void setGain(float g) { gain = g; preamp.setGain(g); amp.setGain(g); ff2.setGain(g); }
    inline float process(float x) noexcept
    {
        x = std::fmax(-4.5f, std::fmin(4.5f, x));              // Centaur::processAudio's clip after the input buffer
        float ff1 = 0.0f;
        float v = preamp.process(x, ff1);
        v = amp.process(v);
        v = std::fmax(-4.5f, std::fmin(4.5f, v));
        v = clip.process(v);
        const float f2 = ff2.process(x);
        v = summing.process(v + ff1 + f2);
        return std::fmax(-13.1f, std::fmin(11.7f, v));
    }
    CentaurPreAmpWDF preamp;
    CentaurAmpStage amp;
    CentaurClippingWDF clip;
    CentaurFeedForward2WDF ff2;
    CentaurSummingAmp summing;
    float gain = 0.5f;
};

// =====================================================================================================
// King of Tone, "Overdrive" mode (king_of_tone/*)
// =====================================================================================================
struct KingOfToneOverdriveWDF
{
    void prepare(float sampleRate) { R9_C7_Vin.prepare(sampleRate); Vbias.setVoltage(4.5f); }
    inline float process(float x) noexcept
    {
        R9_C7_Vin.setVoltage(x);
        dp.incident(S2.reflected());
        S2.incident(dp.reflected());
        return voltage<float>(RL);
    }
    ResistiveCapacitiveVoltageSourceT<float> R9_C7_Vin { 10.0e3f, 0.1e-6f };
    ResistiveVoltageSourceT<float> Vbias { 1.0e6f };
    ResistorT<float> RL { 1.0e9f };
    struct ImpedanceCalc
    {
        template <typename RType>
        static float calcImpedance(RType& R)
        {
            constexpr float Ag = 100.0f;   // op-amp gain
            constexpr float Ri = 1.0e6f;   // op-amp input impedance
            constexpr float Ro = 1.0f;     // op-amp output impedance
            const auto [Ra, Rb, Rc] = R.getPortImpedances();
            // scattering matrix from BYOD (derived with R-Solver, github.com/jatinchowdhury18/R-Solver)
            R.setSMatrixData ({ { -((Ag + 1) * Ra * Ra * Rc * Ri + Ra * Ra * Rb * Rc - (Ra * Ra * Rb - Rc * Ri * Ri + (Ra * Ra - Rb * Rb) * Rc + (Ra * Ra - 2 * Rb * Rc) * Ri) * Ro) / ((Ag + 1) * Ra * Rc * Ri * Ri + ((Ag + 1) * Ra * Ra + (Ag + 2) * Ra * Rb) * Rc * Ri + (Ra * Ra * Rb + Ra * Rb * Rb) * Rc - (Ra * Ra * Rb + Ra * Rb * Rb + (Ra + Rc) * Ri * Ri + (Ra * Ra + 2 * Ra * Rb + Rb * Rb) * Rc + (Ra * Ra + 2 * Ra * Rb + 2 * (Ra + Rb) * Rc) * Ri) * Ro), (Ag * Ra * Rc * Ri * Ri + Ra * Ra * Rb * Rc + ((2 * Ag + 1) * Ra * Ra + Ag * Ra * Rb) * Rc * Ri - (Ra * Ra * Rb + 2 * (Ra * Ra + Ra * Rb) * Rc + (Ra * Ra + 2 * Ra * Rc) * Ri) * Ro) / ((Ag + 1) * Ra * Rc * Ri * Ri + ((Ag + 1) * Ra * Ra + (Ag + 2) * Ra * Rb) * Rc * Ri + (Ra * Ra * Rb + Ra * Rb * Rb) * Rc - (Ra * Ra * Rb + Ra * Rb * Rb + (Ra + Rc) * Ri * Ri + (Ra * Ra + 2 * Ra * Rb + Rb * Rb) * Rc + (Ra * Ra + 2 * Ra * Rb + 2 * (Ra + Rb) * Rc) * Ri) * Ro), -(Ra * Rb + Ra * Ri) * Ro / ((Ag + 1) * Ra * Rc * Ri + Ra * Rb * Rc - (Ra * Rb + (Ra + Rb) * Rc + (Ra + Rc) * Ri) * Ro), -(Ra * Rb * Rc + Ra * Rc * Ri - (Ra * Rb + Ra * Ri) * Ro) / ((Ag + 1) * Ra * Rc * Ri + Ra * Rb * Rc - (Ra * Rb + (Ra + Rb) * Rc + (Ra + Rc) * Ri) * Ro) },
                                { ((Ag + 1) * Ra * Rb * Rc * Ri + Ra * Rb * Rb * Rc - (Ra * Rb * Rb + 2 * (Ra * Rb + Rb * Rb) * Rc + (Ra * Rb + 2 * Rb * Rc) * Ri) * Ro) / ((Ag + 1) * Ra * Rc * Ri * Ri + ((Ag + 1) * Ra * Ra + (Ag + 2) * Ra * Rb) * Rc * Ri + (Ra * Ra * Rb + Ra * Rb * Rb) * Rc - (Ra * Ra * Rb + Ra * Rb * Rb + (Ra + Rc) * Ri * Ri + (Ra * Ra + 2 * Ra * Rb + Rb * Rb) * Rc + (Ra * Ra + 2 * Ra * Rb + 2 * (Ra + Rb) * Rc) * Ri) * Ro), ((Ag + 1) * Ra * Ra * Rc * Ri + (Ag + 1) * Ra * Rc * Ri * Ri - Ra * Rb * Rb * Rc + (Ra * Rb * Rb - (Ra + Rc) * Ri * Ri - (Ra * Ra - Rb * Rb) * Rc - (Ra * Ra + 2 * Ra * Rc) * Ri) * Ro) / ((Ag + 1) * Ra * Rc * Ri * Ri + ((Ag + 1) * Ra * Ra + (Ag + 2) * Ra * Rb) * Rc * Ri + (Ra * Ra * Rb + Ra * Rb * Rb) * Rc - (Ra * Ra * Rb + Ra * Rb * Rb + (Ra + Rc) * Ri * Ri + (Ra * Ra + 2 * Ra * Rb + Rb * Rb) * Rc + (Ra * Ra + 2 * Ra * Rb + 2 * (Ra + Rb) * Rc) * Ri) * Ro), -Ra * Rb * Ro / ((Ag + 1) * Ra * Rc * Ri + Ra * Rb * Rc - (Ra * Rb + (Ra + Rb) * Rc + (Ra + Rc) * Ri) * Ro), -(Ra * Rb * Rc - Ra * Rb * Ro) / ((Ag + 1) * Ra * Rc * Ri + Ra * Rb * Rc - (Ra * Rb + (Ra + Rb) * Rc + (Ra + Rc) * Ri) * Ro) },
                                { -(Ag * Ra * Rb * Rc * Rc * Ri + (Ag * Ag + Ag) * Ra * Rc * Rc * Ri * Ri - ((Ra + 2 * Rb) * Rc * Ri + Rc * Ri * Ri + (Ra * Rb + Rb * Rb) * Rc) * Ro * Ro + ((Ra * Rb + Rb * Rb) * Rc * Rc - (Ag * Ra * Rc + (Ag - 1) * Rc * Rc) * Ri * Ri - (Ag * Ra * Rb * Rc + ((Ag - 1) * Ra + (Ag - 2) * Rb) * Rc * Rc) * Ri) * Ro) / ((Ag + 1) * Ra * Rc * Rc * Ri * Ri + ((Ag + 1) * Ra * Ra + (Ag + 2) * Ra * Rb) * Rc * Rc * Ri + (Ra * Ra * Rb + Ra * Rb * Rb) * Rc * Rc + (Ra * Ra * Rb + Ra * Rb * Rb + (Ra + Rc) * Ri * Ri + (Ra * Ra + 2 * Ra * Rb + Rb * Rb) * Rc + (Ra * Ra + 2 * Ra * Rb + 2 * (Ra + Rb) * Rc) * Ri) * Ro * Ro - ((Ra * Ra + 2 * Ra * Rb + Rb * Rb) * Rc * Rc + ((Ag + 2) * Ra * Rc + Rc * Rc) * Ri * Ri + 2 * (Ra * Ra * Rb + Ra * Rb * Rb) * Rc + (2 * (Ra + Rb) * Rc * Rc + ((Ag + 2) * Ra * Ra + (Ag + 4) * Ra * Rb) * Rc) * Ri) * Ro), ((Ag * Ag + 2 * Ag) * Ra * Rc * Rc * Ri * Ri + (Ag * Ra * Ra + 2 * Ag * Ra * Rb) * Rc * Rc * Ri + (Ra * Rc * Ri + (Ra * Ra + Ra * Rb) * Rc) * Ro * Ro - ((Ra * Ra + Ra * Rb) * Rc * Rc + (2 * Ag * Ra * Rc + Ag * Rc * Rc) * Ri * Ri + (((Ag + 1) * Ra + Ag * Rb) * Rc * Rc + (Ag * Ra * Ra + 2 * Ag * Ra * Rb) * Rc) * Ri) * Ro) / ((Ag + 1) * Ra * Rc * Rc * Ri * Ri + ((Ag + 1) * Ra * Ra + (Ag + 2) * Ra * Rb) * Rc * Rc * Ri + (Ra * Ra * Rb + Ra * Rb * Rb) * Rc * Rc + (Ra * Ra * Rb + Ra * Rb * Rb + (Ra + Rc) * Ri * Ri + (Ra * Ra + 2 * Ra * Rb + Rb * Rb) * Rc + (Ra * Ra + 2 * Ra * Rb + 2 * (Ra + Rb) * Rc) * Ri) * Ro * Ro - ((Ra * Ra + 2 * Ra * Rb + Rb * Rb) * Rc * Rc + ((Ag + 2) * Ra * Rc + Rc * Rc) * Ri * Ri + 2 * (Ra * Ra * Rb + Ra * Rb * Rb) * Rc + (2 * (Ra + Rb) * Rc * Rc + ((Ag + 2) * Ra * Ra + (Ag + 4) * Ra * Rb) * Rc) * Ri) * Ro), -((Ag + 1) * Ra * Rc * Rc * Ri + Ra * Rb * Rc * Rc - (Ra * Rb + Ra * Ri) * Ro * Ro - ((Ra + Rb) * Rc * Rc + Rc * Rc * Ri) * Ro) / ((Ag + 1) * Ra * Rc * Rc * Ri + Ra * Rb * Rc * Rc + (Ra * Rb + (Ra + Rb) * Rc + (Ra + Rc) * Ri) * Ro * Ro - (2 * Ra * Rb * Rc + (Ra + Rb) * Rc * Rc + ((Ag + 2) * Ra * Rc + Rc * Rc) * Ri) * Ro), (Ag * Ra * Rc * Ri - ((Ra + Rb) * Rc + Rc * Ri) * Ro) / ((Ag + 1) * Ra * Rc * Ri + Ra * Rb * Rc - (Ra * Rb + (Ra + Rb) * Rc + (Ra + Rc) * Ri) * Ro) },
                                { -((Ag + 1) * Rc * Ri + Rb * Rc - (Rb + Ri) * Ro) / ((Ra + Rb) * Rc + Rc * Ri - (Ra + Rb + Ri) * Ro), (Ag * Rc * Ri - Ra * Rc + Ra * Ro) / ((Ra + Rb) * Rc + Rc * Ri - (Ra + Rb + Ri) * Ro), -Ro / (Rc - Ro), 0 } });
            const auto Rd = ((Ag + 1) * Ra * Rc * Ri + Ra * Rb * Rc - (Ra * Rb + (Ra + Rb) * Rc + (Ra + Rc) * Ri) * Ro) / ((Ra + Rb) * Rc + Rc * Ri - (Ra + Rb + Ri) * Ro);
            return Rd;
        }
    };
    using RType = RtypeAdaptor<float, 3, ImpedanceCalc, decltype(R9_C7_Vin), decltype(Vbias), decltype(RL)>;
    RType R { R9_C7_Vin, Vbias, RL };
    ResistorT<float> R10 { 220.0e3f };
    WDFParallelT<float, decltype(R), decltype(R10)> P1 { R, R10 };
    ResistorT<float> R11 { 6.8e3f };
    WDFSeriesT<float, decltype(R11), decltype(P1)> S2 { R11, P1 };
    DiodePairT<float, decltype(S2)> dp { S2, 2.9849127806230505e-10f, 25.85e-3f, 3.187726462543485f };
};

// KingOfToneDrive::processAudio in "Overdrive" mode: input high-pass, drive amp (third order, the Drive pot), the
// overdrive stage, -12 dB, (DC blocker: Monolith's own after it).
struct KingOfTone
{
    static constexpr float C3 = 0.01e-6f, C4 = 100e-12f, C5 = 0.01e-6f, C6 = 0.01e-6f, R4 = 1.0e6f, R6 = 10e3f, R7 = 33e3f, R8 = 27e3f, Rp = 100e3f;
    void prepare(float fs)
    {
        fs_ = fs;
        inputFilter.calcCoefs(1.0f / (6.2831853f * C3 * R4), fs);
        od.prepare(fs);
        setDrive(drive);
        reset(); settle();
    }
    void reset() { inputFilter.reset(); driveAmp.reset(); }
    void settle() { for (int i = 0; i < 4000; ++i) process(0.0f); }    // BYOD pre-buffers one second; it is at rest within a few ms
    void setDrive(float driveParam)
    {
        drive = driveParam;
        const auto Rd = R6 + Rp * std::pow(driveParam, 1.5f);
        const auto R1_b2 = C5 * C6 * R7 * R8;
        const auto R1_b1 = C5 * R7 + C6 * R8;
        const auto R1_b0 = 1.0f;
        const auto R1_a2 = C5 * C6 * (R7 + R8);
        const auto R1_a1 = 0.0f;
        const auto R1_a0 = C5 + C6;
        const auto R2_b0 = Rd;
        const auto R2_a1 = C4 * Rd;
        constexpr auto R2_a0 = 1.0f;
        float a_s[4] {}, b_s[4] {};
        a_s[0] = R1_b2 * R2_a1;
        a_s[1] = R1_b1 * R2_a1 + R1_b2 * R2_a0;
        a_s[2] = R1_b0 * R2_a1 + R1_b1 * R2_a0;
        a_s[3] = R1_b0 * R2_a0;
        b_s[0] = a_s[0];
        b_s[1] = a_s[1] + R1_a2 * R2_b0;
        b_s[2] = a_s[2] + R1_a1 * R2_b0;
        b_s[3] = a_s[3] + R1_a0 * R2_b0;
        bilinear<3>(driveAmp.b, driveAmp.a, b_s, a_s, computeKValue(4000.0f, fs_));
    }
    inline float process(float x) noexcept
    {
        x = inputFilter.process(x);
        x = driveAmp.process(x);
        return od.process(x) * 0.25118864f;     // -12 dB
    }
    FirstOrderHPF inputFilter;
    IirN<3> driveAmp;
    KingOfToneOverdriveWDF od;
    float fs_ = 88200.0f, drive = 0.5f;
};

} // namespace byod

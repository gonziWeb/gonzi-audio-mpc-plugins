// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Gonzi Audio
//
// Monolith 1.0: the cabinet models (type "Cab").
//
// No recordings: each cabinet is drawn as a frequency response (the speaker's low resonance and the
// box around it, the cone's break-up peaks, the steep treble roll-off, the microphone's position)
// and turned into a minimum-phase impulse response (real cepstrum), which the zero-latency
// convolver plays like any IR file. Mic (0 = centre of the cone, bright; 1 = edge, dark) and Room
// (a few early reflections from the floor and the walls) are baked into the response, so moving
// them builds a new one (done by the worker thread, in steps).
//
// Not realtime: makeCabIr() allocates. Call it from a worker thread or prepare().

#pragma once

#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace fx {

struct CabPeak { float hz, db, q; };
struct CabModel
{
    const char* name;
    float resHz, resQ, resDb;          // low resonance (the box): where, how sharp, how much bump
    float openBack;                    // 0 closed, 1 open: thinner lows, a dip from the rear wave
    float lpHz;                        // treble roll-off with the mic at the centre
    float lpOrder;                     // how steep above lpHz (x 6 dB / octave)
    CabPeak peaks[4];                  // the cone's character (db 0 = unused)
    float tiltDb;                      // overall tilt across the band (+ = brighter)
    uint32_t seed;                     // its small irregularities
};

// Order = the list on the screen; only ever append.
const CabModel kCabs[] = {
    { "1x12 Open",       105.f, 1.1f, 2.f, 1.0f, 5200.f, 4.f, { { 1300.f, 3.f, 1.2f }, { 2800.f, 4.f, 2.0f }, { 600.f, -2.f, 1.0f }, { 0, 0, 1 } }, 1.0f, 11u },
    { "2x12 Open",       95.f,  1.0f, 2.f, 0.9f, 5600.f, 4.f, { { 1500.f, 3.f, 1.0f }, { 3200.f, 3.f, 2.0f }, { 450.f, -2.f, 1.0f }, { 0, 0, 1 } }, 1.5f, 23u },
    { "2x12 Blue",       100.f, 1.2f, 3.f, 0.8f, 5800.f, 4.f, { { 2400.f, 5.f, 1.6f }, { 4200.f, 3.f, 2.5f }, { 800.f, -3.f, 1.0f }, { 0, 0, 1 } }, 2.0f, 37u },
    { "4x12 Green",  85.f,  1.6f, 5.f, 0.0f, 5520.f, 5.f, { { 1800.f, 4.f, 1.4f }, { 3000.f, 3.f, 2.2f }, { 500.f, -2.f, 1.2f }, { 0, 0, 1 } }, 0.0f, 41u },
    { "4x12 Modern",   80.f,  1.7f, 6.f, 0.0f, 6210.f, 5.f, { { 1500.f, 5.f, 1.2f }, { 2600.f, 4.f, 2.0f }, { 400.f, -3.f, 1.0f }, { 5000.f, -4.f, 3.0f } }, 0.5f, 53u },
    { "4x12 Vintage",    90.f,  1.5f, 4.f, 0.0f, 5290.f, 5.f, { { 1200.f, 3.f, 1.1f }, { 2400.f, 3.f, 2.0f }, { 600.f, -1.f, 1.2f }, { 0, 0, 1 } }, -0.5f, 67u },
    { "4x10 Tweed",      110.f, 1.0f, 2.f, 0.8f, 5500.f, 4.f, { { 1600.f, 3.f, 1.3f }, { 3400.f, 3.f, 2.0f }, { 700.f, -2.f, 1.0f }, { 0, 0, 1 } }, 1.0f, 71u },
    { "1x12 Closed",     95.f,  1.4f, 4.f, 0.0f, 5750.f, 5.f, { { 1700.f, 3.f, 1.4f }, { 3000.f, 3.f, 2.0f }, { 550.f, -2.f, 1.2f }, { 0, 0, 1 } }, 0.0f, 79u },
    { "8x10 Fridge",     60.f,  1.4f, 5.f, 0.0f, 4830.f, 5.f, { { 900.f, 2.f, 1.0f }, { 2200.f, 3.f, 1.6f }, { 350.f, -2.f, 1.0f }, { 0, 0, 1 } }, -1.0f, 83u },
    { "2x15 Bass",       50.f,  1.3f, 6.f, 0.0f, 3200.f, 5.f, { { 700.f, 2.f, 1.0f }, { 1800.f, 2.f, 1.4f }, { 300.f, -2.f, 1.0f }, { 0, 0, 1 } }, -2.0f, 97u },
};
constexpr int kNumCabs = (int)(sizeof(kCabs) / sizeof(CabModel));
constexpr int kCabSteps = 9;          // Mic and Room are baked in 9 steps each

namespace detail {
inline void fft(std::vector<std::complex<double>>& a, bool inverse)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * 3.14159265358979 / (double)len * (inverse ? 1.0 : -1.0);
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w(1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const std::complex<double> u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl;
            }
        }
    }
    if (inverse) for (auto& v : a) v /= (double)n;
}
inline double peakDb(double f, const CabPeak& p)       // a resonance's bell, in dB
{
    if (p.db == 0.0f) return 0.0;
    const double x = std::log2(f / p.hz) * p.q * 1.6;
    return p.db / (1.0 + x * x);
}
} // namespace detail

// The response of a cabinet (dB) at frequency f, mic 0..1.
inline double cabResponseDb(const CabModel& c, double f, float mic)
{
    // the box: second-order high-pass with a resonant bump
    const double r = f / c.resHz;
    const double q = c.resQ * (1.0 - 0.35 * c.openBack);
    const double hp = r * r / std::sqrt((1.0 - r * r) * (1.0 - r * r) + (r / q) * (r / q));
    double db = 20.0 * std::log10(std::max(hp, 1e-6)) * (1.0 - 0.15 * c.openBack);
    db += c.resDb * 0.15 * (1.0 - c.openBack);
    if (c.openBack > 0.0f) db -= 4.0 * c.openBack * std::exp(-std::pow(std::log2(f / 160.0), 2.0) * 2.0);   // the rear wave's dip
    // the mic: moving to the edge lowers the roll-off and the presence peaks
    const double lp = c.lpHz * std::pow(0.45, (double)mic);
    db -= 10.0 * std::log10(1.0 + std::pow(f / lp, 2.0 * c.lpOrder));   // Butterworth-like: -3 dB at lp, then 6 x order dB / octave
    for (const CabPeak& p : c.peaks)
    {
        CabPeak q2 = p;
        if (p.hz > 1000.0f) q2.db = p.db * (1.0f - 0.6f * mic);
        db += detail::peakDb(f, q2);
    }
    db += c.tiltDb * std::log2(f / 1000.0) / 4.0;
    // the cone's small irregularities above 1 kHz (deterministic for each model)
    uint32_t s = c.seed * 2654435761u;
    for (int k = 0; k < 6; ++k)
    {
        s = s * 1664525u + 1013904223u; const double hz = 1000.0 * std::pow(6.0, (s >> 8) / 16777216.0);
        s = s * 1664525u + 1013904223u; const double amp = ((s >> 8) / 16777216.0 - 0.5) * 5.0;
        db += detail::peakDb(f, CabPeak{ (float)hz, (float)amp, 3.0f });
    }
    return db;
}

// Build the impulse response (mono, at sampleRate). mic, room: 0..1.
inline std::vector<float> makeCabIr(const CabModel& c, float mic, float room, double sampleRate)
{
    const int N = 8192;
    std::vector<std::complex<double>> spec((size_t)N);
    // log magnitude -> real cepstrum -> fold (minimum phase) -> exp -> impulse response
    for (int k = 0; k <= N / 2; ++k)
    {
        const double f = std::max(1.0, (double)k * sampleRate / N);
        double db = cabResponseDb(c, f, mic);
        if (f > 0.45 * sampleRate) db -= 60.0;
        spec[(size_t)k] = std::complex<double>(db * (std::log(10.0) / 20.0), 0.0);
        if (k > 0 && k < N / 2) spec[(size_t)(N - k)] = spec[(size_t)k];
    }
    detail::fft(spec, true);                                // real cepstrum
    for (int k = 1; k < N / 2; ++k) { spec[(size_t)k] *= 2.0; spec[(size_t)(N - k)] = 0.0; }
    detail::fft(spec, false);
    for (auto& v : spec) v = std::exp(v);
    detail::fft(spec, true);
    const int len = (int)std::lround(0.025 * sampleRate);   // 25 ms
    std::vector<float> ir((size_t)len);
    for (int i = 0; i < len; ++i) ir[(size_t)i] = (float)spec[(size_t)i].real();
    // room: early reflections (floor, back wall, side walls), each darker than the last
    if (room > 0.0f)
    {
        const float ms[6] = { 1.9f, 3.1f, 4.6f, 6.3f, 8.8f, 12.5f }, g[6] = { 0.55f, 0.42f, 0.33f, 0.26f, 0.2f, 0.15f };
        std::vector<float> dry = ir;
        for (int r = 0; r < 6; ++r)
        {
            const int d = (int)std::lround(ms[r] * 0.001 * sampleRate);
            float z = 0.0f; const float a = 0.55f - 0.06f * r;
            for (int i = 0; i + d < len; ++i) { z += a * (dry[(size_t)i] - z); ir[(size_t)(i + d)] += room * g[r] * (r & 1 ? -z : z); }
        }
    }
    const int fade = len / 5;                               // fade the tail out
    for (int i = 0; i < fade; ++i) ir[(size_t)(len - 1 - i)] *= (float)i / (float)fade;
    double e = 0.0; for (float v : ir) e += (double)v * v;
    const float g = (float)(0.5 / std::sqrt(std::max(e, 1e-18)));
    for (float& v : ir) v *= g;
    return ir;
}

} // namespace fx

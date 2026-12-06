// render_plastic_acid.cpp - Plastic Acid: the level of every program (pattern 1 in Song mode), and a listening WAV:
// the eight factory patterns, two bars each, each with a program, then a Cutoff sweep down to 50 Hz and back.
// Parameters are found by name.
//   g++ -O2 -std=c++17 -Iframework gonzi/tools/render_plastic_acid.cpp -o .sdk-tools/render_plastic_acid -ldl
//   .sdk-tools/render_plastic_acid "plugins/Plastic Acid/build/native/plastic-acid.so" out.wav
#include <dlfcn.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "mpc_vst2_abi.h"
static VstTimeInfo g_time; static const double g_sr = 44100.0, g_bpm = 128.0;
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float)
{ if (op == audioMasterVersion) return 2400; if (op == audioMasterGetTime) return (VstIntPtr)&g_time; return 0; }
typedef AEffect* (*Main)(audioMasterCallback); static Main g_main;
static int idx(AEffect* fx, const char* name)
{ for (int i = 0; i < fx->numParams; ++i) { char b[64] = {0}; fx->dispatcher(fx, effGetParamName, i, 0, b, 0); if (std::string(b) == name) return i; } return -1; }
static AEffect* make()
{
    AEffect* fx = g_main(host); fx->dispatcher(fx, effOpen, 0, 0, nullptr, 0); fx->dispatcher(fx, effSetSampleRate, 0, 0, nullptr, (float)g_sr);
    fx->dispatcher(fx, effSetBlockSize, 0, 128, nullptr, 0); fx->dispatcher(fx, effMainsChanged, 0, 1, nullptr, 0); return fx;
}
struct Clock { double pos = 0; };
static void run(AEffect* fx, Clock& c, double secs, std::vector<float>* outL, std::vector<float>* outR, void (*each)(AEffect*, double) = nullptr)
{
    float l[128], r[128]; float* o[2] = {l, r}; const double bps = g_bpm / 60 / g_sr;
    for (double end = c.pos + secs * g_sr; c.pos < end; c.pos += 128) {
        if (each) each(fx, c.pos / g_sr);
        g_time.tempo = g_bpm; g_time.sampleRate = g_sr; g_time.ppqPos = c.pos * bps; g_time.flags = kVstTempoValid | kVstPpqPosValid | kVstTransportPlaying;
        fx->processReplacing(fx, nullptr, o, 128);
        if (outL) for (int i = 0; i < 128; ++i) { outL->push_back(l[i]); outR->push_back(r[i]); }
    }
}
static int CUT; static double sweepFrom;
static void sweep(AEffect* fx, double t)
{
    const double u = (t - sweepFrom) / (8 * 4 * 60.0 / g_bpm);         // over 8 bars
    const double v = fmin(fmax(u, 0.0), 1.0);
    const double hz = v < .5 ? 870 * pow(50 / 870.0, v * 2) : 50 * pow(870 / 50.0, (v - .5) * 2);
    fx->setParameter(fx, CUT, (float)(log(hz / 50.0) / log(2394.0 / 50.0)));
}
int main(int argc, char** argv)
{
    void* lib = dlopen(argv[1], RTLD_NOW); if (!lib) { printf("%s\n", dlerror()); return 1; }
    g_main = (Main)dlsym(lib, "VSTPluginMain");
    AEffect* fx = make();
    const int SEQ = idx(fx, "Seq"), PAT = idx(fx, "Pattern"); CUT = idx(fx, "Cutoff");
    const double bar = 4 * 60.0 / g_bpm;
    // levels
    printf("%-16s %8s %8s\n", "program", "rms dB", "peak dB");
    for (int p = 0; p < fx->numPrograms; ++p) {
        AEffect* f = make(); f->dispatcher(f, effSetProgram, 0, p, nullptr, 0); f->setParameter(f, SEQ, 2 / 3.0f);
        char nm[64] = {0}; f->dispatcher(f, effGetProgramName, 0, 0, nm, 0);
        Clock c; std::vector<float> L, R; run(f, c, 4 * bar, &L, &R);
        double s = 0, pk = 0; for (size_t i = (size_t)g_sr; i < L.size(); ++i) { s += L[i] * L[i]; pk = fmax(pk, fabs(L[i])); }
        printf("%-16s %8.1f %8.1f\n", nm, 10 * log10(s / (L.size() - g_sr) + 1e-20), 20 * log10(pk + 1e-12));
        f->dispatcher(f, effClose, 0, 0, nullptr, 0);
    }
    if (argc < 3) return 0;
    // listening: pattern n with a program each, 2 bars
    const int progs[8] = {0, 1, 5, 3, 8, 6, 13, 9};
    std::vector<float> L, R; Clock c;
    for (int n = 0; n < 8; ++n) {
        fx->dispatcher(fx, effSetProgram, 0, progs[n], nullptr, 0);
        fx->setParameter(fx, SEQ, 2 / 3.0f); fx->setParameter(fx, PAT, n / 7.0f);
        run(fx, c, 2 * bar, &L, &R);
    }
    fx->dispatcher(fx, effSetProgram, 0, 1, nullptr, 0); fx->setParameter(fx, SEQ, 2 / 3.0f); fx->setParameter(fx, PAT, 0.0f);
    sweepFrom = c.pos / g_sr; run(fx, c, 8 * bar, &L, &R, sweep);
    FILE* f = fopen(argv[2], "wb"); if (!f) return 1;
    std::vector<int16_t> pcm; for (size_t i = 0; i < L.size(); ++i) { pcm.push_back((int16_t)lrintf(fmaxf(-1, fminf(1, L[i])) * 32767)); pcm.push_back((int16_t)lrintf(fmaxf(-1, fminf(1, R[i])) * 32767)); }
    uint32_t ds = (uint32_t)pcm.size() * 2, v; uint16_t w;
    fwrite("RIFF", 1, 4, f); v = 36 + ds; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); v = 16; fwrite(&v, 4, 1, f);
    w = 1; fwrite(&w, 2, 1, f); w = 2; fwrite(&w, 2, 1, f); v = 44100; fwrite(&v, 4, 1, f); v = 44100 * 4; fwrite(&v, 4, 1, f);
    w = 4; fwrite(&w, 2, 1, f); w = 16; fwrite(&w, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&ds, 4, 1, f); fwrite(pcm.data(), 2, pcm.size(), f); fclose(f);
    printf("wrote %s (%.1f s)\n", argv[2], L.size() / g_sr);
    return 0;
}

// test_plastic_rhythm.cpp - behaviour checks for Plastic Rhythm's sequencer, kits and saved patterns.
// Build: g++ -O2 -std=c++17 -Iframework gonzi/tools/test_plastic_rhythm.cpp -o .sdk-tools/test_plastic_rhythm -ldl
// Run:   .sdk-tools/test_plastic_rhythm "plugins/Plastic Rhythm/build/native/plastic-rhythm.so"
#include <dlfcn.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "mpc_vst2_abi.h"

static VstTimeInfo g_time;
static double g_sr = 44100.0;
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float)
{
    if (op == audioMasterVersion) return 2400;
    if (op == audioMasterGetTime) return (VstIntPtr)&g_time;
    if (op == audioMasterGetSampleRate) return (VstIntPtr)g_sr;
    if (op == audioMasterGetBlockSize) return 128;
    return 0;
}
typedef AEffect* (*Main)(audioMasterCallback);
static Main g_main;
static int g_fail = 0, g_pass = 0;
static void check(bool ok, const char* what) { printf("%s  %s\n", ok ? "PASS" : "FAIL", what); ok ? ++g_pass : ++g_fail; }

// parameter indices (see ParamIndex in PlasticRhythm.cpp)
// Plastic Rhythm 1.0's parameter order (permanent)
enum { pMaster = 0, pKit = 1, pMach = 46, pDist = 57, pDistGain, pDistTone, pDistMix, pRumble, pRumbleLen, pRumbleTone, pRumbleDuck,
       pPadMap, pSeq, pPattern, pSteps, pRate, pSwing, pClearPat, pCopy, pPaste, pEdit, pGridMode, pPos, pMute };
// 2.0: the grid (track-major), the accent row, the mutes, the step light
enum { pCell = pMute + 11, pAcc = pCell + 176, pRatCnt = pAcc + 16, pRat = pRatCnt + 176, pCount = pRat + 176 };
static int rcP(int t, int st) { return pRatCnt + 16 * t + st; }
static int ratP(int t, int st) { return pRat + 16 * t + st; }
static int cellP(int t, int st) { return pCell + 16 * t + st; }
static float choice(int i, int n) { return n <= 1 ? 0.0f : (float)i / (float)(n - 1); }

struct Inst
{
    AEffect* fx = nullptr;
    double bpm = 120.0, beat = 0.0;
    bool playing = false;
    int block = 128;
    std::vector<float> L, R;
    std::vector<VstMidiEvent> pend;
    Inst(int blk = 128) : block(blk)
    {
        fx = g_main(host);
        fx->dispatcher(fx, effOpen, 0, 0, nullptr, 0);
        fx->dispatcher(fx, effSetSampleRate, 0, 0, nullptr, (float)g_sr);
        fx->dispatcher(fx, effSetBlockSize, 0, block, nullptr, 0);
        fx->dispatcher(fx, effMainsChanged, 0, 1, nullptr, 0);
    }
    ~Inst() { fx->dispatcher(fx, effMainsChanged, 0, 0, nullptr, 0); fx->dispatcher(fx, effClose, 0, 0, nullptr, 0); }
    void set(int i, float v) { fx->setParameter(fx, i, v); }
    void program(int i) { fx->dispatcher(fx, effSetProgram, 0, i, nullptr, 0); }
    // a touch on a cell in RATCHET mode: the screen's key toggles the cell's ratchet key, the plugin counts it
    void tap(int t, int st) { set(ratP(t, st), get(ratP(t, st)) > 0.5f ? 0.0f : 1.0f); run(0.02); }
    int rc(int t, int st) { return (int)std::lround(get(rcP(t, st)) * 3.0f); }
    float get(int i) { return fx->getParameter(fx, i); }
    void note(int n, int vel)
    {
        VstMidiEvent m; memset(&m, 0, sizeof m);
        m.type = kVstMidiType; m.byteSize = sizeof m; m.midiData[0] = (char)0x90; m.midiData[1] = (char)n; m.midiData[2] = (char)vel;
        pend.push_back(m);
    }
    void run(double seconds)
    {
        size_t total = (size_t)(seconds * g_sr);
        std::vector<float> l(block), r(block);
        for (size_t pos = 0; pos < total; pos += block)
        {
            const int n = (int)std::min<size_t>(block, total - pos);
            if (!pend.empty())
            {
                std::vector<char> store(sizeof(VstEvents) + sizeof(VstEvent*) * pend.size());
                VstEvents* e = (VstEvents*)store.data();
                e->numEvents = (VstInt32)pend.size();
                for (size_t k = 0; k < pend.size(); ++k) e->events[k] = (VstEvent*)&pend[k];
                fx->dispatcher(fx, effProcessEvents, 0, 0, e, 0);
            }
            memset(&g_time, 0, sizeof g_time);
            g_time.sampleRate = g_sr; g_time.tempo = bpm; g_time.ppqPos = beat;
            g_time.timeSigNumerator = 4; g_time.timeSigDenominator = 4;
            g_time.flags = kVstTempoValid | kVstPpqPosValid | kVstTimeSigValid | (playing ? kVstTransportPlaying : 0);
            float* outs[2] = {l.data(), r.data()};
            std::fill(l.begin(), l.end(), 0.0f); std::fill(r.begin(), r.end(), 0.0f);
            fx->processReplacing(fx, nullptr, outs, n);
            pend.clear();
            L.insert(L.end(), l.begin(), l.begin() + n); R.insert(R.end(), r.begin(), r.begin() + n);
            if (playing) beat += n / g_sr * bpm / 60.0;
        }
    }
    float peak(size_t from = 0) const { float p = 0; for (size_t i = from; i < L.size(); ++i) p = std::max(p, std::max(std::fabs(L[i]), std::fabs(R[i]))); return p; }
    // onsets: samples where the level rises above thr after at least `gap` seconds below it
    std::vector<double> onsets(float thr, double gap) const
    {
        std::vector<double> o; long last = -1000000;
        for (size_t i = 0; i < L.size(); ++i)
            if (std::fabs(L[i]) > thr || std::fabs(R[i]) > thr)
            {
                if ((long)i - last > (long)(gap * g_sr)) o.push_back(i / g_sr);
                last = (long)i;
            }
        return o;
    }
    std::vector<uint8_t> save() { void* p = nullptr; VstIntPtr n = fx->dispatcher(fx, effGetChunk, 0, 0, &p, 0); return std::vector<uint8_t>((uint8_t*)p, (uint8_t*)p + n); }
    void load(const std::vector<uint8_t>& c) { fx->dispatcher(fx, effSetChunk, 0, (VstIntPtr)c.size(), (void*)c.data(), 0); }
    bool cell(int t, int st) { return get(cellP(t, st)) > 0.5f; }
    bool acc(int st) { return get(pAcc + st) > 0.5f; }
};

// only the kick of a pattern: every other track's level to 0
static void soloKick(Inst& a) { for (int t = 1; t < 11; ++t) a.set(9 + 3 * t, 0.0f); a.set(11, 0.0f); }   // and its Decay at minimum

static bool kicksOnBeats(int block, double sr, int kit)
{
    g_sr = sr;
    Inst a(block);
    a.set(pKit, choice(kit, 3)); soloKick(a);
    a.set(pSeq, choice(1, 3));              // Song
    a.playing = true; a.run(2.0);           // 120 bpm: kicks at 0, 0.5, 1.0, 1.5 s
    auto o = a.onsets(0.08f, 0.12);
    bool ok = o.size() == 4;
    for (size_t i = 0; ok && i < 4; ++i) ok = std::fabs(o[i] - 0.5 * i) < 0.004;
    if (!ok) { printf("      onsets:"); for (double t : o) printf(" %.4f", t); printf("\n"); }
    g_sr = 44100.0;
    return ok;
}

int main(int argc, char** argv)
{
    if (argc < 2) { fprintf(stderr, "usage: test_plastic_rhythm plugin.so\n"); return 1; }
    void* lib = dlopen(argv[1], RTLD_NOW);
    if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
    g_main = (Main)dlsym(lib, "VSTPluginMain");

    {   // 1-3: Song mode puts the kicks on the beats, at any block size, both kits, 48 kHz too
        check(kicksOnBeats(128, 44100, 0), "Song: 808 kicks on the four beats (block 128)");
        check(kicksOnBeats(32, 44100, 1),  "Song: 909 kicks on the four beats (block 32)");
        check(kicksOnBeats(512, 44100, 0), "Song: 808 kicks on the four beats (block 512)");
        check(kicksOnBeats(128, 48000, 1), "Song: 909 kicks on the four beats at 48 kHz (resampled engine)");
        check(kicksOnBeats(128, 48000, 0), "Song: 808 kicks on the four beats at 48 kHz");
    }
    {   // Seq Off: the transport alone makes no sound; Song with the MPC stopped is silent too
        Inst a; a.playing = true; a.run(1.0);
        check(a.peak() == 0.0f, "Seq Off: silent while the MPC plays");
        Inst b; b.set(pSeq, choice(1, 3)); b.run(1.0);
        check(b.peak() == 0.0f, "Seq Song: silent while the MPC is stopped");
    }
    {   // Run: plays with the MPC stopped, from step 1
        Inst a; soloKick(a); a.set(pSeq, choice(2, 3)); a.run(2.0);
        auto o = a.onsets(0.08f, 0.12);
        check(o.size() == 4 && o[0] < 0.01 && std::fabs(o[1] - 0.5) < 0.004, "Seq Run: plays with the MPC stopped, at its tempo");
    }
    {   // pads: note 36 is the kick, velocity matters, 127 = accent; pad map GM
        Inst a; a.note(36, 88); a.run(0.5); const float soft = a.peak();
        Inst b; b.note(36, 127); b.run(0.5); const float hard = b.peak();
        check(soft > 0.05f && hard > soft * 1.3f, "pads: C plays the kick, an accent is louder");
        Inst c; c.note(40, 100); c.run(0.3); Inst d; d.set(pPadMap, 1.0f); d.note(40, 100); d.run(0.3);
        Inst e; e.note(40, 100); e.run(0.3);
        bool same = true, diff = false;
        for (size_t i = 0; i < c.L.size(); ++i) { same &= c.L[i] == e.L[i]; diff |= c.L[i] != d.L[i]; }
        check(same && diff, "pads: the same hit twice is the same audio; Pad Map GM plays another drum on note 40");
    }
    {   // kits differ; Mix takes each track's machine
        Inst a; a.note(36, 100); a.run(0.4);
        Inst b; b.set(pKit, choice(1, 3)); b.note(36, 100); b.run(0.4);
        Inst c; c.set(pKit, choice(2, 3)); c.note(36, 100); c.run(0.4);                       // Mix, BD Mach = 808
        Inst d; d.set(pKit, choice(2, 3)); d.set(pMach, 1.0f); d.note(36, 100); d.run(0.4);   // Mix, BD Mach = 909
        bool ab = false, ac = true, bd = true;
        for (size_t i = 0; i < a.L.size(); ++i) { ab |= a.L[i] != b.L[i]; ac &= a.L[i] == c.L[i]; bd &= b.L[i] == d.L[i]; }
        check(ab, "Kit: the 808 and the 909 kick are different sounds");
        check(ac && bd, "Kit Mix: each track plays the machine its Mach switch says");
    }
    {   // the grid shows the pattern chosen; accents became the ACC row
        Inst a; a.run(0.05);
        bool bd = a.cell(0, 0) && !a.cell(0, 1) && a.cell(0, 4);           // "House" BD X...X...X...X...
        bool cp = !a.cell(6, 0) && a.cell(6, 4) && a.cell(6, 12);          //         CP ....X.......X...
        bool ac = a.acc(0) && a.acc(4) && a.acc(2) && !a.acc(1) && !a.acc(3);   // OH X at 2, 6, ..
        a.set(pPattern, choice(3, 8)); a.run(0.05);                         // "Boom Bap" SD ....X.......X...
        bool sd = a.cell(1, 4) && a.cell(1, 12) && !a.cell(1, 0) && !a.cell(0, 4);
        check(bd && cp && ac && sd, "grid: the cells and the ACC row show the pattern chosen");
        check(a.fx->numParams == pCount, "parameters: 632");
    }
    {   // editing a cell changes what plays; other patterns untouched; saved and loaded
        Inst a; soloKick(a);
        a.run(0.05);
        a.set(cellP(0, 2), 1.0f);                                         // BD: add a hit on step 3
        a.L.clear(); a.R.clear();
        a.set(pSeq, choice(1, 3)); a.playing = true; a.run(2.0);
        auto o = a.onsets(0.08f, 0.12);
        check(o.size() >= 5 && std::fabs(o[1] - 0.25) < 0.004, "edit: a cell switched on plays (kick on step 3)");
        a.set(pAcc + 5, 1.0f); a.set(pSteps, choice(11, 16)); a.run(0.05);   // 12 steps
        auto chunk = a.save();
        Inst b; b.load(chunk); b.run(0.05);
        bool row = b.cell(0, 2) && b.cell(0, 0) && b.acc(5) && std::lround(b.get(pSteps) * 15.0f) == 11;
        b.set(pPattern, choice(1, 8)); b.run(0.05);
        bool other = std::lround(b.get(pSteps) * 15.0f) == 15 && b.cell(0, 6) && !b.cell(0, 2) && !b.acc(5);   // "Electro" BD X.....X...x.X...
        b.set(pPattern, choice(0, 8)); b.run(0.05);
        check(row && other && b.cell(0, 2) && b.acc(5) && std::lround(b.get(pSteps) * 15.0f) == 11,
              "state: patterns, cells, ACC and lengths come back from a saved project and survive pattern changes");
    }
    {   // ACC: an accented step is louder than a normal one
        Inst a; soloKick(a); a.run(0.05);
        for (int st = 0; st < 16; ++st) a.set(pAcc + st, 0.0f);
        a.set(pSeq, choice(2, 3)); a.L.clear(); a.R.clear(); a.run(0.3); const float soft = a.peak();
        Inst b; soloKick(b); b.run(0.05);
        b.set(pSeq, choice(2, 3)); b.L.clear(); b.R.clear(); b.run(0.3); const float hard = b.peak();
        check(soft > 0.03f && hard > soft * 1.2f, "ACC: an accented step is louder");
    }
    {   // Mute: the sequencer leaves the track out, its pad still plays it
        Inst a; soloKick(a); a.set(pMute + 0, 1.0f); a.set(pSeq, choice(2, 3)); a.run(1.0);
        const bool silent = a.peak() == 0.0f;
        a.set(pSeq, 0.0f); a.run(0.2); a.L.clear(); a.R.clear(); a.note(36, 100); a.run(0.3);
        check(silent && a.peak() > 0.05f, "Mute: the sequencer skips a muted track, its pad still plays");
        Inst b; soloKick(b); b.set(pSeq, choice(2, 3)); b.run(0.6);
        b.set(pMute + 0, 1.0f); b.run(0.05); b.L.clear(); b.R.clear(); b.run(1.5);
        const float muted = b.peak(size_t(0.6 * g_sr));                    // after the last tail
        b.set(pMute + 0, 0.0f); b.L.clear(); b.R.clear(); b.run(1.0);
        check(muted == 0.0f && b.peak() > 0.05f, "Mute: switching it off and on while running");
    }
    {   // the step light: 0 when stopped, the step playing (1..16) when running
        Inst a; a.run(0.1); const bool stopped = a.get(pPos) == 0.0f;
        a.set(pSeq, choice(2, 3)); a.run(0.30);                            // 120 bpm 1/16: step 3 plays from 0.25 s
        const int p = (int)std::lround(a.get(pPos) * 16.0f);
        a.set(pSeq, 0.0f); a.run(0.05);
        check(stopped && p == 3 && a.get(pPos) == 0.0f, "step light: 0 stopped, 3 at 0.3 s, back to 0");
    }
    {   // pattern length: 12 steps at 1/16 repeat every 3 beats
        Inst a; soloKick(a); a.run(0.05);
        a.set(pSteps, choice(11, 16)); a.set(pSeq, choice(1, 3)); a.playing = true; a.run(3.2);
        auto o = a.onsets(0.08f, 0.12);     // kicks at steps 0 4 8 | 12=0 ...: 0, .5, 1.0, 1.5, 2.0, 2.5, 3.0
        check(o.size() == 7, "Steps: a 12-step pattern loops after 12 steps");
    }
    {   // Clear Pat empties the cells and the ACC row of the pattern shown, and springs back
        Inst a; a.run(0.05);
        a.set(pClearPat, 1.0f); a.run(0.05);
        bool empty = true; for (int t = 0; t < 11; ++t) for (int st = 0; st < 16; ++st) empty &= !a.cell(t, st);
        for (int st = 0; st < 16; ++st) empty &= !a.acc(st);
        a.set(pPattern, choice(1, 8)); a.run(0.05);
        const bool other = a.cell(0, 0);
        a.set(pPattern, 0.0f); a.run(0.05);
        a.set(pSeq, choice(2, 3)); a.run(1.0);
        check(empty && other && a.peak() == 0.0f && a.get(pClearPat) < 0.5f, "Clear Pat: empties the pattern shown only, and springs back");
    }
    {   // swing: step 2 (the second 16th) comes late
        Inst a; a.run(0.05);
        for (int t = 0; t < 11; ++t) if (t != 7) a.set(9 + 3 * t, 0.0f);       // closed hat only: xx.xxx.x...
        a.set(pSwing, 1.0f); a.set(pSeq, choice(1, 3));
        a.L.clear(); a.R.clear(); a.playing = true; a.run(0.5);
        auto o = a.onsets(0.004f, 0.03);
        check(o.size() >= 2 && std::fabs(o[1] - (0.125 + 0.0625)) < 0.004, "Swing 100 %: odd steps half a step late");
    }
    {   // a jump of the song position: the grid follows
        Inst a; soloKick(a); a.set(pSeq, choice(1, 3)); a.playing = true; a.run(0.7);
        a.L.clear(); a.R.clear(); a.beat = 8.0; a.run(0.3);
        auto o = a.onsets(0.08f, 0.12);
        check(!o.empty() && o[0] < 0.004, "loop / jump: the kick of the new position plays at once");
    }
    {   // programs change the sound and leave the sequencer and its patterns alone
        Inst a; a.run(0.05);
        a.set(cellP(0, 2), 1.0f); a.set(pSeq, choice(1, 3)); a.set(pPattern, choice(0, 8)); a.run(0.05);
        a.fx->dispatcher(a.fx, effMainsChanged, 0, 0, nullptr, 0);
        a.fx->dispatcher(a.fx, effSetProgram, 0, 1, nullptr, 0);
        a.fx->dispatcher(a.fx, effMainsChanged, 0, 1, nullptr, 0);
        a.run(0.05);
        check(std::lround(a.get(pKit) * 2.0f) == 1 && a.cell(0, 2) && std::lround(a.get(pSeq) * 2.0f) == 1,
              "programs: the kit changes, the sequencer and the edited cells stay");
    }
    {   // notes 12..19 choose the pattern, and the grid follows
        Inst a; a.set(pSeq, choice(2, 3)); a.run(0.05);
        a.note(14, 100); a.run(0.05);                                   // pattern 3 "Techno": PC x.x.x.x.
        check(std::lround(a.get(pPattern) * 7.0f) == 2 && a.cell(10, 0) && !a.cell(10, 1), "notes 12..19 choose pattern 1..8");
        a.note(50, 100); a.run(0.05);                                   // D in an even octave = snare
        check(std::lround(a.get(pEdit) * 11.0f) == 1, "Edit: playing the snare pad shows the snare on the step keys");
    }
    {   // ratchets (2.5): each tap on a cell moves it off -> x2 -> x3 -> x4 -> off; it plays that many hits in its step
        auto hits = [](int taps, std::vector<double>* times, int* shown) {
            Inst a; a.run(0.05);
            a.set(pClearPat, 1.0f); a.run(0.05);
            for (int t = 0; t < 11; ++t) if (t != 5) a.set(9 + 3 * t, 0.0f);        // only the rim shot sounds
            a.set(cellP(5, 0), 1.0f); a.run(0.05);
            for (int k = 0; k < taps; ++k) a.tap(5, 0);
            if (shown) *shown = a.rc(5, 0);
            a.L.clear(); a.R.clear();
            a.set(pSeq, choice(2, 3)); a.run(0.4);                                // 120 bpm, 1/16: a step is 0.125 s
            auto o = a.onsets(0.02f, 0.012);
            std::vector<double> in; for (double x : o) if (x < 0.124) in.push_back(x);
            if (times) *times = in;
            return (int)in.size();
        };
        std::vector<double> t4; int s1 = -1, s2 = -1, s3 = -1, s4 = -1, s0 = -1;
        const int plain = hits(0, nullptr, &s0), r2 = hits(1, nullptr, &s1), r3 = hits(2, nullptr, &s2), r4 = hits(3, &t4, &s3),
                  back = hits(4, nullptr, &s4);
        bool even = t4.size() == 4;
        for (size_t i = 1; even && i < 4; ++i) even = std::fabs((t4[i] - t4[i - 1]) - 0.03125) < 0.002;
        if (!(plain == 1 && r2 == 2 && r3 == 3 && r4 == 4 && back == 1 && even))
            printf("      plain %d x2 %d x3 %d x4 %d back %d\n", plain, r2, r3, r4, back);
        check(s0 == 0 && s1 == 1 && s2 == 2 && s3 == 3 && s4 == 0, "ratchet taps: off -> x2 -> x3 -> x4 -> off (what the cell shows)");
        check(plain == 1 && r2 == 2 && r3 == 3 && r4 == 4 && back == 1 && even, "ratchet: x2 / x3 / x4 hits evenly inside the step");
        Inst a; a.run(0.05); a.tap(1, 4); a.tap(1, 4); a.tap(0, 2);                  // SD 5 = x3, BD 3 = x2
        auto chunk = a.save(); Inst b; b.load(chunk); b.run(0.05);
        const bool kept = b.rc(1, 4) == 2 && b.rc(0, 2) == 1;
        b.set(pPattern, choice(1, 8)); b.run(0.05); const bool other = b.rc(1, 4) == 0;
        b.set(pPattern, 0.0f); b.run(0.05); const bool back2 = b.rc(1, 4) == 2;
        b.tap(1, 4); const bool tapAfterLoad = b.rc(1, 4) == 3;                     // a load is not a tap; a tap after is
        b.set(pClearPat, 1.0f); b.run(0.05);
        check(kept && other && back2 && tapAfterLoad && b.rc(1, 4) == 0, "ratchet: saved, per pattern, a load is not a tap, cleared by Clear Pat");
    }
    {   // the rumble: off = untouched; on = more low end, bounded; it dies away after the kick stops
        Inst ref; ref.set(pSeq, choice(2, 3)); ref.run(2.0);
        Inst off; off.set(pRumble, 0.0f); off.set(pSeq, choice(2, 3)); off.run(2.0);
        bool same = true; for (size_t i = 0; i < off.L.size(); ++i) same &= off.L[i] == ref.L[i];
        Inst on; on.set(pRumble, 0.8f); on.set(pSeq, choice(2, 3)); on.run(2.0);
        double e0 = 0, e1 = 0; bool bounded = true;
        for (size_t i = 0; i < on.L.size(); ++i) { e0 += (double)ref.L[i] * ref.L[i]; e1 += (double)on.L[i] * on.L[i];
                                                   bounded &= std::isfinite(on.L[i]) && std::fabs(on.L[i]) <= 1.0f; }
        check(same, "Rumble 0: the kit sounds exactly as without it");
        check(e1 > e0 * 1.3 && bounded, "Rumble on: louder (the kick's tail), within full scale");
        on.set(pSeq, 0.0f); on.run(0.05); on.L.clear(); on.R.clear(); on.run(8.0);
        check(on.peak(size_t(7.0 * g_sr)) < 1e-4f, "Rumble: silent again a few seconds after the last kick");
    }
    {   // programs set the pedal and the rumble too (they are part of the sound); a loaded project keeps its own
        Inst a; a.run(0.05);
        a.program(9); a.run(0.05);                                       // Berlin Rumble
        const bool berlin = std::lround(a.get(pDist) * 2.0f) == 1 && std::fabs(a.get(pRumble) - 0.6f) < 0.01f;
        a.set(pRumble, 0.2f); a.run(0.05);
        auto chunk = a.save();
        a.program(1); a.run(0.05);                                       // Club 909
        const bool club = a.get(pDist) == 0.0f && a.get(pRumble) == 0.0f;
        Inst b; b.program(9); b.run(0.05); b.load(chunk); b.run(0.05);
        check(berlin && club, "programs: Berlin Rumble sets RAT + rumble, Club 909 switches them off");
        check(std::fabs(b.get(pRumble) - 0.2f) < 0.01f, "programs: a loaded project keeps its own rumble");
    }
    {   // Copy / Paste: a whole pattern (cells, ACC, ratchets, length) onto another; both keys spring back
        Inst a; a.run(0.05);
        a.set(cellP(0, 2), 1.0f); a.set(pAcc + 7, 1.0f); a.run(0.05); a.tap(7, 1); a.set(pSteps, choice(11, 16)); a.run(0.05);
        a.set(pCopy, 1.0f); a.run(0.05);
        a.set(pPattern, choice(4, 8)); a.run(0.05);                      // pattern 5 ("Trap")
        const bool before = !(a.cell(0, 2) && a.acc(7) && a.rc(7, 1) == 1);
        a.set(pPaste, 1.0f); a.run(0.05);
        const bool pasted = a.cell(0, 2) && a.acc(7) && a.rc(7, 1) == 1 && a.cell(0, 0) && std::lround(a.get(pSteps) * 15.0f) == 11;
        auto chunk = a.save(); Inst b; b.load(chunk); b.run(0.05);
        b.set(pPattern, choice(4, 8)); b.run(0.05);
        const bool kept = b.cell(0, 2) && b.rc(7, 1) == 1;
        check(before && pasted && kept && a.get(pCopy) < 0.5f && a.get(pPaste) < 0.5f,
              "Copy / Paste: cells, ACC, ratchets and length onto another pattern, saved; keys spring back");
        Inst c; c.run(0.05); c.set(pPaste, 1.0f); c.run(0.05);
        check(c.cell(0, 0) && c.get(pPaste) < 0.5f, "Paste with nothing copied changes nothing");
    }
    {   // the kit's pedal: Off leaves the sound alone; RAT and DS-1 change it, stay bounded, and differ from each other
        auto render = [](int type, float gain, float mix) {
            Inst a; a.set(pDist, choice(type, 3)); a.set(pDistGain, gain); a.set(pDistMix, mix);
            a.set(pSeq, choice(2, 3)); a.run(2.0); return a;
        };
        Inst off = render(0, 0.5f, 1.0f), ref; ref.set(pSeq, choice(2, 3)); ref.run(2.0);
        bool same = true; for (size_t i = 0; i < off.L.size(); ++i) same &= off.L[i] == ref.L[i];
        Inst rat = render(1, 0.8f, 1.0f), ds1 = render(2, 0.8f, 1.0f);
        bool diffR = false, diffD = false, diffRD = false, bounded = true;
        for (size_t i = 0; i < rat.L.size(); ++i)
        {
            diffR |= std::fabs(rat.L[i] - ref.L[i]) > 1e-3f; diffD |= std::fabs(ds1.L[i] - ref.L[i]) > 1e-3f;
            diffRD |= std::fabs(rat.L[i] - ds1.L[i]) > 1e-3f;
            bounded &= std::isfinite(rat.L[i]) && std::isfinite(ds1.L[i]) && std::fabs(rat.L[i]) <= 1.0f && std::fabs(ds1.L[i]) <= 1.0f;
        }
        check(same, "Dist Off: the kit sounds exactly as without the pedal");
        check(diffR && diffD && diffRD && bounded, "Dist RAT / DS-1: both change the sound, differ, stay within full scale");
        Inst dry = render(1, 0.8f, 0.0f); bool mix0 = true;
        for (size_t i = 0; i < dry.L.size(); ++i) mix0 &= std::fabs(dry.L[i] - ref.L[i]) < 1e-4f;
        check(mix0, "Dist Mix 0 %: the clean kit");
    }
    {   // two instances do not share anything
        Inst a, b; b.set(pKit, choice(1, 3));
        a.note(36, 100); a.run(0.3); b.note(36, 100); b.run(0.3);
        Inst c; c.note(36, 100); c.run(0.3);
        bool same = true; for (size_t i = 0; i < a.L.size(); ++i) same &= a.L[i] == c.L[i];
        check(same, "two instances: a second one with another kit does not change the first one's sound");
    }
    {   // extreme settings stay finite and bounded
        Inst a; srand(7); bool ok = true;
        a.set(pSeq, choice(2, 3));
        for (int round = 0; round < 150 && ok; ++round)
        {
            for (int k = 0; k < 12; ++k) { const int i = rand() % 57; a.set(i, (rand() % 3 == 0) ? (float)(rand() % 2) : (float)rand() / RAND_MAX); }
            a.set(pMaster, 0.87f);
            a.L.clear(); a.R.clear(); a.run(0.25);
            for (size_t i = 0; i < a.L.size(); ++i) ok &= std::isfinite(a.L[i]) && std::fabs(a.L[i]) <= 1.0f && std::isfinite(a.R[i]) && std::fabs(a.R[i]) <= 1.0f;
        }
        check(ok, "150 random extreme sound settings: output finite and within full scale");
    }
    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

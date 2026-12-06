// test_plastic_acid.cpp - Plastic Acid's step sequencer, keys, pedals, Free, Q-Links. Exit code = number of failures.
// Parameters are found by name, so the test follows any renumbering.
//   g++ -O2 -std=c++17 -Iframework gonzi/tools/test_plastic_acid.cpp -o .sdk-tools/test_plastic_acid -ldl
//   .sdk-tools/test_plastic_acid "plugins/Plastic Acid/build/native/plastic-acid.so"
#include <dlfcn.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "mpc_vst2_abi.h"
static VstTimeInfo g_time; static double g_sr = 44100.0; static int g_auto = 0;
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float)
{ if (op == audioMasterVersion) return 2400; if (op == audioMasterGetTime) return (VstIntPtr)&g_time; if (op == audioMasterAutomate) ++g_auto; return 0; }
typedef AEffect* (*Main)(audioMasterCallback);
static Main g_main; static int fails = 0;
static void check(bool ok, const char* what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
static int SEQ, PAT, STEPS, WRITE, CLEAR, POS, NOTE, OCT, TIME, ACC, SLIDE, RND, SHL, SHR, CPY, PST, TONE, MIX, AG, DRIVE, DTYPE,
           CUTOFF, RESO, SUB, CASE, PAGE, Q1;
static int find(AEffect* fx, const char* name)
{
    for (int i = 0; i < fx->numParams; ++i) { char b[64] = {0}; fx->dispatcher(fx, effGetParamName, i, 0, b, 0); if (std::string(b) == name) return i; }
    return -1;
}
static int idx(AEffect* fx, const char* name)
{
    const int i = find(fx, name);
    if (i < 0) { printf("FAIL  no parameter named %s\n", name); ++fails; return 0; }
    return i;
}
struct Inst {
    AEffect* fx; double pos = 0; bool playing = false; std::vector<float> out;
    Inst() { fx = g_main(host); fx->dispatcher(fx, effOpen, 0, 0, nullptr, 0); fx->dispatcher(fx, effSetSampleRate, 0, 0, nullptr, (float)g_sr);
             fx->dispatcher(fx, effSetBlockSize, 0, 128, nullptr, 0); fx->dispatcher(fx, effMainsChanged, 0, 1, nullptr, 0); }
    void set(int i, float n) { fx->setParameter(fx, i, n); }
    float get(int i) { return fx->getParameter(fx, i); }
    int choice(int i, int n) { return (int)lround(get(i) * (n - 1)); }
    void note(int n, int vel) {
        static VstMidiEvent m; memset(&m, 0, sizeof m); m.type = kVstMidiType; m.byteSize = sizeof m;
        m.midiData[0] = (char)(vel ? 0x90 : 0x80); m.midiData[1] = (char)n; m.midiData[2] = (char)vel;
        static char store[sizeof(VstEvents) + sizeof(VstEvent*)]; VstEvents* e = (VstEvents*)store; e->numEvents = 1; e->events[0] = (VstEvent*)&m;
        fx->dispatcher(fx, effProcessEvents, 0, 0, e, 0); }
    void run(double beats) {            // 128 bpm
        const double bps = 128.0 / 60 / g_sr; float l[128], r[128]; float* o[2] = {l, r};
        for (double end = pos + beats / bps; pos < end; pos += 128) {
            g_time.tempo = 128; g_time.sampleRate = g_sr; g_time.ppqPos = pos * bps; g_time.flags = kVstTempoValid | kVstPpqPosValid | (playing ? kVstTransportPlaying : 0);
            fx->processReplacing(fx, nullptr, o, 128); for (float v : l) out.push_back(v); } }
    void blocks(int n) { bool p = playing; playing = false; double keep = pos; run(n * 128 * 128.0 / 60 / g_sr); pos = keep; playing = p; }
    std::vector<int> pattern() { std::vector<int> v; for (int s = 0; s < 16; ++s) v.push_back(choice(NOTE + s, 13) | choice(OCT + s, 3) << 4 | (choice(TIME + s, 3) != 2) << 6 | (get(ACC + s) > 0.5f) << 7 | (get(SLIDE + s) > 0.5f) << 8); return v; }
    float rms(size_t a, size_t b) { double s = 0; for (size_t i = a; i < b && i < out.size(); ++i) s += out[i] * out[i]; return (float)sqrt(s / (double)(b - a)); }
    float peak(size_t from) { float p = 0; for (size_t i = from; i < out.size(); ++i) p = fmaxf(p, fabsf(out[i])); return p; }
};
static double f0(const std::vector<float>& x, size_t at, int n = 4096) {
    double best = 0; int lag = 0; for (int l = 150; l < 1200; ++l) { double a = 0; for (int i = 0; i < n; ++i) a += x[at + i] * x[at + i + l]; if (a > best) { best = a; lag = l; } } return g_sr / lag; }
int main(int, char** argv)
{
    void* lib = dlopen(argv[1], RTLD_NOW); g_main = (Main)dlsym(lib, "VSTPluginMain");
    {
        AEffect* fx = g_main(host);
        SEQ = idx(fx, "Seq"); PAT = idx(fx, "Pattern"); STEPS = idx(fx, "Steps"); WRITE = idx(fx, "Write"); CLEAR = idx(fx, "Clear");
        POS = idx(fx, "Pos"); NOTE = idx(fx, "S1 Note"); OCT = idx(fx, "S1 Oct"); TIME = idx(fx, "S1 Time"); ACC = idx(fx, "S1 Acc");
        SLIDE = idx(fx, "S1 Slide"); RND = idx(fx, "Random"); SHL = idx(fx, "Shift <"); SHR = idx(fx, "Shift >"); CPY = idx(fx, "Copy");
        PST = idx(fx, "Paste"); TONE = idx(fx, "Dist Tone"); MIX = idx(fx, "Dist Mix"); AG = idx(fx, "Auto Gain"); DRIVE = idx(fx, "Drive");
        DTYPE = idx(fx, "Drive Type"); CUTOFF = idx(fx, "Cutoff"); RESO = idx(fx, "Reso"); SUB = idx(fx, "Sub"); CASE = idx(fx, "Case");
        PAGE = idx(fx, "Page"); Q1 = idx(fx, "Q1");
        char nm[64] = {0}; fx->dispatcher(fx, effGetEffectName, 0, 0, nm, 0);
        check(std::string(nm) == "Plastic Acid", "the plugin is called Plastic Acid");
        check(find(fx, "S1 Gate") < 0 && find(fx, "Source") < 0 && find(fx, "Seed") < 0 && fx->numParams == 290,
              "290 parameters: the old gate row, Source, Seed, Length, Mutate are gone");
    }
    Inst a;
    printf("%d parameters, %d programs\n", a.fx->numParams, a.fx->numPrograms);
    auto p1 = a.pattern();
    check(p1[0] == (9 | 0 << 4 | 64 | 128) && !(p1[4] & 64) && (p1[2] & 256), "pattern 1 is the factory line (A down accented, step 5 a rest, step 3 slides)");
    // play it with the transport: Seq = Song, Source = Pattern
    a.set(SEQ, 2 / 3.0f); a.playing = true; g_auto = 0;
    a.run(0.20);
    check(a.choice(POS, 17) == 1, "running light on step 1 during the first step");
    check(fabs(f0(a.out, 2000) - 55.0) < 1.0, "step 1 sounds A1 (55 Hz)");
    a.run(0.25 * 5 - 0.20 + 0.1);
    check(a.choice(POS, 17) == 6, "running light on step 6 after five steps");
    check(g_auto >= 6, "the host was told about the light");
    a.playing = false; a.run(0.25);
    check(a.choice(POS, 17) == 0, "light out when the transport stops");
    // steps = 4: the pattern wraps after four
    a.set(STEPS, 3 / 15.0f); a.pos = 0; a.playing = true; a.run(0.25 * 5 + 0.1);
    check(a.choice(POS, 17) == 2, "with Steps = 4 the sixth step played is step 2");
    a.playing = false; a.run(0.25); a.set(STEPS, 1.0f);
    // pattern 2 differs, an edit in it survives going away and back
    a.set(PAT, 1 / 7.0f); a.blocks(2);
    auto p2 = a.pattern();
    check(p2 != p1, "pattern 2 shows different steps");
    a.set(NOTE + 0, 7 / 12.0f); a.set(ACC + 0, 1.0f); a.blocks(2);
    auto p2e = a.pattern();
    a.set(PAT, 0.0f); a.blocks(2);
    check(a.pattern() == p1, "back on pattern 1: unchanged");
    a.set(PAT, 1 / 7.0f); a.blocks(2);
    check(a.pattern() == p2e, "pattern 2 kept its edit");
    // notes 12..19 choose the pattern
    a.note(12 + 4, 100); a.blocks(2); a.note(12 + 4, 0);
    check(a.choice(PAT, 8) == 4, "note 16 selects pattern 5");
    // write: three notes into pattern 5, then stop writing by hand
    a.set(WRITE, 1.0f); a.blocks(2);
    check(a.choice(POS, 17) == 1, "Write: the light shows step 1");
    a.note(40, 120); a.blocks(2); a.note(40, 0); a.blocks(2);
    a.note(55, 60); a.blocks(2); a.note(55, 0); a.blocks(2);
    a.note(24, 60); a.blocks(2); a.note(24, 0); a.blocks(2);
    auto w = a.pattern();
    check(w[0] == (4 | 1 << 4 | 64 | 128) && w[1] == (7 | 2 << 4 | 64) && w[2] == (0 | 0 << 4 | 64), "Write stored E mid accented, G up, C down");
    check(a.choice(POS, 17) == 4, "Write: the light moved to step 4");
    a.set(STEPS, 4 / 15.0f); a.blocks(2);
    a.note(36, 60); a.blocks(2); a.note(36, 0); a.note(38, 60); a.blocks(2); a.note(38, 0); a.blocks(2);
    check(a.get(WRITE) < 0.5f && a.choice(POS, 17) == 0, "Write turns itself off after the last step (Steps = 5)");
    auto p5 = a.pattern();
    // clear pattern 3
    a.set(PAT, 2 / 7.0f); a.blocks(2); a.set(CLEAR, 1.0f); a.blocks(2); a.set(CLEAR, 0.0f); a.blocks(2);
    bool empty = true; for (int v : a.pattern()) if (v & 64) empty = false;
    check(empty, "Clear empties the pattern shown");
    size_t mark = a.out.size(); a.pos = 0; a.playing = true; a.run(4); a.playing = false; a.run(0.25);
    check(a.peak(mark + 20000) < 1e-4f, "an empty pattern is silent");
    // Random into pattern 4
    a.set(PAT, 3 / 7.0f); a.blocks(2); auto p4 = a.pattern();
    a.set(RND, 1.0f); a.blocks(2);
    auto p4c = a.pattern(); int gates = 0; for (int v : p4c) gates += (v >> 6) & 1;
    check(p4c != p4 && gates >= 5, "Random writes a line into pattern 4");
    // save, load into a new instance
    void* chunk = nullptr; VstIntPtr n = a.fx->dispatcher(a.fx, effGetChunk, 0, 0, &chunk, 0);
    std::vector<char> saved((char*)chunk, (char*)chunk + n);
    Inst b; b.fx->dispatcher(b.fx, effSetChunk, 0, (VstIntPtr)saved.size(), saved.data(), 0); b.blocks(2);
    check(b.choice(PAT, 8) == 3 && b.pattern() == p4c, "new instance after load: pattern 4 shown, as Random wrote it");
    b.set(PAT, 4 / 7.0f); b.blocks(2); check(b.pattern() == p5 && b.choice(STEPS, 16) == 4, "loaded pattern 5 = what Write stored, 5 steps");
    b.set(PAT, 1 / 7.0f); b.blocks(2); check(b.pattern() == p2e, "loaded pattern 2 = the edited one");
    b.set(PAT, 0.0f); b.blocks(2); check(b.pattern() == p1, "loaded pattern 1 = the factory line");
    // a program change leaves the patterns alone
    b.fx->dispatcher(b.fx, effSetProgram, 0, 3, nullptr, 0); b.blocks(2);
    check(b.pattern() == p1, "a program changes the sound, not the pattern");
    b.fx->dispatcher(b.fx, effSetProgram, 0, 7, nullptr, 0); b.blocks(2);
    check(b.choice(SEQ, 4) == 1, "program 8 (Keys: Hold Pad) selects Keys mode");
    // a program covers the step parameters too: the plugin puts the pattern back
    b.set(PAT, 1 / 7.0f); b.blocks(2);
    b.fx->dispatcher(b.fx, effSetProgram, 0, 12, nullptr, 0); b.blocks(3);
    check(b.choice(PAT, 8) == 1 && b.pattern() == p2e && b.get(SUB) > 0.4f, "Wobble (Sub 45) keeps the pattern shown and its steps");
    b.set(PAT, 4 / 7.0f); b.blocks(2); check(b.pattern() == p5, "and the other patterns");
    b.fx->dispatcher(b.fx, effSetProgram, 0, 0, nullptr, 0); b.blocks(3);
    check(b.get(SUB) < 0.01f && b.pattern() == p5 && b.choice(PAT, 8) == 4, "program 1 turns the sub back off and still keeps the pattern");
    b.fx->dispatcher(b.fx, effSetProgram, 0, 0, nullptr, 0); b.blocks(3);
    check(b.pattern() == p5, "choosing the same program again keeps it too");

    // ---- 1.3.0 ----
    const size_t STEP = (size_t)(0.25 * 60.0 / 128.0 * g_sr);          // one 1/16 at 128 bpm
    auto tieRun = [&](int t2, int t3, int t1) {                          // steps: A, t2, t3, rest; returns rms of step 3
        Inst c; c.set(SEQ, 2 / 3.0f); c.set(CLEAR, 1.0f); c.blocks(2); c.set(CLEAR, 0.0f); c.blocks(2);
        c.set(NOTE + 0, 9 / 12.0f); c.set(TIME + 0, t1 * 0.5f); c.set(TIME + 1, t2 * 0.5f); c.set(TIME + 2, t3 * 0.5f);
        c.set(STEPS, 3 / 15.0f); c.blocks(2);
        size_t m = c.out.size(); c.playing = true; c.run(1.0);
        return std::vector<float>{c.rms(m + 2 * STEP + STEP / 2, m + 3 * STEP - 200), c.rms(m + 3 * STEP + STEP / 2, m + 4 * STEP - 200)};
    };
    auto tied = tieRun(1, 1, 0), rested = tieRun(2, 2, 0), lone = tieRun(1, 1, 2);
    check(tied[0] > 0.002f && rested[0] < 1e-4f, "Note + Tie + Tie: the A still sounds in step 3 (with rests it is silent)");
    check(tied[1] < 1e-3f, "and it stops in the rest after the ties");
    check(lone[0] < 1e-4f, "a tie after a rest is a rest");
    // tools
    Inst d; d.blocks(2); auto q1 = d.pattern();
    d.set(SHL, 1.0f); d.blocks(2); d.set(SHL, 0.0f); d.blocks(2); auto ql = d.pattern();
    check(ql[0] == q1[1] && ql[15] == q1[0], "Shift < moves every step one to the left");
    d.set(SHR, 1.0f); d.blocks(2); d.set(SHR, 0.0f); d.blocks(2);
    check(d.pattern() == q1, "Shift > moves it back");
    d.set(CPY, 1.0f); d.blocks(2); d.set(CPY, 0.0f); d.blocks(2);
    d.set(PAT, 5 / 7.0f); d.blocks(2); d.set(PST, 1.0f); d.blocks(2); d.set(PST, 0.0f); d.blocks(2);
    check(d.pattern() == q1, "Copy on pattern 1, Paste on pattern 6: the same steps");
    d.set(RND, 1.0f); d.blocks(2); d.set(RND, 0.0f); d.blocks(2); auto r1 = d.pattern();
    d.set(RND, 1.0f); d.blocks(2); d.set(RND, 0.0f); d.blocks(2); auto r2 = d.pattern();
    int g1 = 0, ties = 0; for (int s = 0; s < 16; ++s) { g1 += (r1[s] >> 6) & 1; ties += d.choice(TIME + s, 3) == 1; }
    check(r1 != q1 && r2 != r1 && g1 >= 5, "Random writes a new line each press");
    d.set(PAT, 0.0f); d.blocks(2);
    check(d.pattern() == q1, "and only into the pattern shown");
    // a tie survives save and load
    d.set(PAT, 5 / 7.0f); d.blocks(2); d.set(TIME + 1, 0.0f); d.set(TIME + 2, 0.5f); d.blocks(2);
    void* ch = nullptr; VstIntPtr cn = d.fx->dispatcher(d.fx, effGetChunk, 0, 0, &ch, 0);
    std::vector<char> sv((char*)ch, (char*)ch + cn);
    Inst e; e.fx->dispatcher(e.fx, effSetChunk, 0, (VstIntPtr)sv.size(), sv.data(), 0); e.blocks(2);
    e.set(PAT, 5 / 7.0f); e.blocks(2);
    check(e.choice(TIME + 2, 3) == 1 && e.choice(TIME + 1, 3) == 0, "a tie is saved with the pattern");
    // distortions: each type sounds, stays bounded; Mix 0 = clean; Auto Gain keeps the clean level
    auto render = [&](int type, float drive, float mix, bool ag, float tone) {
        Inst f; f.set(DRIVE, drive); f.set(DTYPE, type / 5.0f); f.set(MIX, mix); f.set(AG, ag ? 1.0f : 0.0f); f.set(TONE, 0.5f + 0.5f * tone);
        f.set(SEQ, 2 / 3.0f); f.blocks(2); f.playing = true; f.run(4.0); return f.out; };
    auto clean = render(2, 0.0f, 1.0f, false, 0.0f);
    auto lvl = [](const std::vector<float>& v) { double s = 0; for (float x : v) s += x * x; return 10 * log10(s / v.size() + 1e-20); };
    auto pk = [](const std::vector<float>& v) { float p = 0; bool fin = true; for (float x : v) { p = fmaxf(p, fabsf(x)); fin &= std::isfinite(x); } return fin ? p : 99.0f; };
    const char* names[6] = {"Off", "Soft", "Rodent", "Orange", "Fuzz", "Crush"};
    for (int t = 1; t <= 5; ++t) {
        auto v = render(t, 0.7f, 1.0f, false, 0.0f), w = render(t, 0.7f, 1.0f, true, 0.0f), z = render(t, 1.0f, 1.0f, false, 1.0f);
        double diff = 0; for (size_t i = 0; i < v.size(); ++i) diff += fabs(v[i] - clean[i]);
        char msg[160]; snprintf(msg, sizeof msg, "%-5s: changes the sound, peak %.2f / %.2f (full, bright), %+.1f dB; Auto Gain %+.1f dB from clean",
                                names[t], pk(v), pk(z), lvl(v) - lvl(clean), lvl(w) - lvl(clean));
        check(diff > 1.0 && pk(v) < 2.0f && pk(z) < 4.0f && fabs(lvl(w) - lvl(clean)) < 3.0, msg);
    }
    {   // every pedal sounds its own way (1.0.0: a wrong clamp once made three of them the same)
        std::vector<std::vector<float>> all; for (int t = 1; t <= 5; ++t) all.push_back(render(t, 0.7f, 1.0f, false, 0.0f));
        bool distinct = true;
        for (int i = 0; i < 5; ++i) for (int j = i + 1; j < 5; ++j) { double d = 0; for (size_t k = 0; k < all[i].size(); ++k) d += fabs(all[i][k] - all[j][k]); distinct &= d > 1.0; }
        check(distinct, "the five pedals all sound different");
    }
    auto m0 = render(2, 0.8f, 0.0f, false, 0.0f);
    check(m0 == clean, "Rodent with Mix 0 is the clean sound, to the bit");

    // ---- 1.5.0: Seq = Free plays the pattern at once, MPC stopped; a fresh instance plays its pattern (Source = Pattern)
    {
        Inst g; g.blocks(2);
        g.set(SEQ, 1.0f); g.blocks(2);                    // Free (fourth choice), transport stopped
        size_t m = g.out.size(); g.run(1.0);
        check(g.rms(m, g.out.size()) > 0.01f && g.choice(POS, 17) > 0, "Seq = Free plays without the MPC playing, the light runs");
        g.set(SEQ, 0.0f); g.blocks(4); size_t m2 = g.out.size(); g.run(0.5);
        check(g.rms(m2 + 4000, g.out.size()) < 1e-3f, "Seq = Off stops it");
        g.set(CASE, 3 / 4.0f); g.blocks(2); g.fx->dispatcher(g.fx, effSetProgram, 0, 3, nullptr, 0); g.blocks(4);
        check(g.choice(CASE, 5) == 3, "a program keeps the case colour");
    }

    // ---- 1.6.0: the Q-Link relays follow the page shown
    {
        Inst q; q.blocks(2);
        q.set(Q1 + 2, 7 / 12.0f); q.blocks(2);
        check(q.choice(NOTE + 2, 13) == 7, "page Sequence: Q-Link 3 sets step 3's note");
        auto pat = q.pattern();
        q.set(PAGE, 0.5f); q.blocks(2);
        check(fabsf(q.get(Q1) - q.get(CUTOFF)) < 1e-4f, "page Sound: Q-Link 1 shows the cutoff");
        q.set(Q1, 0.8f); q.blocks(2);
        check(fabsf(q.get(CUTOFF) - 0.8f) < 1e-4f && q.pattern() == pat, "page Sound: Q-Link 1 turns the cutoff, the notes stay");
        q.set(RESO, 0.25f); q.blocks(2);
        check(fabsf(q.get(Q1 + 1) - 0.25f) < 1e-4f, "the resonance moved on the screen: Q-Link 2 follows");
        q.fx->dispatcher(q.fx, effSetProgram, 0, 1, nullptr, 0); q.blocks(4);
        check(q.choice(PAGE, 3) == 1 && q.pattern() == pat && fabsf(q.get(Q1) - q.get(CUTOFF)) < 1e-4f,
              "a program keeps the page and the pattern, the relays agree with their targets");
        q.set(PAGE, 0.0f); q.blocks(2);
        check(fabsf(q.get(Q1 + 2) - q.get(NOTE + 2)) < 1e-4f, "back on Sequence: the relays show the notes again");
    }
    // ---- 1.8.1: the keys work as plain buttons (no ResetOnGestureEnd on the One) and put themselves back off
    {
        Inst k; k.blocks(2);
        auto p0 = k.pattern(); g_auto = 0;
        k.set(CLEAR, 1.0f); k.set(CLEAR, 0.0f); k.blocks(2);               // pressed and released between two blocks
        auto pc = k.pattern(); bool empty = true; for (int v : pc) empty &= !(v & 64) && (v & 15) == 0;
        check(empty && pc != p0, "Clear pressed and released inside one block still empties the pattern");
        k.set(RND, 1.0f); k.blocks(2);                                      // a toggle-style button left on
        check(k.pattern() != pc && k.get(RND) < 0.5f && g_auto > 0, "Random acts and puts itself back off (host told)");
        auto pr = k.pattern();
        k.blocks(4);
        check(k.pattern() == pr, "nothing more happens while no key is pressed");
        k.set(SHL, 1.0f); k.blocks(2);
        auto ps = k.pattern();
        check(ps[0] == pr[1] && ps[15 % 16] == pr[0] && k.get(SHL) < 0.5f, "Shift < moves every step left once, then goes off");
        k.set(SHL, 1.0f); k.blocks(2);
        check(k.pattern()[0] == pr[2], "a second tap on Shift < moves them again");
        k.fx->dispatcher(k.fx, effSetProgram, 0, 2, nullptr, 0); k.blocks(4);
        auto pp = k.pattern(); k.blocks(2);
        check(pp == k.pattern(), "a program change presses no key");
    }
    // ---- 1.8.1: Free keeps its own clock, whatever the MPC's transport says
    {
        Inst f; f.set(SEQ, 1.0f); f.playing = true;
        f.out.clear();
        // the host claims to play but its position never moves: Free must still walk through the steps
        const double bps = 128.0 / 60 / g_sr; float l[128], r[128]; float* o[2] = {l, r}; int seen = 0, last = -1;
        for (int b = 0; b < 400; ++b) {
            g_time.tempo = 128; g_time.sampleRate = g_sr; g_time.ppqPos = 0.0; g_time.flags = kVstTempoValid | kVstPpqPosValid | kVstTransportPlaying;
            f.fx->processReplacing(f.fx, nullptr, o, 128);
            const int p = f.choice(POS, 17); if (p != last) { ++seen; last = p; }
        }
        (void)bps;
        check(seen >= 10, "Free walks through the steps on its own clock while the MPC's position stands still");
    }
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails;
}

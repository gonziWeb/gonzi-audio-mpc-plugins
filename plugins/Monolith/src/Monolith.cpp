// Monolith - a guitar multi-effect for the MPC, by Gonzi Audio
//
// Eight blocks in a row, like the pedals and amp of a rig (or a Zoom-style multi-effect). For each
// block you choose a type (a family: overdrive, fuzz, amp, cabinet, delay...), then a model in that
// family's list, then its settings. The order of the blocks is the order of the signal.
//
//   input (L+R, Left or Right) -> Input trim -> DI Comp (optional treble lift for a guitar plugged
//     straight into the MPC's line input) -> [tuner listens here]
//     -> Block 1 -> ... -> Block 8
//     -> Output -> soft limiter (rounds off peaks above -3 dBFS) -> both outputs
//
// Block types, in the order of the Type choice (saved in projects: only ever append):
//   Off        nothing
//   Gate       noise gate                                              Thresh, Release
//   NAM Amp    a Neural Amp Modeler capture (.nam) of an amp or a rig   Gain, Size, Bass, Mid, Treble   (+ file)
//   IR         a cabinet impulse response (.wav), zero latency          Lo Cut, Hi Cut, Mix             (+ file)
//   EQ         bass / sweepable mid / treble                           Bass, Mid, Mid Freq, Treble
//   Drive      overdrives and boosts (10 models)                       Drive, Tone, Bass, Mix
//   Delay      delays (8 models)                                       Time, Feedback, Tone, Mix, Mod, Sync
//   Reverb     reverbs (8 models), stereo                              Decay, Damp, Mix, PreDelay, Low Cut, Mod
//   NAM Pedal  a Neural Amp Modeler capture of a pedal                  Gain, Size                      (+ file)
//   Mod        modulations (12 models)                                 Rate, Depth, Color, Mix, Sync
//   Dist       fuzzes and distortions (12 models)                      Gain, Tone, Bass, Bias, Mix
//   Amp        amp models (13)                                         Gain, Bass, Mid, Treble, Presence, Master, Depth, Sag
//   Cab        cabinet models (10)                                     Mic, Room, Lo Cut, Hi Cut
//   Comp       compressors (5)                                         Sustain, Attack, Tone, Mix
//   Wah        wahs and envelope filters (5)                           Pedal, Range, Q, Sens, Mix
// The built-in models live in fx_*.h; rig_dsp.h has the gate, the EQ, the convolver and the tuner.
// The NAM blocks and the IR block play files from the plugin's Content/ folder (see below).
// Up to 0.5.0 Drive, Delay, Reverb and Mod were four generic circuits with presets; 1.0 replaced
// them with the model lists (a 0.5 project opens with the same block types).
//
// The signal is mono through the chain (a guitar is mono); a stereo block (Reverb, Ping Pong delay,
// Wide Chorus, Dimension, Rotary) makes it stereo, and a later mono block folds it back to mono.
//
// Files: every .nam and .wav in the plugin's Content/ folder on the drive is listed (Content/NAM
// and Content/IR are the suggested places; sub-folders are fine). The list is read when the plugin
// is added to a track, so reload the project after copying new files.
//
// Threads: files (and the cabinet models' impulse responses) are built by a worker thread or by
// prepare(), never by process(). A loaded model or impulse response is handed to the audio thread
// through a three-state flag per block (0 idle, 1 new object waiting, 2 old object waiting to be
// freed), so process() never allocates, frees or locks.
//
// Tuner (0.5.0): with the Tuner switch on, the worker thread measures the pitch of the input ten
// times a second and writes it into two read-only parameters, Note and Cents, which is how it
// reaches the screen (a plugin cannot draw: the skin shows Note as text and Cents as a needle).

#ifndef _FILE_OFFSET_BITS
  #define _FILE_OFFSET_BITS 64       // before any system header: 64-bit readdir / stat on the 32-bit MPCs
#endif

#include "mpc_plugin.h"
#include "dsp/wav.h"

#include "nam_bridge.h"
#include "rig_dsp.h"
#include "fx_amp.h"
#include "fx_cab.h"
#include "fx_pedals.h"
#include "fx_time.h"
#include "fx_octave.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <dirent.h>
#include <sys/stat.h>
#if defined(__linux__)
  #include <dlfcn.h>
#endif
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr char kUid[5] = "GMdM";   // must match plugin.json "uid"; never change after release

constexpr int kSlots = 8;
constexpr int kKnobs = 8;
constexpr int kMaxChunk = 512;

// Block types. The order is saved in projects and wired into the skin (tools/make_skin.py): only ever append.
enum Type { kOff = 0, kGate, kNam, kIr, kEq, kDrive, kDelay, kReverb, kPedal, kMod, kDist, kAmp, kCab, kComp, kWah,
            kOctave,       // 1.6 (appended: a choice parameter keeps its index in saved states)
            kNumTypes };
const std::vector<std::string> kTypeNames = { "Off", "Gate", "NAM Amp", "IR", "EQ", "Drive", "Delay", "Reverb", "NAM Pedal",
                                              "Mod", "Dist", "Amp", "Cab", "Comp", "Filter", "Octave" };   // "Filter" was "Wah" up to 1.9 (same index)

// Parameters. The order is permanent (projects store values by position and by id): only ever append.
//   0..3     Output, Input, In Chan, Quality
//   4..51    blocks 1-6: Type, File, On, Level, K1..K4                 (0.1.0)
//   52       DI Comp                                                   (0.3.0)
//   53..55   Tuner, Note, Cents                                        (0.5.0)
//   56..71   blocks 7-8: Type, File, On, Level, K1..K4                 (1.0.0)
//   72..103  K5..K8 of blocks 1-8                                      (1.0.0)
//   104      In Level (read-only meter), 105 Auto Level                (1.2.0)
//   106      Selected (which block the screen edits), 107 Pick Type, 108 Pick Model   (1.2.0)
//            The two Pick parameters are relays for the screen's pickers: one set of buttons serves every
//            block; the plugin copies them to the selected block's Type / File and back.
enum GlobalParam { kOutput = 0, kInput, kInChan, kQuality, kNumGlobals };
enum SlotParam { kType = 0, kFile, kOn, kLevel, kK1, kK2, kK3, kK4, kK5, kK6, kK7, kK8, kSlotParams };
constexpr int kDiComp = 52, kTuner = 53, kTuneNote = 54, kTuneCents = 55;
constexpr int kBase78 = 56, kBaseK5 = 72, kNumParamsTotal = 104;          // the blocks' parameters end here
constexpr int kInLevel = 104, kAutoLevel = 105;                         // 1.2.0
constexpr int kSelected = 106, kPickType = 107, kPickModel = 108;       // 1.2.0
// 1.12: 109-116 Q1-Q8, relays for the Q-Links: Q-Link n turns knob n of the block shown on the screen (the selected
// block). Their names follow that block's knob names.
constexpr int kQ1 = 109, kNumQ = 8;
// 1.13: 117 Model Page, the page of the MODEL picker (16 models a page). The plugin turns it to the page of the shown
// block's model when another block, type or model is chosen; the arrows on the screen turn it by hand.
constexpr int kModelPage = 117, kPageSize = 16, kMaxPages = 8;
constexpr float kAutoTargetDb = -12.0f;                                 // Auto Level puts the input's peaks here
inline int slotParam(int slot, int which)
{
    if (which < kK5) return slot < 6 ? kNumGlobals + slot * 8 + which : kBase78 + (slot - 6) * 8 + which;
    return kBaseK5 + slot * 4 + (which - kK5);
}
// The other way round: which block and which of its parameters a parameter number is. False for the globals.
inline bool slotOf(int index, int& slot, int& which)
{
    if (index >= kNumGlobals && index < kDiComp) { slot = (index - kNumGlobals) / 8; which = (index - kNumGlobals) % 8; return true; }
    if (index >= kBase78 && index < kBaseK5)     { slot = 6 + (index - kBase78) / 8; which = (index - kBase78) % 8; return true; }
    if (index >= kBaseK5 && index < kNumParamsTotal) { slot = (index - kBaseK5) / 4; which = kK5 + (index - kBaseK5) % 4; return true; }
    return false;
}
constexpr int kTunerRing = 4096, kTunerWindow = 3072;          // samples at half the host rate (139 ms)

// What the eight knobs of a block mean for each type: name ("" = unused) and default position (0..1).
struct KnobSpec { const char* name; float def; };
const KnobSpec kKnob[kNumTypes][kKnobs] = {
    /* Off    */ { { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 } },
    /* Gate   */ { { "Thresh", 0.43f }, { "Release", 0.59f }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 } },
    /* NAM    */ { { "Gain", 0.5f }, { "Size", 0.0f }, { "Bass", 0.5f }, { "Mid", 0.5f }, { "Treble", 0.5f }, { "", 0 }, { "", 0 }, { "", 0 } },
    /* IR     */ { { "Lo Cut", 0.0f }, { "Hi Cut", 1.0f }, { "Mix", 1.0f }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 } },
    /* EQ     */ { { "Bass", 0.5f }, { "Mid", 0.5f }, { "Mid Freq", 0.5f }, { "Treble", 0.5f }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 } },
    /* Drive  */ { { "Drive", 0.5f }, { "Tone", 0.5f }, { "Bass", 0.5f }, { "Mix", 1.0f }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 } },
    /* Delay  */ { { "Time", 0.55f }, { "Feedback", 0.35f }, { "Tone", 0.6f }, { "Mix", 0.25f }, { "Mod", 0.25f }, { "Sync", 0.0f }, { "", 0 }, { "", 0 } },
    /* Reverb */ { { "Decay", 0.5f }, { "Damp", 0.5f }, { "Mix", 0.22f }, { "PreDelay", 0.1f }, { "Low Cut", 0.25f }, { "Mod", 0.3f }, { "", 0 }, { "", 0 } },
    /* Pedal  */ { { "Gain", 0.5f }, { "Size", 0.0f }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 } },
    /* Mod    */ { { "Rate", 0.4f }, { "Depth", 0.5f }, { "Color", 0.2f }, { "Mix", 0.5f }, { "Sync", 0.0f }, { "", 0 }, { "", 0 }, { "", 0 } },
    /* Dist   */ { { "Gain", 0.5f }, { "Tone", 0.5f }, { "Bass", 0.5f }, { "Mix", 1.0f }, { "Bias", 0.0f }, { "", 0 }, { "", 0 }, { "", 0 } },
    /* Amp    */ { { "Gain", 0.5f }, { "Bass", 0.5f }, { "Mid", 0.5f }, { "Treble", 0.5f }, { "Presence", 0.5f }, { "Master", 0.5f }, { "Depth", 0.3f }, { "Sag", 0.5f } },
    /* Cab    */ { { "Mic", 0.25f }, { "Room", 0.1f }, { "Lo Cut", 0.0f }, { "Hi Cut", 1.0f }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 } },
    /* Comp   */ { { "Sustain", 0.5f }, { "Attack", 0.5f }, { "Tone", 0.5f }, { "Mix", 1.0f }, { "", 0 }, { "", 0 }, { "", 0 }, { "", 0 } },
    /* Filter */ { { "Pedal", 0.5f }, { "Range", 0.6f }, { "Q", 0.5f }, { "Mix", 1.0f }, { "Sens", 0.5f }, { "Sync", 0.0f }, { "", 0 }, { "", 0 } },
    /* Octave */ { { "Dry", 0.75f }, { "Oct -1", 0.65f }, { "Oct -2", 0.25f }, { "Oct +1", 0.0f }, { "Tone", 0.45f }, { "Gain", 0.45f }, { "", 0 }, { "", 0 } },
};

// The model list of a built-in type (nullptr / 0 for the others).
inline int modelCount(int t)
{
    switch (t)
    {
        case kDrive:  return fx::kNumOverdrives;
        case kDist:   return fx::kNumDists;
        case kAmp:    return fx::kNumAmps;
        case kCab:    return fx::kNumCabs;
        case kMod:    return fx::kNumMods;
        case kDelay:  return fx::kNumEchoes;
        case kReverb: return fx::kNumVerbs;
        case kComp:   return fx::kNumComps;
        case kWah:    return fx::kNumWahs;
        case kOctave: return fx::kNumOctaves;
        default:      return 0;
    }
}
inline const char* modelName(int t, int i)
{
    switch (t)
    {
        case kDrive:  return fx::kOverdrives[i].name;
        case kDist:   return fx::kDists[i].name;
        case kAmp:    return fx::kAmps[i].name;
        case kCab:    return fx::kCabs[i].name;
        case kMod:    return fx::kMods[i].name;
        case kDelay:  return fx::kEchoes[i].name;
        case kReverb: return fx::kVerbs[i].name;
        case kComp:   return fx::kComps[i].name;
        case kWah:    return fx::kWahs[i].name;
        case kOctave: return fx::kOctaves[i].name;
        default:      return "";
    }
}

// Transparent up to 0.7 (-3 dBFS), then bends towards 0.99: a loud pick attack is rounded off
// instead of being cut square by the track's converter.
inline float softLimit(float x)
{
    const float a = std::fabs(x);
    if (a <= 0.7f) return x;
    const float y = 0.7f + 0.29f * mpc::dsp::fastTanh((a - 0.7f) * (1.0f / 0.29f));
    return x < 0.0f ? -y : y;
}

inline float expRange(float t, float lo, float hi) { return lo * std::pow(hi / lo, mpc::clamp(t, 0.0f, 1.0f)); }

// Knob position -> real value, one function per meaning so that the audio code and the value text agree.
inline float namGainDb(float k)   { return -24.0f + 48.0f * k; }
inline float cabLoCutHz(float k)  { return expRange(k, 20.0f, 500.0f); }
inline float cabHiCutHz(float k)  { return expRange(k, 2000.0f, 20000.0f); }
inline float gateThreshDb(float k){ return -90.0f + 70.0f * k; }
inline float gateReleaseMs(float k){ return expRange(k, 10.0f, 1000.0f); }
inline float eqGainDb(float k)    { return -15.0f + 30.0f * k; }
inline float eqMidHz(float k)     { return expRange(k, 200.0f, 3000.0f); }
inline float delayTimeMs(float k) { return expRange(k, 20.0f, 2000.0f); }
inline float delayToneHz(float k) { return expRange(k, 800.0f, 14000.0f); }
inline float verbDecaySec(float k){ return expRange(k, 0.3f, 10.0f); }
inline float verbPreMs(float k)   { return 200.0f * k; }
inline float verbLowCutHz(float k){ return expRange(k, 20.0f, 600.0f); }
inline float modRateHz(int model, float k) { return expRange(k, fx::kMods[model].rateLo, fx::kMods[model].rateHi); }
inline float compAttackMs(int model, float k) { return expRange(k, fx::kComps[model].attLoMs, fx::kComps[model].attHiMs); }

std::string fmt(const char* f, double v) { char b[32]; std::snprintf(b, sizeof(b), f, v); return b; }
std::string fmtHz(float hz) { return hz >= 1000.0f ? fmt("%.1f kHz", hz / 1000.0f) : fmt("%.0f Hz", hz); }
std::string fmtDb(float db) { return fmt("%+.1f dB", std::fabs(db) < 0.05f ? 0.0 : db); }
std::string fmtPct(float v) { return fmt("%.0f %%", v * 100.0f); }

struct FileEntry { std::string path, name, sortKey; bool pedal = false; };

// Keep this library loaded until the host process ends. The engine has static objects (its model
// registries, the C++ streams) whose destructors are registered to run at exit; the SDK's Zig
// build has no code that runs them when the library is unloaded, so a host that unloads the
// plugin and exits later would call into memory that is gone (seen as a crash at exit in the
// emulated 32-bit test). Opening ourselves once more with RTLD_NODELETE prevents the unload.
void pinLibrary()
{
#if defined(__linux__)
    static std::once_flag once;
    std::call_once(once, [] {
        Dl_info info;
        if (dladdr(reinterpret_cast<void*>(&pinLibrary), &info) != 0 && info.dli_fname != nullptr)
            dlopen(info.dli_fname, RTLD_NOW | RTLD_NODELETE);
    });
#endif
}

std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }

} // namespace

class Monolith : public mpc::Plugin
{
public:
    Monolith() : mpc::Plugin(makeInfo())
    {
        pinLibrary();
        scanFiles();

        addParam(mpc::floatParam("output", "Output", -60.0f, 12.0f, 0.0f, "dB", 1));     // parameter 0: harmless
        addParam(mpc::floatParam("input", "Input", -24.0f, 36.0f, 0.0f, "dB", 1));     // up to +36 dB since 1.2 (a quiet guitar)
        addParam(mpc::choiceParam("in_chan", "In Chan", { "L+R", "Left", "Right" }, 0));
        addParam(mpc::choiceParam("quality", "Quality", { "Hi-Fi", "Eco" }, 0));
        // a new Monolith: gate, overdrive, amp, cabinet, then free places; blocks 7 and 8 must start Off
        // (a 0.5 project, which has no values for them, then sounds as it did)
        static const int defaultType[kSlots] = { kGate, kDrive, kAmp, kCab, kOff, kOff, kOff, kOff };
        auto addBlock = [this](int s)
        {
            const std::string id = "s" + std::to_string(s + 1) + "_";
            const std::string n = std::to_string(s + 1) + " ";
            const int t = defaultType[s];
            addParam(mpc::choiceParam((id + "type").c_str(), ("Block " + std::to_string(s + 1)).c_str(), kTypeNames, t));
            addParam(mpc::floatParam((id + "file").c_str(), (n + "File").c_str(), 0.0f, 1.0f, 0.0f, "", 3));
            addParam(mpc::boolParam((id + "on").c_str(), (n + "On").c_str(), true));
            addParam(mpc::floatParam((id + "level").c_str(), (n + "Level").c_str(), -24.0f, 24.0f, 0.0f, "dB", 1));
            for (int k = 0; k < 4; ++k)
                addParam(mpc::floatParam((id + "k" + std::to_string(k + 1)).c_str(), (n + "K" + std::to_string(k + 1)).c_str(),
                                         0.0f, 1.0f, kKnob[t][k].def, "", 3));
        };
        for (int s = 0; s < 6; ++s) addBlock(s);
        addParam(mpc::boolParam("di_comp", "DI Comp", false));
        addParam(mpc::boolParam("tuner", "Tuner", false));
        mpc::Param note = mpc::floatParam("tune_note", "Note", 0.0f, 1.0f, 0.0f, "", 3);        // written by the tuner
        mpc::Param cents = mpc::floatParam("tune_cents", "Cents", -50.0f, 50.0f, 0.0f, "", 0);
        note.automatable = cents.automatable = false;
        addParam(note); addParam(cents);
        for (int s = 6; s < kSlots; ++s) addBlock(s);
        for (int s = 0; s < kSlots; ++s)
            for (int k = 4; k < kKnobs; ++k)
            {
                const std::string id = "s" + std::to_string(s + 1) + "_k" + std::to_string(k + 1);
                const std::string n = std::to_string(s + 1) + " K" + std::to_string(k + 1);
                addParam(mpc::floatParam(id.c_str(), n.c_str(), 0.0f, 1.0f, kKnob[defaultType[s]][k].def, "", 3));
            }
        mpc::Param level = mpc::floatParam("in_level", "In Level", -60.0f, 0.0f, -60.0f, "dB", 1);   // written by the meter
        level.automatable = false;
        addParam(level);
        addParam(mpc::boolParam("auto_level", "Auto Level", false));    // on: listen for a few seconds, set Input, switch off
        mpc::Param selp = mpc::choiceParam("selected", "Selected", { "1", "2", "3", "4", "5", "6", "7", "8", "In/Out" }, 3);
        mpc::Param pickT = mpc::choiceParam("pick_type", "Pick Type", kTypeNames, defaultType[3]);
        mpc::Param pickM = mpc::floatParam("pick_model", "Pick Model", 0.0f, 1.0f, 0.0f, "", 3);
        selp.automatable = pickT.automatable = pickM.automatable = false;
        addParam(selp); addParam(pickT); addParam(pickM);
        for (int q = 0; q < kNumQ; ++q)
        {
            mpc::Param qp = mpc::floatParam(("q" + std::to_string(q + 1)).c_str(), ("Q" + std::to_string(q + 1)).c_str(), 0.0f, 1.0f,
                                            kKnob[defaultType[3]][q].def, "", 3);
            qp.automatable = false;                       // a relay: automate the block's own knob instead
            addParam(qp);
        }
        mpc::Param pg = mpc::choiceParam("model_page", "Model Page", { "1", "2", "3", "4", "5", "6", "7", "8" }, 0);
        pg.automatable = false;
        addParam(pg);
        for (int s = 0; s < kSlots; ++s) { type_[s].store(defaultType[s]); model_[s].store(0); }
        // The File and K names change with the block type. Give the strings room now so that a later
        // rename never reallocates while the host may be reading them.
        for (int s = 0; s < kSlots; ++s)
        {
            params_[(size_t)slotParam(s, kFile)].name.reserve(24);
            for (int k = 0; k < kKnobs; ++k) params_[(size_t)slotParam(s, kK1 + k)].name.reserve(24);
        }
        for (int q = 0; q < kNumQ; ++q) params_[(size_t)(kQ1 + q)].name.reserve(24);
        addPrograms();
    }

    ~Monolith() override
    {
        quit_.store(true);
        if (worker_.joinable()) worker_.join();
        for (Slot& sl : slot_)
        {
            if (sl.namState.load() != 0) rig::namFree(sl.namOther);
            if (sl.cabState.load() != 0) delete sl.cabOther;
            rig::namFree(sl.nam); delete sl.cab;
        }
    }

    // Called by the host, off the audio thread, before audio starts and whenever the rate or block
    // size changes. Loads whatever the parameters ask for, so the first block already sounds right.
    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        std::lock_guard<std::mutex> lock(loadMutex_);
        const bool rateChanged = std::fabs(sampleRate - loadedRate_) > 0.5;
        loadedRate_ = sampleRate;
        for (int s = 0; s < kSlots; ++s)
        {
            Slot& sl = slot_[s];
            sl.gate.prepare(sampleRate); sl.eq.prepare(sampleRate); sl.namEq.prepare(sampleRate);
            sl.drive.prepare(sampleRate); sl.amp.prepare(sampleRate); sl.mod.prepare(sampleRate); sl.echo.prepare(sampleRate);
            sl.verb.prepare(sampleRate); sl.comp.prepare(sampleRate); sl.wah.prepare(sampleRate); sl.oct.prepare(sampleRate);
            sl.level.setTime(15.0f, sampleRate); sl.gain.setTime(15.0f, sampleRate); sl.on.setTime(8.0f, sampleRate);
            sl.loCut = sl.hiCut = -1.0f;
            // Audio is stopped here, so the objects can be replaced directly.
            // (A new object that was still waiting was never put in use: forget its key so it is rebuilt.)
            if (sl.namState.load() == 1) sl.namKey = -2;
            if (sl.cabState.load() == 1) sl.cabKey = -2;
            if (sl.namState.load() != 0) { rig::namFree(sl.namOther); sl.namOther = nullptr; sl.namState.store(0); }
            if (sl.cabState.load() != 0) { delete sl.cabOther; sl.cabOther = nullptr; sl.cabState.store(0); }
            const int wantNam = wantedNamKey(s), wantCab = wantedCabKey(s);
            if (rateChanged || wantNam != sl.namKey) { rig::namFree(sl.nam); sl.nam = buildNam(wantNam); sl.namKey = wantNam; sl.namFull = -1; }
            if (rateChanged || wantCab != sl.cabKey) { delete sl.cab; sl.cab = buildCab(wantCab); sl.cabKey = wantCab; }
        }
        inGain_.setTime(15.0f, sampleRate); outGain_.setTime(15.0f, sampleRate);
        diComp_.setCoeffs(mpc::dsp::BiquadCoeffs::highShelf(sampleRate, 2800.0f, 0.7071f, 8.0f));
        if (!worker_.joinable()) worker_ = std::thread([this] { workerLoop(); });
        ready_.store(true);
        namesDirty_.store(true);
    }

    void reset() override
    {
        for (int s = 0; s < kSlots; ++s)
        {
            Slot& sl = slot_[s];
            resetEffects(sl);
            sl.level.snap(mpc::dsp::dbToGain(get(slotParam(s, kLevel))));
            sl.gain.snap(1.0f);
            sl.on.snap(blockActive(s) ? 1.0f : 0.0f);
            sl.liveType = -1;
        }
        diComp_.reset();
        inGain_.snap(mpc::dsp::dbToGain(get(kInput)));
        outGain_.snap(mpc::dsp::dbToGain(get(kOutput)));
    }

    // Choosing another type for a block puts its knobs and model at that type's defaults. A state or
    // program load writes Type first and the knobs after it, so loaded values still win.
    void parameterChanged(int index, float plain) override
    {
        if (index == kSelected || index == kPickType || index == kPickModel) { relayChanged(index, plain); return; }
        if (index >= kQ1 && index < kQ1 + kNumQ) { qlinkChanged(index - kQ1, plain); return; }
        int s = 0, which = 0;
        if (!slotOf(index, s, which)) return;
        if (which >= kK1 && s == getInt(kSelected) && !relaying_)            // a knob of the shown block moved: its Q-Link follows
        {
            const int q = which - kK1;
            if (q < kNumQ && std::fabs(get(kQ1 + q) - plain) > 1e-5f) { relaying_ = true; set(kQ1 + q, plain); relaying_ = false; qNotify_.store(true); }
            return;
        }
        if (which == kType)
        {
            const int t = mpc::clamp((int)std::lround(plain), 0, kNumTypes - 1);
            if (type_[s].exchange(t) == t) return;
            for (int k = 0; k < kKnobs; ++k) set(slotParam(s, kK1 + k), kKnob[t][k].def);
            set(slotParam(s, kFile), 0.0f);
            model_[s].store(0);
            notifyMask_.fetch_or(1u << s);
            namesDirty_.store(true);
            if (s == getInt(kSelected)) mirror(s);
        }
        else if (which == kFile)
        {
            const int n = modelCount(type_[s].load());
            if (n > 0)
            {
                const int mi = indexFromNorm(plain, n);
                // 1.6: an Octave model brings its own settings (the voices differ too much for one set of knobs).
                // A state or program load writes the knobs after File, so loaded values still win.
                if (type_[s].load() == kOctave && model_[s].load() != mi)
                    for (int k = 0; k < 6; ++k) set(slotParam(s, kK1 + k), fx::kOctaves[mi].knobs[k]);
                const bool renamed = modelKnobNames(type_[s].load(), model_[s].load()) != modelKnobNames(type_[s].load(), mi);
                model_[s].store(mi);
                if (renamed) namesDirty_.store(true);
            }
            if (s == getInt(kSelected)) mirror(s);
        }
    }

    // The screen's pickers write Pick Type / Pick Model; they go to the selected block. Choosing another block,
    // or changing the block's Type / File elsewhere, copies its values back into the relays.
    void relayChanged(int index, float plain)
    {
        if (relaying_) return;
        const int sel = getInt(kSelected);
        if (index == kSelected) { if (sel < kSlots) mirror(sel); namesDirty_.store(true); return; }
        if (sel < 0 || sel >= kSlots) return;
        if (index == kPickType)
        {
            const int t = mpc::clamp((int)std::lround(plain), 0, kNumTypes - 1);
            if (getInt(slotParam(sel, kType)) != t) set(slotParam(sel, kType), (float)t);   // runs the type change (defaults, mirror)
        }
        else if (std::fabs(get(slotParam(sel, kFile)) - plain) > 1e-4f)
            set(slotParam(sel, kFile), plain);
        notifyMask_.fetch_or(1u << sel);
        typeNotify_.fetch_or(1u << sel);
    }
    void mirror(int s)
    {
        relaying_ = true;
        const int t = getInt(slotParam(s, kType));
        if (getInt(kPickType) != t) set(kPickType, (float)t);           // only when the step differs: a host's in-between value stays
        if (std::fabs(get(kPickModel) - get(slotParam(s, kFile))) > 1e-4f) set(kPickModel, get(slotParam(s, kFile)));
        for (int q = 0; q < kNumQ; ++q)
            if (std::fabs(get(kQ1 + q) - get(slotParam(s, kK1 + q))) > 1e-5f) set(kQ1 + q, get(slotParam(s, kK1 + q)));
        showModelPage(s);
        relaying_ = false;
        relayNotify_.store(true);
        qNotify_.store(true);
    }
    // 1.13: the MODEL picker shows the page that holds block s's model
    void showModelPage(int s)
    {
        const int t = getInt(slotParam(s, kType));
        int page = 0;
        if (hasList(t) && !isFileType(t))
        {
            const int count = listCount(t);
            const int i = count > 1 ? (int)std::lround(get(slotParam(s, kFile)) * (float)(count - 1)) : 0;
            page = std::min(kMaxPages - 1, i / kPageSize);
        }
        if (getInt(kModelPage) != page) set(kModelPage, (float)page);
    }
    // 1.12: Q-Link n -> knob n of the selected block (nothing for an unused knob, or when In / Out is shown)
    void qlinkChanged(int q, float plain)
    {
        if (relaying_) return;
        const int sel = getInt(kSelected);
        if (sel < 0 || sel >= kSlots || kKnob[type_[sel].load()][q].name[0] == '\0') return;
        const int idx = slotParam(sel, kK1 + q);
        if (std::fabs(get(idx) - plain) <= 1e-5f) return;
        relaying_ = true;
        set(idx, plain);
        relaying_ = false;
        notifyMask_.fetch_or(1u << sel);
    }

    bool formatValue(int index, float plain, std::string& out) override
    {
        if (index == kTuneNote)
        {
            static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const int midi = (int)std::lround(plain * 127.0f);
            out = midi <= 0 ? std::string("--") : std::string(names[midi % 12]) + std::to_string(midi / 12 - 1);
            return true;
        }
        if (index == kTuneCents) { out = fmt("%+.0f c", std::fabs(plain) < 0.5f ? 0.0 : plain); return true; }
        if (index == kInLevel)
        {
            out = plain <= -59.5f ? std::string("-- dB") : (plain > -0.5f ? std::string("CLIP") : fmt("%.0f dB", plain));
            return true;
        }
        if (index == kPickModel)
        {
            const int sel = getInt(kSelected);
            if (sel < 0 || sel >= kSlots || !ready_.load()) return false;
            const int t = type_[sel].load();
            out = hasList(t) && listCount(t) > 0 ? listName(t, indexFromNorm(plain, listCount(t))) : std::string("-");
            return true;
        }
        if (index == kAutoLevel) { out = plain >= 0.5f ? (autoState_.load() == 1 ? "Play..." : "Listening") : "Off"; return true; }
        if (index >= kQ1 && index < kQ1 + kNumQ)
        {
            const int sel = getInt(kSelected);
            if (!ready_.load()) return false;
            if (sel < 0 || sel >= kSlots) { out = "-"; return true; }     // In / Out shown: the Q-Links do nothing
            return formatValue(slotParam(sel, kK1 + (index - kQ1)), plain, out);
        }
        int s = 0, which = 0;
        if (!slotOf(index, s, which)) return false;
        // Until the host has prepared the plugin, File and the knobs show plain numbers. The SDK's
        // build reads the parameter list in that state and must see them as continuous controls
        // (file names baked into the skin as fixed steps would be wrong on every other MPC).
        if (!ready_.load() && which != kType) return false;
        const int t = type_[s].load();
        if (which == kFile)
        {
            if (!hasList(t)) { out = ""; return true; }
            const int i = indexFromNorm(plain, listCount(t));
            out = i < 0 ? std::string(t == kIr ? "no .wav" : "no .nam") : listName(t, i);
            return true;
        }
        if (which < kK1) return false;
        const int k = which - kK1;
        if (kKnob[t][k].name[0] == '\0') { out = "-"; return true; }
        const int m = model_[s].load();
        if (t == kDist && m == bracketsIndex())
        {
            if (k == 4) { static const char* const c[4] = { "None", "LED", "1N4148", "Germanium" }; out = c[std::min(3, (int)(plain * 4.0f))]; return true; }
            if (k == 3 && plain <= 0.02f) { out = "Off"; return true; }
        }
        switch (t * 10 + k)
        {
            case kNam * 10 + 0: case kPedal * 10 + 0: out = fmtDb(namGainDb(plain)); break;
            case kNam * 10 + 1: case kPedal * 10 + 1: out = plain >= 0.5f ? "Full" : "Lite"; break;
            case kNam * 10 + 2: case kNam * 10 + 3: case kNam * 10 + 4: out = fmtDb(eqGainDb(plain)); break;
            case kIr * 10 + 0: case kCab * 10 + 2: out = plain <= 0.001f ? std::string("Off") : fmtHz(cabLoCutHz(plain)); break;
            case kIr * 10 + 1: case kCab * 10 + 3: out = plain >= 0.999f ? std::string("Off") : fmtHz(cabHiCutHz(plain)); break;
            case kGate * 10 + 0:   out = fmt("%.0f dB", gateThreshDb(plain)); break;
            case kGate * 10 + 1:   out = fmt("%.0f ms", gateReleaseMs(plain)); break;
            case kEq * 10 + 0: case kEq * 10 + 1: case kEq * 10 + 3: out = fmtDb(eqGainDb(plain)); break;
            case kEq * 10 + 2:     out = fmtHz(eqMidHz(plain)); break;
            case kDelay * 10 + 0:
            {
                const int sy = fx::syncIndex(get(slotParam(s, kK6)));
                out = sy > 0 ? std::string(fx::syncName(sy)) : fmt("%.0f ms", delayTimeMs(plain));
                break;
            }
            case kDelay * 10 + 2:  out = fmtHz(delayToneHz(plain)); break;
            case kDelay * 10 + 5: case kMod * 10 + 4: case kWah * 10 + 5: out = fx::syncName(fx::syncIndex(plain)); break;
            case kWah * 10 + 4:
            {
                const int mm = mpc::clamp(m, 0, fx::kNumWahs - 1);
                const fx::WahMode mode = fx::kWahs[mm].mode;
                if (mode == fx::kWahManual || mode == fx::kWahEnvelope || mode == fx::kWahLadderEnv) { out = fmtPct(plain); break; }
                const int sy = fx::syncIndex(get(slotParam(s, kK6)));
                const bool stepped = mode == fx::kWahStep || mode == fx::kWahSeq || mode == fx::kWahRandom;
                out = sy > 0 ? std::string(fx::syncName(sy)) : fmt("%.2f Hz", fx::expMap(plain, stepped ? 0.5f : 0.1f, stepped ? 16.0f : 8.0f));
                break;
            }
            case kReverb * 10 + 0: out = fmt("%.1f s", verbDecaySec(plain)); break;
            case kReverb * 10 + 3: out = fmt("%.0f ms", verbPreMs(plain)); break;
            case kReverb * 10 + 4: out = plain <= 0.001f ? std::string("Off") : fmtHz(verbLowCutHz(plain)); break;
            case kMod * 10 + 0:
            {
                const int sy = fx::syncIndex(get(slotParam(s, kK5)));
                const int mm = mpc::clamp(m, 0, fx::kNumMods - 1);
                if (fx::kMods[mm].algo == fx::kModRing || fx::kMods[mm].algo == fx::kModCrush) { out = fmtHz(modRateHz(mm, plain)); break; }
                out = sy > 0 ? std::string(fx::syncName(sy)) : fmt("%.2f Hz", modRateHz(mm, plain));
                break;
            }
            case kOctave * 10 + 4: out = fmtHz(fx::expMap(plain, 700.0f, 12000.0f)); break;
            case kComp * 10 + 1:   out = fmt("%.1f ms", compAttackMs(mpc::clamp(m, 0, fx::kNumComps - 1), plain)); break;
            case kCab * 10 + 0:    out = plain < 0.06f ? std::string("Centre") : (plain > 0.94f ? std::string("Edge") : fmtPct(plain)); break;
            default:
                if (t == kAmp) out = fmt("%.1f", plain * 10.0f);                 // an amp's knobs read 0 to 10
                else out = fmtPct(plain);
                break;
        }
        return true;
    }

    // 1.11: models renamed for the public release (names that were other companies' product names). A project saved
    // before keeps its models by position anyway (the lists did not move); this maps the old names too.
    static std::string renamedModel(const std::string& n)
    {
        static const std::pair<const char*, const char*> kOld[] = {
            { "Green Screamer", "Green Drive" },
            { "Gold Centaur", "Gold Horse" },
            { "Blue Driver", "Blue Crunch" },
            { "Obsessive", "Fixation" },
            { "Bluesbreaker", "Brit Blues" },
            { "Timmy", "Glass Drive" },
            { "Tube Drive", "Valve Drive" },
            { "Ram Muff", "Ram Fuzz" },
            { "Super Fuzz", "Scoop Fuzz" },
            { "Face Germanium", "Round Germanium" },
            { "Face Silicon", "Round Silicon" },
            { "War Fuzz", "Wall Fuzz" },
            { "Bender MkII", "Brit Fuzz MkII" },
            { "Dyna Squash", "Squash Comp" },
            { "Cry Wah", "Classic Wah" },
            { "Mu Filter", "Envelope Funk" },
            { "Sub Boss", "Sub Two" },
            { "Blackface Twin", "Blackface 85" },
            { "Blackface Deluxe", "Blackface 22" },
            { "Top Boost 30", "Chime 30" },
            { "JCM 800", "Brit 800" },
            { "Hi-Watt", "Big Watt" },
            { "Supergroup", "Midlands 100" },
            { "Sunn T", "Solar 100" },
            { "Fridge SVT", "Fridge Bass" },
            { "Rectified", "Mega Gain" },
            { "4x12 Greenback", "4x12 Green" },
            { "4x12 V-Thirty", "4x12 Modern" },
            { "Mistress Flange", "Sweep Flange" },
            { "Space Echo", "Tri-Head Echo" }
        };
        for (const auto& p : kOld) if (n == p.first) return p.second;
        return n;
    }

    // Extra state: the file or model NAME of every block (version byte, then per block: length byte, text).
    // The File parameter is a position in the list, which moves when files or models are added; the name does not.
    // Version 1 (up to 0.5.0) had six blocks, version 2 (to 1.2) eight with file names only, version 3 (1.3)
    // the model names of the built-in types too.
    // Model lists that grew since version 2, with their length then: the position is re-read against it.
    // the list lengths of 1.0-1.2 (version < 3 states saved positions only): 1.3 appended Silk Drive and Gold Coast,
    // 1.10 appended to Comp, Filter and Mod
    static int v2ModelCount(int t)
    {
        switch (t) { case kDrive: return 10; case kDist: return 12; case kComp: return 5; case kWah: return 5; case kMod: return 12; default: return modelCount(t); }
    }
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        out.push_back(3);
        for (int s = 0; s < kSlots; ++s)
        {
            std::string name;
            const int t = type_[s].load();
            if (hasList(t))
            {
                const int i = indexFromNorm(get(slotParam(s, kFile)), listCount(t));
                if (i >= 0) name = listName(t, i);
            }
            if (name.size() > 255) name.resize(255);
            out.push_back((uint8_t)name.size());
            out.insert(out.end(), name.begin(), name.end());
        }
    }

    void loadExtraState(const uint8_t* data, size_t size) override
    {
        if (size < 1 || data[0] < 1 || data[0] > 3) return;
        const int version = data[0];
        const int blocks = version == 1 ? 6 : kSlots;
        size_t pos = 1;
        for (int s = 0; s < blocks && pos < size; ++s)
        {
            const size_t len = data[pos++];
            if (pos + len > size) return;
            std::string name(reinterpret_cast<const char*>(data + pos), len); pos += len;
            const int t = type_[s].load();
            if (version < 3 && !isFileType(t) && modelCount(t) > 0 && v2ModelCount(t) != modelCount(t))
            {
                // saved before the list grew: the position meant a model of the shorter list
                const int i = indexFromNorm(get(slotParam(s, kFile)), v2ModelCount(t));
                set(slotParam(s, kFile), (float)i / (float)(modelCount(t) - 1));
                notifyMask_.fetch_or(1u << s);
                continue;
            }
            if (!hasList(t) || name.empty()) continue;
            if (!isFileType(t)) name = renamedModel(name);   // not a .nam / .wav file name
            const int count = listCount(t);
            for (int i = 0; i < count; ++i)
            {
                if (listName(t, i) != name) continue;
                if (indexFromNorm(get(slotParam(s, kFile)), count) != i)
                {
                    set(slotParam(s, kFile), count > 1 ? (float)i / (float)(count - 1) : 0.0f);
                    notifyMask_.fetch_or(1u << s);
                }
                break;
            }
        }
    }

    void process(mpc::ProcessContext& ctx) override
    {
        // Take over anything the worker finished loading.
        for (Slot& sl : slot_)
        {
            if (sl.namState.load(std::memory_order_acquire) == 1)
            { std::swap(sl.nam, sl.namOther); sl.namFull = -1; sl.namState.store(2, std::memory_order_release); }
            if (sl.cabState.load(std::memory_order_acquire) == 1)
            { std::swap(sl.cab, sl.cabOther); sl.cabState.store(2, std::memory_order_release); }
        }

        inGain_.setTarget(mpc::dsp::dbToGain(get(kInput)));
        const float outDb = get(kOutput);
        outGain_.setTarget(outDb <= -59.9f ? 0.0f : mpc::dsp::dbToGain(outDb));
        const int inChan = getInt(kInChan);
        const bool diComp = getBool(kDiComp);
        if (diComp != diCompOn_) { diComp_.reset(); diCompOn_ = diComp; }
        const double bpm = ctx.transport.tempoValid && ctx.transport.bpm > 20.0 ? ctx.transport.bpm : 120.0;

        const float* inL = ctx.inputs != nullptr ? ctx.inputs[0] : nullptr;
        const float* inR = ctx.inputs != nullptr && ctx.numInputs > 1 ? ctx.inputs[1] : inL;
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;

        float peak = 0.0f;                       // the input's peak after the Input trim, for the meter
        for (int done = 0; done < ctx.numFrames; done += kMaxChunk)
        {
            const int n = std::min(kMaxChunk, ctx.numFrames - done);
            float* L = bufL_; float* R = bufR_;
            for (int i = 0; i < n; ++i)
            {
                const float l = inL != nullptr ? inL[done + i] : 0.0f, r = inR != nullptr ? inR[done + i] : l;
                const float x = inChan == 1 ? l : (inChan == 2 ? r : 0.5f * (l + r));
                L[i] = mpc::dsp::sanitize(x) * inGain_.process();
                peak = std::max(peak, std::fabs(L[i]));
            }
            if (getBool(kTuner))                 // the tuner listens here, at half the sample rate
            {
                int w = tunerWrite_.load(std::memory_order_relaxed);
                for (int i = 0; i < n; ++i)
                {
                    if (tunerHalf_) { tunerRing_[w] = 0.5f * (tunerPrev_ + L[i]); w = (w + 1) & (kTunerRing - 1); }
                    tunerPrev_ = L[i]; tunerHalf_ = !tunerHalf_;
                }
                tunerWrite_.store(w, std::memory_order_release);
            }
            if (diComp) diComp_.processBlock(L, n);
            bool stereo = false;
            for (int s = 0; s < kSlots; ++s) processBlock(s, L, R, n, stereo, ctx.sampleRate, bpm);

            for (int i = 0; i < n; ++i)
            {
                const float g = outGain_.process();
                const float l = softLimit(mpc::dsp::sanitize(L[i]) * g);
                const float r = stereo ? softLimit(mpc::dsp::sanitize(R[i]) * g) : l;
                outL[done + i] = l;
                if (outR != nullptr) outR[done + i] = r;
            }
        }
        if (peak > inPeak_.load(std::memory_order_relaxed)) inPeak_.store(peak, std::memory_order_relaxed);
        blocks_.fetch_add(1, std::memory_order_relaxed);
    }

private:
    // ----- one block of the chain ---------------------------------------------------------------
    struct Slot
    {
        // Loaded objects. `nam` / `cab` belong to the audio thread; `*Other` is the object in transit
        // (new one when the state is 1, retired one when it is 2). `cab` serves the IR block and the Cab models.
        rig::NamModel* nam = nullptr; rig::NamModel* namOther = nullptr; std::atomic<int> namState{0}; int namKey = -1;
        rig::Convolver* cab = nullptr; rig::Convolver* cabOther = nullptr; std::atomic<int> cabState{0}; int cabKey = -1;
        int namFull = -1;
        rig::Gate gate; rig::Eq3 eq, namEq;
        fx::DrivePedal drive; fx::Amp amp; fx::ModFx mod; fx::EchoFx echo; fx::VerbFx verb; fx::Compressor comp; fx::Wah wah; fx::Octave oct;
        mpc::dsp::Biquad hp, lp; float loCut = -1.0f, hiCut = -1.0f;
        mpc::dsp::Smoother level, gain, on;
        int liveType = -1;
    };

    static void resetEffects(Slot& sl)
    {
        sl.gate.reset(); sl.eq.reset(); sl.namEq.reset(); sl.drive.reset(); sl.amp.reset(); sl.mod.reset(); sl.echo.reset();
        sl.verb.reset(); sl.comp.reset(); sl.wah.reset(); sl.oct.reset(); sl.hp.reset(); sl.lp.reset();
        if (sl.cab != nullptr) sl.cab->reset();
    }

    bool blockActive(int s) const { return getInt(slotParam(s, kType)) != kOff && getBool(slotParam(s, kOn)); }

    void cutFilters(Slot& sl, float lo, float hi, float* L, int n, double sr)
    {
        if (lo != sl.loCut) { sl.loCut = lo; sl.hp.setCoeffs(mpc::dsp::BiquadCoeffs::highpass(sr, cabLoCutHz(lo))); }
        if (hi != sl.hiCut) { sl.hiCut = hi; sl.lp.setCoeffs(mpc::dsp::BiquadCoeffs::lowpass(sr, std::min(cabHiCutHz(hi), 0.45f * (float)sr))); }
        if (lo > 0.001f) sl.hp.processBlock(L, n);
        if (hi < 0.999f) sl.lp.processBlock(L, n);
    }

    void processBlock(int s, float* L, float* R, int n, bool& stereo, double sr, double bpm)
    {
        Slot& sl = slot_[s];
        const int t = mpc::clamp(getInt(slotParam(s, kType)), 0, kNumTypes - 1);
        sl.on.setTarget(t != kOff && getBool(slotParam(s, kOn)) ? 1.0f : 0.0f);
        if (sl.on.value() == 0.0f && sl.on.target() == 0.0f) { sl.liveType = -1; return; }   // bypassed: costs nothing

        if (t != sl.liveType)      // the block just became something else: start it clean
        {
            resetEffects(sl);
            sl.gain.snap(1.0f);
            sl.liveType = t;
        }
        float k[kKnobs];
        for (int i = 0; i < kKnobs; ++i) k[i] = get(slotParam(s, kK1 + i));
        const int nm = modelCount(t);
        const int m = nm > 0 ? indexFromNorm(get(slotParam(s, kFile)), nm) : 0;

        const bool wasStereo = stereo;
        std::memcpy(dryL_, L, sizeof(float) * (size_t)n);
        if (wasStereo) std::memcpy(dryR_, R, sizeof(float) * (size_t)n);
        if (stereo) { for (int i = 0; i < n; ++i) L[i] = 0.5f * (L[i] + R[i]); stereo = false; }   // every block takes mono in

        switch (t)
        {
            case kNam: case kPedal:
                sl.gain.setTarget(mpc::dsp::dbToGain(namGainDb(k[0])));
                for (int i = 0; i < n; ++i) L[i] *= sl.gain.process();
                if (sl.nam != nullptr)
                {
                    const int full = k[1] >= 0.5f ? 1 : 0;
                    if (full != sl.namFull) { rig::namSetFull(sl.nam, full == 1); sl.namFull = full; }
                    rig::namProcess(sl.nam, L, n);
                }
                if (t == kNam && (std::fabs(k[2] - 0.5f) > 0.004f || std::fabs(k[3] - 0.5f) > 0.004f || std::fabs(k[4] - 0.5f) > 0.004f))
                {
                    sl.namEq.set(eqGainDb(k[2]), eqGainDb(k[3]), 800.0f, eqGainDb(k[4]));
                    sl.namEq.process(L, n);
                }
                break;
            case kIr: case kCab:
                if (sl.cab != nullptr)
                {
                    const float mix = t == kIr ? k[2] : 1.0f;
                    if (mix < 0.999f) std::memcpy(tmp_, L, sizeof(float) * (size_t)n);
                    sl.cab->process(L, n);
                    if (t == kIr) cutFilters(sl, k[0], k[1], L, n, sr); else cutFilters(sl, k[2], k[3], L, n, sr);
                    if (mix < 0.999f) for (int i = 0; i < n; ++i) L[i] = tmp_[i] + mix * (L[i] - tmp_[i]);
                }
                break;
            case kGate:
                sl.gate.set(gateThreshDb(k[0]), gateReleaseMs(k[1]));
                sl.gate.process(L, n);
                break;
            case kEq:
                sl.eq.set(eqGainDb(k[0]), eqGainDb(k[1]), eqMidHz(k[2]), eqGainDb(k[3]));
                sl.eq.process(L, n);
                break;
            case kDrive:
                sl.drive.set(&fx::kOverdrives[m], k[0], k[1], k[2], 0.0f, k[3]);
                sl.drive.process(L, n);
                break;
            case kDist:
                sl.drive.set(&fx::kDists[m], k[0], k[1], k[2], k[4], k[3]);      // Gain, Tone, Bass, Mix (k[3]), Bias (k[4])
                sl.drive.process(L, n);
                break;
            case kAmp:
                sl.amp.set(&fx::kAmps[m], k);
                sl.amp.process(L, n);
                break;
            case kComp:
                sl.comp.set(&fx::kComps[m], k[0], k[1], k[2], k[3]);
                sl.comp.process(L, n);
                break;
            case kWah:
            {
                const float synced = fx::syncSeconds(k[5], bpm);                  // 1.10: Sync for the LFO and step filters
                sl.wah.set(&fx::kWahs[m], k[0], k[1], k[2], k[4], k[3], synced > 0.0f ? 1.0f / synced : 0.0f);   // Pedal, Range, Q, Mix, Sens
                sl.wah.process(L, n);
                break;
            }
            case kOctave:
                sl.oct.set(&fx::kOctaves[m], k);                                  // Dry, Oct -1, Oct -2, Oct +1, Tone, Gain
                sl.oct.process(L, n);
                break;
            case kDelay:
            {
                const float synced = fx::syncSeconds(k[5], bpm);
                const float sec = synced > 0.0f ? std::min(synced, fx::kEchoMaxSec) : delayTimeMs(k[0]) * 0.001f;
                sl.echo.set(&fx::kEchoes[m], sec, k[1], k[2], k[3], k[4]);
                sl.echo.process(L, R, n);
                if (sl.echo.stereoOut()) stereo = true;
                break;
            }
            case kMod:
            {
                const float synced = fx::syncSeconds(k[4], bpm);
                const bool audioRate = fx::kMods[m].algo == fx::kModRing || fx::kMods[m].algo == fx::kModCrush;   // no tempo sync
                const float hz = synced > 0.0f && !audioRate ? 1.0f / synced : modRateHz(m, k[0]);
                sl.mod.set(&fx::kMods[m], hz, k[1], k[2], k[3]);
                sl.mod.process(L, R, n);
                if (sl.mod.stereoOut()) stereo = true;
                break;
            }
            case kReverb:
                sl.verb.set(&fx::kVerbs[m], verbDecaySec(k[0]), k[1], k[2], verbPreMs(k[3]), k[4] <= 0.001f ? 0.0f : verbLowCutHz(k[4]), k[5]);
                std::memcpy(tmp_, L, sizeof(float) * (size_t)n);
                sl.verb.process(tmp_, L, R, n);
                stereo = true;
                break;
            default: break;
        }

        // Block level, then the on/off crossfade against the untouched input.
        sl.level.setTarget(mpc::dsp::dbToGain(get(slotParam(s, kLevel))));
        const bool fading = sl.on.isSmoothing() || sl.on.value() < 1.0f;
        if (fading && !stereo && wasStereo) { std::memcpy(R, L, sizeof(float) * (size_t)n); stereo = true; }
        for (int i = 0; i < n; ++i)
        {
            const float g = sl.level.process();
            L[i] *= g; if (stereo) R[i] *= g;
            if (fading)
            {
                const float a = sl.on.process();
                const float dl = dryL_[i], dr = wasStereo ? dryR_[i] : dl;
                L[i] = dl + a * (L[i] - dl); if (stereo) R[i] = dr + a * (R[i] - dr);
            }
        }
    }

    // ----- files ----------------------------------------------------------------------------------
    static int indexFromNorm(float norm, int count)
    {
        if (count <= 0) return -1;
        return mpc::clamp((int)std::lround(norm * (float)(count - 1)), 0, count - 1);
    }

    // Every .nam and .wav in the plugin's Content/ folder (any depth) and loose in the plugin folder
    // itself, sorted by path so that files in the same pack stay together.
    // Plain opendir/readdir with 64-bit file offsets (see the top of this file): on the 32-bit MPCs
    // the C++ <filesystem> iterator can fail with EOVERFLOW on drives that use 64-bit directory
    // positions or inode numbers.
    void scanFolder(const std::string& dir, const std::string& key, int depth, bool recurse)
    {
        DIR* d = opendir(dir.c_str());
        if (d == nullptr) return;
        while (struct dirent* e = readdir(d))
        {
            const std::string leaf = e->d_name;
            if (leaf.empty() || leaf[0] == '.') continue;        // ".", "..", hidden files, macOS "._" companions
            const std::string path = dir + "/" + leaf;
            struct stat st;
            if (stat(path.c_str(), &st) != 0) continue;
            if (S_ISDIR(st.st_mode)) { if (recurse && depth < 5) scanFolder(path, key + leaf + "/", depth + 1, true); continue; }
            if (!S_ISREG(st.st_mode) || leaf.size() < 5) continue;
            const std::string ext = lower(leaf.substr(leaf.size() - 4));
            if (ext != ".nam" && ext != ".wav") continue;
            if (nams_.size() + cabs_.size() >= 2000) break;
            FileEntry f;
            f.path = path;
            f.name = leaf.substr(0, leaf.size() - 4);
            if (f.name.size() > 22) f.name.resize(22);
            f.sortKey = lower(key + leaf);
            if (ext == ".nam") f.pedal = f.sortKey.find("pedal") != std::string::npos || gearType(path) == "pedal";
            (ext == ".nam" ? nams_ : cabs_).push_back(f);
        }
        closedir(d);
    }
    void scanFiles()
    {
        scanFolder(mpc::pluginFolder(), "", 0, false);
        scanFolder(mpc::contentFolder(), "content/", 0, true);
        auto byKey = [](const FileEntry& a, const FileEntry& b) { return a.sortKey < b.sortKey; };
        std::sort(nams_.begin(), nams_.end(), byKey);
        std::sort(cabs_.begin(), cabs_.end(), byKey);
        for (int i = 0; i < (int)nams_.size(); ++i) (nams_[(size_t)i].pedal ? pedals_ : amps_).push_back(i);
    }

    // What the capture says it is ("amp", "pedal", "amp_cab", ...): the gear_type of its metadata, which
    // sits at the start or at the end of the file. Only those two ends are read: a capture is half a megabyte.
    static std::string gearType(const std::string& path)
    {
        std::string text;
        if (std::FILE* f = std::fopen(path.c_str(), "rb"))
        {
            char buf[16384];
            size_t n = std::fread(buf, 1, sizeof(buf), f);
            text.assign(buf, n);
            if (n == sizeof(buf) && std::fseek(f, -(long)sizeof(buf), SEEK_END) == 0) { n = std::fread(buf, 1, sizeof(buf), f); text.append(buf, n); }
            std::fclose(f);
        }
        size_t at = text.find("\"gear_type\"");
        if (at == std::string::npos) return std::string();
        at = text.find(':', at);
        const size_t q0 = at == std::string::npos ? at : text.find('"', at);
        const size_t q1 = q0 == std::string::npos ? q0 : text.find('"', q0 + 1);
        if (q1 == std::string::npos || q1 - q0 > 32 || text.find_first_not_of(" \t\r\n", at + 1) != q0) return std::string();   // null, or not a string
        return lower(text.substr(q0 + 1, q1 - q0 - 1));
    }

    // The File control's list for a type: captures (amps or pedals), impulse responses, or the models.
    static bool isFileType(int t) { return t == kNam || t == kPedal || t == kIr; }
    static bool hasList(int t) { return isFileType(t) || modelCount(t) > 0; }
    int listCount(int t) const
    {
        if (t == kNam) return (int)amps_.size();
        if (t == kPedal) return (int)pedals_.size();
        if (t == kIr) return (int)cabs_.size();
        return modelCount(t);
    }
    std::string listName(int t, int i) const
    {
        if (t == kNam) return nams_[(size_t)amps_[(size_t)i]].name;
        if (t == kPedal) return nams_[(size_t)pedals_[(size_t)i]].name;
        if (t == kIr) return cabs_[(size_t)i].name;
        return i >= 0 && i < modelCount(t) ? std::string(modelName(t, i)) : std::string();
    }

    // What a block should have loaded, as one comparable number (-1 = nothing).
    int wantedNamKey(int s) const
    {
        const int t = type_[s].load();
        if (t != kNam && t != kPedal) return -1;
        const std::vector<int>& list = t == kNam ? amps_ : pedals_;
        const int i = indexFromNorm(get(slotParam(s, kFile)), (int)list.size());
        return i < 0 ? -1 : list[(size_t)i] * 2 + (getInt(kQuality) == 0 ? 1 : 0);
    }
    // IR files: their position in the list. Cab models: 1000000 + model, Mic step, Room step.
    static constexpr int kCabModelKey = 1000000;
    int wantedCabKey(int s) const
    {
        const int t = type_[s].load();
        if (t == kIr) return indexFromNorm(get(slotParam(s, kFile)), (int)cabs_.size());
        if (t != kCab) return -1;
        const int m = indexFromNorm(get(slotParam(s, kFile)), fx::kNumCabs);
        const int mic = indexFromNorm(get(slotParam(s, kK1)), fx::kCabSteps), room = indexFromNorm(get(slotParam(s, kK2)), fx::kCabSteps);
        return kCabModelKey + m * 100 + mic * 10 + room;
    }
    rig::NamModel* buildNam(int key) const
    {
        if (key < 0) return nullptr;
        std::string error;
        rig::NamModel* m = rig::namLoad(nams_[(size_t)(key / 2)].path, loadedRate_, (key & 1) != 0, error);
        if (m == nullptr) mpc::log("Monolith: %s: %s", nams_[(size_t)(key / 2)].path.c_str(), error.c_str());
        return m;
    }
    rig::Convolver* buildCab(int key) const
    {
        if (key < 0) return nullptr;
        std::vector<float> ir;
        if (key >= kCabModelKey)
        {
            const int m = (key - kCabModelKey) / 100, mic = (key / 10) % 10, room = key % 10;
            ir = fx::makeCabIr(fx::kCabs[m], (float)mic / (fx::kCabSteps - 1), 0.6f * (float)room / (fx::kCabSteps - 1), loadedRate_);
        }
        else
        {
            ::dsp::WavData wav;
            if (!::dsp::loadWav(cabs_[(size_t)key].path, wav) || wav.numChannels() < 1) return nullptr;
            ir = wav.channels[0];
            if (ir.size() > 400000) ir.resize(400000);
            if (!rig::conditionIr(ir, wav.sampleRate, loadedRate_)) return nullptr;
        }
        rig::Convolver* c = new rig::Convolver();
        c->init(ir);
        return c;
    }

    // ----- worker thread: loads files, frees retired objects, keeps the screen names up to date ----
    void workerLoop()
    {
        while (!quit_.load())
        {
            {
                std::lock_guard<std::mutex> lock(loadMutex_);
                for (int s = 0; s < kSlots && !quit_.load(); ++s)
                {
                    Slot& sl = slot_[s];
                    if (sl.namState.load(std::memory_order_acquire) == 2) { rig::namFree(sl.namOther); sl.namOther = nullptr; sl.namState.store(0); }
                    if (sl.cabState.load(std::memory_order_acquire) == 2) { delete sl.cabOther; sl.cabOther = nullptr; sl.cabState.store(0); }
                    const int wantNam = wantedNamKey(s);
                    if (sl.namState.load() == 0 && wantNam != sl.namKey)
                    { sl.namOther = buildNam(wantNam); sl.namKey = wantNam; sl.namState.store(1, std::memory_order_release); }
                    const int wantCab = wantedCabKey(s);
                    if (sl.cabState.load() == 0 && wantCab != sl.cabKey)
                    { sl.cabOther = buildCab(wantCab); sl.cabKey = wantCab; sl.cabState.store(1, std::memory_order_release); }
                }
            }
            if (relayNotify_.exchange(false)) { notifyHostParameterChanged(kPickType); notifyHostParameterChanged(kPickModel); notifyHostParameterChanged(kModelPage); }
            if (qNotify_.exchange(false)) for (int q = 0; q < kNumQ; ++q) notifyHostParameterChanged(kQ1 + q);
            const unsigned tmask = typeNotify_.exchange(0);
            for (int s = 0; s < kSlots; ++s) if (tmask & (1u << s)) notifyHostParameterChanged(slotParam(s, kType));
            const unsigned mask = notifyMask_.exchange(0);
            for (int s = 0; s < kSlots; ++s)
                if (mask & (1u << s))
                {
                    notifyHostParameterChanged(slotParam(s, kFile));
                    for (int k = 0; k < kKnobs; ++k) notifyHostParameterChanged(slotParam(s, kK1 + k));
                }
            if (namesDirty_.exchange(false) && updateNames()) requestDisplayUpdate();
            if ((++tick_ % 2) == 0) updateTuner();
            updateMeter();
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
        }
    }

    // The tuner: measure the last 139 ms of input, show the nearest note and how far off it is.
    // The reading is averaged while the note stays the same, and dropped after half a second of silence.
    void updateTuner()
    {
        if (!getBool(kTuner)) { tunerNote_ = -1; return; }
        const int w = tunerWrite_.load(std::memory_order_acquire);
        tunerCopy_.resize(kTunerWindow);
        for (int i = 0; i < kTunerWindow; ++i) tunerCopy_[(size_t)i] = tunerRing_[(w - kTunerWindow + i) & (kTunerRing - 1)];
        const float hz = rig::detectPitch(tunerCopy_.data(), kTunerWindow, (float)(loadedRate_ * 0.5), tunerScratch_);
        int note = 0; float cents = 0.0f;
        if (hz > 0.0f)
        {
            const float midi = 69.0f + 12.0f * std::log2(hz / 440.0f);
            note = mpc::clamp((int)std::lround(midi), 1, 127);
            cents = (midi - (float)note) * 100.0f;
            tunerCents_ = note == tunerNote_ ? tunerCents_ + 0.45f * (cents - tunerCents_) : cents;
            tunerNote_ = note; tunerSilent_ = 0;
        }
        else if (++tunerSilent_ < 6) return;             // hold the last reading for a moment
        else { tunerNote_ = -1; tunerCents_ = 0.0f; }
        const float noteValue = hz > 0.0f ? (float)note / 127.0f : 0.0f;
        const float centsValue = mpc::clamp(std::round(tunerCents_), -50.0f, 50.0f);
        if (std::fabs(getNormalised(kTuneNote) - noteValue) > 1e-4f) { set(kTuneNote, noteValue); notifyHostParameterChanged(kTuneNote); }
        if (std::fabs(get(kTuneCents) - centsValue) > 0.5f) { set(kTuneCents, centsValue); notifyHostParameterChanged(kTuneCents); }
    }

    // The input meter (peak, falling back at about 40 dB a second) and Auto Level: while Auto Level is on,
    // wait for the guitar, take the loudest peak over four seconds of playing, move Input so that this peak
    // lands at -12 dBFS, then switch Auto Level off. Called by the worker every 40 ms.
    void updateMeter()
    {
        // no audio since the last look (transport stopped, project loading, a host saving state): the meter holds,
        // so the parameter does not move under a save / restore
        const unsigned b = blocks_.load(std::memory_order_relaxed);
        if (b == lastBlocks_ && !getBool(kAutoLevel)) return;
        lastBlocks_ = b;
        const float pk = inPeak_.exchange(0.0f, std::memory_order_relaxed);
        const float db = pk > 1e-6f ? 20.0f * std::log10(pk) : -120.0f;
        meterDb_ = std::max(db, meterDb_ - 1.6f);
        const float shown = mpc::clamp(std::round(meterDb_), -60.0f, 0.0f);
        if (std::fabs(get(kInLevel) - shown) > 0.5f) { set(kInLevel, shown); notifyHostParameterChanged(kInLevel); }

        if (!getBool(kAutoLevel)) { autoState_.store(0); return; }
        int st = autoState_.load();
        if (st == 0) { st = 1; autoTicks_ = 0; autoPeakDb_ = -120.0f; notifyHostParameterChanged(kAutoLevel); }
        ++autoTicks_;
        if (st == 1)                                // waiting for the first note (up to 15 s)
        {
            if (db > -60.0f) { st = 2; autoTicks_ = 0; notifyHostParameterChanged(kAutoLevel); }
            else if (autoTicks_ > 375) { finishAuto(false); return; }
        }
        if (st == 2)                                // listening: four seconds
        {
            autoPeakDb_ = std::max(autoPeakDb_, db);
            if (autoTicks_ >= 100) { finishAuto(true); return; }
        }
        autoState_.store(st);
    }
    void finishAuto(bool apply)
    {
        if (apply && autoPeakDb_ > -90.0f)
        {
            const float input = mpc::clamp(get(kInput) + (kAutoTargetDb - autoPeakDb_), -24.0f, 36.0f);
            set(kInput, std::round(input * 2.0f) * 0.5f);
            notifyHostParameterChanged(kInput);
        }
        autoState_.store(0);
        set(kAutoLevel, 0.0f);
        notifyHostParameterChanged(kAutoLevel);
    }

    // "2 Gain", "2 Model", ... following each block's type. True if anything changed.
    bool updateNames()
    {
        bool changed = false;
        auto rename = [&](int index, const std::string& name)
        {
            std::string& cur = params_[(size_t)index].name;
            if (cur != name) { cur.assign(name); changed = true; }
        };
        for (int s = 0; s < kSlots; ++s)
        {
            const int t = type_[s].load();
            const std::string n = std::to_string(s + 1) + " ";
            rename(slotParam(s, kFile), n + (t == kNam ? "Amp" : (t == kPedal ? "Pedal" : (t == kIr ? "IR" : (hasList(t) ? "Model" : "-")))));
            const char* const* own = modelKnobNames(t, model_[s].load());
            for (int k = 0; k < kKnobs; ++k)
                rename(slotParam(s, kK1 + k), n + (own != nullptr && own[k] != nullptr ? own[k] : (kKnob[t][k].name[0] != '\0' ? kKnob[t][k].name : "-")));
        }
        // the Q-Links carry the shown block's knob names, without the block number
        const int sel = getInt(kSelected);
        for (int q = 0; q < kNumQ; ++q)
        {
            std::string nm = "-";
            if (sel >= 0 && sel < kSlots)
            {
                const int t = type_[sel].load();
                const char* const* own = modelKnobNames(t, model_[sel].load());
                if (own != nullptr && own[q] != nullptr) nm = own[q];
                else if (kKnob[t][q].name[0] != '\0') nm = kKnob[t][q].name;
            }
            rename(kQ1 + q, nm);
        }
        return changed;
    }

    // 1.9: a model whose knobs mean something else than its type's (the Brackets pedal: Distortion, Filter, Octave,
    // Boost, Clipping on the Dist type's Gain, Tone, Bass, Mix, Bias)
    static int bracketsIndex()
    {
        static const int i = [] { for (int k = 0; k < fx::kNumDists; ++k) if (std::string(fx::kDists[k].name) == "Brackets") return k; return -1; }();
        return i;
    }
    // 1.10: the LFO / step filters and the Swell use their knobs differently too
    static const char* const* modelKnobNames(int t, int m)
    {
        static const char* const kBrackets[kKnobs] = { "Distortion", "Filter", "Octave", "Boost", "Clipping", nullptr, nullptr, nullptr };
        static const char* const kLfoFilter[kKnobs] = { "Freq", "Depth", "Reso", "Mix", "Rate", "Sync", nullptr, nullptr };
        static const char* const kEnvFilter[kKnobs] = { "Freq", "Range", "Reso", "Mix", "Sens", nullptr, nullptr, nullptr };
        static const char* const kSwell[kKnobs] = { "Sens", "Rise", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };
        if (t == kDist && m == bracketsIndex()) return kBrackets;
        if (t == kWah && m >= 0 && m < fx::kNumWahs)
        {
            const fx::WahMode mode = fx::kWahs[m].mode;
            if (mode == fx::kWahLadderEnv) return kEnvFilter;
            if (mode != fx::kWahManual && mode != fx::kWahEnvelope) return kLfoFilter;
        }
        if (t == kComp && m >= 0 && m < fx::kNumComps && fx::kComps[m].kind == fx::kCompSwell) return kSwell;
        return nullptr;
    }

    // ----- built-in rigs (programs). Only ever append: projects recall them by number. ----------
    struct B { int type; int model; float level; std::initializer_list<float> k; bool on = true; };
    void addPrograms()
    {
        // outDb: the patch's Output, so that the patches play at about the same loudness
        auto add = [this](const char* name, std::initializer_list<B> blocks, float outDb = 0.0f)
        {
            std::vector<float> v((size_t)numParams(), 0.0f);
            for (int i = 0; i < kNumGlobals; ++i) v[(size_t)i] = param(i).def;
            v[(size_t)kOutput] = outDb;
            for (int i : { kDiComp, kTuner, kAutoLevel }) v[(size_t)i] = 0.0f;
            v[(size_t)kInLevel] = -60.0f;
            v[(size_t)kSelected] = param(kSelected).def;
            for (int i = 0; i < kSlots; ++i) { v[(size_t)slotParam(i, kType)] = kOff; v[(size_t)slotParam(i, kOn)] = 1.0f; }
            int s = 0;
            for (const B& b : blocks)
            {
                if (s >= kSlots) break;
                v[(size_t)slotParam(s, kType)] = (float)b.type;
                v[(size_t)slotParam(s, kLevel)] = b.level;
                v[(size_t)slotParam(s, kOn)] = b.on ? 1.0f : 0.0f;
                const int nm = modelCount(b.type);
                v[(size_t)slotParam(s, kFile)] = nm > 1 && b.model > 0 ? (float)b.model / (float)(nm - 1) : 0.0f;
                int k = 0;
                for (int i = 0; i < kKnobs; ++i) v[(size_t)slotParam(s, kK1 + i)] = kKnob[b.type][i].def;
                for (float x : b.k) { if (k < kKnobs && x >= 0.0f) v[(size_t)slotParam(s, kK1 + k)] = x; ++k; }
                ++s;
            }
            const int selb = (int)v[(size_t)kSelected];
            v[(size_t)kPickType] = v[(size_t)slotParam(selb, kType)];
            v[(size_t)kPickModel] = v[(size_t)slotParam(selb, kFile)];
            for (int q = 0; q < kNumQ; ++q) v[(size_t)(kQ1 + q)] = v[(size_t)slotParam(selb, kK1 + q)];
            addProgram(name, v);
        };
        auto idx = [](int type, const char* name)            // a model's position in its list, by name
        {
            for (int i = 0; i < modelCount(type); ++i) if (std::string(modelName(type, i)) == name) return i;
            return 0;
        };
        // 0.x programs (NAM capture + IR), kept so that projects recall the same numbers
        const B gate { kGate, 0, 0.0f, {} };
        const B nam  { kNam, 0, 0.0f, {} };
        const B ir   { kIr, 0, 0.0f, {} };
        add("Amp + Cab",    { gate, nam, ir });
        add("Boosted Amp",  { gate, { kDrive, idx(kDrive, "Green Drive"), 0.0f, { 0.3f, 0.6f, 0.6f, 1.0f } }, nam, ir });
        add("Lead Echo",    { gate, { kDrive, idx(kDrive, "Green Drive"), 0.0f, { 0.45f, 0.6f, 0.6f, 1.0f } }, nam, ir,
                              { kDelay, idx(kDelay, "Digital"), 0.0f, { 0.55f, 0.4f, 0.55f, 0.28f } }, { kReverb, idx(kReverb, "Room"), 0.0f, { 0.5f, 0.5f, 0.18f, 0.15f } } });
        add("Ambient Wash", { { kNam, 0, 0.0f, { 0.4f } }, ir, { kEq, 0, 0.0f, { 0.45f, 0.5f, 0.5f, 0.4f } },
                              { kDelay, idx(kDelay, "Tape Echo"), 0.0f, { 0.65f, 0.55f, 0.45f, 0.38f } }, { kReverb, idx(kReverb, "Hall"), 0.0f, { 0.8f, 0.4f, 0.45f, 0.3f } } });
        add("Pedal + Amp",  { gate, { kPedal, 0, 0.0f, { 0.5f } }, nam, ir });
        add("Cab Only",     { { kEq, 0, 0.0f, {} }, ir });
        // 1.0 programs: built-in models only (Amp knobs: Gain, Bass, Mid, Treble, Presence, Master, Depth, Sag)
        add("Clean Blackface",   { { kComp, idx(kComp, "Studio VCA"), 0.0f, { 0.3f, 0.5f, 0.5f, 0.8f } },
                              { kAmp, idx(kAmp, "Blackface 85"), 0.0f, { 0.35f, 0.55f, 0.45f, 0.6f, 0.5f, 0.5f, 0.3f, 0.3f } },
                              { kCab, idx(kCab, "2x12 Open"), 0.0f, { 0.25f, 0.1f } },
                              { kMod, idx(kMod, "Classic Chorus"), 0.0f, { 0.3f, 0.5f, 0.0f, 0.35f } },
                              { kDelay, idx(kDelay, "Digital"), 0.0f, { 0.5f, 0.25f, 0.6f, 0.18f } },
                              { kReverb, idx(kReverb, "Spring"), 0.0f, { 0.5f, 0.5f, 0.22f } } }, 13.0f);
        add("Brit Blues",{ { kDrive, idx(kDrive, "Brit Blues"), 0.0f, { 0.45f, 0.55f, 0.5f, 1.0f } },
                              { kAmp, idx(kAmp, "Blackface 22"), 0.0f, { 0.45f, 0.5f, 0.55f, 0.55f, 0.5f, 0.55f, 0.3f, 0.5f } },
                              { kCab, idx(kCab, "1x12 Open"), 0.0f, { 0.3f, 0.15f } },
                              { kReverb, idx(kReverb, "Room"), 0.0f, { 0.45f, 0.5f, 0.2f } } }, 10.5f);
        add("Classic Rock", { gate, { kDrive, idx(kDrive, "Green Drive"), 0.0f, { 0.3f, 0.55f, 0.5f, 1.0f } },
                              { kAmp, idx(kAmp, "Plexi 100"), 0.0f, { 0.6f, 0.55f, 0.6f, 0.6f, 0.55f, 0.55f, 0.3f, 0.4f } },
                              { kCab, idx(kCab, "4x12 Green"), 0.0f, { 0.25f, 0.1f } },
                              { kDelay, idx(kDelay, "Analog"), 0.0f, { 0.55f, 0.3f, 0.5f, 0.18f } },
                              { kReverb, idx(kReverb, "Plate"), 0.0f, { 0.45f, 0.5f, 0.15f } } }, 6.3f);
        add("Hard Rock 800",{ { kGate, 0, 0.0f, { 0.5f, 0.5f } }, { kDrive, idx(kDrive, "Green Drive"), 0.0f, { 0.1f, 0.6f, 0.35f, 1.0f } },
                              { kAmp, idx(kAmp, "Brit 800"), 0.0f, { 0.7f, 0.5f, 0.6f, 0.6f, 0.55f, 0.5f, 0.4f, 0.3f } },
                              { kCab, idx(kCab, "4x12 Modern"), 0.0f, { 0.25f, 0.1f } },
                              { kDelay, idx(kDelay, "Digital"), 0.0f, { 0.5f, 0.25f, 0.5f, 0.12f } } }, 6.8f);
        add("Stoner Fuzz",  { { kDist, idx(kDist, "Ram Fuzz"), 0.0f, { 0.7f, 0.4f, 0.6f, 1.0f, 0.0f } },
                              { kAmp, idx(kAmp, "Citrus Rock"), 0.0f, { 0.5f, 0.6f, 0.6f, 0.5f, 0.45f, 0.55f, 0.5f, 0.6f } },
                              { kCab, idx(kCab, "4x12 Vintage"), 0.0f, { 0.3f, 0.15f } },
                              { kReverb, idx(kReverb, "Room"), 0.0f, { 0.5f, 0.5f, 0.15f } } }, 3.4f);
        add("Doom",         { { kDist, idx(kDist, "Green Russian"), 0.0f, { 0.8f, 0.35f, 0.85f, 1.0f, 0.0f } },
                              { kAmp, idx(kAmp, "Solar 100"), 0.0f, { 0.7f, 0.7f, 0.5f, 0.45f, 0.4f, 0.6f, 0.5f, 0.6f } },
                              { kCab, idx(kCab, "4x12 Vintage"), 0.0f, { 0.35f, 0.2f } },
                              { kReverb, idx(kReverb, "Hall"), 0.0f, { 0.6f, 0.5f, 0.18f } } }, 1.4f);
        add("Heavy Seventies",      { { kDrive, idx(kDrive, "Range Boost"), 0.0f, { 0.65f, 0.6f, 0.5f, 1.0f } },
                              { kAmp, idx(kAmp, "Midlands 100"), 0.0f, { 0.6f, 0.55f, 0.65f, 0.55f, 0.5f, 0.55f, 0.4f, 0.5f } },
                              { kCab, idx(kCab, "4x12 Green"), 0.0f, { 0.3f, 0.15f } },
                              { kReverb, idx(kReverb, "Room"), 0.0f, { 0.45f, 0.5f, 0.15f } } }, 6.0f);
        add("Shoegaze",     { { kDist, idx(kDist, "Ram Fuzz"), 0.0f, { 0.75f, 0.45f, 0.5f, 1.0f, 0.0f } },
                              { kMod, idx(kMod, "Vibe Machine"), 0.0f, { 0.25f, 0.6f, 0.0f, 0.4f } },
                              { kAmp, idx(kAmp, "Blackface 85"), 0.0f, { 0.5f, 0.5f, 0.5f, 0.55f, 0.5f, 0.55f, 0.3f, 0.5f } },
                              { kCab, idx(kCab, "2x12 Blue"), 0.0f, { 0.3f, 0.2f } },
                              { kDelay, idx(kDelay, "Reverse"), 0.0f, { 0.6f, 0.4f, 0.55f, 0.3f } },
                              { kReverb, idx(kReverb, "Shimmer"), 0.0f, { 0.75f, 0.4f, 0.45f, 0.2f, 0.3f, 0.5f } } }, 6.9f);
        add("Surf",         { { kAmp, idx(kAmp, "Blackface 85"), 0.0f, { 0.3f, 0.45f, 0.5f, 0.7f, 0.6f, 0.5f, 0.2f, 0.3f } },
                              { kCab, idx(kCab, "2x12 Open"), 0.0f, { 0.2f, 0.1f } },
                              { kMod, idx(kMod, "Tremolo"), 0.0f, { 0.55f, 0.55f, 0.0f, 1.0f } },
                              { kReverb, idx(kReverb, "Spring"), 0.0f, { 0.55f, 0.4f, 0.45f } } }, 17.6f);
        add("Psych Vibe",   { { kDist, idx(kDist, "Round Germanium"), 0.0f, { 0.7f, 0.6f, 0.5f, 1.0f, 0.1f } },
                              { kMod, idx(kMod, "Vibe Machine"), 0.0f, { 0.35f, 0.7f, 0.0f, 0.3f } },
                              { kAmp, idx(kAmp, "Big Watt"), 0.0f, { 0.55f, 0.5f, 0.55f, 0.55f, 0.5f, 0.6f, 0.3f, 0.4f } },
                              { kCab, idx(kCab, "4x12 Green"), 0.0f, { 0.3f, 0.15f } },
                              { kDelay, idx(kDelay, "Tape Echo"), 0.0f, { 0.55f, 0.35f, 0.5f, 0.22f, 0.4f } } }, 5.5f);
        add("Metal",        { { kGate, 0, 0.0f, { 0.55f, 0.4f } }, { kDrive, idx(kDrive, "Green Drive"), 0.0f, { 0.0f, 0.65f, 0.25f, 1.0f } },
                              { kAmp, idx(kAmp, "Mega Gain"), 0.0f, { 0.75f, 0.55f, 0.35f, 0.6f, 0.6f, 0.5f, 0.5f, 0.3f } },
                              { kCab, idx(kCab, "4x12 Modern"), 0.0f, { 0.2f, 0.05f } },
                              { kDelay, idx(kDelay, "Digital"), 0.0f, { 0.5f, 0.2f, 0.5f, 0.1f } } }, 7.8f);
        add("Funk Wah",     { { kComp, idx(kComp, "Squash Comp"), 0.0f, { 0.6f, 0.4f, 0.55f, 1.0f } },
                              { kWah, idx(kWah, "Auto Wah"), 0.0f, { 0.15f, 0.75f, 0.6f, 1.0f, 0.6f } },
                              { kAmp, idx(kAmp, "Blackface 85"), 0.0f, { 0.3f, 0.5f, 0.5f, 0.6f, 0.5f, 0.5f, 0.3f, 0.3f } },
                              { kCab, idx(kCab, "2x12 Open"), 0.0f, { 0.25f, 0.1f } },
                              { kReverb, idx(kReverb, "Room"), 0.0f, { 0.4f, 0.5f, 0.15f } } }, 14.1f);
        add("Chainsaw",     { { kGate, 0, 0.0f, { 0.5f, 0.4f } }, { kDist, idx(kDist, "Swede Chainsaw"), 0.0f, { 0.8f, 1.0f, 1.0f, 1.0f, 0.0f } },
                              { kAmp, idx(kAmp, "Brit 800"), 0.0f, { 0.35f, 0.5f, 0.5f, 0.55f, 0.5f, 0.5f, 0.4f, 0.3f } },
                              { kCab, idx(kCab, "4x12 Vintage"), 0.0f, { 0.25f, 0.1f } } }, 4.8f);
        add("Fuzz Bass",    { { kComp, idx(kComp, "Opto"), 0.0f, { 0.5f, 0.5f, 0.5f, 1.0f } },
                              { kDist, idx(kDist, "Brit Fuzz MkII"), 0.0f, { 0.6f, 0.45f, 0.9f, 0.7f, 0.0f } },
                              { kAmp, idx(kAmp, "Fridge Bass"), 0.0f, { 0.5f, 0.65f, 0.5f, 0.45f, 0.4f, 0.5f, 0.5f, 0.3f } },
                              { kCab, idx(kCab, "8x10 Fridge"), 0.0f, { 0.3f, 0.1f } } }, 4.4f);
        add("Ambient",      { { kAmp, idx(kAmp, "Blackface 85"), 0.0f, { 0.3f, 0.5f, 0.5f, 0.55f, 0.45f, 0.5f, 0.3f, 0.3f } },
                              { kCab, idx(kCab, "2x12 Open"), 0.0f, { 0.3f, 0.2f } },
                              { kMod, idx(kMod, "Dimension"), 0.0f, { 0.3f, 0.6f, 0.0f, 0.5f } },
                              { kDelay, idx(kDelay, "Mod Delay"), 0.0f, { 0.7f, 0.55f, 0.45f, 0.35f, 0.5f } },
                              { kReverb, idx(kReverb, "Cloud"), 0.0f, { 0.75f, 0.45f, 0.5f, 0.2f, 0.3f, 0.6f } } }, 18.7f);
        // 1.5.2, asked by the user: a light RAT into the Green Russian and the Gold Coast (Acapulco Gold), a fridge
        // bass amp into a Celestion 4x12, a little lo-fi reverb
        add("Fuzz Stack",   { { kDist, idx(kDist, "Rodent"), 0.0f, { 0.25f, 0.55f, 0.5f, 1.0f, 0.0f } },
                              { kDist, idx(kDist, "Green Russian"), 0.0f, { 0.6f, 0.45f, 0.7f, 1.0f, 0.0f } },
                              { kDist, idx(kDist, "Gold Coast"), 0.0f, { 0.4f, 0.5f, 0.5f, 1.0f, 0.0f } },
                              { kAmp, idx(kAmp, "Fridge Bass"), 0.0f, { 0.45f, 0.6f, 0.55f, 0.5f, 0.45f, 0.5f, 0.45f, 0.4f } },
                              { kCab, idx(kCab, "4x12 Green"), 0.0f, { 0.3f, 0.15f } },
                              { kReverb, idx(kReverb, "Lo-Fi"), 0.0f, { 0.4f, 0.55f, 0.15f, 0.1f, 0.3f, 0.3f } } }, 4.5f);
        // 1.6: the octave pedal in a doom rig (sub octaves under a Big Muff, a big amp)
        add("Octave Doom",  { { kOctave, idx(kOctave, "Sub Two"), 0.0f, { 0.75f, 0.65f, 0.25f, 0.0f, 0.45f, 0.45f } },
                              { kDist, idx(kDist, "Green Russian"), 0.0f, { 0.7f, 0.4f, 0.75f, 1.0f, 0.0f } },
                              { kAmp, idx(kAmp, "Solar 100"), 0.0f, { 0.6f, 0.65f, 0.5f, 0.45f, 0.4f, 0.6f, 0.5f, 0.5f } },
                              { kCab, idx(kCab, "4x12 Vintage"), 0.0f, { 0.35f, 0.2f } },
                              { kReverb, idx(kReverb, "Hall"), 0.0f, { 0.55f, 0.5f, 0.14f } } }, 1.0f);
        // 1.9: the Brackets pedal (Parentheses Fuzz): some octave, 1N4148 clipping, boost off (turn Boost up for leads)
        add("Brackets Fuzz", { { kDist, idx(kDist, "Brackets"), 0.0f, { 0.55f, 0.5f, 0.6f, 0.0f, 0.6f } },
                              { kAmp, idx(kAmp, "Citrus Rock"), 0.0f, { 0.45f, 0.6f, 0.6f, 0.5f, 0.45f, 0.55f, 0.5f, 0.6f } },
                              { kCab, idx(kCab, "4x12 Vintage"), 0.0f, { 0.3f, 0.15f } },
                              { kReverb, idx(kReverb, "Room"), 0.0f, { 0.5f, 0.5f, 0.15f } } }, 3.0f);
        // 1.10: the new compressors, filters and modulations
        add("Funk Squeeze",  { { kComp, idx(kComp, "Gray OTA"), 0.0f, { 0.6f, 0.3f, 0.55f, 1.0f } },
                              { kWah, idx(kWah, "Resonator"), 0.0f, { 0.12f, 0.8f, 0.6f, 1.0f, 0.55f, 0.0f } },
                              { kAmp, idx(kAmp, "Blackface 85"), 8.0f, { 0.3f, 0.5f, 0.5f, 0.6f, 0.5f, 0.5f, 0.3f, 0.4f } },
                              { kCab, idx(kCab, "2x12 Open"), 0.0f, { 0.25f, 0.1f } },
                              { kReverb, idx(kReverb, "Room"), 0.0f, { 0.4f, 0.5f, 0.12f } } }, 6.0f);
        add("Swell Pad",     { { kComp, idx(kComp, "Swell"), 0.0f, { 0.5f, 0.6f, 0.45f, 1.0f } },
                              { kAmp, idx(kAmp, "Blackface 22"), 10.0f, { 0.3f, 0.5f, 0.5f, 0.55f, 0.5f, 0.5f, 0.3f, 0.4f } },
                              { kCab, idx(kCab, "1x12 Open"), 0.0f, { 0.25f, 0.1f } },
                              { kMod, idx(kMod, "Detune"), 0.0f, { 0.3f, 0.5f, 0.3f, 0.6f, 0.0f } },
                              { kDelay, idx(kDelay, "Digital"), 0.0f, { 0.6f, 0.45f, 0.5f, 0.3f, 0.2f, 0.0f } },
                              { kReverb, idx(kReverb, "Hall"), 0.0f, { 0.8f, 0.5f, 0.4f } } }, 8.5f);
        add("Glitch Slice",  { { kDist, idx(kDist, "Rodent"), 0.0f, { 0.6f, 0.45f, 0.5f, 1.0f, 0.0f } },
                              { kWah, idx(kWah, "Step Filter"), 0.0f, { 0.2f, 0.85f, 0.7f, 1.0f, 0.5f, 1.0f } },
                              { kAmp, idx(kAmp, "Brit 800"), 4.0f, { 0.45f, 0.5f, 0.6f, 0.55f, 0.5f, 0.5f, 0.4f, 0.5f } },
                              { kCab, idx(kCab, "4x12 Modern"), 0.0f, { 0.3f, 0.15f } },
                              { kMod, idx(kMod, "Slicer"), 0.0f, { 0.5f, 0.9f, 0.45f, 1.0f, 0.778f } } }, 6.0f);
    }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "Monolith";
        info.vendor       = "Gonzi Audio";   // must match plugin.json "manufacturer"
        info.uniqueId     = MPC_FOURCC(kUid[0], kUid[1], kUid[2], kUid[3]);
        info.version      = 1800;            // 1.8.0.0 (1.8: miniatures on the board; 1.7: miniatures; 1.6: Octave, tone circuits, 12AX7, Q-Links)
        info.isInstrument = false;
        info.numInputs    = 2;
        info.numOutputs   = 2;
        info.tailSamples  = 0;               // delays and reverbs ring on
        return info;
    }

    std::vector<FileEntry> nams_, cabs_;     // filled once in the constructor, read-only afterwards
    std::vector<int> amps_, pedals_;         // positions in nams_: the Amp list and the Pedal list
    Slot slot_[kSlots];
    std::atomic<int> type_[kSlots];          // each block's type, for the threads that cannot call get()
    std::atomic<int> model_[kSlots];         // each block's model, for the value texts
    mpc::dsp::Smoother inGain_, outGain_;
    mpc::dsp::Biquad diComp_; bool diCompOn_ = false;

    float tunerRing_[kTunerRing] = {};       // written by process(), read by the worker (a torn read only costs one reading)
    std::atomic<int> tunerWrite_{0};
    float tunerPrev_ = 0.0f; bool tunerHalf_ = false;
    std::vector<float> tunerCopy_, tunerScratch_;
    int tunerNote_ = -1, tunerSilent_ = 0, tick_ = 0; float tunerCents_ = 0.0f;
    std::atomic<float> inPeak_{0.0f};        // written by process(), taken by the worker
    std::atomic<unsigned> blocks_{0};        // process() calls, so the worker knows whether audio is running (1.4)
    unsigned lastBlocks_ = 0;
    float meterDb_ = -120.0f, autoPeakDb_ = -120.0f; int autoTicks_ = 0;
    std::atomic<int> autoState_{0};          // Auto Level: 0 idle, 1 waiting for a note, 2 listening
    std::atomic<bool> relaying_{false}, relayNotify_{false}, qNotify_{false};
    std::atomic<unsigned> typeNotify_{0};
    float bufL_[kMaxChunk], bufR_[kMaxChunk], dryL_[kMaxChunk], dryR_[kMaxChunk], tmp_[kMaxChunk];

    std::thread worker_;
    std::mutex loadMutex_;                   // worker <-> prepare(); never taken by process()
    std::atomic<bool> quit_{false}, namesDirty_{false}, ready_{false};
    std::atomic<unsigned> notifyMask_{0};
    double loadedRate_ = 0.0;
};

MPC_PLUGIN_ENTRY(Monolith)

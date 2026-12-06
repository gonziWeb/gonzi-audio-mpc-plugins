// SPDX-License-Identifier: GPL-3.0-only
// Plastic Acid (formerly Acid Rat) - an acid bass line synth with its own step sequencer, for the MPC.
// Copyright (C) 2026 Gonzi Audio.
//
// The sound engine and the line generator come from X0X, Charles Vestal's firmware for the M-VAVE FM-1
// (github.com/charlesvestal/fm1-x0x, GPL-3.0-only): its bass303 engine is a port of Open303 (Robin Schmidt, MIT)
// with Devilfish-style slide / accent-decay ranges and a soft drive, and TB-3PO writes random acid lines.
// Those sources are in src/x0x/ (see LICENSING.md); the Rodent and Orange pedals are Monolith's circuit models
// (BYOD, chowdsp_wdf) in src/monolith/. This file is the MPC plugin around them.
//
// Signal flow (mono until the delay):
//
//   MIDI notes ──┐                     ┌──────────── bass303 (X0X / Open303) ────────────┐
//                ├─> note / accent / ─>│ saw or square -> 4-pole diode ladder -> VCA     │─> pedal ─┬─> dry ──────┐
//   step         │   slide             │ (4x oversampled, Analog: the ladder saturates)  │          │             ├─> Master -> L / R
//   sequencer ───┘                     └─────────────────────────────────────────────────┘          └─> ping-pong ─┘
//   (16 steps x 8 patterns, the MPC's tempo)                                                            tempo delay
//
// Playing it from the MPC (Seq = Off):
//   * one note at a time, like the original;
//   * a note with velocity >= "Acc Vel" (100) is ACCENTED (louder, the filter opens further and "wows");
//   * a note that starts while the previous one is still held SLIDES to it without retriggering the envelopes.
// Seq = Keys: the pattern plays while a note is held, transposed by that note (C3 / note 60 = as written).
// Seq = Song: the pattern plays whenever the MPC plays; the last note received transposes it.
// Seq = Free: the pattern plays all the time on its own clock, at the MPC's tempo.
// A pattern: up to 16 steps, each a note (C..C), an octave (Down / Mid / Up), a time (Note / Tie / Rest), accent and
// slide, as on the original's panel. The pattern shown is 80 parameters (the touch grid and the Q-Links edit it);
// eight patterns are kept in the saved state and "Pattern" chooses which one is shown. RANDOM writes a new line from
// the generator into it. With Write on, each note played is stored in the next step. Notes 12..19 choose pattern 1..8.
//
// Realtime: nothing in process() allocates, locks or does I/O. The engine renders in pieces of at most 32 frames,
// cut at MIDI events and at the sequencer's steps, so timing is sample-accurate.

#include "mpc_plugin.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <stdint.h>
#include <utility>
#include <vector>

// ---- the X0X engine, compiled into this file (C sources that are also valid C++) --------------------------------
#define BASS303_OS 4          // oversampling of oscillator + filter: 4 as Open303 (X0X uses 2 on its microcontroller)
#define BASS303_LITE 0        // X0X's overload guard (drop the oversampling): not needed here
#define BASS303_CTRL 4        // envelopes and filter coefficients every 4 samples, interpolated (X0X's setting)
namespace x0x {
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "x0x/bass303.c"
#include "x0x/tb3po.c"
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
} // namespace x0x

// 1.7.0: the RAT and DS-1 pedals: Gonzi Audio's Monolith's "Rodent" (BYOD's circuit model of the ProCo RAT's
// clipping stage and filter, 2x oversampled) and "Orange Dist" (a Boss DS-1 style clipper and tone), in src/monolith/
// (copied unchanged from Plastic Rhythm 2.2; licences in LICENSING.md).
#include "monolith/fx_pedals.h"

namespace {

// The order here is the parameter order the MPC saves. Plastic Acid 1.0.0 renumbered it once, before the first publication (the
// saved state finds parameters by id, so older projects still load what still exists). From now on: permanent, only
// ever append.
enum ParamIndex
{
    // ---- the 303 -------------------------------------------------------------------------------------------------
    kMaster = 0,   // dB, output level after everything (parameter 0: harmless when the host nudges it)
    kCutoff,       // Hz, the filter's resting cutoff (50..2394 Hz; the original's knob is 314..2394; the envelope goes above)
    kReso,         // %
    kEnvMod,       // %, how far the decay envelope opens the filter
    kDecay,        // ms, filter envelope decay of normal notes (accented notes use Acc Decay)
    kAccent,       // %, how much an accented note adds (level and filter)
    kWave,         // Saw / Square
    kTune,         // cents
    kOctave,       // -2..+2 octaves, applied to every note
    kSlide,        // ms, slide time (stock: 60)
    kAccDecay,     // ms, filter envelope decay of accented notes (stock: 200)
    kAccVel,       // velocity from which a played note is accented
    kAnalog,       // %, the filter's input stage and the VCA saturating (0 = Open303's linear filter)
    // ---- the drive pedal and the echo ------------------------------------------------------------------------------
    kDrive,        // %, 0 = bypassed
    kDriveType,    // Off / Soft / Rodent / Orange / Fuzz / Crush
    kDistTone,     // %, -100 dark .. +100 bright
    kDistMix,      // %, the driven sound against the clean one (100 = all driven)
    kAutoGain,     // on: the drive's level follows the clean sound's
    kDelayMix,     // %
    kDelayTime,    // tempo division
    kDelayFdbk,    // %
    // ---- the sequencer -----------------------------------------------------------------------------------------
    kSeqMode,      // Off / Keys / Song / Free
    kRate,         // step length
    kGate,         // %, note length within a step
    kSwing,        // %
    kPattern,      // 1..8: which stored pattern the step parameters show and play
    kSteps,        // 1..16: the pattern's length (stored with the pattern)
    kWrite,        // on: notes played are stored step by step, then it turns itself off
    // ---- what RANDOM writes (TB-3PO, the line generator) -------------------------------------------------------
    kDensity,      // %, how many steps play
    kSeqAccent,    // %, chance of an accent
    kSeqSlide,     // %, chance of a slide
    kOctRange,     // 1..3 octaves the line may use
    kRoot,         // C..B
    kScale,
    kBaseOct,      // octave of the root
    // ---- beyond the 303 (every default leaves the sound as the original's) ---------------------------------------
    kBlend,        // %, the other wave mixed in
    kSub,          // %, sub-oscillator level (a square below the note)
    kSubOct,       // 1 or 2 octaves down
    kPulseW,       // %, the square's duty (46.9 = the original's)
    kNoise,        // %, white noise into the filter
    kCutShift,     // octaves added to the cutoff
    kKeyTrack,     // %, how far the cutoff follows the note
    kFiltFM,       // %, the oscillator moves the cutoff at audio rate
    kLowCut,       // Hz, highpass after the synth (20 = off)
    kEnvAttack,    // ms, the filter envelope's rise (3 = the original's)
    kAccSweep,     // %, size of the accent's filter sweep (100 = the original's)
    kAmpAttack,    // ms, volume fade-in (0 = none)
    kAmpDecay,     // ms, how the volume falls while the note is held (1230 = the original's)
    kRelease,      // ms, after the note ends (0 = the original's: 1 ms, 50 ms accented)
    kLfoShape,     // Sine / Triangle / Saw / Square / S&H
    kLfoSync,      // Free (Hz) / Sync (tempo division)
    kLfoRate,      // Hz, when Free
    kLfoDiv,       // length of one cycle, when Sync
    kLfoCut,       // %, LFO to cutoff (100 = +-3 octaves)
    kLfoPitch,     // semitones, LFO to pitch
    kLfoPW,        // %, LFO to the square's duty
    // ---- the screen ------------------------------------------------------------------------------------------------
    kCase,         // the case colour: Green / Purple / Orange / Black / White (programs leave it)
    kPage,         // the page shown: Sequence / Sound / More
    kClear,        // key: empty the pattern
    kRandom,       // key: a new line from the generator in the pattern shown
    kShiftL,       // key: every step one to the left (the first goes last)
    kShiftR,       // key: every step one to the right
    kCopy,         // key: the pattern shown into the clipboard
    kPaste,        // key: the clipboard into the pattern shown
    // ---- the pattern shown: 16 steps (the touch grid and the Q-Links edit these) --------------------------------
    kStepNote,                              // 16 x C, C#, .. B, C'
    kStepOct   = kStepNote + 16,            // 16 x Down / Mid / Up
    kStepTime  = kStepOct + 16,             // 16 x Note / Tie / Rest: the step's length (the "time" row)
    kStepAcc   = kStepTime + 16,            // 16 x accent
    kStepSlide = kStepAcc + 16,             // 16 x slide into the next step
    // ---- read-only, written by the plugin for the screen -----------------------------------------------------------
    kPos = kStepSlide + 16,        // the step being played (0 = stopped), for the running light
    kLevel,                        // 0..1 = -48..0 dB, the synth's peak (the needle)
    kScope0,                       // 128 points of the waveform, -1..1
    kNumScope = 128,
    // ---- the Q-Links' relays, aimed at the page shown (kQTarget) ----------------------------------------------------
    kQ1 = kScope0 + kNumScope,
    kNumQ = 16,
    kNumParams = kQ1 + kNumQ       // 290
};
enum { kTimeNote = 0, kTimeTie, kTimeRest };
enum { kDrvOff = 0, kDrvSoft, kDrvRodent, kDrvOrange, kDrvFuzz, kDrvCrush };   // (Plastic Acid 1.0.0: Tube and Fold gone)
constexpr float kStockDuty = 46.9f, kStockAmpDecay = 1230.0f;
constexpr float kLfoDivBeats[10] = {32.0f, 16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 2.0f / 3.0f, 1.0f / 3.0f};

constexpr int kNumPatterns = 8, kPatSteps = 16;

// 1.6.0: what Q-Link n turns on each page (the MPC One's four knobs bank by rows: bank 1 = Q1..Q4, ...).
// Sequence: the notes of the 16 steps. Sound: the 303's classic knobs first. More: the generator and the LFO.
constexpr int kQTarget[3][16] = {
    {kStepNote + 0, kStepNote + 1, kStepNote + 2,  kStepNote + 3,  kStepNote + 4,  kStepNote + 5,  kStepNote + 6,  kStepNote + 7,
     kStepNote + 8, kStepNote + 9, kStepNote + 10, kStepNote + 11, kStepNote + 12, kStepNote + 13, kStepNote + 14, kStepNote + 15},
    {kCutoff, kReso, kEnvMod, kDecay,  kAccent, kAccDecay, kSlide, kTune,          // the classic knobs first
     kDrive, kDistTone, kDistMix, kDelayMix,  kDelayFdbk, kOctave, kMaster, kAnalog},
    {kRoot, kScale, kBaseOct, kOctRange,  kDensity, kSeqAccent, kSeqSlide, kSwing,  // what RANDOM writes, then sound
     kBlend, kSub, kNoise, kKeyTrack,  kLfoRate, kLfoCut, kLfoPitch, kLfoPW}};

// A step packed into an integer: note 0..12 | octave 0..2 << 4 | gate << 6 | accent << 7 | slide << 8 | tie << 9.
// Octave Down starts at MIDI note 24 (C1), Mid at 36, Up at 48; the thirteenth key is the C above.
// Tie (1.3.0): the step holds the note before it (no new note, no retrigger); only meaningful with the gate on.
inline uint32_t packStep(int note, int oct, bool gate, bool acc, bool slide, bool tie = false)
{
    return (uint32_t)(note & 15) | ((uint32_t)(oct & 3) << 4) | (gate ? 64u : 0u) | (acc ? 128u : 0u) | (slide ? 256u : 0u)
         | (gate && tie ? 512u : 0u);
}
inline uint32_t packMidi(int midi, bool gate, bool acc, bool slide)     // any MIDI note, folded into 24..60
{
    while (midi < 24) midi += 12;
    while (midi > 60) midi -= 12;
    if (midi == 60) return packStep(12, 2, gate, acc, slide);
    return packStep((midi - 24) % 12, (midi - 24) / 12, gate, acc, slide);
}
inline int  stepMidi(uint32_t v)  { return 24 + 12 * (int)((v >> 4) & 3) + (int)(v & 15); }
inline bool stepGate(uint32_t v)  { return (v & 64u) != 0; }
inline bool stepAcc(uint32_t v)   { return (v & 128u) != 0; }
inline bool stepSlide(uint32_t v) { return (v & 256u) != 0; }
inline bool stepTie(uint32_t v)   { return (v & 512u) != 0; }
inline int  timeOf(uint32_t v)  { return !stepGate(v) ? kTimeRest : stepTie(v) ? kTimeTie : kTimeNote; }

enum { kSeqOff = 0, kSeqKeys, kSeqSong, kSeqFree };   // Free (1.5.0): plays all the time, at the MPC's tempo

constexpr float kStepBeats[5]   = {0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f};   // 1/8 1/8T 1/16 1/16T 1/32
constexpr bool  kStepTriplet[5] = {false, true, false, true, false};
constexpr float kDelayBeats[5]  = {0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f};           // 1/16 1/8T 1/8 1/8D 1/4
constexpr int   kChunk = 32;            // frames rendered at once at most
constexpr int   kScopeHist = 8192;      // samples of the synth kept for the oscilloscope (power of two)
constexpr int   kScopeRate = 20;        // screen updates a second (the MPC One redraws about that often)
constexpr int   kMaxHeld = 8;           // held notes remembered (for slides back to a note still held)
constexpr float kEngineVolume = 96.0f;  // the engine's own Volume pot (X0X's default): it sits before the drive

inline float dbToGain(float db) { return db <= -59.9f ? 0.0f : std::pow(10.0f, db * 0.05f); }

} // namespace

class PlasticAcid : public mpc::Plugin
{
public:
    PlasticAcid() : mpc::Plugin(makeInfo())
    {
        makeFactoryPatterns();
        // ---- the 303
        addParam(mpc::floatParam ("master",    "Master",     -60.0f, 6.0f, 0.0f, "dB", 1));
        addParam(mpc::logParam   ("cutoff",    "Cutoff",     50.0f, 2394.0f, 870.0f, "Hz", 0));
        addParam(mpc::floatParam ("reso",      "Reso",       0.0f, 100.0f, 60.0f, "%", 0));
        addParam(mpc::floatParam ("envmod",    "Env Mod",    0.0f, 100.0f, 50.0f, "%", 0));
        addParam(mpc::logParam   ("decay",     "Decay",      200.0f, 2000.0f, 630.0f, "ms", 0));
        addParam(mpc::floatParam ("accent",    "Accent",     0.0f, 100.0f, 60.0f, "%", 0));
        addParam(mpc::choiceParam("wave",      "Wave",       {"Saw", "Square"}, 0));
        addParam(mpc::floatParam ("tune",      "Tune",       -100.0f, 100.0f, 0.0f, "ct", 0));
        addParam(mpc::intParam   ("octave",    "Octave",     -2, 2, 0));
        addParam(mpc::floatParam ("slide",     "Slide",      2.0f, 360.0f, 60.0f, "ms", 0, 0.5f));
        addParam(mpc::floatParam ("accdecay",  "Acc Decay",  30.0f, 3000.0f, 200.0f, "ms", 0, 0.4f));
        addParam(mpc::intParam   ("accvel",    "Acc Vel",    1, 127, 100));
        addParam(mpc::floatParam ("analog",    "Analog",     0.0f, 100.0f, 50.0f, "%", 0));
        // ---- the drive pedal and the echo
        addParam(mpc::floatParam ("drive",     "Drive",      0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::choiceParam("drivetype", "Drive Type", {"Off", "Soft", "Rodent", "Orange", "Fuzz", "Crush"}, 2));
        addParam(mpc::floatParam ("disttone",  "Dist Tone",  -100.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("distmix",   "Dist Mix",   0.0f, 100.0f, 100.0f, "%", 0));
        addParam(mpc::boolParam  ("autogain",  "Auto Gain",  false));
        addParam(mpc::floatParam ("delaymix",  "Delay Mix",  0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::choiceParam("delaytime", "Delay Time", {"1/16", "1/8T", "1/8", "1/8D", "1/4"}, 3));
        addParam(mpc::floatParam ("delayfdbk", "Delay Fdbk", 0.0f, 90.0f, 45.0f, "%", 0));
        // ---- the sequencer
        addParam(mpc::choiceParam("seqmode",   "Seq",        {"Off", "Keys", "Song", "Free"}, 0));
        addParam(mpc::choiceParam("rate",      "Rate",       {"1/8", "1/8T", "1/16", "1/16T", "1/32"}, 2));
        addParam(mpc::floatParam ("gate",      "Gate",       10.0f, 95.0f, 50.0f, "%", 0));
        addParam(mpc::floatParam ("swing",     "Swing",      0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::choiceParam("pattern",   "Pattern",    {"1", "2", "3", "4", "5", "6", "7", "8"}, 0));
        addParam(mpc::choiceParam("steps",     "Steps",      {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16"},
                                  factoryLen_[0] - 1));
        addParam(notAutomated(mpc::boolParam("write", "Write", false)));
        // ---- what RANDOM writes
        addParam(mpc::floatParam ("density",   "Density",    0.0f, 100.0f, 70.0f, "%", 0));
        addParam(mpc::floatParam ("seqaccent", "Seq Accent", 0.0f, 100.0f, 40.0f, "%", 0));
        addParam(mpc::floatParam ("seqslide",  "Seq Slide",  0.0f, 100.0f, 25.0f, "%", 0));
        addParam(mpc::intParam   ("octrange",  "Oct Range",  1, 3, 2));
        addParam(mpc::choiceParam("root",      "Root",       {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, 9));
        addParam(mpc::choiceParam("scale",     "Scale",      {"Minor", "Phrygian", "Harm Minor", "Min Pent", "Dorian", "Major"}, 0));
        addParam(mpc::intParam   ("baseoct",   "Base Oct",   0, 3, 1));
        // ---- beyond the 303
        addParam(mpc::floatParam ("blend",     "Blend",      0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("sub",       "Sub",        0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::choiceParam("suboct",    "Sub Oct",    {"1 down", "2 down"}, 0));
        addParam(mpc::floatParam ("pulsew",    "Pulse W",    5.0f, 95.0f, kStockDuty, "%", 1));
        addParam(mpc::floatParam ("noise",     "Noise",      0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("cutshift",  "Cut Shift",  -3.0f, 3.0f, 0.0f, "oct", 2));
        addParam(mpc::floatParam ("keytrack",  "Key Track",  0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("filtfm",    "Filter FM",  0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::logParam   ("lowcut",    "Low Cut",    20.0f, 800.0f, 20.0f, "", 0));      // (unit in formatValue)
        addParam(mpc::logParam   ("envattack", "Env Attack", 3.0f, 300.0f, 3.0f, "ms", 0));
        addParam(mpc::floatParam ("accsweep",  "Acc Sweep",  0.0f, 200.0f, 100.0f, "%", 0));
        addParam(mpc::floatParam ("ampattack", "Amp Attack", 0.0f, 500.0f, 0.0f, "", 0, 0.4f));
        addParam(mpc::logParam   ("ampdecay",  "Amp Decay",  30.0f, 8000.0f, kStockAmpDecay, "ms", 0));
        addParam(mpc::floatParam ("release",   "Release",    0.0f, 2000.0f, 0.0f, "", 0, 0.4f));
        addParam(mpc::choiceParam("lfoshape",  "LFO Shape",  {"Sine", "Triangle", "Saw", "Square", "S&H"}, 0));
        addParam(mpc::choiceParam("lfosync",   "LFO Sync",   {"Free", "Sync"}, 1));
        addParam(mpc::logParam   ("lforate",   "LFO Rate",   0.05f, 30.0f, 2.0f, "Hz", 2));
        addParam(mpc::choiceParam("lfodiv",    "LFO Div",    {"8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/4T", "1/8T"}, 3));
        addParam(mpc::floatParam ("lfocut",    "LFO>Cut",    0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("lfopitch",  "LFO>Pitch",  0.0f, 12.0f, 0.0f, "st", 2, 0.5f));
        addParam(mpc::floatParam ("lfopw",     "LFO>PW",     0.0f, 100.0f, 0.0f, "%", 0));
        // ---- the screen
        addParam(notAutomated(mpc::choiceParam("case", "Case", {"Green", "Purple", "Orange", "Black", "White"}, 1)));
        addParam(notAutomated(mpc::choiceParam("page", "Page", {"Sequence", "Sound", "More"}, 0)));
        addParam(notAutomated(mpc::boolParam("clear",  "Clear",   false)));
        addParam(notAutomated(mpc::boolParam("random", "Random",  false)));
        addParam(notAutomated(mpc::boolParam("shiftl", "Shift <", false)));
        addParam(notAutomated(mpc::boolParam("shiftr", "Shift >", false)));
        addParam(notAutomated(mpc::boolParam("copy",   "Copy",    false)));
        addParam(notAutomated(mpc::boolParam("paste",  "Paste",   false)));
        // ---- the pattern shown (pattern 1 to begin with)
        static const char* const kinds[5][2] = {{"note", "Note"}, {"oct", "Oct"}, {"time", "Time"}, {"acc", "Acc"}, {"slide", "Slide"}};
        for (int kind = 0; kind < 5; ++kind)
            for (int st = 0; st < kPatSteps; ++st)
            {
                char id[24], name[24];
                std::snprintf(id, sizeof id, "s%02d_%s", st + 1, kinds[kind][0]);
                std::snprintf(name, sizeof name, "S%d %s", st + 1, kinds[kind][1]);
                const uint32_t v = factory_[0][st];
                if (kind == 0)      addParam(mpc::choiceParam(id, name, {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "C'"}, (int)(v & 15)));
                else if (kind == 1) addParam(mpc::choiceParam(id, name, {"Down", "Mid", "Up"}, (int)((v >> 4) & 3)));
                else if (kind == 2) addParam(mpc::choiceParam(id, name, {"Note", "Tie", "Rest"}, timeOf(v)));
                else                addParam(mpc::boolParam(id, name, kind == 3 ? stepAcc(v) : stepSlide(v)));
            }
        for (int pt = 0; pt < kNumPatterns; ++pt)
        {
            for (int st = 0; st < kPatSteps; ++st) slots_[pt][st].store(factory_[pt][st], std::memory_order_relaxed);
            slotLen_[pt].store(factoryLen_[pt], std::memory_order_relaxed);
        }
        // ---- read-only, for the screen
        addParam(notAutomated(mpc::choiceParam("pos", "Pos", {"-", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16"}, 0)));
        addParam(notAutomated(mpc::floatParam("level", "Level", 0.0f, 1.0f, 0.0f, "", 2)));
        for (int i = 0; i < kNumScope; ++i)
        {
            char id[16], name[16];
            std::snprintf(id, sizeof id, "scope%03d", i + 1);
            std::snprintf(name, sizeof name, "Scope %d", i + 1);
            addParam(notAutomated(mpc::floatParam(id, name, -1.0f, 1.0f, 0.0f, "", 2)));
        }
        // ---- the Q-Links' relays
        for (int q = 0; q < kNumQ; ++q)
        {
            char id[16], name[16];
            std::snprintf(id, sizeof id, "q%02d", q + 1);
            std::snprintf(name, sizeof name, "Q%d", q + 1);
            addParam(notAutomated(mpc::floatParam(id, name, 0.0f, 1.0f, 0.0f, "", 2)));
        }
        for (int pg = 0; pg < 3; ++pg)
            for (int q = 0; q < kNumQ; ++q) qOf_[pg][kQTarget[pg][q]] = (int8_t)(q + 1);

        for (int i = 0; i < fx::kNumDists; ++i)    // the pedals from Monolith
        {
            if (std::strcmp(fx::kDists[i].name, "Rodent") == 0) rodentModel_ = &fx::kDists[i];
            if (std::strcmp(fx::kDists[i].name, "Orange Dist") == 0) orangeModel_ = &fx::kDists[i];
        }

        // Built-in programs: the defaults with a few values changed each. A program sets every parameter (so that
        // choosing "Acid Rat" also turns the sub-oscillator and the LFO back off), which includes the step
        // parameters: reset() puts the patterns, the pattern shown and the sequencer's source back afterwards.
        program("Plastic Acid",  {});
        program("Squelch",       {{kCutoff, 520}, {kReso, 88}, {kEnvMod, 78}, {kDecay, 330}, {kAccent, 80}, {kAnalog, 70}});
        program("Hollow Square", {{kWave, 1}, {kCutoff, 430}, {kReso, 72}, {kEnvMod, 62}, {kDecay, 520}, {kAccent, 70}});
        program("Rodent Bite",   {{kCutoff, 700}, {kReso, 80}, {kEnvMod, 70}, {kDecay, 380}, {kAccent, 75},
                                  {kDrive, 55}, {kDriveType, kDrvRodent}, {kMaster, -0.5f}});
        program("Soft Burn",     {{kCutoff, 600}, {kReso, 66}, {kEnvMod, 55}, {kDecay, 900}, {kDrive, 60}, {kDriveType, kDrvSoft}, {kMaster, 3}});
        program("Devil Slide",   {{kCutoff, 480}, {kReso, 84}, {kEnvMod, 66}, {kDecay, 450}, {kSlide, 220}, {kAccDecay, 900},
                                  {kAccent, 85}});
        program("Dub Acid",      {{kCutoff, 560}, {kReso, 78}, {kEnvMod, 60}, {kDecay, 300}, {kDelayMix, 38}, {kDelayTime, 3},
                                  {kDelayFdbk, 55}});
        program("Keys: Hold Pad", {{kSeqMode, kSeqKeys}, {kCutoff, 540}, {kReso, 84}, {kEnvMod, 74}, {kDecay, 340}, {kAccent, 80}});
        program("Rave Song",     {{kSeqMode, kSeqSong}, {kCutoff, 640}, {kReso, 86}, {kEnvMod, 76}, {kDecay, 300}, {kAccent, 85},
                                  {kDrive, 40}, {kDriveType, kDrvRodent}, {kAnalog, 80}, {kMaster, 0.6f}});
        program("Deep Growl",    {{kCutoff, 90}, {kReso, 82}, {kEnvMod, 85}, {kDecay, 520}, {kAccent, 80}, {kAnalog, 100},
                                  {kSub, 35}, {kMaster, 1.5f}});
        program("Sub Acid",      {{kCutoff, 480}, {kReso, 72}, {kEnvMod, 62}, {kDecay, 380}, {kAccent, 75}, {kSub, 75},
                                  {kDrive, 25}, {kDriveType, kDrvRodent}, {kMaster, 0.5f}});
        program("PWM Hollow",    {{kWave, 1}, {kCutoff, 700}, {kReso, 58}, {kEnvMod, 48}, {kDecay, 700}, {kLfoPW, 75}, {kLfoSync, 0},
                                  {kLfoRate, 0.45f}, {kAmpDecay, 4000}, {kRelease, 120}, {kMaster, 1.5f}});
        program("Wobble",        {{kCutoff, 420}, {kReso, 74}, {kEnvMod, 20}, {kDecay, 900}, {kSub, 45}, {kBlend, 30}, {kLfoCut, 42},
                                  {kLfoSync, 1}, {kLfoDiv, 6}, {kLfoShape, 0}, {kAmpDecay, 6000}, {kRelease, 60}, {kMaster, 0.5f}});
        program("Screamer",      {{kCutoff, 620}, {kReso, 86}, {kEnvMod, 70}, {kDecay, 360}, {kAccent, 85}, {kFiltFM, 55},
                                  {kKeyTrack, 70}, {kCutShift, 0.6f}, {kAccSweep, 160}, {kDrive, 35}, {kDriveType, kDrvRodent}, {kMaster, 1.5f}});
        program("Slow Riser",    {{kCutoff, 420}, {kReso, 80}, {kEnvMod, 80}, {kDecay, 1100}, {kEnvAttack, 140}, {kAmpAttack, 60},
                                  {kRelease, 350}, {kAmpDecay, 5000}, {kBlend, 40}, {kDelayMix, 25}, {kMaster, 0.0f}});
        program("S&H Robot",     {{kWave, 1}, {kCutoff, 560}, {kReso, 82}, {kEnvMod, 35}, {kDecay, 300}, {kLfoShape, 4}, {kLfoSync, 1},
                                  {kLfoDiv, 7}, {kLfoCut, 38}, {kNoise, 8}, {kPulseW, 30}, {kMaster, 3}});
        program("Orange Crunch", {{kCutoff, 660}, {kReso, 78}, {kEnvMod, 64}, {kDecay, 400}, {kAccent, 75},
                                  {kDrive, 60}, {kDriveType, kDrvOrange}, {kDistTone, 10}, {kMaster, 1.5f}});
        program("Fuzz Box",      {{kCutoff, 560}, {kReso, 78}, {kEnvMod, 66}, {kDecay, 360}, {kAccent, 75},
                                  {kDrive, 62}, {kDriveType, kDrvFuzz}, {kDistTone, -20}, {kAutoGain, 1}, {kMaster, 0}});
        program("Crushed",       {{kCutoff, 640}, {kReso, 80}, {kEnvMod, 64}, {kDecay, 380}, {kAccent, 75},
                                  {kDrive, 55}, {kDriveType, kDrvCrush}, {kDistTone, 25}, {kDistMix, 85}, {kAutoGain, 1}, {kMaster, 0}});
        program("Free Runner",   {{kSeqMode, kSeqFree}, {kCutoff, 580}, {kReso, 82}, {kEnvMod, 70}, {kDecay, 340}, {kAccent, 80},
                                  {kDelayMix, 20}});
    }

    bool formatValue(int index, float plain, std::string& out) override
    {
        char buf[32];
        if (index >= kQ1 && index < kQ1 + kNumQ)            // a Q-Link relay shows what it turns: "Cutoff 870 Hz"
        {
            const int t = kQTarget[mpc::clamp(getInt(kPage), 0, 2)][index - kQ1];
            const float tp = param(t).toPlain(param(index).toNormalised(plain));
            std::string v;
            if (!formatValue(t, tp, v)) v = param(t).display(tp);
            out = param(t).name + " " + v;
            return true;
        }
        if (index == kLowCut)         { if (plain <= 20.5f) out = "Off"; else { std::snprintf(buf, sizeof buf, "%d Hz", (int)std::lround(plain)); out = buf; } return true; }
        if (index == kAmpAttack)      { if (plain < 0.5f) out = "Off"; else { std::snprintf(buf, sizeof buf, "%d ms", (int)std::lround(plain)); out = buf; } return true; }
        if (index == kRelease)        { if (plain < 0.5f) out = "Stock"; else { std::snprintf(buf, sizeof buf, "%d ms", (int)std::lround(plain)); out = buf; } return true; }
        return false;
    }

    // 1.6.0: the Q-Link relays. Turning Q-Link n moves its target on the page shown; the target moving otherwise
    // (the screen, a pattern shown, a program) moves the relay; choosing another page re-aims all sixteen.
    void parameterChanged(int index, float plain) override
    {
        // 1.8.1: a key pressed on the screen is remembered here, the moment the host sets it (the MPC One does not
        // do ResetOnGestureEnd/, and a press shorter than a block would be missed by reading the value once a block)
        if (plain >= 0.5f && !selfSet_.load(std::memory_order_relaxed))
            for (int k = 0; k < kNumKeys; ++k)
                if (index == kKeys[k]) { presses_.fetch_or(1u << k, std::memory_order_acq_rel); return; }
        if (relaying_.load()) return;
        const int pg = mpc::clamp((int)std::lround(index == kPage ? plain : get(kPage)), 0, 2);
        if (index >= kQ1 && index < kQ1 + kNumQ)
        {
            const int t = kQTarget[pg][index - kQ1];
            const float n = param(index).toNormalised(plain);
            if (std::fabs(getNormalised(t) - n) <= 1e-5f) return;
            relaying_.store(true);
            setNormalised(t, n);
            relaying_.store(false);
            pendingNotify_[t].store(true);
            anyPending_.store(true);
        }
        else if (index == kPage) mirrorQ(pg);
        else if (index >= 0 && index < kNumParams && qOf_[pg][index] > 0)
        {
            const int q = qOf_[pg][index] - 1;
            relaying_.store(true);
            setNormalised(kQ1 + q, getNormalised(index));
            relaying_.store(false);
            pendingNotify_[kQ1 + q].store(true);
            anyPending_.store(true);
        }
    }

    void mirrorQ(int pg)
    {
        relaying_.store(true);
        for (int q = 0; q < kNumQ; ++q)
        {
            const float n = getNormalised(kQTarget[pg][q]);
            if (std::fabs(getNormalised(kQ1 + q) - n) > 1e-6f) setNormalised(kQ1 + q, n);
            pendingNotify_[kQ1 + q].store(true);
        }
        relaying_.store(false);
        anyPending_.store(true);
    }

    void prepare(double sampleRate, int maxBlockSize) override
    {
        (void)maxBlockSize;
        sampleRate_ = (float)sampleRate;
        x0x::bass303_set_rate(sampleRate_);
        pedal_.prepare(sampleRate);
        size_t want = 1;
        while (want < (size_t)(sampleRate_ * 2.05f)) want <<= 1;    // 2 s of delay: a quarter note down to 30 bpm
        if (delayL_.size() != want) { delayL_.assign(want, 0.0f); delayR_.assign(want, 0.0f); }
        reset();
    }

    void reset() override
    {
        x0x::bass303_init(&eng_);
        x0x::bass303_set(&eng_, x0x::BASS303_VOLUME, kEngineVolume);
        for (float& v : potSet_) v = -1.0f;
        smoothInit_ = true;
        std::fill(delayL_.begin(), delayL_.end(), 0.0f);
        std::fill(delayR_.begin(), delayR_.end(), 0.0f);
        delayPos_ = 0; delayLen_ = 0.0f; fbLpL_ = fbLpR_ = fbHpL_ = fbHpR_ = 0.0f;
        gain_ = dbToGain(get(kMaster));
        numHeld_ = 0; latchNote_ = 60;
        seqRunning_ = false; seqSounding_ = false; seqPrevSlide_ = false; offCountdown_ = -1;
        beat_ = 0.0; wasPlaying_ = false; lastMode_ = -1;

        for (float& v : deepSet_) v = -1e9f;
        analogSet_ = -1.0f; lowOct_ = std::log2(std::fmin(get(kCutoff), 314.0f) / 314.0f);      // the engine was initialised: give it the 1.2 settings again
        lowCutX_ = lowCutY_ = 0.0f; lfoPhase_ = 0.0f; lfoCycle_ = 0; lfoHold_ = 0.0f;

        // The patterns: after a state load the saved ones are waiting in the staging copy (see loadExtraState).
        // Otherwise a program may just have written defaults over the step parameters: the patterns, which pattern
        // is shown and (unless the program chooses it) what the sequencer plays are put back from what the audio
        // thread last had. When no program was applied this changes nothing.
        const bool staged = stagedReady_.exchange(false, std::memory_order_acq_rel);
        if (!staged)
        {
            setParam(kPattern, (float)curPattern_);
            setParam(kCase, (float)caseSeen_);       // 1.5.0: a program does not change the case colour
            setParam(kPage, (float)pageSeen_);       // 1.6.0: nor the page shown
            setParam(kWrite, 0.0f);
            showPattern(curPattern_);
        }
        seenProgram_ = currentProgram();
        curPattern_ = mpc::clamp(getInt(kPattern), 0, kNumPatterns - 1);
        if (staged)
        {
            for (int pt = 0; pt < kNumPatterns; ++pt)
            {
                for (int st = 0; st < kPatSteps; ++st) slots_[pt][st].store(staged_[pt][st], std::memory_order_relaxed);
                slotLen_[pt].store(stagedLen_[pt], std::memory_order_relaxed);
            }
            showPattern(curPattern_);
        }
        for (int k = 0; k < kNumKeys; ++k) lastKey_[k] = getBool(kKeys[k]);     // (a key saved on: no action at load)
        presses_.store(0u);
        pedal_.reset(); pedalModel_ = nullptr;
        dcX_ = dcY_ = toneLp_ = 0.0f; agDry_ = agWet_ = 0.0f; agGain_ = 1.0f; crushHold_ = 0.0f; crushCount_ = 0;
        std::fill(scopeHist_, scopeHist_ + kScopeHist, 0.0f); scopePos_ = 0; scopePeak_ = 0.0f; scopeScale_ = 1.0f;
        scopeUntil_ = 0;
        scopeHold_ = (int)(2.0f * sampleRate_);   // the displays keep the values they had (or were loaded with) for 2 s
        // Write and the running light as they were saved: the light is only moved when the step changes, so a
        // state that is loaded comes back exactly (a light saved mid-pattern stays until the next start or stop).
        writing_ = lastWrite_ = getBool(kWrite); writeCursor_ = 0; writeHeld_ = -1;
        pos_ = writing_ ? 1 : 0;
        mirrorQ(mpc::clamp(getInt(kPage), 0, 2));   // 1.6.0: the relays on the page's targets
    }

    // The eight patterns travel in the saved state next to the parameters: "ARP1", then per pattern its length
    // and 16 steps of two bytes. Both run on the UI thread; the audio thread only sees them through atomics and
    // the staging copy that reset() swaps in.
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        out.insert(out.end(), {'A', 'R', 'P', '1'});
        const bool pending = stagedReady_.load(std::memory_order_acquire);   // loaded but not yet taken by reset()
        for (int pt = 0; pt < kNumPatterns; ++pt)
        {
            out.push_back((uint8_t)(pending ? stagedLen_[pt] : slotLen_[pt].load(std::memory_order_relaxed)));
            for (int st = 0; st < kPatSteps; ++st)
            {
                const uint32_t v = pending ? staged_[pt][st] : slots_[pt][st].load(std::memory_order_relaxed);
                out.push_back((uint8_t)(v & 255)); out.push_back((uint8_t)(v >> 8));
            }
        }
    }

    void loadExtraState(const uint8_t* data, size_t size) override
    {
        const size_t need = 4 + (size_t)kNumPatterns * (1 + 2 * kPatSteps);
        if (size < need || std::memcmp(data, "ARP1", 4) != 0) return;
        const uint8_t* q = data + 4;
        for (int pt = 0; pt < kNumPatterns; ++pt)
        {
            stagedLen_[pt] = mpc::clamp((int)*q++, 1, kPatSteps);
            for (int st = 0; st < kPatSteps; ++st, q += 2)
            {
                const uint32_t v = (uint32_t)q[0] | ((uint32_t)q[1] << 8);
                staged_[pt][st] = packStep(mpc::clamp((int)(v & 15), 0, 12), mpc::clamp((int)((v >> 4) & 3), 0, 2),
                                           stepGate(v), stepAcc(v), stepSlide(v), stepTie(v));
            }
        }
        stagedReady_.store(true, std::memory_order_release);
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int numFrames = ctx.numFrames;
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        const float sr = (float)ctx.sampleRate > 1000.0f ? (float)ctx.sampleRate : sampleRate_;

        // ---- parameters that only matter per block --------------------------------------------------------------
        updateEnginePots(false);
        const int mode = getInt(kSeqMode);
        const int rate = mpc::clamp(getInt(kRate), 0, 4);
        stepBeats_ = (double)kStepBeats[rate];
        swingBeats_ = kStepTriplet[rate] ? 0.0 : (double)(get(kSwing) * 0.005f) * stepBeats_;   // up to half a step late
        gateFrac_ = get(kGate) * 0.01f;
        accVel_ = getInt(kAccVel);
        octaveShift_ = 12 * getInt(kOctave);
        if (currentProgram() == seenProgram_) updateStepSequencer();   // (a program is being applied: wait for reset)
        updateDeep();
        seqLen_ = patSteps_;

        // ---- the clock: the MPC's song position while it plays, our own count otherwise --------------------------
        const mpc::Transport& tr = ctx.transport;
        const float bpm = (tr.bpm > 20.0 && tr.bpm < 999.0) ? (float)tr.bpm : 120.0f;
        beatsPerSample_ = (double)bpm / 60.0 / (double)sr;
        const bool playing = tr.valid && tr.playing && mode != kSeqFree;    // 1.8.1: Free keeps its own clock
        bool resync = false;
        if (playing && tr.ppqValid)
        {
            if (!wasPlaying_ || std::fabs(tr.ppqPos - beat_) > 0.02) resync = true;   // started, looped or jumped
            beat_ = tr.ppqPos;
        }
        if (playing && !wasPlaying_) latchNote_ = 60;      // every playback starts untransposed
        wasPlaying_ = playing;

        const int modeNow = writing_ ? (int)kSeqOff + 100 : mode;     // Write behaves as its own mode
        if (modeNow != lastMode_)         // changing mode: nothing left hanging
        {
            if (lastMode_ >= 0) { x0x::bass303_note_off(&eng_); numHeld_ = 0; }
            seqRunning_ = false; seqSounding_ = false; offCountdown_ = -1;
            lastMode_ = modeNow;
            if (!writing_) setPos(0);
        }
        if (resync && seqRunning_) alignToGrid(0.1);

        // ---- delay time (glides to a new division or tempo), master ----------------------------------------------
        const float delayTarget = mpc::clamp(kDelayBeats[mpc::clamp(getInt(kDelayTime), 0, 4)] * 60.0f / bpm * sr,
                                             16.0f, (float)delayL_.size() - 8.0f);
        if (delayLen_ <= 0.0f) delayLen_ = delayTarget;
        const float delayMix = get(kDelayMix) * 0.01f, delayFb = get(kDelayFdbk) * 0.01f;
        const float gainTarget = dbToGain(get(kMaster));
        const float lpC = 1.0f - std::exp(-6.2832f * 4500.0f / sr), hpC = 1.0f - std::exp(-6.2832f * 160.0f / sr);
        const float lowCut = get(kLowCut);
        lowCutC_ = lowCut > 20.5f ? std::exp(-6.2832f * lowCut / sr) : 0.0f;
        lfoSynced_ = getInt(kLfoSync) == 1;
        lfoDivBeats_ = (double)kLfoDivBeats[mpc::clamp(getInt(kLfoDiv), 0, 9)];
        lfoStep_ = get(kLfoRate) / sr;
        updateDrive(sr);
        const size_t mask = delayL_.size() - 1;

        // ---- render, cut at MIDI events and sequencer steps ------------------------------------------------------
        int pos = 0, mi = 0;
        float mono[kChunk];
        while (pos < numFrames)
        {
            while (mi < ctx.numMidiEvents && ctx.midi[mi].sampleOffset <= pos) handleMidi(ctx.midi[mi++], writing_ ? (int)kSeqOff : mode);
            int until = runSequencer(writing_ ? (int)kSeqOff : mode, playing);      // frames until the sequencer needs us again
            int n = numFrames - pos;
            if (n > chunk_) n = chunk_;
            if (until < n) n = until;
            if (mi < ctx.numMidiEvents && ctx.midi[mi].sampleOffset - pos < n) n = ctx.midi[mi].sampleOffset - pos;
            if (n < 1) n = 1;

            smoothPots(n, sr);
            modulate(n, sr);
            x0x::bass303_render(&eng_, mono, n);
            if (extDrive_) distort(mono, n);
            if (lowCutC_ > 0.0f)                      // Low Cut: a one-pole highpass after the synth
                for (int i = 0; i < n; ++i)
                {
                    const float x = mono[i];
                    lowCutY_ = lowCutC_ * (lowCutY_ + x - lowCutX_);
                    lowCutX_ = x;
                    mono[i] = lowCutY_;
                }
            if (std::fabs(lowCutY_) < 1e-18f) lowCutY_ = 0.0f;      // (its tail: stop before the numbers get tiny)

            for (int i = 0; i < n; ++i)
            {
                delayLen_ += (delayTarget - delayLen_) * 0.0004f;
                const float rd = (float)delayPos_ - delayLen_;
                const int   ri = (int)std::floor(rd);
                const float fr = rd - (float)ri;
                const size_t i0 = (size_t)ri & mask, i1 = (size_t)(ri + 1) & mask;
                const float dl = delayL_[i0] + fr * (delayL_[i1] - delayL_[i0]);
                const float dr = delayR_[i0] + fr * (delayR_[i1] - delayR_[i0]);
                // feedback: left -> right -> left (ping-pong), band-limited so repeats get thinner and darker
                fbLpL_ += lpC * (dr - fbLpL_); fbHpL_ += hpC * (fbLpL_ - fbHpL_);
                fbLpR_ += lpC * (dl - fbLpR_); fbHpR_ += hpC * (fbLpR_ - fbHpR_);
                const float x = mono[i];
                scopeHist_[scopePos_] = x; scopePos_ = (scopePos_ + 1) & (kScopeHist - 1);     // (the synth, before the echo)
                const float ax = std::fabs(x);
                scopePeak_ = ax > scopePeak_ ? ax : scopePeak_ * 0.99985f;
                delayL_[delayPos_] = x + delayFb * (fbLpL_ - fbHpL_);
                delayR_[delayPos_] = delayFb * (fbLpR_ - fbHpR_);
                delayPos_ = (delayPos_ + 1) & mask;
                gain_ += (gainTarget - gain_) * 0.002f;
                outL[pos + i] = (x + delayMix * dl) * gain_;
                if (outR) outR[pos + i] = (x + delayMix * dr) * gain_;
            }

            pos += n;
            beat_ += beatsPerSample_ * (double)n;
            if (offCountdown_ > 0) offCountdown_ -= n;
        }
        while (mi < ctx.numMidiEvents) handleMidi(ctx.midi[mi++], writing_ ? (int)kSeqOff : mode);

        // The oscilloscope and the needle, about 20 times a second (after a start or a load: kept 2 s as they are).
        if (scopeHold_ > 0) scopeHold_ -= numFrames;
        else if ((scopeUntil_ -= numFrames) <= 0)
        {
            scopeUntil_ += (int)(sr / (float)kScopeRate);
            if (scopeUntil_ < 1) scopeUntil_ = 1;
            updateScope();
        }

        // Tell the MPC which parameters the plugin moved itself (a pattern shown, the running light, Write going
        // off), so the screen follows. Nothing else in the plugin depends on this being honoured.
        if (anyPending_.exchange(false))          // (1.6.0: what the Q-Link relays moved)
            for (int i = 0; i < kNumParams; ++i)
                if (pendingNotify_[i].exchange(false)) { dirty_[i] = true; anyDirty_ = true; }
        if (anyDirty_)
        {
            anyDirty_ = false;
            for (int i = 0; i < kNumParams; ++i)
                if (dirty_[i]) { dirty_[i] = false; notifyHostParameterChanged(i); }
        }
    }

private:
    // ---- engine parameters -------------------------------------------------------------------------------------
    // The engine takes "pots" 0..127 as X0X's panel does; these convert our units to its scale.
    float potTarget(int which) const
    {
        switch (which)
        {
            case x0x::BASS303_CUTOFF:  return 127.0f * std::log2(std::fmax(get(kCutoff), 314.0f) / 314.0f) / 2.930586688f;   // (below 314 Hz: modulate())
            case x0x::BASS303_RESO:    return 1.27f * get(kReso);
            case x0x::BASS303_ENVMOD:  return 1.27f * get(kEnvMod);
            case x0x::BASS303_DECAY:   return 127.0f * std::log2(get(kDecay) / 200.0f) / 3.321928095f;
            case x0x::BASS303_ACCENT:  return 1.27f * get(kAccent);
            case x0x::BASS303_WAVE:    return (float)getInt(kWave);
            case x0x::BASS303_TUNE:    return 64.0f + (440.0f * std::pow(2.0f, get(kTune) / 1200.0f) - 440.0f) / 0.625f;
            case x0x::BASS303_DRIVE:   return 1.27f * get(kDrive);
            case x0x::BASS303_DRVTYPE: { const int t = getInt(kDriveType); return t == kDrvSoft ? (float)t : 0.0f; }   // (only Soft is the engine's now)
            case x0x::BASS303_SLIDE:   return 127.0f * (get(kSlide) - 2.0f) / 358.0f;
            case x0x::BASS303_ACCDEC:  return 127.0f * (get(kAccDecay) - 30.0f) / 2970.0f;
            default:                   return kEngineVolume;
        }
    }

    void setPot(int which, float v)
    {
        if (std::fabs(v - potSet_[which]) < 0.002f) return;
        potSet_[which] = v;
        x0x::bass303_set(&eng_, which, v);
    }

    // Once per block: the controls that may step. Cutoff, Reso and Env Mod glide instead (smoothPots).
    void updateEnginePots(bool all)
    {
        static const int stepped[] = {x0x::BASS303_DECAY, x0x::BASS303_ACCENT, x0x::BASS303_WAVE, x0x::BASS303_TUNE,
                                      x0x::BASS303_DRIVE, x0x::BASS303_DRVTYPE, x0x::BASS303_SLIDE, x0x::BASS303_ACCDEC};
        for (int which : stepped) setPot(which, potTarget(which));
        (void)all;
    }

    void smoothPots(int n, float sr)
    {
        static const int smooth[3] = {x0x::BASS303_CUTOFF, x0x::BASS303_RESO, x0x::BASS303_ENVMOD};
        const float a = smoothInit_ ? 1.0f : (float)n / ((float)n + 0.006f * sr);    // ~6 ms
        smoothInit_ = false;
        for (int k = 0; k < 3; ++k)
        {
            const float target = potTarget(smooth[k]);
            potSmooth_[k] += (target - potSmooth_[k]) * a;
            if (std::fabs(target - potSmooth_[k]) < 0.01f) potSmooth_[k] = target;
            setPot(smooth[k], potSmooth_[k]);
        }
    }

    // ---- notes -------------------------------------------------------------------------------------------------
    void engineOn(int note, bool accent, bool slide)
    {
        const int n = mpc::clamp(note + octaveShift_, 0, 127);
        x0x::bass303_note_on(&eng_, n, accent ? 1 : 0, slide ? 1 : 0);
        noteHz_ = 440.0f * std::exp2(((float)n - 69.0f) / 12.0f);
    }

    void handleMidi(const mpc::MidiEvent& e, int mode)
    {
        if (e.isNoteOn() && !writing_ && e.note() >= 12 && e.note() < 12 + kNumPatterns)
        {
            setParam(kPattern, (float)(e.note() - 12));       // notes 12..19 choose the pattern (from the next block)
            return;
        }
        if (e.isNoteOn() && writing_)                         // Write: the note goes into the next step, and sounds
        {
            const bool accent = e.velocity() >= accVel_;
            const uint32_t v = packMidi(e.note(), true, accent, false);
            showStep(writeCursor_, v);
            x0x::bass303_note_on(&eng_, mpc::clamp(stepMidi(v) + octaveShift_, 0, 127), accent ? 1 : 0, 0);
            writeHeld_ = e.note();
            if (++writeCursor_ >= patSteps_) { writing_ = false; lastWrite_ = false; setParam(kWrite, 0.0f); setPos(0); }
            else setPos(writeCursor_ + 1);
            return;
        }
        if (e.isNoteOff() && e.note() == writeHeld_)
        {
            writeHeld_ = -1;
            if (numHeld_ == 0) x0x::bass303_note_off(&eng_);
            return;
        }
        if (e.isNoteOn())
        {
            const int note = e.note();
            const bool accent = e.velocity() >= accVel_;
            const bool slide = numHeld_ > 0;                  // another key is still down: slide, no retrigger
            for (int i = 0; i < numHeld_; ++i)                // (a key cannot be held twice)
                if (held_[i].note == note) { removeHeld(i); break; }
            if (numHeld_ == kMaxHeld) removeHeld(0);
            held_[numHeld_].note = (uint8_t)note; held_[numHeld_].accent = accent; ++numHeld_;
            latchNote_ = note;
            if (mode == kSeqOff) engineOn(note, accent, slide);
        }
        else if (e.isNoteOff())
        {
            const int note = e.note();
            for (int i = 0; i < numHeld_; ++i)
            {
                if (held_[i].note != note) continue;
                const bool wasTop = (i == numHeld_ - 1);
                removeHeld(i);
                if (mode == kSeqOff && wasTop)
                {
                    if (numHeld_ > 0) engineOn(held_[numHeld_ - 1].note, held_[numHeld_ - 1].accent, true);   // slide back
                    else x0x::bass303_note_off(&eng_);
                }
                break;
            }
        }
        else if (e.isAllNotesOff())
        {
            numHeld_ = 0;
            if (mode == kSeqOff) x0x::bass303_note_off(&eng_);
        }
    }

    void removeHeld(int i)
    {
        for (int k = i; k + 1 < numHeld_; ++k) held_[k] = held_[k + 1];
        --numHeld_;
    }

    // When step k plays, in beats: the grid, odd steps late by the swing.
    double stepTime(int64_t k) const { return (double)k * stepBeats_ + ((k & 1) ? swingBeats_ : 0.0); }

    // Find the next step to play from where the clock is. A step that began less than "catchUp" of a step ago
    // is played now rather than skipped: a pad hit slightly late (Keys), or a loop that the host reports a few
    // samples after its first beat.
    void alignToGrid(double catchUp)
    {
        int64_t k = (int64_t)std::floor(beat_ / stepBeats_) - 1;
        while (stepTime(k) < beat_ - 1e-7) ++k;
        if (beat_ - stepTime(k - 1) < catchUp * stepBeats_) --k;
        nextStep_ = k;
    }

    void seqRelease()
    {
        if (seqSounding_) x0x::bass303_note_off(&eng_);
        seqSounding_ = false; seqPrevSlide_ = false; offCountdown_ = -1;
    }

    // Plays what is due now; returns the frames until the next step or gate end (at least 1).
    int runSequencer(int mode, bool playing)
    {
        const bool run = (mode == kSeqKeys && numHeld_ > 0) || (mode == kSeqSong && playing) || mode == kSeqFree;
        if (run != seqRunning_)
        {
            seqRunning_ = run;
            if (run)
            {
                if (!playing) { beat_ = 0.0; nextStep_ = 0; }     // free-running: the line starts with the key
                else alignToGrid(mode == kSeqKeys ? 0.35 : 0.1);
            }
            else { seqRelease(); setPos(0); }
        }
        if (!run) { if (!writing_) setPos(0); return kChunk; }

        if (offCountdown_ == 0 || (offCountdown_ < 0 && offCountdown_ != -1)) { seqRelease(); }

        int guard = 0;
        while (stepTime(nextStep_) <= beat_ + 1e-9 && guard++ < 4) fireStep(nextStep_++);

        double frames = std::ceil((stepTime(nextStep_) - beat_) / beatsPerSample_);
        int until = frames > (double)kChunk ? kChunk : (frames < 1.0 ? 1 : (int)frames);
        if (offCountdown_ > 0 && offCountdown_ < until) until = offCountdown_;
        return until;
    }

    void fireStep(int64_t k)
    {
        const int len = seqLen_;
        const int p = (int)(((k % len) + len) % len);

        int stepNote; bool accent, slideNext, holdNext = false;
        {                                                         // the pattern: the step parameters
            const uint32_t v = readStep(p);
            setPos(p + 1);
            if (!stepGate(v)) { seqRelease(); return; }
            const uint32_t nx = readStep((p + 1) % len);
            holdNext = stepGate(nx) && stepTie(nx);               // the next step ties on: keep the gate up
            if (stepTie(v))                                       // a tie: the note before goes on, nothing new
            {
                if (!seqSounding_) return;                        // (after a rest or at the start: a rest)
                seqPrevSlide_ = stepSlide(v);
                if (seqPrevSlide_ || holdNext) offCountdown_ = -1;
                else
                {
                    offCountdown_ = (int)((double)gateFrac_ * stepBeats_ / beatsPerSample_);
                    if (offCountdown_ < 1) offCountdown_ = 1;
                }
                return;
            }
            stepNote = stepMidi(v); accent = stepAcc(v); slideNext = stepSlide(v);
        }
        const int base = (getInt(kSeqMode) == kSeqKeys && numHeld_ > 0) ? held_[numHeld_ - 1].note : latchNote_;
        const bool slide = seqSounding_ && seqPrevSlide_;         // the step before slides into this one
        engineOn(stepNote + (base - 60), accent, slide);
        seqSounding_ = true;
        seqPrevSlide_ = slideNext;
        if (seqPrevSlide_ || holdNext) offCountdown_ = -1;        // held until the next step
        else
        {
            offCountdown_ = (int)((double)gateFrac_ * stepBeats_ / beatsPerSample_);
            if (offCountdown_ < 1) offCountdown_ = 1;
        }
    }

    // ---- beyond the 303 (1.2.0) --------------------------------------------------------------------------------
    // Once per block: what does not move within a block. The engine is only told when a value changed.
    void updateDeep()
    {
        const float osc[4] = {get(kBlend) * 0.01f, get(kSub) * 0.01f, (float)(getInt(kSubOct) + 1), get(kNoise) * 0.006f};
        if (std::memcmp(osc, deepSet_, sizeof osc) != 0)
        {
            std::memcpy(deepSet_, osc, sizeof osc);
            x0x::bass303_ext_osc(&eng_, osc[0], osc[1], (int)osc[2], osc[3]);
        }
        const float env[4] = {get(kEnvAttack), get(kAmpAttack) < 0.5f ? 0.0f : get(kAmpAttack),
                              std::fabs(get(kAmpDecay) - kStockAmpDecay) < 1.0f ? kStockAmpDecay : get(kAmpDecay),
                              get(kRelease) < 0.5f ? 0.0f : get(kRelease)};
        if (std::memcmp(env, deepSet_ + 4, sizeof env) != 0)
        {
            std::memcpy(deepSet_ + 4, env, sizeof env);
            x0x::bass303_ext_env(&eng_, env[0] <= 3.05f ? 3.0f : env[0], env[1], env[2], env[3]);
        }
        cutShift_ = get(kCutShift);
        const float an = get(kAnalog) * 0.01f;                   // 1.8.0: 0 = linear; 50 % = 1.8; 100 % = 3.0
        if (an != analogSet_) { analogSet_ = an; x0x::bass303_ext_sat(&eng_, an > 0.0f ? 0.6f + 2.4f * an : 0.0f); }
        keyTrack_ = get(kKeyTrack) * 0.01f; filtFM_ = get(kFiltFM) * 0.01f; accSweep_ = get(kAccSweep) * 0.01f;
        lfoCut_ = get(kLfoCut) * 0.03f;                       // octaves
        lfoPitch_ = get(kLfoPitch) / 12.0f;                   // octaves
        lfoPW_ = get(kLfoPW) * 0.0045f;                       // duty
        dutyBase_ = std::fabs(get(kPulseW) - kStockDuty) < 0.05f ? 0.0f : get(kPulseW) * 0.01f;   // 0: the 303's own
        lfoShape_ = getInt(kLfoShape);
        const bool lfoOn = lfoCut_ > 0.0f || lfoPitch_ > 0.0f || lfoPW_ > 0.0f;
        chunk_ = lfoOn ? 16 : kChunk;                         // a moving LFO: finer steps
    }

    // The LFO, -1..1, at the clock's position (Sync) or its own phase (Free).
    float lfoValue()
    {
        double ph; int64_t cycle;
        if (lfoSynced_) { const double c = beat_ / lfoDivBeats_; cycle = (int64_t)std::floor(c); ph = c - (double)cycle; }
        else            { ph = (double)lfoPhase_; cycle = lfoCycle_; }
        const float p = (float)ph;
        switch (lfoShape_)
        {
            case 1:  return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;         // triangle
            case 2:  return 1.0f - 2.0f * p;                                       // saw, falling
            case 3:  return p < 0.5f ? 1.0f : -1.0f;                               // square
            case 4:                                                                // sample and hold: one value a cycle
            {
                uint32_t h = (uint32_t)cycle * 2654435761u + 0x9e3779b9u;
                h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
                return (float)(h & 0xffff) * (2.0f / 65535.0f) - 1.0f;
            }
            default: return std::sin(6.2831853f * p);
        }
    }

    // Before each piece of audio: cutoff shift and the LFO's three destinations.
    void modulate(int n, float sr)
    {
        (void)sr;
        const bool lfoOn = lfoCut_ > 0.0f || lfoPitch_ > 0.0f || lfoPW_ > 0.0f;
        const float v = lfoOn ? lfoValue() : 0.0f;
        // 1.8.0: a Cutoff under the 303's 314 Hz moves the whole range down (in octaves, smoothed over ~6 ms)
        const float lowTarget = std::log2(std::fmin(get(kCutoff), 314.0f) / 314.0f);
        lowOct_ += (lowTarget - lowOct_) * ((float)n / ((float)n + 0.006f * sampleRate_));
        if (std::fabs(lowTarget - lowOct_) < 1e-4f) lowOct_ = lowTarget;
        const float filt[4] = {cutShift_ + v * lfoCut_ + lowOct_, keyTrack_, filtFM_, accSweep_};
        if (std::memcmp(filt, deepSet_ + 8, sizeof filt) != 0)
        {
            std::memcpy(deepSet_ + 8, filt, sizeof filt);
            x0x::bass303_ext_filter(&eng_, filt[0] == 0.0f ? 1.0f : std::exp2(filt[0]), filt[1], filt[2], filt[3]);
        }
        const float pitch = v * lfoPitch_;
        if (pitch != deepSet_[12]) { deepSet_[12] = pitch; x0x::bass303_ext_pitch(&eng_, pitch == 0.0f ? 1.0f : std::exp2(pitch)); }
        float duty = dutyBase_;
        if (lfoPW_ > 0.0f) duty = mpc::clamp((dutyBase_ > 0.0f ? dutyBase_ : kStockDuty * 0.01f) + v * lfoPW_, 0.05f, 0.95f);
        if (duty != deepSet_[13]) { deepSet_[13] = duty; x0x::bass303_ext_duty(&eng_, duty); }
        lfoPhase_ += lfoStep_ * (float)n;
        if (lfoPhase_ >= 1.0f) { lfoPhase_ -= std::floor(lfoPhase_); ++lfoCycle_; }
    }

    // ---- the oscilloscope (1.4.0) -------------------------------------------------------------------------------
    // Two periods of the note being played, starting at a rising zero crossing so the trace stands still, 128
    // points, auto-scaled (smoothly) to fill the screen; silence draws a flat line. Each point is a parameter the
    // screen shows as a film strip; only the points that moved are reported (setParam -> notify at block end).
    void updateScope()
    {
        const float db = 20.0f * std::log10(scopePeak_ + 1e-6f);
        setParam(kLevel, mpc::clamp((db + 48.0f) / 48.0f, 0.0f, 1.0f), 0.004f);
        const float period = mpc::clamp(sampleRate_ / mpc::clamp(noteHz_, 10.0f, 5000.0f), 8.0f, (float)(kScopeHist / 8));
        const int win = mpc::clamp((int)(2.0f * period), 64, kScopeHist / 4);
        const int end = scopePos_;
        int start = (end - win - 1) & (kScopeHist - 1);
        const int search = mpc::clamp((int)period + 2, 2, kScopeHist / 4);
        for (int s = 0; s < search; ++s)
        {
            const int p = (end - win - 1 - s) & (kScopeHist - 1);
            if (scopeHist_[(p - 1) & (kScopeHist - 1)] < 0.0f && scopeHist_[p] >= 0.0f) { start = p; break; }
        }
        float peak = 0.0f;
        for (int s = 0; s < win; ++s) peak = std::fmax(peak, std::fabs(scopeHist_[(start + s) & (kScopeHist - 1)]));
        const float target = 0.9f / std::fmax(peak, 0.05f);
        scopeScale_ += (target - scopeScale_) * 0.35f;
        for (int j = 0; j < kNumScope; ++j)
        {
            const int p = (start + (int)((long)j * (win - 1) / (kNumScope - 1))) & (kScopeHist - 1);
            const float v = peak < 0.002f ? 0.0f : mpc::clamp(scopeHist_[p] * scopeScale_, -1.0f, 1.0f);
            setParam(kScope0 + j, v, 0.015f);
        }
    }

    // ---- the distortions (1.3.0) ---------------------------------------------------------------------------------
    // Soft and RAT are the engine's own. With Tone, Mix or Auto Gain away from neutral the plugin runs them itself
    // (the engine's drive_ext), so it has the clean sound to mix with; left neutral, the engine does as in 1.2 and
    // the sound is the same to the bit. Fuzz runs here, 2x oversampled through the engine's own
    // up / down sampler (unused by the engine while they are chosen); Crush works at the host rate on purpose.
    void updateDrive(float sr)
    {
        drvType_ = mpc::clamp(getInt(kDriveType), 0, (int)kDrvCrush);
        drvAmt_ = get(kDrive) * 0.01f;
        distTone_ = get(kDistTone) * 0.01f;
        distMix_ = get(kDistMix) * 0.01f;
        autoGain_ = getBool(kAutoGain);
        const bool neutral = std::fabs(distTone_) < 0.005f && distMix_ > 0.995f && !autoGain_;
        const bool on = drvAmt_ > 0.0f && drvType_ != kDrvOff;
        extDrive_ = on && (drvType_ >= kDrvRodent || !neutral);
        eng_.drive_ext = (extDrive_ && drvType_ == kDrvSoft) ? 1 : 0;
        if (drvType_ == kDrvRodent || drvType_ == kDrvOrange)      // 1.7.0: Monolith's pedals
        {
            const fx::DriveModel* m = drvType_ == kDrvRodent ? rodentModel_ : orangeModel_;
            if (m != pedalModel_) { pedalModel_ = m; pedal_.reset(); }
            pedalTrim_ = pedalTrim(drvType_ == kDrvRodent, drvAmt_);
        }
        toneC_ = 1.0f - std::exp(-6.2832f * 700.0f / sr);
        toneK_ = distTone_ < 0.0f ? 1.0f + 0.95f * distTone_ : 1.0f + 2.0f * distTone_;
        agC_ = 1.0f - std::exp(-1.0f / (0.15f * sr));             // level followers: 150 ms
        const float d = drvAmt_;
        if (drvType_ == kDrvFuzz)      { preGain_ = dbToGain(18.0f + 30.0f * d); postGain_ = 0.30f; }
        else if (drvType_ == kDrvCrush)
        {
            const float bits = 12.0f - 9.0f * d;                         // 12 bits down to 3
            crushQ_ = std::exp2(bits - 1.0f);
            crushN_ = 1 + (int)(23.0f * d * d);                          // the rate: 1/1 down to 1/24
            preGain_ = 4.0f; postGain_ = 0.25f;
        }
    }

    static inline float sat(float u) { return u * x0x::fm_rsqrtf(1.0f + u * u); }     // x / sqrt(1 + x^2)

    void distort(float* x, int n)
    {
        float dry[kChunk];
        std::memcpy(dry, x, sizeof(float) * (size_t)n);
        if (drvType_ == kDrvSoft) x0x::bass303_drive(&eng_, x, n);
        else if ((drvType_ == kDrvRodent || drvType_ == kDrvOrange) && pedalModel_ != nullptr)
        {
            // the pedal's own tone circuit takes the Tone knob (-100..100 -> 0..1); its Mix stays at 1: ours blends
            pedal_.set(pedalModel_, drvAmt_, 0.5f + 0.5f * distTone_, kPedalBass, 0.0f, 1.0f);
            pedal_.process(x, n);
            for (int i = 0; i < n; ++i) x[i] *= pedalTrim_;
        }
        else if (drvType_ == kDrvCrush)
        {
            for (int i = 0; i < n; ++i)
            {
                if (crushCount_ <= 0) { crushHold_ = std::round(x[i] * preGain_ * crushQ_) / crushQ_; crushCount_ = crushN_; }
                --crushCount_;
                x[i] = crushHold_ * postGain_;
            }
        }
        else
        {
            float u[2 * kChunk];
            x0x::bass303_up2(&eng_, x, u, n);
            const float g = preGain_;
            for (int i = 0; i < 2 * n; ++i)           // Fuzz: asymmetric, hard
            {
                const float y = sat(g * u[i] + 0.6f) - 0.51449576f;                // sat(0.6)
                u[i] = mpc::clamp(1.6f * y, -1.0f, 1.0f);
            }
            x0x::bass303_down2(&eng_, u, x, n, postGain_);
            for (int i = 0; i < n; ++i)               // DC blocker (the asymmetric curves leave an offset)
            {
                const float y = x[i] - dcX_ + 0.9995f * dcY_;
                dcX_ = x[i]; dcY_ = y; x[i] = y;
            }
            if (std::fabs(dcY_) < 1e-18f) dcY_ = 0.0f;
        }
        if (std::fabs(distTone_) >= 0.005f && drvType_ != kDrvRodent && drvType_ != kDrvOrange)   // Tone: a tilt around 700 Hz
            for (int i = 0; i < n; ++i)
            {
                toneLp_ += toneC_ * (x[i] - toneLp_);
                x[i] = toneLp_ + (x[i] - toneLp_) * toneK_;
            }
        if (std::fabs(toneLp_) < 1e-18f) toneLp_ = 0.0f;
        if (autoGain_)                                // the driven level follows the clean one
        {
            for (int i = 0; i < n; ++i) { agDry_ += agC_ * (dry[i] * dry[i] - agDry_); agWet_ += agC_ * (x[i] * x[i] - agWet_); }
            const float a = agDry_ + 1e-10f, b = agWet_ + 1e-10f;
            const float target = mpc::clamp(a * x0x::fm_rsqrtf(a * b), 0.05f, 4.0f);   // sqrt(a / b)
            for (int i = 0; i < n; ++i) { agGain_ += 0.002f * (target - agGain_); x[i] *= agGain_; }
            if (agDry_ < 1e-20f) agDry_ = 0.0f;
            if (agWet_ < 1e-20f) agWet_ = 0.0f;
        }
        if (distMix_ < 0.995f)
            for (int i = 0; i < n; ++i) x[i] = dry[i] + distMix_ * (x[i] - dry[i]);
    }

    // ---- the step sequencer (1.1.0) ----------------------------------------------------------------------------
    static mpc::Param notAutomated(mpc::Param p) { p.automatable = false; return p; }

    // A parameter the plugin moves itself: store it, and remember to tell the host at the end of the block.
    void setParam(int i, float plain, float eps = 1e-4f)
    {
        if (std::fabs(get(i) - plain) < eps) return;
        set(i, plain);
        dirty_[i] = true; anyDirty_ = true;
    }

    void setPos(int v) { if (v != pos_) { pos_ = v; setParam(kPos, (float)v); } }

    uint32_t readStep(int st) const
    {
        const int t = mpc::clamp(getInt(kStepTime + st), 0, 2);          // (1.3.0: the time row decides the gate)
        return packStep(mpc::clamp(getInt(kStepNote + st), 0, 12), mpc::clamp(getInt(kStepOct + st), 0, 2),
                        t != kTimeRest, getBool(kStepAcc + st), getBool(kStepSlide + st), t == kTimeTie);
    }

    void showStep(int st, uint32_t v)
    {
        setParam(kStepNote + st, (float)(v & 15));
        setParam(kStepOct + st, (float)((v >> 4) & 3));
        setParam(kStepAcc + st, stepAcc(v) ? 1.0f : 0.0f);
        setParam(kStepSlide + st, stepSlide(v) ? 1.0f : 0.0f);
        setParam(kStepTime + st, (float)timeOf(v));
    }

    void showPattern(int pt)                    // a stored pattern into the step parameters
    {
        for (int st = 0; st < kPatSteps; ++st) showStep(st, slots_[pt][st].load(std::memory_order_relaxed));
        setParam(kSteps, (float)(mpc::clamp(slotLen_[pt].load(std::memory_order_relaxed), 1, kPatSteps) - 1));
    }

    // Once per block: the pattern chosen, the step parameters kept in their slot, the three buttons.
    void updateStepSequencer()
    {
        caseSeen_ = mpc::clamp(getInt(kCase), 0, 4);
        pageSeen_ = mpc::clamp(getInt(kPage), 0, 2);
        const int want = mpc::clamp(getInt(kPattern), 0, kNumPatterns - 1);
        if (want != curPattern_) { curPattern_ = want; showPattern(want); }
        patSteps_ = mpc::clamp(getInt(kSteps) + 1, 1, kPatSteps);

        // 1.8.1: the keys act on a press remembered by parameterChanged (or seen here going on), then the plugin puts
        // them back off itself and tells the host, so the key on the screen goes dark again
        const uint32_t pr = presses_.exchange(0u, std::memory_order_acq_rel);
        bool lv[kNumKeys], hit[kNumKeys];
        for (int k = 0; k < kNumKeys; ++k) { lv[k] = getBool(kKeys[k]); hit[k] = ((pr >> k) & 1u) || (lv[k] && !lastKey_[k]); }
        for (int k = 0; k < kNumKeys; ++k)
            if (lv[k]) { selfSet_.store(true); setParam(kKeys[k], 0.0f); selfSet_.store(false); }
        for (int k = 0; k < kNumKeys; ++k) lastKey_[k] = false;
        const bool clear = hit[0], write = getBool(kWrite);
        if (clear)
            for (int st = 0; st < kPatSteps; ++st) showStep(st, packStep(0, 1, false, false, false));

        // 1.3.0: Random, Shift < >, Copy, Paste (momentary keys: they act when pressed)
        const bool rnd = hit[1], shl = hit[2], shr = hit[3] && !hit[2];
        const bool cpy = hit[4], pst = hit[5];
        if (rnd) randomPattern();
        if (shl || shr)
        {
            uint32_t tmp[kPatSteps];
            const int n = patSteps_;
            for (int st = 0; st < n; ++st) tmp[st] = readStep(st);
            for (int st = 0; st < n; ++st) showStep(st, shl ? tmp[(st + 1) % n] : tmp[(st + n - 1) % n]);
        }
        if (cpy)
        {
            for (int st = 0; st < kPatSteps; ++st) clip_[st] = readStep(st);
            clipLen_ = patSteps_;
        }
        if (pst && clipLen_ > 0)
        {
            for (int st = 0; st < kPatSteps; ++st) showStep(st, clip_[st]);
            setParam(kSteps, (float)(clipLen_ - 1));
            patSteps_ = clipLen_;
        }

        if (write != lastWrite_)                // Write on: start at step 1, the sequencer waits
        {
            lastWrite_ = write; writing_ = write; writeCursor_ = 0; writeHeld_ = -1;
            setPos(write ? 1 : 0);
        }

        for (int st = 0; st < kPatSteps; ++st)
        {
            const uint32_t v = readStep(st);
            slots_[curPattern_][st].store(v, std::memory_order_relaxed);
        }
        slotLen_[curPattern_].store(patSteps_, std::memory_order_relaxed);
    }

    // A new line from the generator in the pattern shown, with the page LINE's key, scale, density, accents and
    // slides, a fresh seed each press; then a few notes become ties (as the original's time row allows).
    void randomPattern()
    {
        x0x::bpart_t part = {};
        part.gen.density   = (uint8_t)mpc::clamp((int)std::lround(get(kDensity)), 0, 100);
        part.gen.accent    = (uint8_t)mpc::clamp((int)std::lround(get(kSeqAccent)), 0, 100);
        part.gen.slide     = (uint8_t)mpc::clamp((int)std::lround(get(kSeqSlide)), 0, 100);
        part.gen.oct_range = (uint8_t)mpc::clamp(getInt(kOctRange), 1, 3);
        part.gen.root      = (uint8_t)mpc::clamp(getInt(kRoot), 0, 11);
        part.gen.scale     = (uint8_t)mpc::clamp(getInt(kScale), 0, TB3PO_NSCALES - 1);
        part.gen.base_oct  = (uint8_t)mpc::clamp(getInt(kBaseOct), 0, 3);
        part.gen.mutate_bars = 0;
        rollCount_ = rollCount_ * 1664525u + 1013904223u + (uint32_t)(beat_ * 1000.0);
        part.gen.seed = x0x::tb3po_new_seed(rollCount_);
        part.len = kPatSteps;
        x0x::tb3po_generate(&part);
        uint32_t r = rollCount_ ^ 0x5bd1e995u;
        bool prevGate = false;
        for (int st = 0; st < kPatSteps; ++st)
        {
            const x0x::bstep_t& b = part.step[st];
            const bool gate = x0x::bstep_gate(&b) != x0x::G_REST;
            r = r * 1664525u + 1013904223u;
            const bool tie = gate && prevGate && st > 0 && (r >> 24) < 30;     // about one note in nine
            showStep(st, packMidi(b.note, gate, !tie && (b.flags & BS_ACCENT) != 0, (b.flags & BS_SLIDE) != 0) | (tie ? 512u : 0u));
            prevGate = gate;
        }
    }

    // Eight lines to start from (written for Plastic Acid). Per step: MIDI note (0 = rest), tie, accent, slide into
    // the next step. A tie holds the note before it (its note is shown the same).
    void makeFactoryPatterns()
    {
        struct S { int note, tie, acc, slide; };
        static const int lens[kNumPatterns] = {16, 16, 16, 12, 16, 16, 16, 8};
        static const S pats[kNumPatterns][kPatSteps] = {
            // 1: the classic, in A
            {{33,0,1,0},{33,0,0,0},{45,0,0,1},{33,0,0,0},{0,0,0,0},{36,0,1,0},{33,0,0,1},{43,0,0,0},
             {33,0,0,0},{0,0,0,0},{45,0,1,1},{40,0,0,0},{33,0,0,0},{31,0,0,1},{33,0,1,0},{38,0,0,0}},
            // 2: driving sixteenths in E, octave jumps
            {{28,0,1,0},{28,0,0,0},{40,0,0,1},{28,0,0,0},{31,0,0,0},{28,0,1,0},{0,0,0,0},{40,0,0,1},
             {43,0,0,0},{28,0,0,0},{28,0,1,1},{31,0,0,0},{0,0,0,0},{28,0,0,0},{40,0,1,0},{38,0,0,1}},
            // 3: long notes and ties, in C minor
            {{36,0,1,1},{36,1,0,0},{39,0,0,0},{0,0,0,0},{36,0,0,1},{43,0,1,0},{43,1,0,0},{0,0,0,0},
             {34,0,0,0},{36,0,0,1},{48,0,1,0},{48,1,0,0},{46,0,0,1},{43,0,0,0},{0,0,0,0},{39,0,1,0}},
            // 4: twelve steps against the bar, G phrygian
            {{31,0,1,0},{31,0,0,0},{32,0,0,1},{31,0,0,0},{0,0,0,0},{43,0,1,1},{31,0,0,0},{34,0,0,0},
             {0,0,0,0},{31,0,1,0},{44,0,0,1},{43,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0}},
            // 5: rave octaves, in F
            {{29,0,1,0},{41,0,0,0},{29,0,0,0},{41,0,1,1},{29,0,0,0},{41,0,0,0},{32,0,1,0},{44,0,0,1},
             {29,0,0,0},{41,0,0,0},{29,0,1,0},{41,0,0,1},{36,0,0,0},{48,0,1,0},{34,0,0,0},{46,0,0,1}},
            // 6: sparse, for echoes, in D
            {{38,0,1,1},{38,1,0,0},{0,0,0,0},{0,0,0,0},{45,0,0,0},{0,0,0,0},{38,0,0,1},{50,0,1,0},
             {0,0,0,0},{0,0,0,0},{41,0,0,0},{41,1,0,0},{0,0,0,0},{36,0,0,1},{38,0,1,0},{0,0,0,0}},
            // 7: slides everywhere, in A
            {{33,0,1,1},{45,0,0,1},{40,0,0,1},{43,0,1,0},{33,0,0,1},{36,0,0,1},{45,0,1,0},{0,0,0,0},
             {33,0,0,1},{48,0,1,1},{45,0,0,1},{40,0,0,0},{33,0,1,1},{31,0,0,1},{33,0,0,0},{0,0,0,0}},
            // 8: a short loop of eight, in B minor
            {{35,0,1,0},{35,0,0,0},{47,0,0,1},{35,0,0,0},{38,0,1,0},{35,0,0,1},{42,0,0,0},{0,0,0,0},
             {0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0}}};
        for (int pt = 0; pt < kNumPatterns; ++pt)
        {
            factoryLen_[pt] = lens[pt];
            for (int st = 0; st < kPatSteps; ++st)
            {
                const S& s = pats[pt][st];
                factory_[pt][st] = s.note ? packMidi(s.note, true, s.acc != 0, s.slide != 0) | (s.tie ? 512u : 0u)
                                          : packStep(0, 1, false, false, false);
            }
        }
    }

    // ---- programs ----------------------------------------------------------------------------------------------
    void program(const char* name, std::vector<std::pair<int, float>> changes)
    {
        std::vector<float> v((size_t)numParams());
        for (int i = 0; i < numParams(); ++i) v[(size_t)i] = param(i).def;
        for (auto& c : changes) v[(size_t)c.first] = c.second;
        for (int q = 0; q < kNumQ; ++q)          // (1.6.0) the relays agree with their targets, so applying them moves nothing
            v[(size_t)(kQ1 + q)] = param(kQTarget[0][q]).toNormalised(v[(size_t)kQTarget[0][q]]);
        addProgram(name, v);
    }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "Plastic Acid";
        info.vendor       = "Gonzi Audio";   // must match plugin.json "manufacturer"
        info.uniqueId     = MPC_FOURCC(kUid[0], kUid[1], kUid[2], kUid[3]);   // must match plugin.json "uid"
        info.version      = 1000;           // Plastic Acid 1.0.0 (formerly Acid Rat 1.8.1), parameters renumbered
        info.isInstrument = true;
        info.numInputs    = 0;
        info.numOutputs   = 2;
        info.tailSamples  = 0;
        return info;
    }

    static constexpr char kUid[5] = "G37u";

    struct Held { uint8_t note; bool accent; };

    float sampleRate_ = 44100.0f;
    x0x::bass303_t eng_;
    float potSet_[x0x::BASS303_NPARAMS];        // what the engine was last given
    float potSmooth_[3] = {0, 0, 0};
    bool  smoothInit_ = true;

    Held held_[kMaxHeld];
    int  numHeld_ = 0, latchNote_ = 60, accVel_ = 100, octaveShift_ = 0;

    int      seqLen_ = 16, lastMode_ = -1;
    int64_t  nextStep_ = 0;
    double   beat_ = 0.0, beatsPerSample_ = 0.0, stepBeats_ = 0.25, swingBeats_ = 0.0;
    float    gateFrac_ = 0.5f;
    int      offCountdown_ = -1;                // frames until the gate falls; -1 = none pending
    bool     seqRunning_ = false, seqSounding_ = false, seqPrevSlide_ = false, wasPlaying_ = false;

    // the step sequencer
    uint32_t factory_[kNumPatterns][kPatSteps];
    int      factoryLen_[kNumPatterns] = {};
    std::atomic<uint32_t> slots_[kNumPatterns][kPatSteps];     // the eight patterns (the audio thread writes, save reads)
    std::atomic<int>      slotLen_[kNumPatterns];
    uint32_t staged_[kNumPatterns][kPatSteps];                 // a loaded state, until reset() takes it
    int      stagedLen_[kNumPatterns];
    std::atomic<bool> stagedReady_{false};
    int  caseSeen_ = 1, pageSeen_ = 0, curPattern_ = 0, patSteps_ = kPatSteps, pos_ = -1, writeCursor_ = 0, writeHeld_ = -1;
    bool writing_ = false, lastWrite_ = false;
    uint32_t clip_[kPatSteps] = {}, rollCount_ = 12345u;
    int clipLen_ = 0;
    bool dirty_[kNumParams] = {}, anyDirty_ = false;
    // 1.6.0: the Q-Link relays
    int8_t qOf_[3][kNumParams] = {};                 // page, parameter -> Q-Link number (1..16), 0 = none
    std::atomic<bool> relaying_{false}, anyPending_{false};
    // the screen's keys (plain buttons: the plugin puts them back off, see updateStepSequencer)
    static constexpr int kNumKeys = 6;
    static constexpr int kKeys[kNumKeys] = {kClear, kRandom, kShiftL, kShiftR, kCopy, kPaste};
    std::atomic<uint32_t> presses_{0u};
    std::atomic<bool> selfSet_{false};
    bool lastKey_[kNumKeys] = {};
    std::atomic<bool> pendingNotify_[kNumParams] = {};

    // beyond the 303
    float deepSet_[14];                          // what the engine was last given (osc 4, env 4, filter 4, pitch, duty)
    float lowOct_ = 0, analogSet_ = -1;
    float cutShift_ = 0, keyTrack_ = 0, filtFM_ = 0, accSweep_ = 1, lfoCut_ = 0, lfoPitch_ = 0, lfoPW_ = 0, dutyBase_ = 0;
    float lowCutC_ = 0, lowCutX_ = 0, lowCutY_ = 0, lfoPhase_ = 0, lfoStep_ = 0, lfoHold_ = 0;
    double lfoDivBeats_ = 4.0;
    int64_t lfoCycle_ = 0;
    int  lfoShape_ = 0, chunk_ = kChunk, seenProgram_ = 0;
    bool lfoSynced_ = true;

    // the oscilloscope (1.4.0)
    float scopeHist_[kScopeHist] = {};
    int   scopePos_ = 0, scopeUntil_ = 0, scopeHold_ = 0;
    float scopePeak_ = 0, scopeScale_ = 1, noteHz_ = 55.0f;

    // the distortions (1.3.0)
    int   drvType_ = 0, crushN_ = 1, crushCount_ = 0;
    float drvAmt_ = 0, distTone_ = 0, distMix_ = 1, preGain_ = 1, postGain_ = 1, crushQ_ = 2048, crushHold_ = 0;
    float toneC_ = 0, toneK_ = 1, toneLp_ = 0, dcX_ = 0, dcY_ = 0, agC_ = 0, agDry_ = 0, agWet_ = 0, agGain_ = 1;
    bool  autoGain_ = false, extDrive_ = false;
    // 1.7.0: Monolith's pedals
    fx::DrivePedal pedal_;
    const fx::DriveModel* rodentModel_ = nullptr;
    const fx::DriveModel* orangeModel_ = nullptr;
    const fx::DriveModel* pedalModel_ = nullptr;
    float pedalTrim_ = 1.0f;
    static constexpr float kPedalBass = 0.55f;      // the pedals' Bass knob, fixed: some low end into the clipping
    // The pedals' levels were set for a guitar; this brings the 303 back to about its clean loudness at every Drive
    // (measured with render_acid_steps' line, Drive 0, 12.5 .. 100 %, read between the points, dB).
    static float pedalTrim(bool rat, float g)
    {
        static const float kRatDb[9] = {6.0f, 6.03f, 8.36f, 7.01f, 7.48f, 4.54f, 2.87f, 2.53f, 2.81f};
        static const float kDs1Db[9] = {6.3f, 6.29f, 5.81f, 5.62f, 5.69f, 4.34f, 3.20f, 2.31f, 1.57f};
        const float* t = rat ? kRatDb : kDs1Db;
        const float x = mpc::clamp(g, 0.0f, 1.0f) * 8.0f;
        const int i = x >= 8.0f ? 7 : (int)x;
        return std::pow(10.0f, (t[i] + (t[i + 1] - t[i]) * (x - (float)i)) * 0.05f);
    }

    std::vector<float> delayL_, delayR_;
    size_t delayPos_ = 0;
    float  delayLen_ = 0.0f, fbLpL_ = 0, fbLpR_ = 0, fbHpL_ = 0, fbHpR_ = 0, gain_ = 1.0f;
};

// This macro creates the exported VSTPluginMain entry point. Keep it last.
MPC_PLUGIN_ENTRY(PlasticAcid)

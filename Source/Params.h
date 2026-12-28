#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>

// Single parameter table. The enum and the table share the same order
// because both are generated from TW_PARAMS.

inline juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

namespace tw
{
enum Kind { Float, Int, Choice, Bool };
enum Flag { None = 0, Lock = 1 };              // Lock: can be locked per step

enum Mode { ModeSingle, ModeMulti, ModeKit, ModeGrain };

constexpr int kPads = 8;
constexpr int kPadBaseNote = 36;

#define TW_SYNCS "Free|8 bars|4 bars|2 bars|1 bar|1/2|1/4|1/8|1/16|1/32|1/4T|1/8T|1/16T"
#define TW_WAVES "Sine|Triangle|Saw|Ramp|Square|Exp|Random|Drift"
#define TW_VDEST "None|Pitch|Start|Position|Size|Density|Spray|Cutoff|Resonance|Shape|Base|Drive|Volume|Pan"
#define TW_FXTYPES "Empty|Chorus|Flanger|Phaser|Comb|Freq shifter|Degrader|Saturator|4-band EQ|Compressor|Tape|Echo|Reverb|Filter|Pitch shifter"
#define TW_FDEST "None|FX1 A|FX1 B|FX1 C|FX1 D|FX1 Mix|FX2 A|FX2 B|FX2 C|FX2 D|FX2 Mix|Chorus send|Delay send|Reverb send|Volume"
#define TW_DIVS "1/32|1/16T|1/16|1/16.|1/8T|1/8|1/8.|1/4T|1/4|1/4.|1/2"

//  X(enum, id, name, kind, min, max, default, centre (0 = linear), unit, choices, flags)
#define TW_PARAMS(X) \
 X(MODE,  "mode",  "Source",            Choice, 0,3,0,0, "", "Sample|Multi|Kit|Grain", None) \
 X(GAIN,  "gain",  "Main volume",   Float, -60,6,-3,-12, "dB", "", None) \
 X(WARM,  "warm",  "Warmth",        Float, 0,1,0.35f,0, "%", "", None) \
 X(DRIFT, "drift", "Drift",         Float, 0,1,0.3f,0, "%", "", Lock) \
 X(POLY,  "poly",  "Voices",             Choice, 0,2,0,0, "", "Poly|Mono|Legato", None) \
 X(GLIDE, "glide", "Glide",             Float, 0,2,0,0.2f, "s", "", Lock) \
 X(BEND,  "bend",  "Bend range",     Int, 0,24,2,0, "st", "", None) \
 X(TUNE,  "tune",  "Tune",         Int, -36,36,0,0, "st", "", Lock) \
 X(FINE,  "fine",  "Fine",              Float, -100,100,0,0, "ct", "", Lock) \
 X(START, "start", "Start",            Float, 0,1,0,0, "%", "", Lock) \
 X(END,   "end",   "End",               Float, 0,1,1,0, "%", "", Lock) \
 X(LSTART,"lstart","Loop start",   Float, 0,1,0,0, "%", "", Lock) \
 X(XFADE, "xfade", "Loop crossfade",  Float, 0,1,0.2f,0, "%", "", Lock) \
 X(LOOP,  "loop",  "Loop",             Choice, 0,2,0,0, "", "Off|Forward|Ping-pong", Lock) \
 X(REV,   "rev",   "Reverse",          Bool, 0,1,0,0, "", "Off|On", Lock) \
 X(GPOS,  "gpos",  "Position",          Float, 0,1,0.2f,0, "%", "", Lock) \
 X(GSCAN, "gscan", "Scan",           Float, -2,2,0.1f,0, "x", "", Lock) \
 X(GSIZE, "gsize", "Size",            Float, 5,800,120,120, "ms", "", Lock) \
 X(GDENS, "gdens", "Density",          Float, 1,120,24,20, "Hz", "", Lock) \
 X(GSPRAY,"gspray","Spray",        Float, 0,1,0.1f,0.2f, "%", "", Lock) \
 X(GPITCH,"gpitch","Pitch random",      Float, 0,24,0,4, "st", "", Lock) \
 X(GWIDTH,"gwidth","Width",           Float, 0,1,0.6f,0, "%", "", Lock) \
 X(GREV,  "grev",  "Reverse grains",   Float, 0,1,0,0, "%", "", Lock) \
 X(GSHAPE,"gshape","Window",           Float, 0,1,0.8f,0, "%", "", Lock) \
 X(DRIVE, "drive", "Drive",        Float, 0,1,0,0, "%", "", Lock) \
 X(DRVPOS,"drvpos","Drive",           Choice, 0,1,0,0, "", "Pre|Post", Lock) \
 X(CUT,   "cut",   "Cutoff",             Float, 20,20000,20000,900, "Hz", "", Lock) \
 X(RES,   "res",   "Resonance",        Float, 0,1,0.1f,0, "%", "", Lock) \
 X(MORPH, "morph", "Shape",             Float, 0,1,0,0, "morph", "", Lock) \
 X(BASE,  "base",  "Base",              Float, 20,8000,20,400, "Hz", "", Lock) \
 X(SLOPE, "slope", "Slope",         Choice, 0,1,0,0, "", "12 dB|24 dB", Lock) \
 X(FENV,  "fenv",  "Env to cutoff",      Float, -1,1,0,0, "%", "", Lock) \
 X(FA,    "fa",    "Filter attack",     Float, 0,8,0,0.6f, "s", "", Lock) \
 X(FD,    "fd",    "Filter decay",      Float, 0,12,0.4f,1, "s", "", Lock) \
 X(FS,    "fs",    "Filter sustain",     Float, 0,1,0,0, "%", "", Lock) \
 X(FR,    "fr",    "Filter release", Float, 0,12,0.4f,1, "s", "", Lock) \
 X(KEYT,  "keyt",  "Key tracking",       Float, 0,1,0.3f,0, "%", "", Lock) \
 X(VELF,  "velf",  "Vel to cutoff",      Float, 0,1,0,0, "%", "", Lock) \
 X(AA,    "aa",    "Attack",            Float, 0,8,0.002f,0.6f, "s", "", Lock) \
 X(AD,    "ad",    "Decay",             Float, 0,12,0.5f,1, "s", "", Lock) \
 X(AS,    "as",    "Sustain",            Float, 0,1,1,0, "%", "", Lock) \
 X(AR,    "ar",    "Release",        Float, 0,12,0.25f,1, "s", "", Lock) \
 X(VELA,  "vela",  "Vel to volume",    Float, 0,1,0.7f,0, "%", "", Lock) \
 X(PAN,   "pan",   "Pan",             Float, -1,1,0,0, "pan", "", Lock) \
 X(LEVEL, "level", "Level",             Float, -60,12,0,-8, "dB", "", Lock) \
 X(MA,    "ma",    "Mod env attack",   Float, 0,8,0,0.6f, "s", "", Lock) \
 X(MD,    "md",    "Mod env decay",    Float, 0,12,0.3f,1, "s", "", Lock) \
 X(MS,    "ms",    "Mod env sustain",   Float, 0,1,0,0, "%", "", Lock) \
 X(MR,    "mr",    "Mod env release",Float, 0,12,0.3f,1, "s", "", Lock) \
 X(MDEP,  "mdep",  "Mod env amount", Float, -1,1,0,0, "%", "", Lock) \
 X(MDEST, "mdest", "Mod env destination",  Choice, 0,13,1,0, "", TW_VDEST, Lock) \
 X(L1RATE,"l1rate","LFO 1 rate",   Float, 0.02f,40,2,2, "Hz", "", Lock) \
 X(L1SYNC,"l1sync","LFO 1 sync",   Choice, 0,12,0,0, "", TW_SYNCS, Lock) \
 X(L1WAVE,"l1wave","LFO 1 wave",        Choice, 0,7,0,0, "", TW_WAVES, Lock) \
 X(L1TRIG,"l1trig","LFO 1 trigger",     Choice, 0,3,1,0, "", "Free|Note|Hold|One shot", Lock) \
 X(L1PH,  "l1ph",  "LFO 1 phase",        Float, 0,1,0,0, "%", "", Lock) \
 X(L1FADE,"l1fade","LFO 1 fade in",     Float, 0,8,0,1, "s", "", Lock) \
 X(L1DEP, "l1dep", "LFO 1 amount",    Float, -1,1,0,0, "%", "", Lock) \
 X(L1DEST,"l1dest","LFO 1 destination",     Choice, 0,13,7,0, "", TW_VDEST, Lock) \
 X(L2RATE,"l2rate","LFO 2 rate",   Float, 0.02f,40,5,2, "Hz", "", Lock) \
 X(L2SYNC,"l2sync","LFO 2 sync",   Choice, 0,12,0,0, "", TW_SYNCS, Lock) \
 X(L2WAVE,"l2wave","LFO 2 wave",        Choice, 0,7,0,0, "", TW_WAVES, Lock) \
 X(L2TRIG,"l2trig","LFO 2 trigger",     Choice, 0,3,1,0, "", "Free|Note|Hold|One shot", Lock) \
 X(L2PH,  "l2ph",  "LFO 2 phase",        Float, 0,1,0,0, "%", "", Lock) \
 X(L2FADE,"l2fade","LFO 2 fade in",     Float, 0,8,0,1, "s", "", Lock) \
 X(L2DEP, "l2dep", "LFO 2 amount",    Float, -1,1,0,0, "%", "", Lock) \
 X(L2DEST,"l2dest","LFO 2 destination",     Choice, 0,13,1,0, "", TW_VDEST, Lock) \
 X(WDEP,  "wdep",  "Wheel amount",    Float, -1,1,0.3f,0, "%", "", None) \
 X(WDEST, "wdest", "Wheel destination",     Choice, 0,13,7,0, "", TW_VDEST, None) \
 X(PDEP,  "pdep",  "Pressure amount",  Float, -1,1,0.2f,0, "%", "", None) \
 X(PDEST, "pdest", "Pressure destination",   Choice, 0,13,7,0, "", TW_VDEST, None) \
 X(F1T,   "f1t",   "FX1 type",          Choice, 0,14,0,0, "", TW_FXTYPES, None) \
 X(F1A,   "f1a",   "FX1 A",             Float, 0,1,0.5f,0, "%", "", Lock) \
 X(F1B,   "f1b",   "FX1 B",             Float, 0,1,0.5f,0, "%", "", Lock) \
 X(F1C,   "f1c",   "FX1 C",             Float, 0,1,0.3f,0, "%", "", Lock) \
 X(F1D,   "f1d",   "FX1 D",             Float, 0,1,0.5f,0, "%", "", Lock) \
 X(F1M,   "f1m",   "FX1 Mix",        Float, 0,1,0.5f,0, "%", "", Lock) \
 X(F2T,   "f2t",   "FX2 type",          Choice, 0,14,0,0, "", TW_FXTYPES, None) \
 X(F2A,   "f2a",   "FX2 A",             Float, 0,1,0.5f,0, "%", "", Lock) \
 X(F2B,   "f2b",   "FX2 B",             Float, 0,1,0.5f,0, "%", "", Lock) \
 X(F2C,   "f2c",   "FX2 C",             Float, 0,1,0.3f,0, "%", "", Lock) \
 X(F2D,   "f2d",   "FX2 D",             Float, 0,1,0.5f,0, "%", "", Lock) \
 X(F2M,   "f2m",   "FX2 Mix",        Float, 0,1,0.5f,0, "%", "", Lock) \
 X(X1RATE,"x1rate","FX LFO 1 rate",Float, 0.02f,40,0.3f,2, "Hz", "", Lock) \
 X(X1SYNC,"x1sync","FX LFO 1 sync",Choice, 0,12,0,0, "", TW_SYNCS, Lock) \
 X(X1WAVE,"x1wave","FX LFO 1 wave",     Choice, 0,7,0,0, "", TW_WAVES, Lock) \
 X(X1DEP, "x1dep", "FX LFO 1 amount", Float, -1,1,0,0, "%", "", Lock) \
 X(X1DEST,"x1dest","FX LFO 1 destination",  Choice, 0,14,1,0, "", TW_FDEST, Lock) \
 X(X2RATE,"x2rate","FX LFO 2 rate",Float, 0.02f,40,0.1f,2, "Hz", "", Lock) \
 X(X2SYNC,"x2sync","FX LFO 2 sync",Choice, 0,12,0,0, "", TW_SYNCS, Lock) \
 X(X2WAVE,"x2wave","FX LFO 2 wave",     Choice, 0,7,1,0, "", TW_WAVES, Lock) \
 X(X2DEP, "x2dep", "FX LFO 2 amount", Float, -1,1,0,0, "%", "", Lock) \
 X(X2DEST,"x2dest","FX LFO 2 destination",  Choice, 0,14,6,0, "", TW_FDEST, Lock) \
 X(SCHO,  "scho",  "Chorus send",      Float, 0,1,0,0, "%", "", Lock) \
 X(SDLY,  "sdly",  "Delay send",       Float, 0,1,0,0, "%", "", Lock) \
 X(SREV,  "srev",  "Reverb send",    Float, 0,1,0.15f,0, "%", "", Lock) \
 X(CRATE, "crate", "Chorus rate",    Float, 0.05f,5,0.6f,0.8f, "Hz", "", None) \
 X(CDEPTH,"cdepth","Chorus depth",  Float, 0,1,0.5f,0, "%", "", None) \
 X(DTIME, "dtime", "Delay time",        Choice, 0,10,6,0, "", TW_DIVS, None) \
 X(DFB,   "dfb",   "Delay feedback",Float, 0,1.05f,0.45f,0, "%", "", None) \
 X(DTONE, "dtone", "Delay tone",          Float, 0,1,0.5f,0, "%", "", None) \
 X(DPING, "dping", "Delay ping-pong",     Float, 0,1,0.7f,0, "%", "", None) \
 X(DREV,  "drev",  "Delay to reverb",      Float, 0,1,0.2f,0, "%", "", None) \
 X(RSIZE, "rsize", "Reverb size",     Float, 0,1,0.6f,0, "%", "", None) \
 X(RDAMP, "rdamp", "Reverb damping", Float, 0,1,0.4f,0, "%", "", None) \
 X(RPRE,  "rpre",  "Reverb pre-delay",Float, 0,200,15,40, "ms", "", None) \
 X(ARP,   "arp",   "Arpeggiator",        Choice, 0,5,0,0, "", "Off|Played|Up|Down|Up-down|Random", None) \
 X(ARATE, "arate", "Arp rate",     Choice, 0,10,2,0, "", TW_DIVS, None) \
 X(ARANGE,"arange","Arp octaves",       Int, 1,4,1,0, "", "", None) \
 X(AGATE, "agate", "Arp gate",      Float, 0.05f,1.5f,0.6f,0, "%", "", None) \
 X(SEQ,   "seq",   "Sequencer",      Choice, 0,2,0,0, "", "Off|Transport|Key held", None) \
 X(SLEN,  "slen",  "Steps",             Int, 1,64,16,0, "", "", None) \
 X(SRATE, "srate", "Step size",        Choice, 0,10,2,0, "", TW_DIVS, None) \
 X(SWING, "swing", "Swing",             Float, 0.5f,0.8f,0.5f,0, "%", "", None) \
 X(BPM,   "bpm",   "Internal tempo",     Float, 40,240,120,0, "bpm", "", None) \
 X(GEN,   "gen",   "Generate",          Choice, 0,4,0,0, "", "Off|Notes|Beats|Steps|All", None) \
 X(GNDEN, "gnden", "Generator density", Float, 0,1,0.5f,0, "%", "", None) \
 X(GNCHG, "gnchg", "Generator change",  Float, 0,1,0.15f,0.2f, "%", "", None) \
 X(GNSEED,"gnseed","Generator seed",    Int, 1,999,1,0, "", "", None) \
 X(GNROOT,"gnroot","Generator key",     Choice, 0,11,0,0, "", "C|C#|D|D#|E|F|F#|G|G#|A|A#|B", None) \
 X(GNSCALE,"gnscale","Generator scale", Choice, 0,11,8,0, "", "Chromatic|Major|Minor|Dorian|Phrygian|Lydian|Mixolydian|Major pent|Minor pent|Whole tone|Harmonic min|Hirajoshi", None) \
 X(GNRANGE,"gnrange","Generator octaves",Int, 1,4,2,0, "", "", None)

// Per-pad kit parameters
#define TW_PADPARAMS(X) \
 X(PLEV,  "lev",   "Level",     Float, -60,12,0,-8, "dB", "", Lock) \
 X(PPAN,  "pan",   "Pan",     Float, -1,1,0,0, "pan", "", Lock) \
 X(PTUNE, "tune",  "Tune", Float, -24,24,0,0, "st", "", Lock) \
 X(PSTART,"start", "Start",    Float, 0,1,0,0, "%", "", Lock) \
 X(PDEC,  "dec",   "Decay",     Float, 0.01f,6,6,0.5f, "decay", "", Lock) \
 X(PFILT, "filt",  "Filter",    Float, -1,1,0,0, "lphp", "", Lock) \
 X(PDRV,  "drv",   "Drive",Float, 0,1,0,0, "%", "", Lock) \
 X(PSDLY, "sdly",  "To delay",     Float, 0,1,0,0, "%", "", Lock) \
 X(PSREV, "srev",  "To reverb",  Float, 0,1,0,0, "%", "", Lock) \
 X(PCHOKE,"choke", "Choke group",Choice, 0,4,0,0, "", "Off|1|2|3|4", Lock)

enum Param {
#define X(e, ...) e,
    TW_PARAMS(X)
#undef X
    kNumMain
};
enum PadParam {
#define X(e, ...) e,
    TW_PADPARAMS(X)
#undef X
    kNumPad
};
constexpr int kNumParams = kNumMain + kPads * kNumPad;
constexpr int padParam (int pad, int p) { return kNumMain + pad * kNumPad + p; }

struct Def
{
    juce::String id, name;
    Kind kind;
    float lo, hi, def, mid;
    juce::String unit;
    juce::StringArray choices;
    int flags;
};

const std::vector<Def>& defs();
juce::String formatValue (int param, float v);
float toNorm (int param, float v);
float fromNorm (int param, float n);

using Values = std::array<float, (size_t) kNumParams>;

inline float divBeats (int i)
{
    static const float b[] { 0.125f, 1.f/6, 0.25f, 0.375f, 1.f/3, 0.5f, 0.75f, 2.f/3, 1.f, 1.5f, 2.f };
    return b[juce::jlimit (0, 10, i)];
}
inline float syncBeats (int i)   // 0 = free
{
    static const float b[] { 0, 32, 16, 8, 4, 2, 1, 0.5f, 0.25f, 0.125f, 2.f/3, 1.f/3, 1.f/6 };
    return b[juce::jlimit (0, 12, i)];
}
}

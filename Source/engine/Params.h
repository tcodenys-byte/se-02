// SE-02 emulation - parameter table
// Developed by byte. Personal, non-commercial use.
//
// Parameter IDs are identical to the keys used in the hardware's .PRM patch
// files, value ranges are the raw ranges stored in those files (0-255 for
// knobs, switch indices counted from the BOTTOM position of the panel switch
// upwards - this matches every factory/user dump we could find).
#pragma once
#include <cstdint>

namespace se02
{
enum class Kind : uint8_t { Knob, Switch, Setup, Extra };

struct ParamDef
{
    const char* id;      // PRM key
    const char* name;    // human readable
    int minV, maxV, defV;
    Kind kind;
    int cc;              // hardware MIDI CC (-1 = none)
    const char* choices; // '|' separated labels for switches (nullptr otherwise)
};

// NOTE: order is significant (index == ParamIndex enum below)
#define SE02_PARAMS(X) \
    X(COM_BENDRANGE,  "Bend Range",        0, 24,   2, Setup, 87, nullptr) \
    X(COM_MOD_SENS,   "Mod Wheel Depth",   0, 127, 100, Setup, 80, nullptr) \
    X(COM_AFT_SENS1,  "Aftertouch>LFO",    0, 127,  0, Setup, 84, nullptr) \
    X(COM_AFT_SENS2,  "Aftertouch>Cutoff", 0, 127,  0, Setup, 85, nullptr) \
    X(COM_DYNAMICS,   "Velocity>Contour",  0, 127,  0, Setup, 81, nullptr) \
    X(COM_VOLUME,     "Patch Volume",      0, 127, 100, Setup, 115, nullptr) \
    X(COM_PWM_RATE,   "PWM LFO Rate",      0, 127,  0, Setup, -1, nullptr) \
    X(COM_PWM_DEPTH,  "PWM LFO Depth",     0, 127,  0, Setup, -1, nullptr) \
    X(COM_OCT,        "Octave Shift",     -3, 3,    0, Setup, 112, nullptr) \
    X(COM_TRNS,       "Transpose",       -12, 12,   0, Setup, 113, nullptr) \
    X(COM_TRNS_SW,    "Transpose On",      0, 1,    0, Switch, 114, "OFF|ON") \
    X(CTRL_GLIDE,     "Glide",             0, 255,  0, Knob, 5, nullptr) \
    X(CTRL_GLIDE_TYPE,"Glide Type",        0, 2,    1, Switch, 9, "OFF|EXP|LIN") \
    X(CTRL_WHL,       "Wheel Mix",         0, 255, 128, Knob, 13, nullptr) \
    X(OSC_RANGE1,     "OSC1 Range",        0, 5,    3, Switch, 22, "LO|32'|16'|8'|4'|2'") \
    X(OSC_RANGE2,     "OSC2 Range",        0, 5,    3, Switch, 19, "LO|32'|16'|8'|4'|2'") \
    X(OSC_RANGE3,     "OSC3 Range",        0, 5,    3, Switch, 25, "LO|32'|16'|8'|4'|2'") \
    X(OSC_FINE1,      "OSC2 Fine",         0, 255, 128, Knob, 27, nullptr) \
    X(OSC_FINE2,      "OSC3 Fine",         0, 255, 128, Knob, 28, nullptr) \
    X(OSC_WAVEFORM1,  "OSC1 Wave",         0, 5,    2, Switch, 24, "TRI|SHARK|SAW|SQR|WIDE|NARROW") \
    X(OSC_WAVEFORM2,  "OSC2 Wave",         0, 5,    2, Switch, 20, "TRI|SHARK|SAW|SQR|WIDE|NARROW") \
    X(OSC_WAVEFORM3,  "OSC3 Wave",         0, 5,    2, Switch, 26, "TRI|RAMP|SAW|SQR|WIDE|NARROW") \
    X(OSC_SYNC,       "Sync",              0, 1,    0, Switch, 21, "OFF|ON") \
    X(OSC_ENV1,       "ENV1 > OSC2",       0, 255, 128, Knob, 29, nullptr) \
    X(OSC_KYBD,       "OSC3 Kybd",         0, 1,    1, Switch, 30, "OFF|ON") \
    X(OSC_XMOD,       "XMOD to MW",        0, 2,    2, Switch, 31, "C|B|A") \
    X(XMOD_O2FLT,     "O2-Filter",         0, 255,  0, Knob, 16, nullptr) \
    X(XMOD_O3TO,      "O3-O2",             0, 255,  0, Knob, 17, nullptr) \
    X(XMOD_O3PW,      "O3-PW1,2",          0, 255,  0, Knob, 18, nullptr) \
    X(MIX_OSC1,       "Mix OSC1",          0, 255, 254, Knob, 48, nullptr) \
    X(MIX_OSC2,       "Mix OSC2",          0, 255,  0, Knob, 49, nullptr) \
    X(MIX_OSC3,       "Mix OSC3",          0, 255,  0, Knob, 50, nullptr) \
    X(MIX_FEEDBACK,   "Feedback",          0, 255,  0, Knob, 51, nullptr) \
    X(MIX_NOISE,      "Noise",             0, 255,  0, Knob, 41, nullptr) \
    X(FLT_CUTOFF,     "Cutoff",            0, 255, 200, Knob, 74, nullptr) \
    X(FLT_ATTACK1,    "Filter Attack",     0, 255,  0, Knob, 47, nullptr) \
    X(FLT_ATTACK2,    "Amp Attack",        0, 255,  0, Knob, 73, nullptr) \
    X(FLT_EMPHASIS,   "Emphasis",          0, 255,  0, Knob, 71, nullptr) \
    X(FLT_DECAY1,     "Filter Decay",      0, 255, 100, Knob, 52, nullptr) \
    X(FLT_DECAY2,     "Amp Decay",         0, 255, 100, Knob, 75, nullptr) \
    X(FLT_KEY13,      "Key Track 1/3",     0, 1,    0, Switch, 57, "OFF|ON") \
    X(FLT_KEY23,      "Key Track 2/3",     0, 1,    0, Switch, 58, "OFF|ON") \
    X(FLT_SUSTAIN1,   "Filter Sustain",    0, 255, 255, Knob, 53, nullptr) \
    X(FLT_SUSTAIN2,   "Amp Sustain",       0, 255, 255, Knob, 56, nullptr) \
    X(FLT_CONTOUR,    "Contour",           0, 255,  0, Knob, 59, nullptr) \
    X(FLT_MTRIG,      "MTrig",             0, 1,    0, Switch, 60, "OFF|ON") \
    X(FLT_NORM,       "Norm/Invert",       0, 1,    1, Switch, 61, "INVERT|NORM") \
    X(FLT_REL,        "Release",           0, 2,    1, Switch, 62, "OFF|1,2|2") \
    X(FLT_GATE,       "LFO/Gate",          0, 1,    0, Switch, 63, "GATE|LFO") \
    X(LFO_RATE,       "LFO Rate",          0, 255, 128, Knob, 102, nullptr) \
    X(LFO_OSC,        "LFO > OSC",         0, 255,  0, Knob, 103, nullptr) \
    X(LFO_WAVE,       "LFO Wave",          0, 8,    1, Switch, 104, "S&H|SINE|TRI|SAW|RAMP|SQR1|SQR2|SQR3|RND") \
    X(LFO_FILTER,     "LFO > Filter",      0, 255,  0, Knob, 105, nullptr) \
    X(LFO_OSC_SEL,    "MWHL OSC",          0, 2,    0, Switch, 106, "OFF|H|F") \
    X(LFO_FLT,        "MWHL FIL",          0, 2,    0, Switch, 107, "OFF|H|F") \
    X(LFO_MODE,       "LFO Mode",          0, 2,    0, Switch, 108, "FREE|KEY|1X") \
    X(LFO_SYNC,       "LFO/DLY Sync",      0, 3,    0, Switch, 109, "OFF|L|D|LD") \
    X(DLY_TIME,       "Delay Time",        0, 255, 100, Knob, 82, nullptr) \
    X(DLY_REGEN,      "Delay Regen",       0, 255,  0, Knob, 83, nullptr) \
    X(DLY_AMOUNT,     "Delay Amount",      0, 255,  0, Knob, 91, nullptr) \
    /* ---- not stored in PRM ---- */ \
    X(OSC1_TUNE,      "Master Tune",       0, 255, 128, Extra, -1, nullptr) \
    X(MASTER_VOLUME,  "Volume",            0, 255, 200, Extra, 7, nullptr)

enum ParamIndex : int
{
#define SE02_ENUM(id, n, a, b, c, k, cc, ch) P_##id,
    SE02_PARAMS(SE02_ENUM)
#undef SE02_ENUM
    P_COUNT
};

inline const ParamDef& paramDef(int i)
{
    static const ParamDef defs[] = {
#define SE02_DEF(id, n, a, b, c, k, cc, ch) { #id, n, a, b, c, Kind::k, cc, ch },
        SE02_PARAMS(SE02_DEF)
#undef SE02_DEF
    };
    return defs[i];
}

inline bool storedInPrm(int i) { return paramDef(i).kind != Kind::Extra; }

} // namespace se02

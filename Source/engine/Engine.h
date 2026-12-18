// SE-02 emulation - monophonic analog voice engine
// Developed by byte.
//
// Signal flow (mirrors the hardware):
//   OSC1/2/3 + NOISE + FEEDBACK -> MIXER (hot, saturating) -> 24dB LADDER
//   -> VCA (Model-D style, gently overdriving) -> [FEEDBACK tap] -> DELAY -> OUT
// The analog core runs oversampled (4x at 44.1/48k); envelopes run on a
// 500 Hz control clock like the SE-02's PIC24, LFO + delay at base rate.
#pragma once
#include "Params.h"
#include "Dsp.h"
#include <array>
#include <vector>

namespace se02
{

// Calibration constants (tuned against hardware recordings, see docs/RESEARCH.md)
struct Calib
{
    // Round 2 (Dec 2026): fitted against 14 factory patches vs. their hardware demo recordings,
    // with the absolute cutoff anchored by "The Kicker" (filter self-oscillation ping, knob 67
    // ~ 60 Hz, sweeping from ~500 Hz). Mean band error 9.4 dB (first guess) -> 4.0 dB.
    // Round 3: 23 pairs, 3.50 dB (cutoff base nudged to keep the kick ping at ~70 Hz).
    // Round 4: INVERT model fixed + less VCA drive; 25 pairs incl. all INVERT patches, 3.80 dB.
    float cutoffMinHz = 50.0f;     // floor of cutoff / self-oscillation (SOS)
    float cutoffBaseHz = 7.0f;     // cutoff at knob 0 at the keytrack reference note
    float cutoffSpanOct = 12.8f;   // octaves over the full knob (upper end is past audio; mid-knob is bright)
    float contourOct = 10.5f;      // envelope depth at CONTOUR 10
    float keytrackRef = 12.0f;
    float emphMax = 5.6f;          // ladder feedback at EMPHASIS 10 (strong, clean SOS)
    float bassComp = 0.8f;         // passband compensation (1 + bassComp * k)
    float outHpfHz = 35.0f;        // output coupling (2 x 1st order)
    float mixDrive = 1.5f;         // mixer into the filter
    float vcaDrive = 3.0f;         // post-filter (VCA) overdrive; higher re-adds treble after the filter
    float decayScale = 1.0f;       // decay/release curve itself is fitted (see Engine.cpp)
    float emphCurve = 1.2f;        // EMPHASIS knob law (k = emphMax * knob^emphCurve)
    float fbGain = 1.0f;           // feedback loop return level
    float invOffset = 0.6f;        // INVERT: cutoff + contour * (invOffset - env); 0 = plain subtraction
    float attackScale = 1.0f;
};
Calib& calib();

class Engine
{
public:
    Engine();

    void prepare (double sampleRate, int maxBlock);
    void reset();

    // raw parameter values exactly as stored in .PRM (see Params.h)
    void setParam (int index, float rawValue);
    float getParam (int index) const { return params[(size_t) index]; }
    // sequencer "PRM" motion: overrides a parameter until cleared (value < 0)
    void setParamOverride (int index, float rawValue);
    void clearOverrides();

    // performance
    void noteOn (int note, float velocity01, bool forceGlide = false, bool tieLegato = false);
    void noteOff (int note);
    void allNotesOff();
    void setPitchBend (float minus1to1) { bend = minus1to1; }
    void setModWheel (float v01) { modWheel = v01; }
    void setAftertouch (float v01) { aftertouch = v01; }
    void setSustainPedal (bool down);
    void setTempo (double bpm) { tempoBpm = bpm > 1.0 ? bpm : 120.0; }
    void syncLfoToBeat (double ppqPosition, bool playing);

    bool isGateOn() const { return gate; }
    // PITCH CALIBRATION: re-centres the (simulated) VCO drift
    void recalibrate() { for (auto& o : osc) { o.drift = 0.0f; o.driftTarget = 0.0f; } }
    float lfoValueForLed() const { return lfoOut; }

    // renders mono output (caller duplicates to stereo)
    void process (float* out, int numSamples);

private:
    // ---------- helpers
    float p (int i) const { return overrideActive[(size_t) i] ? overrides[(size_t) i] : params[(size_t) i]; }
    float knob01 (int i) const { return clampf (p (i) / 255.0f, 0.0f, 1.0f); }
    int sw (int i) const { return (int) std::lround (p (i)); }

    void controlTick();          // 500 Hz
    void triggerEnvelopes (bool legato);
    float lfoWave (float phase, int wave);
    double lfoRateHz() const;
    double delayTimeSeconds() const;
    void renderOversampled (float* dst, int count, float pitchBase, float noteForKeytrack);

    // ---------- params
    std::array<float, P_COUNT> params {};
    std::array<float, P_COUNT> overrides {};
    std::array<bool, P_COUNT> overrideActive {};

    // ---------- rates
    double sr = 48000.0;
    int os = 4;
    double fsOS = 192000.0;

    // ---------- note handling (mono, last-note priority)
    std::vector<int> heldNotes;
    std::vector<int> sustainedNotes;
    bool sustainDown = false;
    int currentNote = 60;
    bool gate = false;
    float velocity = 1.0f;
    float bend = 0.0f, modWheel = 0.0f, aftertouch = 0.0f;
    double tempoBpm = 120.0;

    // glide
    float glidePitch = 60.0f, glideFrom = 60.0f, glideTarget = 60.0f;
    float glideLinPos = 1.0f;
    bool forceGlideNext = false;

    // ---------- envelopes (ADS + switchable release), 500 Hz clock
    struct Env
    {
        enum Stage { Idle, Attack, Decay, Release } stage = Idle;
        float level = 0.0f;   // control-rate value
        float out = 0.0f;     // smoothed audio-rate value
        bool gate = false;
    };
    Env fenv, aenv;
    double tickPhase = 0.0, tickInc = 0.0;
    float envSmoothCoef = 0.0f;
    bool pendingTrigger = false, pendingLegato = false;
    bool lfoGatePrev = false;

    // ---------- LFO
    double lfoPhase = 0.0;
    float lfoOut = 0.0f, lfoSH = 0.0f, lfoRndA = 0.0f, lfoRndB = 0.0f;
    bool lfoOneShotDone = false;
    double pwmLfoPhase = 0.0;

    // ---------- oscillators (oversampled)
    struct Osc
    {
        double phase = 0.0;
        float lastOut = 0.0f;
        float drift = 0.0f, driftTarget = 0.0f, staticCents = 0.0f;
        OnePoleHP dcBlock;
    };
    std::array<Osc, 3> osc;
    float osc2Prev = 0.0f, osc3Prev = 0.0f;

    // ---------- ladder (TPT, per-stage tanh)
    float s1 = 0, s2 = 0, s3 = 0, s4 = 0;
    float vcaPrev = 0.0f;
    OnePoleHP fbHP;
    OnePoleLP fbLP;
    Rng rng { 0x5E02u };

    // ---------- smoothing of knob values (analog RC on the CV DACs)
    struct Smooth { float y = 0.0f; };
    OnePoleLP smCutoff, smEmph, smMix1, smMix2, smMix3, smNoise, smFb, smO2F, smO3O2, smO3PW, smEnv1, smFine2, smFine3, smTune;

    // ---------- VCA / output
    OnePoleHP outDC, outDC2;

    // ---------- delay (base rate)
    std::vector<float> dbuf;
    int dpos = 0;
    OnePoleLP dTimeSm, dLoopLP;
    OnePoleHP dLoopHP;

    // ---------- decimation
    HalfbandDecimator dec1, dec2;
    std::vector<float> osBuf, midBuf;
};

} // namespace se02

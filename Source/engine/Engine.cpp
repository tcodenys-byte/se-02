// SE-02 emulation - monophonic analog voice engine
// Developed by byte.
#include "Engine.h"
#include <cstring>

namespace se02
{

// ---------------------------------------------------------------------------
// Calibration tables (see docs/RESEARCH.md for where these numbers come from)
// ---------------------------------------------------------------------------
// Envelope dial: panel legend 10ms / 50ms / 500ms / 1s / 5s / 10s, SE measured
// Model D contours at each marking; SOS measured ~14 s at maximum.
static const float kAttackNodes[][2] = {
    { 0.00f, 0.0010f }, { 0.08f, 0.010f }, { 0.20f, 0.050f }, { 0.40f, 0.50f },
    { 0.60f, 1.00f }, { 0.80f, 5.0f }, { 1.00f, 14.0f } };
// Decay/release: fitted to hardware demos (Kicker ping: setting 23 ~ 60 ms; Thumbtacker sweep:
// setting 120 ~ 230 ms) while keeping SOS's ~14 s at maximum.
static const float kDecayNodes[][2] = {
    { 0.00f, 0.040f }, { 0.09f, 0.062f }, { 0.20f, 0.110f }, { 0.47f, 0.230f },
    { 0.60f, 0.50f }, { 0.80f, 2.5f }, { 1.00f, 14.0f } };
static const LogCurve kAttackCurve { kAttackNodes, 7 };
static const LogCurve kDecayCurve { kDecayNodes, 7 };

static constexpr float kEnvTick = 0.002f;          // PIC24 update period
static constexpr float kAttackTarget = 1.30f;      // RC attack charges past the peak comparator
static constexpr float kFastRelease = 0.003f;      // REL switch "off"
static constexpr float kBleed = 0.0025f;           // oscillator bleed at zero level (SOS)
static constexpr float kNoiseGain = 1.45f;         // SE-02 noise is notably loud

Calib& calib() { static Calib c; return c; }

// LFO sync divisions in quarter-note beats, slow -> fast
static const double kLfoDiv[] = { 16, 12, 8, 6, 4, 3, 2, 1.5, 4.0 / 3.0, 1, 0.75, 2.0 / 3.0, 0.5,
                                  0.375, 1.0 / 3.0, 0.25, 0.1875, 1.0 / 6.0, 0.125, 1.0 / 12.0, 0.0625 };
// delay sync divisions in beats, short -> long
static const double kDlyDiv[] = { 1.0 / 16, 1.0 / 12, 0.125, 1.0 / 6, 0.1875, 0.25, 1.0 / 3, 0.375, 0.5,
                                  2.0 / 3, 0.75, 1.0, 4.0 / 3, 1.5, 2.0 };

Engine::Engine()
{
    for (int i = 0; i < P_COUNT; ++i)
        params[(size_t) i] = (float) paramDef (i).defV;
    osc[0].staticCents = 0.0f;
    osc[1].staticCents = 0.6f;
    osc[2].staticCents = -0.9f;
}

void Engine::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    os = sr <= 50000.0 ? 4 : (sr <= 100000.0 ? 2 : 1);
    fsOS = sr * os;
    tickInc = 1.0 / (kEnvTick * sr);
    envSmoothCoef = 1.0f - std::exp (-1.0f / (0.0007f * (float) sr));

    for (auto& o : osc) o.dcBlock.setup (6.0f, (float) fsOS);
    fbHP.setup (90.0f, (float) fsOS);
    fbLP.setup (9000.0f, (float) fsOS);
    outDC.setup (calib().outHpfHz, (float) sr);
    outDC2.setup (calib().outHpfHz, (float) sr);

    const float rcTau = 0.004f; // CV DAC smoothing
    for (auto* s : { &smCutoff, &smEmph, &smMix1, &smMix2, &smMix3, &smNoise, &smFb, &smO2F, &smO3O2, &smO3PW, &smEnv1, &smFine2, &smFine3, &smTune })
        s->setTau (rcTau, (float) sr);

    dbuf.assign ((size_t) (sr * 2.6) + 8, 0.0f);
    dpos = 0;
    dTimeSm.setTau (0.12f, (float) sr);
    dLoopLP.setup (6500.0f, (float) sr);
    dLoopHP.setup (40.0f, (float) sr);

    dec1.design (31, 9.0);
    dec2.design (127, 10.0);
    osBuf.assign (8, 0.0f);
    midBuf.assign (4, 0.0f);
    (void) maxBlock;
    reset();
}

void Engine::reset()
{
    s1 = s2 = s3 = s4 = 0.0f;
    vcaPrev = 0.0f;
    fenv = Env {};
    aenv = Env {};
    for (auto& o : osc) { o.phase = rng.uni(); o.dcBlock.reset(); o.lastOut = 0.0f; }
    std::fill (dbuf.begin(), dbuf.end(), 0.0f);
    dec1.reset();
    dec2.reset();
    outDC.reset();
    fbHP.reset();
    glidePitch = glideTarget = glideFrom = (float) currentNote;

    smCutoff.reset (knob01 (P_FLT_CUTOFF));
    smEmph.reset (knob01 (P_FLT_EMPHASIS));
    smMix1.reset (knob01 (P_MIX_OSC1));
    smMix2.reset (knob01 (P_MIX_OSC2));
    smMix3.reset (knob01 (P_MIX_OSC3));
    smNoise.reset (knob01 (P_MIX_NOISE));
    smFb.reset (knob01 (P_MIX_FEEDBACK));
    smO2F.reset (knob01 (P_XMOD_O2FLT));
    smO3O2.reset (knob01 (P_XMOD_O3TO));
    smO3PW.reset (knob01 (P_XMOD_O3PW));
    smEnv1.reset (p (P_OSC_ENV1));
    smFine2.reset (p (P_OSC_FINE1));
    smFine3.reset (p (P_OSC_FINE2));
    smTune.reset (p (P_OSC1_TUNE));
    dTimeSm.reset ((float) (delayTimeSeconds() * sr));
}

void Engine::setParam (int index, float rawValue)
{
    if (index < 0 || index >= P_COUNT) return;
    const auto& d = paramDef (index);
    params[(size_t) index] = clampf (rawValue, (float) d.minV, (float) d.maxV);
}

void Engine::setParamOverride (int index, float rawValue)
{
    if (index < 0 || index >= P_COUNT) return;
    if (rawValue < 0.0f) { overrideActive[(size_t) index] = false; return; }
    const auto& d = paramDef (index);
    overrides[(size_t) index] = clampf (rawValue, (float) d.minV, (float) d.maxV);
    overrideActive[(size_t) index] = true;
}

void Engine::clearOverrides()
{
    overrideActive.fill (false);
}

// ---------------------------------------------------------------------------
// notes
// ---------------------------------------------------------------------------
void Engine::noteOn (int note, float vel, bool forceGlide, bool tieLegato)
{
    heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), note), heldNotes.end());
    sustainedNotes.erase (std::remove (sustainedNotes.begin(), sustainedNotes.end(), note), sustainedNotes.end());
    heldNotes.push_back (note);

    const bool legato = gate || tieLegato;
    currentNote = note;
    velocity = clampf (vel, 0.0f, 1.0f);
    forceGlideNext = forceGlide;

    // glide
    const int type = sw (P_CTRL_GLIDE_TYPE);
    const bool glideOn = (type != 0 && p (P_CTRL_GLIDE) > 0.5f) || forceGlide;
    glideTarget = (float) note;
    if (! glideOn)
        glidePitch = glideTarget;
    glideFrom = glidePitch;
    glideLinPos = 0.0f;

    gate = true;
    if (! tieLegato)
    {
        pendingTrigger = true;
        pendingLegato = legato;
    }

    // LFO key / one-shot modes restart on a fresh trigger
    const int mode = sw (P_LFO_MODE);
    if (! legato && mode != 0)
    {
        lfoPhase = 0.0;
        lfoOneShotDone = false;
        lfoSH = rng.bi();
        lfoRndA = lfoRndB;
        lfoRndB = rng.bi();
    }
}

void Engine::noteOff (int note)
{
    if (sustainDown)
    {
        if (std::find (heldNotes.begin(), heldNotes.end(), note) != heldNotes.end())
            sustainedNotes.push_back (note);
        return;
    }
    heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), note), heldNotes.end());
    if (heldNotes.empty())
    {
        gate = false;
        return;
    }
    if (note == currentNote)
    {
        // return to previous held note, legato (no retrigger) like the hardware
        const int back = heldNotes.back();
        currentNote = back;
        const int type = sw (P_CTRL_GLIDE_TYPE);
        const bool glideOn = type != 0 && p (P_CTRL_GLIDE) > 0.5f;
        glideTarget = (float) back;
        if (! glideOn) glidePitch = glideTarget;
        glideFrom = glidePitch;
        glideLinPos = 0.0f;
        if (sw (P_FLT_MTRIG) == 1) { pendingTrigger = true; pendingLegato = true; }
    }
}

void Engine::setSustainPedal (bool down)
{
    sustainDown = down;
    if (! down)
    {
        auto pending = sustainedNotes;
        sustainedNotes.clear();
        for (int n : pending) noteOff (n);
    }
}

void Engine::allNotesOff()
{
    heldNotes.clear();
    sustainedNotes.clear();
    gate = false;
}

void Engine::syncLfoToBeat (double ppq, bool playing)
{
    const int s = sw (P_LFO_SYNC);
    if (! playing || ! (s == 1 || s == 3) || sw (P_LFO_MODE) != 0) return;
    const int n = (int) (sizeof (kLfoDiv) / sizeof (kLfoDiv[0]));
    const int idx = std::min (n - 1, (int) (knob01 (P_LFO_RATE) * n));
    const double div = kLfoDiv[idx];
    double ph = std::fmod (ppq / div, 1.0);
    if (ph < 0.0) ph += 1.0;
    // only snap when drifted, to avoid S&H double-triggers
    double diff = std::fabs (ph - lfoPhase);
    diff = std::min (diff, 1.0 - diff);
    if (diff > 0.02) lfoPhase = ph;
}

// ---------------------------------------------------------------------------
// envelopes - 500 Hz control clock
// ---------------------------------------------------------------------------
void Engine::triggerEnvelopes (bool legato)
{
    const bool mtrig = sw (P_FLT_MTRIG) == 1;
    if (! legato || mtrig)
        fenv.stage = Env::Attack;
    if (! legato && sw (P_FLT_GATE) == 0)
        aenv.stage = Env::Attack;
}

void Engine::controlTick()
{
    if (pendingTrigger)
    {
        triggerEnvelopes (pendingLegato);
        pendingTrigger = false;
    }

    // amp envelope may be clocked by the LFO instead of the keyboard gate
    const bool lfoGate = sw (P_FLT_GATE) == 1;
    bool aGate = gate;
    if (lfoGate)
    {
        const bool g = lfoOut > 0.0f;
        if (g && ! lfoGatePrev) aenv.stage = Env::Attack;
        aGate = g;
        lfoGatePrev = g;
    }

    const int rel = sw (P_FLT_REL); // 0 = OFF, 1 = "1,2", 2 = "2"
    auto run = [&] (Env& e, bool g, int atk, int dec, int sus, bool releaseUsesDecay) {
        const float tA = kAttackCurve.eval (knob01 (atk)) * calib().attackScale;
        const float tD = kDecayCurve.eval (knob01 (dec)) * calib().decayScale;
        const float sL = knob01 (sus);
        if (! g && e.stage != Env::Idle) e.stage = Env::Release;
        switch (e.stage)
        {
            case Env::Attack:
            {
                const float tau = tA / std::log (kAttackTarget / (kAttackTarget - 1.0f));
                const float c = 1.0f - std::exp (-kEnvTick / tau);
                e.level += (kAttackTarget - e.level) * c;
                if (e.level >= 1.0f) { e.level = 1.0f; e.stage = Env::Decay; }
                break;
            }
            case Env::Decay:
            {
                const float c = 1.0f - std::exp (-kEnvTick * 4.6f / tD);
                e.level += (sL - e.level) * c;
                break;
            }
            case Env::Release:
            {
                const float tR = releaseUsesDecay ? tD : kFastRelease;
                const float c = 1.0f - std::exp (-kEnvTick * 4.6f / tR);
                e.level -= e.level * c;
                if (e.level < 1.0e-5f) { e.level = 0.0f; e.stage = Env::Idle; }
                break;
            }
            case Env::Idle: default: break;
        }
    };
    run (fenv, gate, P_FLT_ATTACK1, P_FLT_DECAY1, P_FLT_SUSTAIN1, rel == 1);
    run (aenv, aGate, P_FLT_ATTACK2, P_FLT_DECAY2, P_FLT_SUSTAIN2, rel == 1 || rel == 2);
}

// ---------------------------------------------------------------------------
// LFO
// ---------------------------------------------------------------------------
double Engine::lfoRateHz() const
{
    const int s = sw (P_LFO_SYNC);
    if (s == 1 || s == 3)
    {
        const int n = (int) (sizeof (kLfoDiv) / sizeof (kLfoDiv[0]));
        const int idx = std::min (n - 1, (int) (knob01 (P_LFO_RATE) * n));
        return tempoBpm / 60.0 / kLfoDiv[idx];
    }
    // measured from factory demos: rate 46 -> 0.46 Hz, 59 -> 0.69 Hz, 109 -> 2.77 Hz
    return 0.134 * std::pow (1200.0, (double) knob01 (P_LFO_RATE));
}

float Engine::lfoWave (float ph, int wave)
{
    switch (wave)
    {
        case 0: return lfoSH;                                                     // S&H
        case 1: return std::sin (2.0f * (float) kPi * ph);                        // sine
        case 2: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;          // triangle
        case 3: return 2.0f * ph - 1.0f;                                          // saw
        case 4: return 1.0f - 2.0f * ph;                                          // reverse saw
        case 5: return ph < 0.5f ? 1.0f : -1.0f;                                  // square 1
        case 6: return ph < 0.30f ? 1.0f : -1.0f;                                 // square 2 (wide)
        case 7: return ph < 0.10f ? 1.0f : -1.0f;                                 // square 3 (narrow)
        case 8: { const float t = 0.5f - 0.5f * std::cos ((float) kPi * ph);       // smooth random
                  return lfoRndA + (lfoRndB - lfoRndA) * t; }
        default: return 0.0f;
    }
}

double Engine::delayTimeSeconds() const
{
    const int s = sw (P_LFO_SYNC);
    if (s == 2 || s == 3)
    {
        const int n = (int) (sizeof (kDlyDiv) / sizeof (kDlyDiv[0]));
        const int idx = std::min (n - 1, (int) (knob01 (P_DLY_TIME) * n));
        return std::min (2.5, kDlyDiv[idx] * 60.0 / tempoBpm);
    }
    return 0.003 * std::pow (400.0, (double) knob01 (P_DLY_TIME));
}

// ---------------------------------------------------------------------------
// audio
// ---------------------------------------------------------------------------
static inline float rangeOffset (int r)
{
    static const float offs[] = { -72.0f, -24.0f, -12.0f, 0.0f, 12.0f, 24.0f };
    return offs[std::max (0, std::min (5, r))];
}

static inline float pulseWidthFor (int wave)
{
    return wave == 3 ? 0.5f : (wave == 4 ? 0.30f : 0.12f);
}

// one oversampled oscillator step. wrapFrac returns time since wrap (0..1 samples) or -1
static inline float oscNaive (double phase, int wave, bool isOsc3, float pw, float dt)
{
    const float t = (float) phase;
    switch (wave)
    {
        case 0: // triangle, slightly rounded peaks (analog shaper)
        {
            float y = t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t;
            return y + 0.10f * (y - y * y * y);
        }
        case 1:
            if (isOsc3) // reverse sawtooth
                return 1.0f - 2.0f * t + polyBlep (t, dt);
            else        // "narrow triangle" / sharktooth: fast rise, slow fall
            {
                const float sk = 0.22f;
                float y = t < sk ? -1.0f + 2.0f * t / sk : 1.0f - 2.0f * (t - sk) / (1.0f - sk);
                return y + 0.08f * (y - y * y * y);
            }
        case 2: // sawtooth, slight curvature of the analog ramp
        {
            float y = 2.0f * t - 1.0f;
            y += 0.06f * (y * y - 1.0f / 3.0f);
            return y - polyBlep (t, dt);
        }
        default: // pulses
        {
            float y = t < pw ? 1.0f : -1.0f;
            y += polyBlep (t, dt);
            float t2 = t - pw;
            if (t2 < 0.0f) t2 += 1.0f;
            y -= polyBlep (t2, dt);
            return y;
        }
    }
}

void Engine::process (float* out, int numSamples)
{
    const float srf = (float) sr;
    const float fsOSf = (float) fsOS;
    const float maxFc = std::min (20000.0f, 0.42f * fsOSf);

    // per-block constants
    const int w1 = sw (P_OSC_WAVEFORM1), w2 = sw (P_OSC_WAVEFORM2), w3 = sw (P_OSC_WAVEFORM3);
    const int r1 = sw (P_OSC_RANGE1), r2 = sw (P_OSC_RANGE2), r3 = sw (P_OSC_RANGE3);
    const bool syncOn = sw (P_OSC_SYNC) == 1;
    const bool kybd3 = sw (P_OSC_KYBD) == 1;
    const int xmodSel = sw (P_OSC_XMOD); // 0=C,1=B,2=A
    const float kt = (sw (P_FLT_KEY13) ? 1.0f / 3.0f : 0.0f) + (sw (P_FLT_KEY23) ? 2.0f / 3.0f : 0.0f);
    const float polarity = sw (P_FLT_NORM) == 1 ? 1.0f : -1.0f;
    const int lfoW = sw (P_LFO_WAVE);
    const int lfoMode = sw (P_LFO_MODE);
    static const float kMwOsc[] = { 0.0f, 1.0f, 7.0f };   // MWHL OSC: OFF / H / F (semitones)
    static const float kMwFil[] = { 0.0f, 0.8f, 2.5f };   // MWHL FIL: OFF / H / F (octaves)
    const float mwOsc = kMwOsc[std::max (0, std::min (2, sw (P_LFO_OSC_SEL)))];
    const float mwFil = kMwFil[std::max (0, std::min (2, sw (P_LFO_FLT)))];
    const float lfoInc = (float) (lfoRateHz() / sr);
    const float pwmInc = (float) (0.05 * std::pow (400.0, p (P_COM_PWM_RATE) / 127.0) / sr);
    const float pwmDepth = p (P_COM_PWM_DEPTH) / 127.0f * 0.45f;
    const float bendSemis = bend * p (P_COM_BENDRANGE);
    const float octTr = 12.0f * p (P_COM_OCT) + (sw (P_COM_TRNS_SW) ? p (P_COM_TRNS) : 0.0f);
    const float wheel = modWheel * p (P_COM_MOD_SENS) / 127.0f;
    const float whlMix = knob01 (P_CTRL_WHL);
    const float lfoOscDepth = clampf (std::pow (knob01 (P_LFO_OSC), 2.0f) * 12.0f
                                      + aftertouch * p (P_COM_AFT_SENS1) / 127.0f * 2.0f, 0.0f, 24.0f);
    const float lfoFltDepth = std::pow (knob01 (P_LFO_FILTER), 1.5f) * 3.0f;
    const float dyn = p (P_COM_DYNAMICS) / 127.0f;
    const float contour = knob01 (P_FLT_CONTOUR) * calib().contourOct * (1.0f - dyn + dyn * velocity);
    const float atCut = aftertouch * p (P_COM_AFT_SENS2) / 127.0f * 3.0f;
    const float vol = p (P_COM_VOLUME) / 100.0f * (p (P_MASTER_VOLUME) / 255.0f) * 1.25f;

    // glide
    const int gType = sw (P_CTRL_GLIDE_TYPE);
    float gTime = 2.0f * std::pow (knob01 (P_CTRL_GLIDE), 3.0f);
    if (forceGlideNext && gTime < 0.06f) gTime = 0.06f;
    const float gExpCoef = gTime > 0.0f ? 1.0f - std::exp (-3.0f / (gTime * srf)) : 1.0f;
    const float gLinInc = gTime > 0.0f ? 1.0f / (gTime * srf) : 1.0f;

    // delay
    const float dTarget = (float) (delayTimeSeconds() * sr);
    const float regen = 1.06f * std::pow (knob01 (P_DLY_REGEN), 0.9f);
    const float dAmt = std::pow (knob01 (P_DLY_AMOUNT), 1.2f);
    const int dlen = (int) dbuf.size();

    float osTmp[4];

    for (int n = 0; n < numSamples; ++n)
    {
        // ---- control clock (500 Hz)
        tickPhase += tickInc;
        if (tickPhase >= 1.0) { tickPhase -= 1.0; controlTick(); }
        fenv.out += (fenv.level - fenv.out) * envSmoothCoef;
        aenv.out += (aenv.level - aenv.out) * envSmoothCoef;

        // ---- glide
        if (glidePitch != glideTarget)
        {
            if (gType == 2 && ! forceGlideNext)
            {
                glideLinPos = std::min (1.0f, glideLinPos + gLinInc);
                glidePitch = glideFrom + (glideTarget - glideFrom) * glideLinPos;
            }
            else
            {
                glidePitch += (glideTarget - glidePitch) * gExpCoef;
                if (std::fabs (glideTarget - glidePitch) < 0.0005f) glidePitch = glideTarget;
            }
        }

        // ---- LFO (digital, base rate)
        if (! (lfoMode == 2 && lfoOneShotDone))
        {
            lfoPhase += lfoInc;
            if (lfoPhase >= 1.0)
            {
                lfoPhase -= 1.0;
                lfoSH = rng.bi();
                lfoRndA = lfoRndB;
                lfoRndB = rng.bi();
                if (lfoMode == 2) { lfoOneShotDone = true; lfoPhase = 0.9999; }
            }
        }
        lfoOut = lfoWave ((float) lfoPhase, lfoW);
        pwmLfoPhase += pwmInc;
        if (pwmLfoPhase >= 1.0) pwmLfoPhase -= 1.0;
        const float pwmL = (float) (pwmLfoPhase < 0.5 ? 4.0 * pwmLfoPhase - 1.0 : 3.0 - 4.0 * pwmLfoPhase) * pwmDepth;

        // ---- smoothed knob CVs
        const float cut = smCutoff.process (knob01 (P_FLT_CUTOFF));
        const float emph = smEmph.process (knob01 (P_FLT_EMPHASIS));
        const float m1 = std::pow (smMix1.process (knob01 (P_MIX_OSC1)), 1.6f);
        const float m2 = std::pow (smMix2.process (knob01 (P_MIX_OSC2)), 1.6f);
        const float m3 = std::pow (smMix3.process (knob01 (P_MIX_OSC3)), 1.6f);
        const float mn = std::pow (smNoise.process (knob01 (P_MIX_NOISE)), 1.6f) * kNoiseGain;
        const float fbAmt = 3.2f * std::pow (smFb.process (knob01 (P_MIX_FEEDBACK)), 1.5f);
        const float wheelLfo = wheel * (1.0f - whlMix) * lfoOut;
        const float wheelXM = wheel * whlMix;
        const float o2f = std::pow (clampf (smO2F.process (knob01 (P_XMOD_O2FLT)) + (xmodSel == 2 ? wheelXM : 0.0f), 0.0f, 1.0f), 1.5f) * 4.0f;
        const float o3o2 = std::pow (clampf (smO3O2.process (knob01 (P_XMOD_O3TO)) + (xmodSel == 1 ? wheelXM : 0.0f), 0.0f, 1.0f), 2.0f) * 48.0f;
        const float o3pw = clampf (smO3PW.process (knob01 (P_XMOD_O3PW)) + (xmodSel == 0 ? wheelXM : 0.0f), 0.0f, 1.0f) * 0.45f;
        const float e1s = (smEnv1.process (p (P_OSC_ENV1)) - 128.0f) / 127.0f;
        const float env1Semis = (e1s >= 0 ? 1.0f : -1.0f) * std::pow (std::fabs (e1s), 1.5f) * 60.0f;
        const float fine2 = clampf ((smFine2.process (p (P_OSC_FINE1)) - 128.0f) / 127.0f, -1.0f, 1.0f);
        const float fine3 = clampf ((smFine3.process (p (P_OSC_FINE2)) - 128.0f) / 127.0f, -1.0f, 1.0f);
        const float tune = clampf ((smTune.process (p (P_OSC1_TUNE)) - 128.0f) / 127.0f, -1.0f, 1.0f) * 2.0f;
        const float k = calib().emphMax * std::pow (emph, calib().emphCurve);

        // ---- slow analog drift (VCOs are temperature stabilised + auto tuned -> small)
        for (auto& o : osc)
        {
            if (rng.uni() < 2.0f / srf) o.driftTarget = rng.bi() * 1.2f;
            o.drift += (o.driftTarget - o.drift) * (1.0f / (0.8f * srf));
        }

        // ---- pitch (semitones)
        const float modPitch = lfoOut * lfoOscDepth + wheelLfo * mwOsc + tune;
        const float keyPitch = glidePitch + octTr + bendSemis;
        const float p1 = keyPitch + rangeOffset (r1) + modPitch + (osc[0].drift + osc[0].staticCents) * 0.01f;
        float p2;
        if (r2 == 0) // v1.11: OSC2 LO = no keyboard CV, FINE becomes coarse
            p2 = 48.0f - 72.0f + fine2 * 24.0f;
        else
            p2 = keyPitch + rangeOffset (r2) + fine2 * 8.0f;
        p2 += modPitch + env1Semis * fenv.out + (osc[1].drift + osc[1].staticCents) * 0.01f;
        const float p3 = (kybd3 ? keyPitch : 48.0f + octTr) + rangeOffset (r3) + fine3 * 8.0f + modPitch
                         + (osc[2].drift + osc[2].staticCents) * 0.01f;

        const float f1 = midiToHz (p1), f2base = midiToHz (p2), f3 = midiToHz (p3);
        const double inc1 = std::min (0.45, (double) f1 / fsOS);
        const double inc3 = std::min (0.45, (double) f3 / fsOS);

        // ---- filter cutoff (log2 Hz) without audio-rate terms
        float cutOct = std::log2 (calib().cutoffBaseHz) + calib().cutoffSpanOct * cut
                       + kt * (glidePitch + octTr - calib().keytrackRef) / 12.0f
                       + (polarity > 0.0f ? contour * fenv.out : contour * (calib().invOffset - fenv.out))
                       + lfoOut * lfoFltDepth + wheelLfo * mwFil + atCut;

        const float pw1 = pulseWidthFor (w1), pw2 = pulseWidthFor (w2), pw3 = pulseWidthFor (w3);
        const float aEnv = aenv.out;

        // ---- oversampled analog core
        for (int j = 0; j < os; ++j)
        {
            // OSC3 first (modulator)
            auto& O3 = osc[2];
            O3.phase += inc3;
            if (O3.phase >= 1.0) O3.phase -= 1.0;
            const float pwm3 = clampf (pw3 + pwmL, 0.03f, 0.97f);
            const float o3 = oscNaive (O3.phase, w3, true, pwm3, (float) inc3);

            // OSC1
            auto& O1 = osc[0];
            O1.phase += inc1;
            float syncFrac = -1.0f;
            if (O1.phase >= 1.0) { O1.phase -= 1.0; syncFrac = (float) (O1.phase / inc1); }
            const float pwm1 = clampf (pw1 + o3 * o3pw + pwmL, 0.03f, 0.97f);
            const float o1 = oscNaive (O1.phase, w1, false, pwm1, (float) inc1);

            // OSC2 with exponential FM from OSC3 and hard sync from OSC1
            auto& O2 = osc[1];
            const double inc2 = std::min (0.45, (double) (f2base * fastExp2 (o3 * o3o2 / 12.0f)) / fsOS);
            O2.phase += inc2;
            if (O2.phase >= 1.0) O2.phase -= 1.0;
            const float pwm2 = clampf (pw2 + o3 * o3pw + pwmL, 0.03f, 0.97f);
            float o2;
            if (syncOn && syncFrac >= 0.0f)
            {
                const float before = oscNaive (O2.phase, w2, false, pwm2, (float) inc2);
                O2.phase = syncFrac * inc2;
                const float after = oscNaive (O2.phase, w2, false, pwm2, (float) inc2);
                // spread the discontinuity with a 2-point BLEP residual
                const float A = after - before;
                const float x = syncFrac;
                o2 = after - 0.5f * A * (1.0f - x) * (1.0f - x);
            }
            else
                o2 = oscNaive (O2.phase, w2, false, pwm2, (float) inc2);

            // ---- mixer (AC-coupled VCO outputs, hot summing stage)
            const float a1 = O1.dcBlock.process (o1);
            const float a2 = O2.dcBlock.process (o2);
            const float a3 = O3.dcBlock.process (o3);
            const float nz = rng.bi();
            // Boomstar-style feedback: post-VCA tap, AC coupled, diode limited
            float fb = fbHP.process (vcaPrev) * fbAmt;
            fb = fb / (1.0f + std::fabs (fb));
            fb = fbLP.process (fb);
            float mix = a1 * m1 + a2 * m2 + a3 * m3 + nz * mn + (a1 + a2 + a3) * kBleed + fb * 1.6f * calib().fbGain;
            mix *= calib().mixDrive;

            // ---- 24 dB ladder (TPT core, tanh input + per-stage soft saturation)
            const float oct = cutOct + a2 * o2f;
            const float fc = clampf (fastExp2 (oct), calib().cutoffMinHz, maxFc);
            const float g = std::tan ((float) kPi * fc / fsOSf);
            const float G = g / (1.0f + g);
            const float b = 1.0f / (1.0f + g);
            const float G2 = G * G, G3 = G2 * G, G4 = G2 * G2;
            const float S = b * (G3 * s1 + G2 * s2 + G * s3 + s4);
            float u = (mix - k * S) / (1.0f + k * G4);
            u = fastTanh (u + 1.0e-4f * rng.bi());
            float v = (u - s1) * G;      float y1 = v + s1; s1 = y1 + v;
            float in2 = fastTanh (y1 * 1.05f) / 1.05f;
            v = (in2 - s2) * G;          float y2 = v + s2; s2 = y2 + v;
            float in3 = fastTanh (y2 * 1.05f) / 1.05f;
            v = (in3 - s3) * G;          float y3 = v + s3; s3 = y3 + v;
            float in4 = fastTanh (y3 * 1.05f) / 1.05f;
            v = (in4 - s4) * G;          float y4 = v + s4; s4 = y4 + v;
            const float filt = y4 * (1.0f + calib().bassComp * k);

            // ---- VCA (Model D derived, dual gain stage, gentle overdrive)
            const float vd = calib().vcaDrive;
            float vca = filt * aEnv * 1.15f * vd;
            vca = fastTanh (vca + 0.06f * vca * vca) * 0.95f / (0.5f + 0.5f * vd);
            vcaPrev = vca;
            osTmp[j] = vca;
        }

        // ---- decimate
        float s;
        if (os == 4)      s = dec2.process (dec1.process (osTmp[0], osTmp[1]), dec1.process (osTmp[2], osTmp[3]));
        else if (os == 2) s = dec2.process (osTmp[0], osTmp[1]);
        else              s = osTmp[0];
        s = outDC2.process (outDC.process (s));

        // ---- digital delay (mono)
        const float dSamp = clampf (dTimeSm.process (dTarget), 1.0f, (float) (dlen - 4));
        float rp = (float) dpos - dSamp;
        while (rp < 0.0f) rp += (float) dlen;
        const int i0 = (int) rp;
        const float fr = rp - (float) i0;
        const int i1 = (i0 + 1) % dlen;
        const float d = dbuf[(size_t) i0] + (dbuf[(size_t) i1] - dbuf[(size_t) i0]) * fr;
        const float loop = dLoopHP.process (dLoopLP.process (d));
        dbuf[(size_t) dpos] = s + regen * fastTanh (loop * 0.9f) / 0.9f;
        if (++dpos >= dlen) dpos = 0;

        out[n] = (s + dAmt * d) * vol;
    }
}

} // namespace se02

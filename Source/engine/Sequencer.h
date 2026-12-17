// SE-02 emulation - 16 step sequencer (pattern engine)
// Developed by byte.
#pragma once
#include <array>
#include <functional>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace se02
{
struct SeqStep
{
    int note = 48;     // MIDI note
    bool on = false;   // lit step = note on
    int gate = 50;     // 10..100 (% of step), 101 = TIE
    bool glide = false;
    int prm = -1;      // motion value for pattern.prmParam (-1 = none)
};

struct SeqPattern
{
    std::array<SeqStep, 16> steps {};
    int prmParam = -1;  // ParamIndex recorded by PRM mode
    int scale = 0;      // 0 1/16, 1 1/8, 2 1/4, 3 1/16T, 4 1/8T, 5 1/4T
    int shuffle = 0;    // -50..50
    int direction = 0;  // 0 fwd, 1 back, 2 fwd/back, 3 random
    int first = 1, last = 16;
    int tempo = 120;    // 40..300
    // SEQ SETUP (stored with the pattern)
    int dest = 0;       // 0 Int, 1 Ext, 2 bot (no MIDI out in the plugin: informational)
    int sync = 1;       // 0 internal, 1 host (MIDI IN / USB)
    int keyTrigger = 0; // 0 OFF, 1 On, 2 trn

    static SeqPattern demo()
    {
        SeqPattern p;
        static const int def[16] = { 36, 36, 48, 36, 39, 36, 43, 41, 36, 36, 48, 36, 46, 43, 41, 39 };
        for (int i = 0; i < 16; ++i) { p.steps[(size_t) i].note = def[i]; p.steps[(size_t) i].on = true; }
        return p;
    }
};

struct SeqEvent
{
    enum Type { NoteOn, NoteOff, ParamSet, ParamClear, Click } type;
    int note = 0;
    bool glide = false, tie = false;
    int param = -1;
    int value = 0;
};

class Sequencer
{
public:
    SeqPattern pattern;
    // Called on the audio thread (inside process) right before a new pattern cycle
    // begins. The handler may replace `pattern` (queued pattern / song part change).
    std::function<void()> onCycleStart;
    int metronome = 0;       // 0 off, 1..5 (realtime recording)
    int tempoOverride = 0;   // song tempo (0 = use the pattern's)
    int syncOverride = -1;   // song sync (-1 = use the pattern's)
    int keyTrigOverride = -1;

    void setRunning (bool r)
    {
        if (r == running) return;
        running = r;
        if (r) pendingRestart = true;
        else   pendingStopNote = true;
    }
    bool isRunning() const { return running; }
    int currentStep() const { return lastStep; }
    // 0..1 position inside the current step (for realtime recording quantise)
    double stepPhase() const
    {
        if (stepBeatLen <= 0.0) return 0.0;
        const double v = (pos - lastStepBeat) / stepBeatLen;
        return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
    }
    int followingStep() const
    {
        const int f = firstIndex(), l = std::max (f, lastIndex());
        if (lastStep < f || lastStep > l) return f;
        if (pattern.direction == 1) return lastStep - 1 < f ? l : lastStep - 1;
        return lastStep + 1 > l ? f : lastStep + 1;
    }

    int keyTriggerMode() const { return keyTrigOverride >= 0 ? keyTrigOverride : pattern.keyTrigger; }
    int syncMode() const { return syncOverride >= 0 ? syncOverride : pattern.sync; }

    bool keyDown (int note)
    {
        if (keyTriggerMode() == 0) return false;
        ++keysHeld;
        transpose = keyTriggerMode() == 2 ? note - 60 : 0;
        if (keysHeld == 1) { running = true; pendingRestart = true; }
        return true;
    }
    bool keyUp (int)
    {
        if (keyTriggerMode() == 0) return false;
        if (keysHeld > 0 && --keysHeld == 0) { running = false; pendingStopNote = true; }
        return true;
    }

    double stepBeats() const
    {
        static const double b[] = { 0.25, 0.5, 1.0, 0.25 * 2.0 / 3.0, 0.5 * 2.0 / 3.0, 1.0 * 2.0 / 3.0 };
        return b[pattern.scale < 0 || pattern.scale > 5 ? 0 : pattern.scale];
    }

    int cycleLength() const
    {
        const int f = firstIndex(), l = std::max (f, lastIndex());
        const int n = l - f + 1;
        return pattern.direction == 2 && n > 1 ? 2 * n - 2 : n;
    }

    template <typename Emit>
    void process (int numSamples, double sr, double hostBpm, bool hostPlaying, double hostPpq, Emit&& emit)
    {
        const bool useHost = syncMode() == 1 && keyTriggerMode() == 0;
        const int tempo = tempoOverride > 0 ? tempoOverride : pattern.tempo;
        const double bpm = useHost ? (hostBpm > 1.0 ? hostBpm : 120.0) : (double) tempo;
        const double beatsPerSample = bpm / 60.0 / sr;

        if (pendingStopNote)
        {
            pendingStopNote = false;
            if (soundingNote >= 0) { emit (0, SeqEvent { SeqEvent::NoteOff, soundingNote }); soundingNote = -1; }
            emit (0, SeqEvent { SeqEvent::ParamClear });
        }

        bool active = running;
        if (useHost)
        {
            active = running && hostPlaying;
            if (running && hostPlaying && ! wasHostPlaying) pendingRestart = true;
            if (running && ! hostPlaying && wasHostPlaying && soundingNote >= 0)
            {
                emit (0, SeqEvent { SeqEvent::NoteOff, soundingNote });
                soundingNote = -1;
            }
            wasHostPlaying = hostPlaying;
        }
        if (! active) return;

        if (pendingRestart)
        {
            pendingRestart = false;
            pingDir = 1;
            lastStep = -1;
            stepsPlayed = 0;
            gateOffBeat = -1.0;
            const double sb = stepBeats();
            if (useHost) { pos = hostPpq; nextK = (int64_t) std::ceil (hostPpq / sb - 1e-9); }
            else { pos = 0.0; nextK = 0; }
            nextClick = std::ceil (pos - 1e-9);
        }
        if (useHost) pos = hostPpq;

        for (int i = 0; i < numSamples; ++i)
        {
            if (gateOffBeat >= 0.0 && pos >= gateOffBeat)
            {
                gateOffBeat = -1.0;
                if (soundingNote >= 0) { emit (i, SeqEvent { SeqEvent::NoteOff, soundingNote }); soundingNote = -1; }
            }
            if (pos >= nextClick)
            {
                if (metronome > 0)
                {
                    const int beat = (int) std::llround (nextClick);
                    emit (i, SeqEvent { SeqEvent::Click, 0, false, false, -1, (beat % 4) == 0 ? 2 : 1 });
                }
                nextClick = std::floor (pos) + 1.0;
            }
            const double sb = stepBeats();
            const double kBeat = (double) nextK * sb + ((nextK & 1) ? pattern.shuffle / 100.0 * sb : 0.0);
            if (pos >= kBeat)
            {
                advance (i, kBeat, emit);
                ++nextK;
            }
            pos += beatsPerSample;
        }
    }

private:
    int firstIndex() const { return std::max (1, std::min (16, pattern.first)) - 1; }
    int lastIndex() const { return std::max (firstIndex(), std::min (16, pattern.last) - 1); }

    int chooseNext()
    {
        const int f = firstIndex(), l = std::max (f, lastIndex());
        if (lastStep < f || lastStep > l)
            return pattern.direction == 1 ? l : f;
        switch (pattern.direction)
        {
            case 1: return lastStep - 1 < f ? l : lastStep - 1;
            case 2:
            {
                if (f == l) return f;
                int n = lastStep + pingDir;
                if (n > l) { pingDir = -1; n = l - 1; }
                if (n < f) { pingDir = 1; n = f + 1; }
                return n;
            }
            case 3:
            {
                rnd = rnd * 1664525u + 1013904223u;
                return f + (int) ((rnd >> 8) % (uint32_t) (l - f + 1));
            }
            default: return lastStep + 1 > l ? f : lastStep + 1;
        }
    }

    template <typename Emit>
    void advance (int offset, double beat, Emit& emit)
    {
        // a new cycle starts: let the owner swap the pattern (queued pattern / song part)
        if (stepsPlayed > 0 && (stepsPlayed % std::max (1, cycleLength())) == 0 && onCycleStart)
        {
            onCycleStart();
            lastStep = -1;
            pingDir = 1;
            stepsPlayed = 0;
        }
        const int prev = lastStep;
        const int s = (prev < 0) ? (pattern.direction == 1 ? lastIndex() : firstIndex()) : chooseNext();
        lastStep = s;
        lastStepBeat = beat;
        stepBeatLen = stepBeats();
        ++stepsPlayed;
        const auto& st = pattern.steps[(size_t) s];
        const SeqStep* pst = prev >= 0 ? &pattern.steps[(size_t) prev] : nullptr;

        if (pattern.prmParam >= 0)
        {
            if (st.prm >= 0) emit (offset, SeqEvent { SeqEvent::ParamSet, 0, false, false, pattern.prmParam, st.prm });
            else             emit (offset, SeqEvent { SeqEvent::ParamClear, 0, false, false, pattern.prmParam, 0 });
        }

        if (! st.on)
        {
            if (soundingNote >= 0) { emit (offset, SeqEvent { SeqEvent::NoteOff, soundingNote }); soundingNote = -1; }
            gateOffBeat = -1.0;
            return;
        }
        const int note = std::max (0, std::min (127, st.note + transpose));
        const bool tie = pst && pst->on && pst->gate > 100 && soundingNote >= 0;
        const bool glide = pst && pst->on && pst->glide && soundingNote >= 0;

        SeqEvent on { SeqEvent::NoteOn, note, glide, tie || glide };
        const int old = soundingNote;
        emit (offset, on);
        if (old >= 0 && old != note) emit (offset, SeqEvent { SeqEvent::NoteOff, old });
        soundingNote = note;

        if (st.gate > 100 || st.glide) gateOffBeat = -1.0;
        else gateOffBeat = beat + stepBeatLen * std::max (10, std::min (100, st.gate)) / 100.0 * 0.999;
    }

    bool running = false, pendingRestart = false, pendingStopNote = false, wasHostPlaying = false;
    double pos = 0.0, gateOffBeat = -1.0, lastStepBeat = 0.0, stepBeatLen = 0.25, nextClick = 0.0;
    int64_t nextK = 0, stepsPlayed = 0;
    int lastStep = -1, pingDir = 1, soundingNote = -1, keysHeld = 0, transpose = 0;
    uint32_t rnd = 12345u;
};

} // namespace se02

// SE-02 emulation - 16 step sequencer (pattern mode)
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
    int keyTrigger = 0; // 0 OFF, 1 On, 2 trn
    int sync = 1;       // 0 internal, 1 host

    SeqPattern()
    {
        static const int def[16] = { 36, 36, 48, 36, 39, 36, 43, 41, 36, 36, 48, 36, 46, 43, 41, 39 };
        for (int i = 0; i < 16; ++i) { steps[(size_t) i].note = def[i]; steps[(size_t) i].on = true; }
    }
};

struct SeqEvent
{
    enum Type { NoteOn, NoteOff, ParamSet, ParamClear } type;
    int note = 0;
    bool glide = false, tie = false;
    int param = -1;
    int value = 0;
};

class Sequencer
{
public:
    SeqPattern pattern;

    void setRunning (bool r)
    {
        if (r == running) return;
        running = r;
        if (r) { pendingRestart = true; }
        else   { pendingStopNote = true; }
    }
    bool isRunning() const { return running; }
    int currentStep() const { return lastStep; }

    // keyboard interaction for key-trigger modes. returns true if consumed
    bool keyDown (int note)
    {
        if (pattern.keyTrigger == 0) return false;
        ++keysHeld;
        transpose = pattern.keyTrigger == 2 ? note - 60 : 0;
        if (keysHeld == 1) { running = true; pendingRestart = true; }
        return true;
    }
    bool keyUp (int)
    {
        if (pattern.keyTrigger == 0) return false;
        if (keysHeld > 0 && --keysHeld == 0) { running = false; pendingStopNote = true; }
        return true;
    }

    double stepBeats() const
    {
        static const double b[] = { 0.25, 0.5, 1.0, 0.25 * 2.0 / 3.0, 0.5 * 2.0 / 3.0, 1.0 * 2.0 / 3.0 };
        return b[pattern.scale < 0 || pattern.scale > 5 ? 0 : pattern.scale];
    }

    // Generates events for a block. emit(sampleOffset, event)
    template <typename Emit>
    void process (int numSamples, double sr, double hostBpm, bool hostPlaying, double hostPpq, Emit&& emit)
    {
        const bool useHost = pattern.sync == 1 && pattern.keyTrigger == 0;
        const double bpm = useHost ? (hostBpm > 1.0 ? hostBpm : 120.0) : (double) pattern.tempo;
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
            // follow the host transport when the sequencer is armed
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

        const double sb = stepBeats();
        if (pendingRestart)
        {
            pendingRestart = false;
            pingDir = 1;
            lastStep = -1;
            gateOffBeat = -1.0;
            if (useHost)
            {
                pos = hostPpq;
                nextK = (int64_t) std::ceil (hostPpq / sb - 1e-9);
            }
            else { pos = 0.0; nextK = 0; }
        }
        if (useHost) pos = hostPpq;

        for (int i = 0; i < numSamples; ++i)
        {
            // gate off
            if (gateOffBeat >= 0.0 && pos >= gateOffBeat)
            {
                gateOffBeat = -1.0;
                if (soundingNote >= 0) { emit (i, SeqEvent { SeqEvent::NoteOff, soundingNote }); soundingNote = -1; }
            }
            const double kBeat = (double) nextK * sb + ((nextK & 1) ? pattern.shuffle / 100.0 * sb : 0.0);
            if (pos >= kBeat)
            {
                advance (i, kBeat, sb, emit);
                ++nextK;
            }
            pos += beatsPerSample;
        }
    }

private:
    int chooseNext()
    {
        const int f = std::max (1, std::min (16, pattern.first)) - 1;
        const int l = std::max (f + 1, std::min (16, pattern.last)) - 1;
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
    void advance (int offset, double beat, double sb, Emit& emit)
    {
        const int prev = lastStep;
        const int s = (prev < 0) ? (pattern.direction == 1 ? std::min (16, pattern.last) - 1 : std::max (1, pattern.first) - 1)
                                 : chooseNext();
        lastStep = s;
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

        // gate length; glide / tie steps hold into the next step
        if (st.gate > 100 || st.glide) gateOffBeat = -1.0;
        else gateOffBeat = beat + sb * std::max (10, std::min (100, st.gate)) / 100.0 * 0.999;
    }

    bool running = false, pendingRestart = false, pendingStopNote = false, wasHostPlaying = false;
    double pos = 0.0, gateOffBeat = -1.0;
    int64_t nextK = 0;
    int lastStep = -1, pingDir = 1, soundingNote = -1, keysHeld = 0, transpose = 0;
    uint32_t rnd = 12345u;
};

} // namespace se02

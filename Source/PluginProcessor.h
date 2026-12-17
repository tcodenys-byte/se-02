// SE-02 emulation - plugin processor
// Developed by byte.
#pragma once
#include <JuceHeader.h>
#include "engine/Engine.h"
#include "engine/Sequencer.h"
#include "engine/PrmFile.h"

struct SongPart
{
    int pattern = 1;     // 1..128
    int repeats = 1;     // 1..100
    int bank = 0;        // patch bank (0..4)
    int patch = 1;       // 1..
    bool manual = false; // use MANUAL (current panel) sound
};

struct Song
{
    std::vector<SongPart> parts;   // 1..16
    int dest = 0, sync = 1, tempo = 120, keyTrigger = 0;
    bool loop = false;
    bool isEmpty() const { return parts.empty(); }
};

class SE02Processor : public juce::AudioProcessor, private juce::Timer
{
public:
    SE02Processor();
    ~SE02Processor() override;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "SE-02"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return patchName; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ------------------------------------------------------------------ patches
    enum Bank { BankA = 0, BankB, BankC, BankD, BankUser, NumBanks };
    struct PatchRef { juce::String name; juce::File file; juce::String embedded; };

    void rescanBanks();
    // Patch files in hardware order: SE02_PATCH<n>.PRM by n, then the rest in natural name order
    static void sortPatchFiles (juce::Array<juce::File>& files);
    static int hardwareSlot (const juce::File& f);
    const juce::Array<PatchRef>& bankList (int b) const { return banks[(size_t) juce::jlimit (0, NumBanks - 1, b)]; }
    int currentBank = BankA, currentPatchNumber = 1; // 1-based like the hardware
    bool manualMode = false;
    bool selectPatch (int bank, int number);
    bool loadPrmFile (const juce::File&);
    bool loadFromBrowser (const juce::File&);   // keeps bank/number in sync when the file is in a bank folder
    juce::File lastLoadedFile;
    int lastFactoryIndex = -1;   // built-in patch loaded from the browser
    bool loadPrmText (const juce::String& text, const juce::String& fallbackName);
    bool savePrmFile (const juce::File&, const juce::String& name);
    bool writeUserSlot (int slot, const juce::String& name); // Patch Write to USER-slot
    juce::File userFolder (int bank) const;
    juce::File rootFolder() const;
    void initPatch();       // PATCH SETUP [9] Clear Patch
    void toggleCompare();
    bool compareActive = false;
    bool isEdited() const;
    juce::String patchName { "INIT" };
    void pitchCalibration() { engine.recalibrate(); }

    se02::Patch currentToPatch() const;
    void applyPatch (const se02::Patch&);

    // ------------------------------------------------------------------ patterns (128) & songs (16)
    enum Mode { ModePatch = 0, ModeSeq, ModeSong };
    std::atomic<int> mode { ModePatch };
    se02::Sequencer seq;            // seq.pattern is the edit buffer
    juce::SpinLock seqLock;
    std::array<se02::SeqPattern, 128> patterns;
    std::array<juce::String, 128> patternPatch;   // patch saved together with the pattern (PRM text)
    int currentPattern = 0;                        // 0-based
    std::atomic<int> queuedPattern { -1 };
    void selectPattern (int index);                // message thread
    void writePattern (int index);
    void clearPattern();

    std::array<Song, 16> songs;
    Song songEdit;                                 // edit buffer
    int currentSong = 0;
    void selectSong (int index);
    void writeSong (int index);
    void clearSong();
    void setSongRunning (bool r);
    bool isSongRunning() const { return songRunning.load(); }
    std::atomic<int> songPart { 0 };

    void setSeqRunning (bool r);
    bool isSeqRunning() const { return seq.isRunning(); }
    int seqStep() const { return seq.currentStep(); }

    // realtime recording (PERFORM + START/STOP)
    std::atomic<bool> rtRecording { false };
    std::atomic<int> metronomeLevel { 3 };
    void startRealtimeRecording();
    void stopRealtimeRecording();
    void recordParamAtCurrentStep (int param, int value);

    // keyboard from the panel (PLAY mode / note entry)
    void panelNoteOn (int note);
    void panelNoteOff (int note);
    bool popPlayedNote (int& note);   // notes played (MIDI or panel) for step entry
    std::atomic<int> lastPlayedNote { -1 };

    // ------------------------------------------------------------------ SYSTEM SETUP (global, like hardware memory)
    int sysMidiChannel = 0;   // 0 = ONn (omni), 1..16
    bool sysMidiKeyTrigger = true;
    int sysSync = 0;          // 0 P-S (pattern/song setting), 1 Int, 2 host
    void saveSystem();
    void loadMemory();
    void saveMemory();
    void factoryReset();
    bool backupTo (const juce::File& dir);
    bool restoreFrom (const juce::File& dir);

    juce::AudioProcessorValueTreeState apvts;
    std::array<juce::RangedAudioParameter*, se02::P_COUNT> paramPtrs {};
    void setRaw (int index, int raw);   // message thread: notifies host
    int getRaw (int index) const;

    std::atomic<bool> gateLed { false };
    std::atomic<float> lfoLed { 0.0f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void handleMidi (const juce::MidiMessage&);
    void handleCC (int cc, int value);
    void applyParamsToEngine();
    void onCycleStart();            // audio thread
    void loadSongPart (int part, bool fromAudioThread);

    se02::Engine engine;
    std::array<juce::Array<PatchRef>, NumBanks> banks;
    se02::Patch savedPatch;
    se02::Patch compareStash;

    juce::MidiBuffer panelMidi;
    juce::CriticalSection panelMidiLock;
    std::array<int, 128> ccToParam {};
    double currentSr = 48000.0;

    // song playback (audio thread)
    std::atomic<bool> songRunning { false };
    int songRepeat = 0;
    std::atomic<int> pendingPatternPatch { -1 };   // load patternPatch[i] on the message thread
    std::atomic<int> pendingSongPart { -1 };       // load the part's patch on the message thread

    // played-note FIFO (audio -> UI)
    juce::AbstractFifo noteFifo { 64 };
    std::array<int, 64> noteFifoData {};
    void pushPlayedNote (int n);

    // metronome click
    float clickPhase = 0.0f, clickEnv = 0.0f, clickFreq = 1000.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SE02Processor)
};

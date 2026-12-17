// SE-02 emulation - plugin processor
// Developed by byte.
#pragma once
#include <JuceHeader.h>
#include "engine/Engine.h"
#include "engine/Sequencer.h"
#include "engine/PrmFile.h"

class SE02Processor : public juce::AudioProcessor
{
public:
    SE02Processor();
    ~SE02Processor() override = default;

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
    enum Bank { BankA = 0, BankB, BankC, BankUser, NumBanks };
    struct PatchRef { juce::String name; juce::File file; juce::String embedded; };

    void rescanBanks();
    const juce::Array<PatchRef>& bankList (int b) const { return banks[(size_t) juce::jlimit (0, NumBanks - 1, b)]; }
    int currentBank = BankA, currentPatchNumber = 1; // 1-based like the hardware
    bool manualMode = false;
    bool selectPatch (int bank, int number);          // returns false if empty slot
    bool loadPrmFile (const juce::File&);
    bool loadPrmText (const juce::String& text, const juce::String& fallbackName);
    bool savePrmFile (const juce::File&, const juce::String& name);
    juce::File userFolder (int bank) const;
    void initPatch();
    void toggleCompare();
    bool compareActive = false;
    bool isEdited() const;
    juce::String patchName { "INIT" };

    se02::Patch currentToPatch() const;
    void applyPatch (const se02::Patch&);

    // ------------------------------------------------------------------ panel / sequencer state
    enum Mode { ModePatch = 0, ModeSeq, ModeSong };
    std::atomic<int> mode { ModePatch };
    se02::Sequencer seq;
    juce::SpinLock seqLock;
    void setSeqRunning (bool r) { const juce::SpinLock::ScopedLockType l (seqLock); seq.setRunning (r); }
    bool isSeqRunning() const { return seq.isRunning(); }
    int seqStep() const { return seq.currentStep(); }

    // keyboard from the panel (PLAY mode / note entry)
    void panelNoteOn (int note);
    void panelNoteOff (int note);
    std::atomic<int> lastPlayedNote { -1 };

    // sequencer PRM recording: set while a step is selected in PRM mode
    std::atomic<int> prmRecordStep { -1 };

    juce::AudioProcessorValueTreeState apvts;
    std::array<juce::RangedAudioParameter*, se02::P_COUNT> paramPtrs {};
    void setRaw (int index, int raw);   // message thread: notifies host
    int getRaw (int index) const;

    std::atomic<bool> gateLed { false };
    std::atomic<float> lfoLed { 0.0f };
    std::atomic<int> lastTouchedParam { -1 };
    std::atomic<int> lastTouchedValue { 0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void handleMidi (const juce::MidiMessage&);
    void handleCC (int cc, int value);
    void applyParamsToEngine();

    se02::Engine engine;
    std::array<juce::Array<PatchRef>, NumBanks> banks;
    se02::Patch savedPatch;
    se02::Patch compareStash;

    juce::MidiBuffer panelMidi;
    juce::CriticalSection panelMidiLock;
    std::array<int, 128> ccToParam {};
    double currentSr = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SE02Processor)
};

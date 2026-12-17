// SE-02 emulation - editor
// Developed by byte.
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "ui/Controls.h"

class SetupOverlay;

// The hardware panel, laid out 1:1 on a 1590 x 590 canvas (coordinates measured
// from the owner's manual panel drawing) and scaled by the editor.
class PanelComponent : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1590, H = 590;
    explicit PanelComponent (SE02Processor&);
    ~PanelComponent() override;
    void paint (juce::Graphics&) override;
    void resized() override {}

private:
    enum LabelSet { LNone, L010, LCut, LTune, LFine, LEnv1, LTime, LRange, LWave12, LWave3, LLfoWave, LWhl, LAmount, LTimeDly };
    struct KnobSpec { int param; int x, y; LabelSet labels; const char* title; bool bipolar; int detents; };
    struct SwitchSpec { int param; int x, y; int n; const char* title; const char* sub; const char* pos; bool labelsLeft; };

    void timerCallback() override;
    void drawKnobLabels (juce::Graphics&, const KnobSpec&);
    void drawSwitchLabels (juce::Graphics&, const SwitchSpec&);
    void drawSequencerLabels (juce::Graphics&);
    void drawBottomBar (juce::Graphics&);
    void drawWaveIcon (juce::Graphics&, int kind, juce::Point<float> c, float s);

    // interaction
    void paramTouched (int param);
    void functionButton (int idx, const juce::ModifierKeys&);
    void stepDown (int idx, const juce::MouseEvent&);
    void stepUp (int idx, const juce::MouseEvent&);
    void valueStep (int d);
    void manualButton();
    void writePatch();
    void loadPatchDialog();
    void showTemp (const juce::String& s, int ms = 1300);
    juce::String noteName (int n) const;
    juce::String patchDisplay() const;
    void updateLights();

    SE02Processor& proc;
    PanelLookAndFeel lnf;
    std::vector<KnobSpec> knobSpecs;
    std::vector<SwitchSpec> switchSpecs;
    juce::OwnedArray<PanelKnob> knobs;
    juce::OwnedArray<juce::SliderParameterAttachment> knobAttach;
    juce::OwnedArray<SlideSwitch> switches;

    ValueEncoder valueKnob;
    SlideSwitch* modeSwitch = nullptr;
    std::unique_ptr<SlideSwitch> modeSwitchOwned;
    std::array<LedButton, 5> funcButtons;
    std::array<PadButton, 16> steps;
    LedButton manual;
    SevenSeg display;
    juce::Rectangle<int> writeArea, gateLedPos, tempoLedPos;

    // bottom bar
    LedButton prevPatch, nextPatch, initBtn, saveBtn, loadBtn, setupBtn;
    juce::Rectangle<int> nameDisplay;
    std::unique_ptr<SetupOverlay> setup;
    std::unique_ptr<juce::FileChooser> chooser;

    // panel state
    int seqFunc = -1;           // 0 NOTE 1 GATE 2 GLIDE 3 PRM 4 PERFORM
    uint32_t selectedSteps = 0;
    int performEdit = -1;       // 8 shuffle, 14 first, 15 last, 16 tempo
    bool playKeys = false;
    int pendingBank = -1;
    juce::String digitEntry;
    juce::uint32 digitTime = 0;
    juce::String tempText;
    juce::uint32 tempUntil = 0;
    int heldPanelNote = -1;
    juce::String lastName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelComponent)
};

class SE02Editor : public juce::AudioProcessorEditor
{
public:
    explicit SE02Editor (SE02Processor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }
private:
    PanelComponent panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SE02Editor)
};

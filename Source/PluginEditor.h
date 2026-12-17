// SE-02 emulation - editor
// Developed by byte.
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "ui/Controls.h"
#include "ui/PresetBrowser.h"

class SetupOverlay;

// The hardware panel, laid out 1:1 on a 1590 x 590 canvas (coordinates measured
// from the owner's manual panel drawing) and scaled by the editor.
//
// Button holds: hardware combinations ("hold X and press Y") work two ways:
//   * left mouse held down on a button = that button is held (turn VALUE with the wheel meanwhile)
//   * RIGHT-CLICK latches a button as held (white ring). Right-click again releases it.
// Releasing a held button that took part in no combination counts as a normal press.
// Esc or clicking the display = EXIT.
class PanelComponent : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1590, H = 590;
    explicit PanelComponent (SE02Processor&);
    ~PanelComponent() override;
    void paint (juce::Graphics&) override;
    void resized() override {}
    bool keyPressed (const juce::KeyPress&) override;
    std::function<void()> onTogglePresets;
    bool presetsOpen = false;
    void mouseDown (const juce::MouseEvent&) override;

private:
    enum LabelSet { LNone, L010, LCut, LTune, LFine, LEnv1, LTime, LRange, LWave12, LWave3, LLfoWave, LWhl, LAmount };
    struct KnobSpec { int param; int x, y; LabelSet labels; const char* title; bool bipolar; int detents; };
    struct SwitchSpec { int param; int x, y; int n; const char* title; const char* sub; const char* pos; bool labelsLeft; };

    // keys of the sequencer row
    enum Key { K_F0 = 0, K_F1, K_F2, K_F3, K_F4, K_STEP0 = 5, K_MANUAL = 21, K_COUNT = 22 };
    static int stepKey (int s) { return K_STEP0 + s; }

    enum class UiState { None, PatchSetup, SeqSetup, SongSetup, WriteSelect, WriteConfirm, ClearConfirm, TuneArm, StepNote };
    enum WriteKind { WritePatch, WritePattern, WriteSong };
    enum SongSub { SubPattern, SubRepeat, SubPatch };

    void timerCallback() override;
    void drawKnobLabels (juce::Graphics&, const KnobSpec&);
    void drawSwitchLabels (juce::Graphics&, const SwitchSpec&);
    void drawSequencerLabels (juce::Graphics&);
    void drawBottomBar (juce::Graphics&);
    void drawWaveIcon (juce::Graphics&, int kind, juce::Point<float> c, float s);

    // ---- key / hold model
    void mouseDownOnKey (int k, const juce::MouseEvent&);
    void mouseUpOnKey (int k, const juce::MouseEvent&);
    void press (int k, bool latch);
    void release (int k);
    bool held (int k) const { return ((heldMouse | latched) >> k) & 1u; }
    void markUsed (int k) { used |= (1u << k); }
    uint32_t heldSteps() const { return ((heldMouse | latched) >> K_STEP0) & 0xffffu; }
    void releaseAllLatches();

    // ---- dispatch
    void keyDown (int k);
    void keyTap (int k);
    void keyUpAlways (int k);
    void valueStep (int d);
    void valuePush();
    void exitPressed();
    void paramTouched (int param);
    void modeChanged();

    // ---- helpers
    void startDigits (int maxDigits, std::function<void (int)> commit);
    void digitPressed (int digit);
    void bankPressed (int s, std::function<void (int)> setBank, int currentBank);
    void showTemp (const juce::String& s, int ms = 1300);
    juce::String num3 (int v) const { return juce::String (v).paddedLeft (' ', 3); }
    juce::String patchDisplay() const;
    juce::String setupValueText() const;
    void setupEdit (int d);
    void beginWrite (WriteKind kind);
    void performClear();
    void writePatchDialog();
    void loadPatchDialog();
    void updateLights();
    juce::String computeDisplay (bool& dot, bool& blink);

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

    LedButton prevPatch, nextPatch, initBtn, saveBtn, loadBtn, setupBtn;
    juce::Rectangle<int> nameDisplay;
    std::unique_ptr<SetupOverlay> setup;
    std::unique_ptr<juce::FileChooser> chooser;

    // ---- hold state
    uint32_t heldMouse = 0, latched = 0, used = 0;
    std::array<int, 16> stepNote {};   // panel keyboard note per step key (PLAY)

    // ---- panel state
    UiState state = UiState::None;
    int setupParam = 0;           // selected [n] in a setup page (0 = none, 9 = clear armed)
    WriteKind writeKind = WritePatch;
    int writeDest = 1;
    UiState confirmFrom = UiState::None;
    int seqFunc = -1;             // SEQ: 0 NOTE 1 GATE 2 GLIDE 3 PRM 4 PERFORM
    int performEdit = -1;         // 8 shuffle, 14 first, 15 last, 16 tempo
    int stepCursor = 0;           // STEP NOTE position
    bool playKeys = false;
    bool songEditing = false;
    SongSub songSub = SubPattern;
    int songCursor = 0;
    int lastMode = 0;

    juce::String digitEntry;
    int digitMax = 3;
    juce::uint32 digitTime = 0;
    std::function<void (int)> digitCommit;

    juce::String tempText;
    juce::uint32 tempUntil = 0;
    juce::String lastName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelComponent)
};

class SE02Editor : public juce::AudioProcessorEditor
{
public:
    explicit SE02Editor (SE02Processor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }
    void togglePresets();
private:
    void applyLayout (bool keepWidth);
    PanelComponent panel;
    PresetBrowser browser;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SE02Editor)
};

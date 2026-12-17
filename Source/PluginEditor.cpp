// SE-02 emulation - editor
// Developed by byte.
#include "PluginEditor.h"

using namespace se02;

static constexpr int kLift = 10;

// =====================================================================================
// SETUP overlay: PATCH SETUP knobs + SYSTEM SETUP (hardware: hold EXIT at power-on)
// and the power-on functions (factory reset, backup, restore).
// =====================================================================================
class SetupOverlay : public juce::Component
{
public:
    SetupOverlay (SE02Processor& p, PanelLookAndFeel& lnf) : proc (p)
    {
        const int ids[] = { P_COM_BENDRANGE, P_COM_MOD_SENS, P_COM_AFT_SENS1, P_COM_AFT_SENS2, P_COM_DYNAMICS,
                            P_COM_VOLUME, P_COM_PWM_RATE, P_COM_PWM_DEPTH, P_COM_OCT, P_COM_TRNS, P_MASTER_VOLUME };
        const char* names[] = { "[1] BEND RANGE", "[2] MOD WHEEL", "[3] AT > LFO", "[4] AT > CUTOFF", "[5] CONTOUR/VELO",
                                "[6] PATCH VOL", "[7] PWM RATE", "[8] PWM DEPTH", "OCTAVE", "TRANSPOSE", "MASTER VOL" };
        for (int i = 0; i < 11; ++i)
        {
            auto* k = knobs.add (new PanelKnob());
            k->setLookAndFeel (&lnf);
            k->getProperties().set ("radius", 17.0);
            if (ids[i] == P_COM_OCT || ids[i] == P_COM_TRNS) k->getProperties().set ("bipolar", true);
            addAndMakeVisible (k);
            attach.add (new juce::SliderParameterAttachment (*proc.paramPtrs[(size_t) ids[i]], *k));
            labels.add (names[i]);
            paramIds.add (ids[i]);
        }
        midiCh.addItem ("[1] MIDI CH: ONn (omni)", 1);
        for (int c = 1; c <= 16; ++c) midiCh.addItem ("[1] MIDI CH: " + juce::String (c), c + 1);
        keyTrig.addItemList ({ "[8] MIDI KEY TRIG: OFF", "[8] MIDI KEY TRIG: On" }, 1);
        sync.addItemList ({ "[7] SYNC: P-S (pattern/song)", "[7] SYNC: Int", "[7] SYNC: HOST (Nid/USb)" }, 1);
        for (auto* c : { &midiCh, &keyTrig, &sync })
        {
            c->setLookAndFeel (&lnf);
            c->setColour (juce::ComboBox::backgroundColourId, theme::display);
            c->setColour (juce::ComboBox::textColourId, theme::displayText);
            c->setColour (juce::ComboBox::outlineColourId, theme::sectionLine);
            c->setColour (juce::ComboBox::arrowColourId, theme::displayText);
            addAndMakeVisible (*c);
        }
        refresh();
        midiCh.onChange = [this] { proc.sysMidiChannel = midiCh.getSelectedItemIndex(); proc.saveSystem(); };
        keyTrig.onChange = [this] { proc.sysMidiKeyTrigger = keyTrig.getSelectedItemIndex() == 1; proc.saveSystem(); };
        sync.onChange = [this] { proc.sysSync = sync.getSelectedItemIndex(); proc.saveSystem(); };

        for (auto* b : { &folderBtn, &rescanBtn, &backupBtn, &restoreBtn, &resetBtn, &closeBtn })
        {
            b->textInside = true;
            addAndMakeVisible (*b);
        }
        folderBtn.text = "PATCH FOLDER";
        rescanBtn.text = "RESCAN";
        backupBtn.text = "BACKUP [2]";
        restoreBtn.text = "RESTORE [3]";
        resetBtn.text = "FACTORY RESET [1]";
        resetBtn.textColour = theme::orangeLit;
        closeBtn.text = "CLOSE";
        folderBtn.onClick = [this] (const juce::ModifierKeys&) { proc.rootFolder().startAsProcess(); };
        rescanBtn.onClick = [this] (const juce::ModifierKeys&) { proc.rescanBanks(); };
        closeBtn.onClick = [this] (const juce::ModifierKeys&) { setVisible (false); };
        backupBtn.onClick = [this] (const juce::ModifierKeys&) {
            chooser = std::make_unique<juce::FileChooser> ("Backup to folder", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [this] (const juce::FileChooser& fc) {
                                      if (fc.getResult().isDirectory()) status = proc.backupTo (fc.getResult()) ? "Backup written." : "Backup failed.";
                                      repaint();
                                  });
        };
        restoreBtn.onClick = [this] (const juce::ModifierKeys&) {
            chooser = std::make_unique<juce::FileChooser> ("Restore from an SE-02 Backup folder", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [this] (const juce::FileChooser& fc) {
                                      if (fc.getResult().isDirectory()) status = proc.restoreFrom (fc.getResult()) ? "Restored." : "Not an SE-02 backup folder.";
                                      refresh(); repaint();
                                  });
        };
        resetBtn.onClick = [this] (const juce::ModifierKeys&) {
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Factory Reset",
                "Reset all 128 patterns, 16 songs and the system settings to factory state?\n(.PRM patch files are not touched.)",
                "Reset", "Cancel", this,
                juce::ModalCallbackFunction::create ([this] (int r) { if (r == 1) { proc.factoryReset(); status = "Factory reset done (Fin)."; refresh(); repaint(); } }));
        };
    }
    ~SetupOverlay() override
    {
        for (auto* k : knobs) k->setLookAndFeel (nullptr);
        for (auto* c : { &midiCh, &keyTrig, &sync }) c->setLookAndFeel (nullptr);
    }
    void refresh()
    {
        midiCh.setSelectedItemIndex (proc.sysMidiChannel, juce::dontSendNotification);
        keyTrig.setSelectedItemIndex (proc.sysMidiKeyTrigger ? 1 : 0, juce::dontSendNotification);
        sync.setSelectedItemIndex (proc.sysSync, juce::dontSendNotification);
    }
    void resized() override
    {
        for (int i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds (50 + 100 * i - 32, 66, 64, 64);
        midiCh.setBounds (30, 186, 220, 26);
        keyTrig.setBounds (260, 186, 220, 26);
        sync.setBounds (490, 186, 240, 26);
        resetBtn.setBounds (30, 226, 170, 32);
        backupBtn.setBounds (210, 226, 130, 32);
        restoreBtn.setBounds (350, 226, 130, 32);
        folderBtn.setBounds (getWidth() - 450, 226, 140, 32);
        rescanBtn.setBounds (getWidth() - 300, 226, 120, 32);
        closeBtn.setBounds (getWidth() - 170, 226, 140, 32);
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r.translated (0, 4), 10.0f);
        g.setColour (theme::barDark);
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (theme::orangeLit);
        g.drawRoundedRectangle (r.reduced (1.0f), 10.0f, 1.5f);
        g.setColour (theme::panel);
        g.setFont (theme::label (14.0f));
        g.drawText ("PATCH SETUP", 20, 8, 200, 20, juce::Justification::left);
        g.drawText ("SYSTEM SETUP", 20, 162, 200, 20, juce::Justification::left);
        g.setFont (theme::label (10.5f, false));
        g.setColour (theme::panel.withAlpha (0.6f));
        g.drawText ("On the panel: right-click COMP, then click PLAY (= COMP+PLAY), select [1]-[9] and turn VALUE.",
                    200, 9, getWidth() - 220, 18, juce::Justification::left);
        g.drawText ("Stored globally (like the hardware's memory) in Documents/byte/SE-02/Memory.xml",
                    200, 163, getWidth() - 220, 18, juce::Justification::left);
        if (status.isNotEmpty())
        {
            g.setColour (theme::displayText);
            g.drawText (status, 750, 190, getWidth() - 770, 18, juce::Justification::left);
        }
        g.setFont (theme::label (9.5f));
        for (int i = 0; i < knobs.size(); ++i)
        {
            auto b = knobs[i]->getBounds();
            g.setColour (theme::panel);
            g.drawText (labels[i], b.getCentreX() - 50, b.getY() - 16, 100, 13, juce::Justification::centred);
            g.setColour (theme::displayText);
            g.drawText (juce::String (proc.getRaw (paramIds[i])), b.getCentreX() - 50, b.getBottom() - 2, 100, 14, juce::Justification::centred);
        }
    }
private:
    SE02Processor& proc;
    juce::OwnedArray<PanelKnob> knobs;
    juce::OwnedArray<juce::SliderParameterAttachment> attach;
    juce::StringArray labels;
    juce::Array<int> paramIds;
    juce::ComboBox midiCh, keyTrig, sync;
    LedButton folderBtn, rescanBtn, backupBtn, restoreBtn, resetBtn, closeBtn;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String status;
};

// =====================================================================================
// Panel
// =====================================================================================
static juce::Image makeGrain (int w, int h)
{
    juce::Image img (juce::Image::RGB, w, h, false);
    juce::Random rnd (0x5E02);
    std::vector<float> row ((size_t) w), streak ((size_t) h);
    for (int y = 0; y < h; ++y) streak[(size_t) y] = rnd.nextFloat();
    for (int y = 0; y < h; ++y)
    {
        float lp = 0.0f;
        const float base = 0.5f * streak[(size_t) y] + 0.5f * streak[(size_t) juce::jmax (0, y - 1)];
        for (int x = 0; x < w; ++x)
        {
            lp += 0.02f * (rnd.nextFloat() - lp);
            const float v = (base - 0.5f) * 0.035f + (lp - 0.5f) * 0.05f;
            const auto c = theme::panel.withMultipliedBrightness (1.0f + v);
            img.setPixelAt (x, y, c);
        }
    }
    return img;
}

PanelComponent::PanelComponent (SE02Processor& p) : proc (p)
{
    setSize (W, H);

    // ------------------------------------------------------------- knobs (x, y measured from the hardware panel)
    knobSpecs = {
        { P_CTRL_GLIDE,     65, 120, L010,     "GLIDE", false, 0 },
        { P_CTRL_WHL,       65, 312, LWhl,     "WHL MIX", true, 0 },
        { P_OSC_RANGE1,    174, 120, LRange,   "RANGE", false, 6 },
        { P_OSC_RANGE2,    174, 216, LRange,   "RANGE", false, 6 },
        { P_OSC_RANGE3,    174, 312, LRange,   "RANGE", false, 6 },
        { P_OSC1_TUNE,     276, 120, LTune,    "TUNE", true, 0 },
        { P_OSC_FINE1,     276, 216, LFine,    "FINE", true, 0 },
        { P_OSC_FINE2,     276, 312, LFine,    "FINE", true, 0 },
        { P_OSC_WAVEFORM1, 377, 120, LWave12,  "WAVEFORM", false, 6 },
        { P_OSC_WAVEFORM2, 377, 216, LWave12,  "WAVEFORM", false, 6 },
        { P_OSC_WAVEFORM3, 377, 312, LWave3,   "WAVEFORM", false, 6 },
        { P_OSC_ENV1,      478, 216, LEnv1,    "ENV1", true, 0 },
        { P_XMOD_O2FLT,    580, 120, L010,     "O2-FILTER", false, 0 },
        { P_XMOD_O3TO,     580, 216, L010,     "O3-O2", false, 0 },
        { P_XMOD_O3PW,     580, 314, L010,     "O3-PW1,2", false, 0 },
        { P_MIX_OSC1,      682, 120, L010,     "OSC 1", false, 0 },
        { P_MIX_OSC2,      682, 216, L010,     "OSC 2", false, 0 },
        { P_MIX_OSC3,      682, 314, L010,     "OSC 3", false, 0 },
        { P_MIX_FEEDBACK,  784, 168, L010,     "FEEDBACK", false, 0 },
        { P_MIX_NOISE,     784, 264, L010,     "NOISE", false, 0 },
        { P_FLT_CUTOFF,    886, 120, LCut,     "CUTOFF", false, 0 },
        { P_FLT_EMPHASIS,  988, 120, L010,     "EMPHASIS", false, 0 },
        { P_FLT_CONTOUR,  1190, 118, L010,     "CONTOUR", false, 0 },
        { P_FLT_ATTACK1,   886, 216, LTime,    "ATTACK", false, 0 },
        { P_FLT_DECAY1,    988, 216, LTime,    "DECAY", false, 0 },
        { P_FLT_SUSTAIN1, 1090, 216, L010,     "SUSTAIN", false, 0 },
        { P_FLT_ATTACK2,   886, 312, LTime,    "ATTACK", false, 0 },
        { P_FLT_DECAY2,    988, 312, LTime,    "DECAY", false, 0 },
        { P_FLT_SUSTAIN2, 1090, 312, L010,     "SUSTAIN", false, 0 },
        { P_LFO_RATE,     1292, 120, L010,     "RATE", false, 0 },
        { P_LFO_WAVE,     1394, 120, LLfoWave, "WAVE", false, 9 },
        { P_LFO_OSC,      1292, 216, L010,     "OSC", false, 0 },
        { P_LFO_FILTER,   1394, 216, L010,     "FILTER", false, 0 },
        { P_DLY_TIME,     1515, 118, L010,     "TIME", false, 0 },
        { P_DLY_REGEN,    1515, 216, L010,     "REGEN", false, 0 },
        { P_DLY_AMOUNT,   1515, 314, LAmount,  "AMOUNT", false, 0 },
    };
    // OSCILLATORS and FILTER/ENVELOPES sit 10 px higher to balance their sections
    auto lifted = [] (int x) { return (x > 125 && x < 528) || (x > 837 && x < 1241); };
    for (auto& s : knobSpecs) if (lifted (s.x)) s.y -= kLift;

    for (auto& s : knobSpecs)
    {
        auto* k = knobs.add (new PanelKnob());
        k->setLookAndFeel (&lnf);
        k->getProperties().set ("radius", s.detents ? 18.5 : 19.0);
        if (s.bipolar) k->getProperties().set ("bipolar", true);
        if (s.detents) { k->getProperties().set ("detent", true); k->setMouseDragSensitivity (90 * s.detents / 6); }
        k->setBounds (s.x - 34, s.y - 34, 68, 68);
        addAndMakeVisible (k);
        knobAttach.add (new juce::SliderParameterAttachment (*proc.paramPtrs[(size_t) s.param], *k));
        const int pid = s.param;
        k->onValueChange = [this, pid, k] { if (k->isMouseButtonDown() || k->isMouseOver()) paramTouched (pid); };
        k->onTouched = [this, pid] { paramTouched (pid); };
        k->setTooltip (paramDef (pid).name);
    }

    // ------------------------------------------------------------- slide switches (positions listed top -> bottom)
    switchSpecs = {
        { P_CTRL_GLIDE_TYPE, 59, 222, 3, "TYPE", nullptr, "LIN|EXP|OFF", false },
        { P_OSC_SYNC,       478, 128, 2, "SYNC", nullptr, nullptr, false },
        { P_OSC_KYBD,       455, 318, 2, "KYBD", nullptr, nullptr, false },
        { P_OSC_XMOD,       503, 318, 3, "XMOD", "TO MW", "A|B|C", false },
        { P_FLT_KEY13,     1066, 122, 2, "1/3", nullptr, nullptr, false },
        { P_FLT_KEY23,     1112, 122, 2, "2/3", nullptr, nullptr, false },
        { P_FLT_MTRIG,     1166, 222, 2, "MTRIG", nullptr, nullptr, false },
        { P_FLT_NORM,      1214, 222, 2, "NORM", "INVERT", nullptr, false },
        { P_FLT_REL,       1166, 318, 3, "REL", nullptr, "2|1,2|OFF", true },
        { P_FLT_GATE,      1214, 318, 2, "LFO", "GATE", nullptr, false },
        { P_LFO_OSC_SEL,   1270, 318, 3, "OSC", nullptr, "F|H|OFF", false },
        { P_LFO_FLT,       1318, 318, 3, "FIL", nullptr, nullptr, false },
        { P_LFO_MODE,      1372, 318, 3, "MODE", nullptr, "1X|KEY|FREE", true },
        { P_LFO_SYNC,      1420, 316, 4, "SYNC", nullptr, "LD|D|L|\xc3\x98", false },
    };
    for (auto& s : switchSpecs) if (lifted (s.x)) s.y -= kLift;
    for (auto& s : switchSpecs)
    {
        auto* sw = switches.add (new SlideSwitch (*proc.paramPtrs[(size_t) s.param], s.n));
        const int h = s.n >= 4 ? 50 : (s.n == 3 ? 44 : 36);
        sw->setBounds (s.x - 10, s.y - h / 2, 20, h);
        const int pid = s.param;
        sw->onTouched = [this, pid] { paramTouched (pid); };
        addAndMakeVisible (sw);
    }

    // ------------------------------------------------------------- sequencer / common section
    valueKnob.knob.setLookAndFeel (&lnf);
    valueKnob.knob.getProperties().set ("radius", 17.0);
    valueKnob.setBounds (72 - 32, 420 - 32, 64, 64);
    valueKnob.onStep = [this] (int d) { valueStep (d); };
    valueKnob.onPush = [this] { valuePush(); };
    addAndMakeVisible (valueKnob);
    writeArea = { 40, 452, 64, 16 };
    tempoLedPos = { 116, 413, 10, 10 };
    gateLedPos = { 932, 263 - kLift, 10, 10 };

    modeSwitchOwned = std::make_unique<SlideSwitch> (3);
    modeSwitch = modeSwitchOwned.get();
    modeSwitch->setBounds (175 - 10, 420 - 26, 20, 52);
    modeSwitch->setIndex (2 - proc.mode.load());
    lastMode = proc.mode.load();
    modeSwitch->onChange = [this] (int idx) { proc.mode = 2 - idx; modeChanged(); };
    addAndMakeVisible (*modeSwitch);

    const int fx[] = { 228, 280, 332, 384, 436 };
    for (int i = 0; i < 5; ++i)
    {
        funcButtons[(size_t) i].setBounds (fx[i] - 18, 420 - 20, 36, 40);
        funcButtons[(size_t) i].onDown = [this, i] (const juce::MouseEvent& e) { mouseDownOnKey (K_F0 + i, e); };
        funcButtons[(size_t) i].onUp = [this, i] (const juce::MouseEvent& e) { mouseUpOnKey (K_F0 + i, e); };
        addAndMakeVisible (funcButtons[(size_t) i]);
    }
    const int sx[] = { 502, 555, 607, 659, 711, 763, 815, 867, 1066, 1118, 1170, 1222, 1274, 1327, 1379, 1431 };
    for (int i = 0; i < 16; ++i)
    {
        auto& b = steps[(size_t) i];
        b.setBounds (sx[i] - 19, 420 - 21, 38, 42);
        b.onDown = [this, i] (const juce::MouseEvent& e) { mouseDownOnKey (stepKey (i), e); };
        b.onUp = [this, i] (const juce::MouseEvent& e) { mouseUpOnKey (stepKey (i), e); };
        addAndMakeVisible (b);
    }
    display.setBounds (905, 393, 130, 54);
    display.onClick = [this] { exitPressed(); };
    addAndMakeVisible (display);
    manual.setBounds (1500 - 18, 420 - 20, 36, 40);
    manual.onDown = [this] (const juce::MouseEvent& e) { mouseDownOnKey (K_MANUAL, e); };
    manual.onUp = [this] (const juce::MouseEvent& e) { mouseUpOnKey (K_MANUAL, e); };
    addAndMakeVisible (manual);

    // ------------------------------------------------------------- bottom bar
    nameDisplay = { 940, 518, 238, 54 };
    prevPatch.setBounds (888, 518, 46, 54);  prevPatch.text = "<";
    nextPatch.setBounds (1184, 518, 46, 54); nextPatch.text = ">";
    initBtn.setBounds (1238, 518, 88, 54);  initBtn.text = "INIT"; initBtn.textColour = theme::orangeLit;
    saveBtn.setBounds (1330, 518, 72, 54);  saveBtn.text = "SAVE";
    loadBtn.setBounds (1406, 518, 72, 54);  loadBtn.text = "PRESETS";
    setupBtn.setBounds (1482, 518, 80, 54); setupBtn.text = "SETUP";
    for (auto* b : { &prevPatch, &nextPatch, &initBtn, &saveBtn, &loadBtn, &setupBtn })
    {
        b->textInside = true;
        addAndMakeVisible (*b);
    }
    auto step = [this] (int d) {
        int bank = proc.currentBank, num = proc.currentPatchNumber + d;
        for (int guard = 0; guard < 8; ++guard)
        {
            const int n = proc.bankList (bank).size();
            if (num >= 1 && num <= n) break;
            if (num < 1) { bank = (bank + SE02Processor::NumBanks - 1) % SE02Processor::NumBanks; num = proc.bankList (bank).size(); }
            else { bank = (bank + 1) % SE02Processor::NumBanks; num = 1; }
        }
        proc.selectPatch (bank, num);
        showTemp (juce::String (proc.currentPatchNumber).paddedLeft (' ', 3));
    };
    prevPatch.onClick = [step] (const juce::ModifierKeys&) { step (-1); };
    nextPatch.onClick = [step] (const juce::ModifierKeys&) { step (1); };
    initBtn.onClick = [this] (const juce::ModifierKeys&) { proc.initPatch(); showTemp ("INI"); };
    saveBtn.onClick = [this] (const juce::ModifierKeys&) { writePatchDialog(); };
    loadBtn.onClick = [this] (const juce::ModifierKeys&) { if (onTogglePresets) onTogglePresets(); };
    setupBtn.onClick = [this] (const juce::ModifierKeys&) { setup->setVisible (! setup->isVisible()); setup->toFront (false); };

    setup = std::make_unique<SetupOverlay> (proc, lnf);
    setup->setBounds (160, 56, 1130, 276);
    setWantsKeyboardFocus (true);
    addChildComponent (*setup);

    startTimerHz (30);
}

PanelComponent::~PanelComponent()
{
    stopTimer();
    for (auto* k : knobs) k->setLookAndFeel (nullptr);
    valueKnob.knob.setLookAndFeel (nullptr);
}

// ------------------------------------------------------------------ painting
void PanelComponent::paint (juce::Graphics& g)
{
    static juce::Image grain = makeGrain (W, H);
    g.drawImageAt (grain, 0, 0);

    // sections
    struct Sec { int x0, x1; const char* name; };
    const Sec secs[] = { { 8, 122, "CONTROL" }, { 125, 528, "OSCILLATORS" }, { 531, 630, "XMOD" }, { 633, 834, "MIXER" },
                         { 837, 1241, "FILTER / ENVELOPES" }, { 1244, 1446, "LFO" }, { 1449, 1582, "DELAY" } };
    for (auto& s : secs)
    {
        auto r = juce::Rectangle<float> ((float) s.x0, 6.0f, (float) (s.x1 - s.x0), 348.0f);
        g.setColour (theme::section.withAlpha (0.55f));
        g.fillRoundedRectangle (r, 9.0f);
        g.setColour (theme::sectionLine);
        g.drawRoundedRectangle (r, 9.0f, 1.3f);
        g.setColour (theme::ink);
        g.setFont (theme::label (14.0f));
        g.drawText (s.name, r.withHeight (30.0f).translated (0, 4), juce::Justification::centred);
    }
    // oscillator row captions (vertical, orange)
    {
        g.setFont (theme::label (10.0f));
        g.setColour (theme::orange);
        auto drawV = [&] (const juce::String& t, float x, float y) {
            g.saveState();
            g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, x, y));
            g.drawText (t, (int) x - 40, (int) y - 7, 80, 14, juce::Justification::centred);
            g.restoreState();
        };
        for (int i = 0; i < 3; ++i) drawV ("OSC " + juce::String (i + 1), 438.0f, 120.0f - kLift + 96.0f * i);
        // envelope captions between the knob rows
        g.setFont (theme::label (9.0f));
        drawV ("FILTER ENV", 1143.0f, 216.0f - kLift);
        drawV ("AMP ENV", 1143.0f, 279.0f - kLift);
    }
    // key track caption + contour bracket
    g.setColour (theme::ink);
    g.setFont (theme::label (11.0f));
    g.drawText ("KEY TRACK", 1039, 66 - kLift, 100, 14, juce::Justification::centred);
    g.setColour (theme::ink.withAlpha (0.8f));
    g.drawLine (1190.0f, 158.0f - kLift, 1190.0f, 166.0f - kLift, 1.2f);
    g.drawLine (1190.0f, 166.0f - kLift, 1214.0f, 166.0f - kLift, 1.2f);
    g.drawLine (1214.0f, 166.0f - kLift, 1214.0f, 196.0f - kLift, 1.2f);
    g.setFont (theme::label (11.0f));
    g.drawText ("MWHL", 1264, 342, 60, 12, juce::Justification::centred);

    for (auto& s : knobSpecs) drawKnobLabels (g, s);
    for (auto& s : switchSpecs) drawSwitchLabels (g, s);

    // gate LED
    {
        const bool on = proc.gateLed.load();
        auto r = gateLedPos.toFloat();
        g.setColour (on ? theme::orangeLit : theme::ledOff);
        g.fillEllipse (r);
        if (on) { g.setColour (theme::orangeLit.withAlpha (0.3f)); g.fillEllipse (r.expanded (4.0f)); }
    }

    // sequencer box
    {
        auto r = juce::Rectangle<float> (28.0f, 364.0f, 1556.0f, 132.0f);
        g.setColour (theme::section.withAlpha (0.55f));
        g.fillRoundedRectangle (r, 9.0f);
        g.setColour (theme::sectionLine);
        g.drawRoundedRectangle (r, 9.0f, 1.3f);
        drawSequencerLabels (g);
        const float l = juce::jlimit (0.0f, 1.0f, (proc.lfoLed.load() + 1.0f) * 0.5f);
        auto led = tempoLedPos.toFloat();
        const bool tick = proc.isSeqRunning() && proc.seqStep() >= 0 && (proc.seqStep() % 4) == 0;
        const auto c = theme::ledOff.interpolatedWith (theme::orangeLit, tick ? 1.0f : l * 0.6f);
        g.setColour (c);
        g.fillEllipse (led);
    }
    drawBottomBar (g);
}

void PanelComponent::drawWaveIcon (juce::Graphics& g, int kind, juce::Point<float> c, float s)
{
    juce::Path p;
    const float x0 = c.x - s, x1 = c.x + s, y0 = c.y - s * 0.6f, y1 = c.y + s * 0.6f, xm = c.x;
    switch (kind)
    {
        case 0: p.startNewSubPath (x0, y1); p.lineTo (xm, y0); p.lineTo (x1, y1); break;                          // tri
        case 1: p.startNewSubPath (x0, y1); p.lineTo (x0 + s * 0.45f, y0); p.quadraticTo (xm + s * 0.2f, c.y, x1, y1); break; // shark
        case 2: p.startNewSubPath (x0, y1); p.lineTo (x1, y0); p.lineTo (x1, y1); break;                          // saw
        case 3: p.startNewSubPath (x0, y1); p.lineTo (x0, y0); p.lineTo (xm, y0); p.lineTo (xm, y1); p.lineTo (x1, y1); break;
        case 4: p.startNewSubPath (x0, y1); p.lineTo (x0, y0); p.lineTo (x0 + s * 0.6f, y0); p.lineTo (x0 + s * 0.6f, y1); p.lineTo (x1, y1); break;
        case 5: p.startNewSubPath (x0, y1); p.lineTo (x0, y0); p.lineTo (x0 + s * 0.3f, y0); p.lineTo (x0 + s * 0.3f, y1); p.lineTo (x1, y1); break;
        case 6: p.startNewSubPath (x0, y1); p.lineTo (x0, y0); p.lineTo (x1, y1); break;                          // ramp
        case 10: p.startNewSubPath (x0, c.y); p.lineTo (x0 + s * 0.5f, c.y); p.lineTo (x0 + s * 0.5f, y0); p.lineTo (xm + s * 0.2f, y0);
                 p.lineTo (xm + s * 0.2f, y1); p.lineTo (x1, y1); break;                                            // S&H
        case 11: p.startNewSubPath (x0, c.y);
                 for (int i = 1; i <= 16; ++i) { const float t = i / 16.0f; p.lineTo (x0 + 2 * s * t, c.y - std::sin (t * 6.2832f) * s * 0.6f); }
                 break;
        case 12: drawWaveIcon (g, 0, c, s); return;
        case 13: drawWaveIcon (g, 2, c, s); return;
        case 14: drawWaveIcon (g, 6, c, s); return;
        case 15: drawWaveIcon (g, 3, c, s); return;
        case 16: drawWaveIcon (g, 4, c, s); return;
        case 17: drawWaveIcon (g, 5, c, s); return;
        case 18: p.startNewSubPath (x0, c.y); p.lineTo (x0 + s * 0.4f, y0); p.lineTo (x0 + s * 0.8f, y1 - 2); p.lineTo (xm + s * 0.3f, c.y - 2);
                 p.lineTo (xm + s * 0.6f, y1); p.lineTo (x1, y0 + 3); break;                                         // random
        default: return;
    }
    g.strokePath (p, juce::PathStrokeType (1.3f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
}

void PanelComponent::drawKnobLabels (juce::Graphics& g, const KnobSpec& s)
{
    const float cx = (float) s.x, cy = (float) s.y;
    g.setColour (theme::ink);
    g.setFont (theme::label (11.0f));
    g.drawText (s.title, (int) cx - 60, (int) cy - 54, 120, 13, juce::Justification::centred);

    auto at = [&] (float t, const juce::String& txt, float r = 38.0f) {
        const float a = juce::degreesToRadians (-150.0f + 300.0f * t);
        const float x = cx + r * std::sin (a), y = cy - r * std::cos (a);
        g.drawText (txt, (int) x - 18, (int) y - 6, 36, 12, juce::Justification::centred);
    };
    g.setFont (theme::label (9.0f));
    g.setColour (theme::inkSoft);
    switch (s.labels)
    {
        case L010:   for (int i = 0; i <= 5; ++i) at (i / 5.0f, juce::String (i * 2)); break;
        case LCut:   at (0.0f, "-4"); at (0.25f, "-2"); at (0.5f, "0"); at (0.75f, "2"); at (1.0f, "4"); break;
        case LTune:  at (0.0f, "-2"); at (0.25f, "-1"); at (0.5f, "0"); at (0.75f, "1"); at (1.0f, "2"); break;
        case LFine:  for (int v = -7; v <= 7; v += 2) at ((v + 8) / 16.0f, juce::String (v)); break;
        case LEnv1:  at (0.0f, "-5", 40.0f); at (0.5f, "0"); at (1.0f, "+5", 40.0f); break;
        case LTime:
        {
            const char* t[] = { "10ms", "50", "500", "1", "5", "10s" };
            for (int i = 0; i < 6; ++i) at (i / 5.0f, t[i], (i == 0 || i == 5) ? 40.0f : 38.0f);
            break;
        }
        case LRange: { const char* t[] = { "LO", "32'", "16'", "8'", "4'", "2'" }; for (int i = 0; i < 6; ++i) at (i / 5.0f, t[i], 36.0f); break; }
        case LWave12:
        case LWave3:
        {
            g.setColour (theme::ink);
            for (int i = 0; i < 6; ++i)
            {
                int kind = i;
                if (s.labels == LWave3 && i == 1) kind = 6;
                const float a = juce::degreesToRadians (-150.0f + 300.0f * i / 5.0f);
                drawWaveIcon (g, kind, { cx + 36.0f * std::sin (a), cy - 36.0f * std::cos (a) }, 5.5f);
            }
            break;
        }
        case LLfoWave:
        {
            g.setColour (theme::ink);
            for (int i = 0; i < 9; ++i)
            {
                const float a = juce::degreesToRadians (-150.0f + 300.0f * i / 8.0f);
                drawWaveIcon (g, 10 + i, { cx + 37.0f * std::sin (a), cy - 37.0f * std::cos (a) }, 5.0f);
            }
            break;
        }
        case LWhl:   at (0.0f, "LFO", 40.0f); at (0.5f, "50/50", 40.0f); at (1.0f, "XM", 40.0f); break;
        case LAmount: at (0.0f, "DRY", 40.0f); for (int i = 1; i <= 5; ++i) at (i / 5.0f, juce::String (i * 2)); break;
        default: break;
    }
    // XMOD letters
    g.setColour (theme::ink);
    g.setFont (theme::label (11.0f));
    if (s.param == P_XMOD_O2FLT) g.drawText ("A", (int) cx + 36, (int) cy + 26, 14, 14, juce::Justification::centred);
    if (s.param == P_XMOD_O3TO)  g.drawText ("B", (int) cx + 36, (int) cy + 26, 14, 14, juce::Justification::centred);
    if (s.param == P_XMOD_O3PW)  g.drawText ("C", (int) cx + 36, (int) cy + 26, 14, 14, juce::Justification::centred);
}

void PanelComponent::drawSwitchLabels (juce::Graphics& g, const SwitchSpec& s)
{
    const int h = s.n >= 4 ? 50 : (s.n == 3 ? 44 : 36);
    g.setColour (theme::ink);
    g.setFont (theme::label (10.5f));
    g.drawText (s.title, s.x - 30, s.y - h / 2 - 16, 60, 13, juce::Justification::centred);
    if (s.sub) g.drawText (s.sub, s.x - 30, s.y + h / 2 + 3, 60, 13, juce::Justification::centred);
    if (s.pos)
    {
        auto parts = juce::StringArray::fromTokens (juce::CharPointer_UTF8 (s.pos), "|", "");
        g.setFont (theme::label (8.5f));
        for (int i = 0; i < parts.size(); ++i)
        {
            const float t = parts.size() > 1 ? i / (float) (parts.size() - 1) : 0.5f;
            const int y = (int) (s.y - h / 2 + 7 + t * (h - 14));
            if (s.labelsLeft) g.drawText (parts[i], s.x - 44, y - 5, 32, 10, juce::Justification::centredRight);
            else              g.drawText (parts[i], s.x + 12, y - 5, 32, 10, juce::Justification::centredLeft);
        }
    }
}

void PanelComponent::drawSequencerLabels (juce::Graphics& g)
{
    const int mode = proc.mode.load();
    auto lab = [&] (const juce::String& t, int x, int y, bool active, float size = 9.5f) {
        if (t.isEmpty()) return;
        g.setColour (active ? theme::ink : theme::inkSoft.withAlpha (0.55f));
        g.setFont (theme::label (size));
        g.drawText (t, x - 34, y - 6, 68, 12, juce::Justification::centred);
    };
    lab ("VALUE", 72, 382, true, 10.5f);
    g.setColour (theme::orange);
    g.setFont (theme::label (10.0f));
    g.drawText ("WRITE", writeArea, juce::Justification::centred);

    // mode switch legends
    auto legend = [&] (const juce::String& t, int y, bool active) {
        g.setColour (active ? theme::ink : theme::inkSoft.withAlpha (0.55f));
        g.setFont (theme::label (8.5f));
        g.drawText (t, 128, y - 5, 34, 10, juce::Justification::centredRight);
    };
    legend ("PATCH", 403, mode == 0);
    legend ("SEQ", 420, mode == 1);
    legend ("SONG", 437, mode == 2);

    const char* top[] = { "COMP", "PLAY", "TRANSPOSE", "OCT-", "OCT+" };
    const char* mid[] = { "NOTE", "GATE", "GLIDE", "PRM", "PERFORM" };
    const char* bot[] = { "EDIT", "PTN", "PATCH", "INS", "DEL" };
    const int fx[] = { 228, 280, 332, 384, 436 };
    for (int i = 0; i < 5; ++i)
    {
        lab (top[i], fx[i], 384, mode == 0);
        lab (mid[i], fx[i], 458, mode == 1);
        lab (bot[i], fx[i], 476, mode == 2);
    }
    const int sx[] = { 502, 555, 607, 659, 711, 763, 815, 867, 1066, 1118, 1170, 1222, 1274, 1327, 1379, 1431 };
    const char* ptop[] = { "A", "B", "C", "USER", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "", "" };
    const char* pbot[] = { "1/16", "1/8", "1/4", "1/16T", "1/8T", "1/4T", "", "SHUFFLE", "\xe2\x86\x92", "\xe2\x86\x90", "\xe2\x86\x94", "RND", "", "FIRST", "LAST", "TEMPO" };
    for (int i = 0; i < 16; ++i)
    {
        lab (juce::CharPointer_UTF8 (ptop[i]), sx[i], 384, mode == 0);
        lab (juce::String (i + 1), sx[i], 458, mode != 0);
        lab (juce::CharPointer_UTF8 (pbot[i]), sx[i], 476, mode == 1 && seqFunc == 4, 8.5f);
    }
    g.setColour (theme::sectionLine);
    g.drawLine (485.0f, 467.0f, 885.0f, 467.0f, 0.8f);
    g.drawLine (1048.0f, 467.0f, 1450.0f, 467.0f, 0.8f);
    lab ("MANUAL", 1500, 384, true, 10.0f);
    lab (juce::CharPointer_UTF8 ("\xe2\x96\xa0/\xe2\x96\xb6"), 1500, 458, true, 10.0f);
}

void PanelComponent::drawBottomBar (juce::Graphics& g)
{
    g.setColour (theme::ink);
    g.setFont (theme::label (48.0f));
    g.drawText ("SE-02", 34, 512, 220, 64, juce::Justification::centredLeft);
    g.setColour (theme::ink);
    g.fillRect (262, 520, 2, 48);
    g.fillRect (560, 520, 2, 48);
    g.setFont (theme::label (12.0f));
    g.drawText ("3 VCO ANALOG", 280, 526, 260, 16, juce::Justification::left);
    g.drawText ("MONOPHONIC SYNTHESIZER", 280, 546, 260, 16, juce::Justification::left);
    g.drawText ("SOFTWARE EMULATION", 578, 526, 240, 16, juce::Justification::left);
    g.drawText ("DEVELOPED BY BYTE", 578, 546, 240, 16, juce::Justification::left);

    // [byte] badge
    auto badge = juce::Rectangle<float> (770.0f, 518.0f, 110.0f, 54.0f);
    g.setColour (theme::barDark);
    g.fillRoundedRectangle (badge, 6.0f);
    g.setColour (theme::panel);
    g.setFont (theme::mono (26.0f, false));
    g.drawText ("[byte]", badge, juce::Justification::centred);

    // preset display
    auto nd = nameDisplay.toFloat();
    g.setColour (theme::display);
    g.fillRoundedRectangle (nd, 5.0f);
    g.setColour (theme::displayText);
    g.setFont (theme::mono (13.0f));
    static const char* bankNames[] = { "A", "B", "C", "D", "U" };
    const juce::String top = juce::String (bankNames[juce::jlimit (0, 4, proc.currentBank)]) + "-"
                           + juce::String (proc.currentPatchNumber).paddedLeft ('0', 3)
                           + (proc.isEdited() ? "  *EDITED" : "")
                           + (proc.compareActive ? "  COMP" : "");
    g.drawText (top, nd.reduced (10.0f, 6.0f).removeFromTop (16.0f), juce::Justification::centredLeft);
    g.setFont (theme::mono (20.0f));
    g.drawText (proc.patchName, nd.reduced (10.0f, 6.0f).removeFromBottom (26.0f), juce::Justification::centredLeft);
}

void PanelComponent::mouseDown (const juce::MouseEvent& e)
{
    if (writeArea.contains (e.getPosition())) valuePush();   // WRITE (push VALUE), left or right click
}

// ------------------------------------------------------------------ interaction: hold model
void PanelComponent::mouseDownOnKey (int k, const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        // right-click: latch / unlatch the button as "held"
        if ((latched >> k) & 1u) { latched &= ~(1u << k); release (k); }
        else press (k, true);
        return;
    }
    press (k, false);
}

void PanelComponent::mouseUpOnKey (int k, const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if ((latched >> k) & 1u) return;
    heldMouse &= ~(1u << k);
    release (k);
}

void PanelComponent::press (int k, bool latch)
{
    if (held (k)) return;
    used &= ~(1u << k);
    if (latch) latched |= (1u << k);
    else heldMouse |= (1u << k);
    keyDown (k);
    updateLights();
}

void PanelComponent::release (int k)
{
    const bool wasUsed = (used >> k) & 1u;
    heldMouse &= ~(1u << k);
    latched &= ~(1u << k);
    keyUpAlways (k);
    if (! wasUsed) keyTap (k);
    used &= ~(1u << k);
    updateLights();
}

void PanelComponent::releaseAllLatches()
{
    // drop latches without generating taps (EXIT)
    for (int k = 0; k < K_COUNT; ++k)
        if ((latched >> k) & 1u) { markUsed (k); latched &= ~(1u << k); keyUpAlways (k); used &= ~(1u << k); }
}

bool PanelComponent::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey) { exitPressed(); return true; }
    return false;
}

// ------------------------------------------------------------------ helpers
void PanelComponent::showTemp (const juce::String& s, int ms)
{
    tempText = s;
    tempUntil = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
}

juce::String PanelComponent::patchDisplay() const
{
    if (proc.manualMode) return "---";
    return num3 (proc.currentPatchNumber);
}

void PanelComponent::startDigits (int maxDigits, std::function<void (int)> commit)
{
    if (digitEntry.isEmpty() || digitMax != maxDigits) digitEntry.clear();
    digitMax = maxDigits;
    digitCommit = std::move (commit);
}

void PanelComponent::digitPressed (int digit)
{
    digitEntry += juce::String (digit);
    digitTime = juce::Time::getMillisecondCounter();
    showTemp (digitEntry.paddedLeft (' ', 3), 1500);
    if (digitEntry.length() >= digitMax && digitCommit)
    {
        const int v = digitEntry.getIntValue();
        digitEntry.clear();
        digitCommit (v);
    }
}

// A: press once = bank A, press again while A is current = bank D (blinking), again = A
void PanelComponent::bankPressed (int s, std::function<void (int)> setBank, int currentBank)
{
    int bank;
    if (s == 0) bank = (currentBank == SE02Processor::BankA) ? SE02Processor::BankD : SE02Processor::BankA;
    else if (s == 3) bank = SE02Processor::BankUser;
    else bank = s; // B, C
    setBank (bank);
}

void PanelComponent::modeChanged()
{
    const int m = proc.mode.load();
    if (m == lastMode) return;
    proc.setSongRunning (false);
    proc.setSeqRunning (false);
    proc.stopRealtimeRecording();
    state = UiState::None;
    seqFunc = -1; performEdit = -1; playKeys = false; songEditing = false; setupParam = 0;
    latched = heldMouse = used = 0;
    digitEntry.clear();
    lastMode = m;
    showTemp (m == 0 ? "PAt" : (m == 1 ? "SEq" : "SnG"));
}

// ------------------------------------------------------------------ setup pages
static const int kPatchSetupParams[] = { P_COM_BENDRANGE, P_COM_MOD_SENS, P_COM_AFT_SENS1, P_COM_AFT_SENS2,
                                         P_COM_DYNAMICS, P_COM_VOLUME, P_COM_PWM_RATE, P_COM_PWM_DEPTH };

juce::String PanelComponent::setupValueText() const
{
    if (setupParam == 9) return "CLr";
    if (state == UiState::PatchSetup)
    {
        if (setupParam >= 1 && setupParam <= 8) return num3 (proc.getRaw (kPatchSetupParams[setupParam - 1]));
        if (setupParam == 15 || setupParam == 16) return "n-A";
        return "SEt";
    }
    if (state == UiState::SeqSetup)
    {
        const auto& pt = proc.seq.pattern;
        static const char* dest[] = { "Int", "Ext", "bot" };
        static const char* kt[] = { "OFF", " On", "trn" };
        if (setupParam == 1) return dest[juce::jlimit (0, 2, pt.dest)];
        if (setupParam == 2) return pt.sync == 0 ? "Int" : "nid";
        if (setupParam == 3) return kt[juce::jlimit (0, 2, pt.keyTrigger)];
        return "SEt";
    }
    if (state == UiState::SongSetup)
    {
        const auto& s = proc.songEdit;
        static const char* dest[] = { "Int", "Ext", "bot" };
        static const char* kt[] = { "OFF", " On", "trn" };
        if (setupParam == 1) return dest[juce::jlimit (0, 2, s.dest)];
        if (setupParam == 2) return s.sync == 0 ? "Int" : "nid";
        if (setupParam == 3) return num3 (s.tempo);
        if (setupParam == 4) return kt[juce::jlimit (0, 2, s.keyTrigger)];
        if (setupParam == 5) return s.loop ? " On" : "OFF";
        return "SEt";
    }
    return "---";
}

void PanelComponent::setupEdit (int d)
{
    if (state == UiState::PatchSetup && setupParam >= 1 && setupParam <= 8)
    {
        const int id = kPatchSetupParams[setupParam - 1];
        proc.setRaw (id, proc.getRaw (id) + d);
    }
    else if (state == UiState::SeqSetup)
    {
        const juce::SpinLock::ScopedLockType l (proc.seqLock);
        auto& pt = proc.seq.pattern;
        if (setupParam == 1) pt.dest = juce::jlimit (0, 2, pt.dest + d);
        if (setupParam == 2) pt.sync = juce::jlimit (0, 1, pt.sync + d);
        if (setupParam == 3) pt.keyTrigger = juce::jlimit (0, 2, pt.keyTrigger + d);
    }
    else if (state == UiState::SongSetup)
    {
        const juce::SpinLock::ScopedLockType l (proc.seqLock);
        auto& s = proc.songEdit;
        if (setupParam == 1) s.dest = juce::jlimit (0, 2, s.dest + d);
        if (setupParam == 2) s.sync = juce::jlimit (0, 1, s.sync + d);
        if (setupParam == 3) s.tempo = juce::jlimit (40, 400, s.tempo + d);
        if (setupParam == 4) s.keyTrigger = juce::jlimit (0, 2, s.keyTrigger + d);
        if (setupParam == 5) s.loop = d > 0;
    }
    showTemp (setupValueText());
}

void PanelComponent::beginWrite (WriteKind kind)
{
    writeKind = kind;
    if (kind == WritePatch)
        writeDest = proc.currentBank == SE02Processor::BankUser ? proc.currentPatchNumber
                                                                : proc.bankList (SE02Processor::BankUser).size() + 1;
    else if (kind == WritePattern) writeDest = proc.currentPattern + 1;
    else writeDest = proc.currentSong + 1;
    state = UiState::WriteSelect;
    digitEntry.clear();
    const int maxDest = kind == WritePattern ? 128 : (kind == WriteSong ? 16 : 128);
    startDigits (3, [this, maxDest] (int v) { writeDest = juce::jlimit (1, maxDest, v); });
}

void PanelComponent::performClear()
{
    if (confirmFrom == UiState::PatchSetup) { proc.initPatch(); }
    else if (confirmFrom == UiState::SeqSetup) { proc.clearPattern(); }
    else if (confirmFrom == UiState::SongSetup) { proc.clearSong(); songCursor = 0; }
    showTemp ("Fin");
    state = UiState::None;
    setupParam = 0;
}

void PanelComponent::exitPressed()
{
    releaseAllLatches();
    digitEntry.clear();
    if (state == UiState::StepNote) seqFunc = 0;
    if (state != UiState::None) showTemp ("ESC", 600);
    state = UiState::None;
    setupParam = 0;
    updateLights();
}

// ------------------------------------------------------------------ dispatch: key down
void PanelComponent::keyDown (int k)
{
    const int mode = proc.mode.load();
    const bool isStep = k >= K_STEP0 && k < K_STEP0 + 16;
    const int s = k - K_STEP0;

    // ---------------- common: write destination selection
    if (state == UiState::WriteSelect)
    {
        markUsed (k);
        if (isStep)
        {
            if (writeKind == WriteSong) writeDest = s + 1;            // songs: [1]-[16]
            else if (s >= 4 && s <= 13) digitPressed (s - 4);         // numeric keys
        }
        return;
    }
    if (state == UiState::WriteConfirm || state == UiState::ClearConfirm || state == UiState::TuneArm)
    {
        markUsed (k);
        return;
    }

    // ================= PATCH mode
    if (mode == SE02Processor::ModePatch)
    {
        if (k == K_F0 && held (K_F1)) { state = state == UiState::PatchSetup ? UiState::None : UiState::PatchSetup; setupParam = 0; markUsed (K_F0); markUsed (K_F1); return; }
        if (k == K_F1 && held (K_F0)) { state = state == UiState::PatchSetup ? UiState::None : UiState::PatchSetup; setupParam = 0; markUsed (K_F0); markUsed (K_F1); return; }
        if (k == K_F3 || k == K_F4)
        {
            const int d = k == K_F3 ? -1 : 1;
            const int other = k == K_F3 ? K_F4 : K_F3;
            markUsed (k);
            if (held (K_F2))
            {
                markUsed (K_F2);
                if (held (other)) { markUsed (other); proc.setRaw (P_COM_TRNS, 0); }
                else proc.setRaw (P_COM_TRNS, proc.getRaw (P_COM_TRNS) + d);
                showTemp (num3 (proc.getRaw (P_COM_TRNS)));
            }
            else if (held (other)) { markUsed (other); proc.setRaw (P_COM_OCT, 0); showTemp ("  0"); }
            else { proc.setRaw (P_COM_OCT, proc.getRaw (P_COM_OCT) + d); showTemp (num3 (proc.getRaw (P_COM_OCT))); }
            return;
        }
        if (k == K_MANUAL) { markUsed (k); proc.manualMode = ! proc.manualMode; return; }
        if (isStep)
        {
            markUsed (k);
            if (state == UiState::PatchSetup)
            {
                setupParam = s + 1;
                if (setupParam > 9 && setupParam < 15) setupParam = 0;
                showTemp (setupValueText());
                return;
            }
            if (playKeys && s >= 4)
            {
                stepNote[(size_t) s] = 48 + (s - 4) + 12 * proc.getRaw (P_COM_OCT)
                                       + (proc.getRaw (P_COM_TRNS_SW) ? proc.getRaw (P_COM_TRNS) : 0);
                proc.panelNoteOn (stepNote[(size_t) s]);
                return;
            }
            if (s < 4)
            {
                bankPressed (s, [this] (int bank) {
                    digitEntry.clear();
                    const int n = proc.bankList (bank).size();
                    if (n > 0 && proc.selectPatch (bank, juce::jlimit (1, n, proc.currentPatchNumber)))
                        showTemp (patchDisplay());
                    else { proc.currentBank = bank; showTemp ("---"); }
                }, proc.currentBank);
                return;
            }
            if (s <= 13)
            {
                startDigits (3, [this] (int v) { if (! proc.selectPatch (proc.currentBank, v)) showTemp ("---"); });
                digitPressed (s - 4);
            }
        }
        return;
    }

    // ================= SEQ mode
    if (mode == SE02Processor::ModeSeq)
    {
        if (k == K_F0 && held (K_F4)) // PERFORM + NOTE = STEP NOTE
        {
            markUsed (K_F0); markUsed (K_F4);
            state = UiState::StepNote; seqFunc = 0; stepCursor = 0;
            int dummy; while (proc.popPlayedNote (dummy)) {}
            showTemp ("S 1");
            return;
        }
        if ((k == K_F0 && held (K_F1)) || (k == K_F1 && held (K_F0))) // NOTE + GATE = SEQ SETUP
        {
            markUsed (K_F0); markUsed (K_F1);
            state = state == UiState::SeqSetup ? UiState::None : UiState::SeqSetup;
            setupParam = 0;
            return;
        }
        if (k == K_MANUAL)
        {
            markUsed (k);
            if (held (K_F4)) { markUsed (K_F4); proc.startRealtimeRecording(); showTemp ("rEc"); return; }  // PERFORM + START
            if (proc.rtRecording.load()) { proc.stopRealtimeRecording(); showTemp ("StP"); return; }
            proc.setSeqRunning (! proc.isSeqRunning());
            return;
        }
        if (! isStep) return;

        if (state == UiState::SeqSetup)
        {
            markUsed (k);
            setupParam = (s <= 2 || s == 8) ? s + 1 : 0;
            showTemp (setupValueText());
            return;
        }
        if (seqFunc < 0 && state != UiState::StepNote && ! proc.rtRecording.load())
        {
            markUsed (k);
            if (s >= 4 && s <= 13)
            {
                startDigits (3, [this] (int v) { proc.selectPattern (juce::jlimit (1, 128, v) - 1); });
                digitPressed (s - 4);
            }
            return;
        }
        const juce::SpinLock::ScopedLockType l (proc.seqLock);
        auto& pt = proc.seq.pattern;
        auto& st = pt.steps[(size_t) s];
        if (state == UiState::StepNote) { markUsed (k); st.on = false; stepCursor = s; showTemp ("S" + juce::String (s + 1).paddedLeft (' ', 2)); return; }
        if (proc.rtRecording.load()) { markUsed (k); st.on = false; st.prm = -1; showTemp ("dEL"); return; }
        switch (seqFunc)
        {
            case 0: case 1: break;                 // tap toggles, hold + VALUE edits
            case 2: markUsed (k); st.glide = ! st.glide; break;
            case 3:
                if (held (K_F3)) { markUsed (k); markUsed (K_F3); st.prm = -1; showTemp ("OFF"); }
                break;                             // hold step + move knob records
            case 4:
                markUsed (k);
                if (s <= 5) { pt.scale = s; performEdit = -1; showTemp ("SCL"); }
                else if (s == 7) { performEdit = 8; showTemp (num3 (pt.shuffle)); }
                else if (s >= 8 && s <= 11) { pt.direction = s - 8; performEdit = -1; showTemp ("dir"); }
                else if (s == 13) { performEdit = 14; showTemp (num3 (pt.first)); }
                else if (s == 14) { performEdit = 15; showTemp (num3 (pt.last)); }
                else if (s == 15) { performEdit = 16; showTemp (num3 (pt.tempo)); }
                break;
            default: break;
        }
        return;
    }

    // ================= SONG mode
    if ((k == K_F0 && held (K_F1)) || (k == K_F1 && held (K_F0))) // EDIT + PTN = SONG SETUP
    {
        markUsed (K_F0); markUsed (K_F1);
        state = state == UiState::SongSetup ? UiState::None : UiState::SongSetup;
        setupParam = 0;
        return;
    }
    if (k == K_MANUAL)
    {
        markUsed (k);
        if (songEditing && songSub == SubPatch)
        {
            const juce::SpinLock::ScopedLockType l (proc.seqLock);
            if (songCursor < (int) proc.songEdit.parts.size()) proc.songEdit.parts[(size_t) songCursor].manual = true;
            showTemp ("---");
            return;
        }
        proc.setSongRunning (! proc.isSongRunning());
        return;
    }
    if (! isStep) return;
    markUsed (k);
    if (state == UiState::SongSetup)
    {
        setupParam = (s <= 4 || s == 8) ? s + 1 : 0;
        showTemp (setupValueText());
        return;
    }
    if (! songEditing) { proc.selectSong (s); showTemp (num3 (s + 1)); return; }

    auto partRef = [this] () -> SongPart* {
        auto& parts = proc.songEdit.parts;
        if (songCursor < 0 || songCursor >= (int) parts.size()) return nullptr;
        return &parts[(size_t) songCursor];
    };
    if (songSub == SubPatch && s < 4)
    {
        int curBank = 0;
        { const juce::SpinLock::ScopedLockType l (proc.seqLock); if (auto* p = partRef()) curBank = p->bank; }
        bankPressed (s, [this, partRef] (int bank) {
            const juce::SpinLock::ScopedLockType l (proc.seqLock);
            if (auto* p = partRef()) { p->bank = bank; p->manual = false; }
        }, curBank);
        static const char* bn[] = { "A", "b", "C", "d", "U" };
        int nb = 0;
        { const juce::SpinLock::ScopedLockType l (proc.seqLock); if (auto* p = partRef()) nb = p->bank; }
        showTemp (juce::String (bn[juce::jlimit (0, 4, nb)]) + "--");
        return;
    }
    if (s >= 4 && s <= 13)
    {
        startDigits (3, [this, partRef] (int v) {
            const juce::SpinLock::ScopedLockType l (proc.seqLock);
            if (auto* p = partRef())
            {
                if (songSub == SubPattern) p->pattern = juce::jlimit (1, 128, v);
                else if (songSub == SubRepeat) p->repeats = juce::jlimit (1, 100, v);
                else { p->patch = juce::jmax (1, v); p->manual = false; }
            }
        });
        digitPressed (s - 4);
    }
}

// ------------------------------------------------------------------ dispatch: release without combination
void PanelComponent::keyUpAlways (int k)
{
    if (k >= K_STEP0 && k < K_STEP0 + 16)
    {
        const int s = k - K_STEP0;
        if (stepNote[(size_t) s] > 0) { proc.panelNoteOff (stepNote[(size_t) s]); stepNote[(size_t) s] = 0; }
    }
}

void PanelComponent::keyTap (int k)
{
    const int mode = proc.mode.load();
    const bool isStep = k >= K_STEP0 && k < K_STEP0 + 16;
    const int s = k - K_STEP0;
    if (state == UiState::WriteSelect || state == UiState::WriteConfirm || state == UiState::ClearConfirm) return;

    if (mode == SE02Processor::ModePatch)
    {
        if (state == UiState::PatchSetup) return;
        if (k == K_F0) { proc.toggleCompare(); showTemp (proc.compareActive ? "CnP" : "Edt"); }
        if (k == K_F1) playKeys = ! playKeys;
        if (k == K_F2) { proc.setRaw (P_COM_TRNS_SW, proc.getRaw (P_COM_TRNS_SW) ? 0 : 1); showTemp (proc.getRaw (P_COM_TRNS_SW) ? " On" : "OFF"); }
        return;
    }
    if (mode == SE02Processor::ModeSeq)
    {
        if (state == UiState::SeqSetup) return;
        if (k <= K_F4)
        {
            if (state == UiState::StepNote) { state = UiState::None; showTemp ("End"); return; }
            seqFunc = (seqFunc == k) ? -1 : k;
            performEdit = -1;
            const char* t[] = { "not", "GAt", "GLd", "Prn", "PEr" };
            if (seqFunc >= 0) showTemp (t[seqFunc], 700);
            return;
        }
        if (isStep && (seqFunc == 0 || seqFunc == 1))
        {
            const juce::SpinLock::ScopedLockType l (proc.seqLock);
            auto& st = proc.seq.pattern.steps[(size_t) s];
            st.on = ! st.on;
        }
        return;
    }
    // SONG
    if (state == UiState::SongSetup) return;
    const juce::SpinLock::ScopedLockType l (proc.seqLock);
    auto& parts = proc.songEdit.parts;
    if (k == K_F0)
    {
        songEditing = ! songEditing;
        songSub = SubPattern;
        songCursor = 0;
        if (songEditing && parts.empty()) parts.push_back (SongPart {});
        return;
    }
    if (! songEditing) return;
    if (k == K_F1) songSub = songSub == SubRepeat ? SubPattern : SubRepeat;
    if (k == K_F2) songSub = SubPatch;
    if (k == K_F3 && parts.size() < 16)
    {
        parts.insert (parts.begin() + juce::jlimit (0, (int) parts.size(), songCursor), SongPart {});
        showTemp ("InS");
    }
    if (k == K_F4 && ! parts.empty())
    {
        parts.erase (parts.begin() + juce::jlimit (0, (int) parts.size() - 1, songCursor));
        songCursor = juce::jlimit (0, juce::jmax (0, (int) parts.size() - 1), songCursor);
        if (parts.empty()) parts.push_back (SongPart {});
        showTemp ("dEL");
    }
}

// ------------------------------------------------------------------ VALUE knob
void PanelComponent::valueStep (int d)
{
    const int mode = proc.mode.load();
    if (state == UiState::WriteSelect)
    {
        const int maxDest = writeKind == WriteSong ? 16 : 128;
        writeDest = juce::jlimit (1, maxDest, writeDest + d);
        return;
    }
    if (state == UiState::PatchSetup || state == UiState::SeqSetup || state == UiState::SongSetup)
    {
        if (setupParam > 0 && setupParam != 9) setupEdit (d);
        return;
    }
    if (state == UiState::ClearConfirm || state == UiState::WriteConfirm || state == UiState::TuneArm) return;

    if (mode == SE02Processor::ModePatch)
    {
        if (held (K_F2)) // TRANSPOSE + VALUE
        {
            markUsed (K_F2);
            proc.setRaw (P_COM_TRNS, proc.getRaw (P_COM_TRNS) + d);
            showTemp (num3 (proc.getRaw (P_COM_TRNS)));
            return;
        }
        const int n = proc.bankList (proc.currentBank).size();
        if (n == 0) { showTemp ("---"); return; }
        proc.selectPatch (proc.currentBank, juce::jlimit (1, n, proc.currentPatchNumber + d));
        showTemp (patchDisplay());
        return;
    }

    if (mode == SE02Processor::ModeSeq)
    {
        if (state == UiState::StepNote) { stepCursor = juce::jlimit (0, 15, stepCursor + d); showTemp ("S" + juce::String (stepCursor + 1).paddedLeft (' ', 2)); return; }
        if (proc.rtRecording.load())
        {
            const int lv = juce::jlimit (0, 5, proc.metronomeLevel.load() + d);
            proc.metronomeLevel = lv;
            { const juce::SpinLock::ScopedLockType l (proc.seqLock); proc.seq.metronome = lv; }
            showTemp (lv == 0 ? "OFF" : "n-" + juce::String (lv));
            return;
        }
        const juce::SpinLock::ScopedLockType l (proc.seqLock);
        auto& pt = proc.seq.pattern;
        const uint32_t hs = heldSteps();
        if (seqFunc == 4)
        {
            if (performEdit == 8)  { pt.shuffle = juce::jlimit (-50, 50, pt.shuffle + d); showTemp (num3 (pt.shuffle)); }
            if (performEdit == 14) { pt.first = juce::jlimit (1, 16, pt.first + d); showTemp (num3 (pt.first)); }
            if (performEdit == 15) { pt.last = juce::jlimit (1, 16, pt.last + d); showTemp (num3 (pt.last)); }
            if (performEdit == 16) { pt.tempo = juce::jlimit (40, 300, pt.tempo + d); showTemp (num3 (pt.tempo)); }
            return;
        }
        if (seqFunc == 3 && hs == 0 && held (K_F3)) // PRM + VALUE: erase all
        {
            markUsed (K_F3);
            for (auto& st : pt.steps) st.prm = -1;
            pt.prmParam = -1;
            showTemp ("OFF");
            return;
        }
        if ((seqFunc == 0 || seqFunc == 1) && hs == 0 && held (seqFunc == 0 ? K_F0 : K_F1))
        {
            // NOTE/GATE held + VALUE: apply to every lit step
            markUsed (seqFunc == 0 ? K_F0 : K_F1);
            int ref = -1;
            for (auto& st : pt.steps)
                if (st.on)
                {
                    if (seqFunc == 0) { if (ref < 0) ref = juce::jlimit (0, 127, st.note + d); st.note = ref; }
                    else { if (ref < 0) ref = juce::jlimit (10, 101, st.gate + d); st.gate = ref; }
                }
            if (ref >= 0) showTemp (seqFunc == 1 && ref > 100 ? "tIE" : num3 (ref));
            return;
        }
        if (hs != 0 && seqFunc >= 0 && seqFunc <= 3)
        {
            for (int i = 0; i < 16; ++i)
            {
                if (! ((hs >> i) & 1u)) continue;
                markUsed (stepKey (i));
                auto& st = pt.steps[(size_t) i];
                if (seqFunc == 0) { st.note = juce::jlimit (0, 127, st.note + d); st.on = true; showTemp (num3 (st.note)); }
                if (seqFunc == 1) { st.gate = juce::jlimit (10, 101, st.gate + d); showTemp (st.gate > 100 ? "tIE" : num3 (st.gate)); }
                if (seqFunc == 3 && pt.prmParam >= 0)
                {
                    const auto& def = paramDef (pt.prmParam);
                    st.prm = juce::jlimit (def.minV, def.maxV, (st.prm < 0 ? proc.getRaw (pt.prmParam) : st.prm) + d);
                    showTemp (num3 (st.prm));
                }
            }
            return;
        }
        if (seqFunc < 0)
        {
            const int target = juce::jlimit (0, 127, (proc.queuedPattern.load() >= 0 ? proc.queuedPattern.load() : proc.currentPattern) + d);
            juce::SpinLock::ScopedUnlockType ul (proc.seqLock);
            proc.selectPattern (target);
            showTemp (num3 (target + 1));
        }
        return;
    }

    // SONG
    if (songEditing)
    {
        const int n = (int) proc.songEdit.parts.size();
        songCursor = juce::jlimit (0, juce::jmax (0, n - 1), songCursor + d);
        showTemp ("P" + juce::String (songCursor + 1).paddedLeft (' ', 2));
        return;
    }
    proc.selectSong (juce::jlimit (0, 15, proc.currentSong + d));
    showTemp (num3 (proc.currentSong + 1));
}

void PanelComponent::valuePush()
{
    const int mode = proc.mode.load();
    switch (state)
    {
        case UiState::TuneArm:
            proc.pitchCalibration();
            showTemp ("Fin");
            state = UiState::None;
            return;
        case UiState::WriteSelect:
            state = UiState::WriteConfirm;
            return;
        case UiState::WriteConfirm:
            if (writeKind == WritePatch)
            {
                if (proc.writeUserSlot (writeDest, proc.patchName)) showTemp ("Fin");
                else showTemp ("Err");
            }
            else if (writeKind == WritePattern) { proc.writePattern (writeDest - 1); showTemp ("Fin"); }
            else { proc.writeSong (writeDest - 1); showTemp ("Fin"); }
            state = UiState::None;
            return;
        case UiState::ClearConfirm:
            performClear();
            return;
        case UiState::PatchSetup:
        case UiState::SeqSetup:
        case UiState::SongSetup:
            if (setupParam == 9) { confirmFrom = state; state = UiState::ClearConfirm; }
            return;
        default: break;
    }
    if (mode == SE02Processor::ModePatch && held (K_F2)) // TRANSPOSE + VALUE push = PITCH CALIBRATION
    {
        markUsed (K_F2);
        state = UiState::TuneArm;
        return;
    }
    if (state == UiState::StepNote) return;
    beginWrite (mode == SE02Processor::ModePatch ? WritePatch : (mode == SE02Processor::ModeSeq ? WritePattern : WriteSong));
}

void PanelComponent::paramTouched (int param)
{
    const int v = proc.getRaw (param);
    if (state == UiState::None) showTemp (num3 (v));
    if (! storedInPrm (param)) return;
    if (proc.mode.load() != SE02Processor::ModeSeq) return;

    // realtime recording: knob/switch moves are recorded at the current step
    if (proc.rtRecording.load()) { proc.recordParamAtCurrentStep (param, v); return; }

    // PRM: hold step(s) + operate a knob or switch
    const uint32_t hs = heldSteps();
    if (seqFunc == 3 && hs != 0)
    {
        const juce::SpinLock::ScopedLockType l (proc.seqLock);
        auto& pt = proc.seq.pattern;
        if (pt.prmParam != param)
        {
            for (auto& st : pt.steps) st.prm = -1;   // only one parameter per pattern
            pt.prmParam = param;
        }
        for (int i = 0; i < 16; ++i)
            if ((hs >> i) & 1u) { pt.steps[(size_t) i].prm = v; markUsed (stepKey (i)); }
    }
}

// ------------------------------------------------------------------ dialogs (bottom bar)
void PanelComponent::writePatchDialog()
{
    auto* w = new juce::AlertWindow ("WRITE PATCH", "Name the patch and choose the USER slot", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.patchName, "Name (16 chars)");
    const int defSlot = proc.currentBank == SE02Processor::BankUser ? proc.currentPatchNumber : proc.bankList (SE02Processor::BankUser).size() + 1;
    w->addTextEditor ("slot", juce::String (defSlot), "USER slot");
    w->addButton ("WRITE", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("SAVE AS FILE...", 2);
    w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r) {
        const auto name = w->getTextEditorContents ("name").substring (0, 16).trim();
        const int slot = w->getTextEditorContents ("slot").getIntValue();
        if (r == 1 && name.isNotEmpty())
            showTemp (proc.writeUserSlot (slot, name) ? "Fin" : "Err");
        else if (r == 2)
        {
            chooser = std::make_unique<juce::FileChooser> ("Save PRM", proc.userFolder (SE02Processor::BankUser).getChildFile (name + ".PRM"), "*.PRM");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this, name] (const juce::FileChooser& fc) {
                                      auto f = fc.getResult();
                                      if (f != juce::File()) proc.savePrmFile (f.withFileExtension ("PRM"), name.isNotEmpty() ? name : f.getFileNameWithoutExtension());
                                  });
        }
    }), true);
}

void PanelComponent::loadPatchDialog()
{
    chooser = std::make_unique<juce::FileChooser> ("Load SE-02 patch (.PRM)", proc.userFolder (SE02Processor::BankUser), "*.PRM;*.prm;*.txt");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc) {
                              auto f = fc.getResult();
                              if (f.existsAsFile()) showTemp (proc.loadPrmFile (f) ? "Ld " : "Err");
                          });
}

// ------------------------------------------------------------------ lights & display
void PanelComponent::updateLights()
{
    const int mode = proc.mode.load();
    modeSwitch->setIndex (2 - mode);
    for (auto& b : funcButtons) { b.lit = false; b.blink = 0; }
    for (auto& s : steps) { s.lit = false; s.cursor = false; s.playing = false; s.blink = false; s.dim = false; s.base = theme::padBlue; }
    manual.lit = false; manual.blink = 0;
    for (int i = 0; i < 5; ++i) funcButtons[(size_t) i].held = held (i);
    for (int i = 0; i < 16; ++i) steps[(size_t) i].held = held (stepKey (i));
    manual.held = held (K_MANUAL);

    const bool inSetup = state == UiState::PatchSetup || state == UiState::SeqSetup || state == UiState::SongSetup;
    if (inSetup || state == UiState::ClearConfirm)
    {
        funcButtons[0].lit = funcButtons[1].lit = true;
        if (setupParam >= 1) steps[(size_t) (setupParam - 1)].lit = true;
        if (setupParam == 9 || state == UiState::ClearConfirm) steps[8].blink = true;
        return;
    }
    if (state == UiState::WriteSelect || state == UiState::WriteConfirm)
    {
        if (writeKind == WriteSong) { steps[(size_t) juce::jlimit (0, 15, writeDest - 1)].lit = true; steps[(size_t) juce::jlimit (0, 15, writeDest - 1)].blink = true; }
        return;
    }

    if (mode == SE02Processor::ModePatch)
    {
        funcButtons[0].lit = proc.compareActive;
        funcButtons[1].lit = playKeys;
        funcButtons[2].lit = proc.getRaw (P_COM_TRNS_SW) == 1;
        const int oc = proc.getRaw (P_COM_OCT);
        funcButtons[3].lit = oc < 0; funcButtons[3].blink = oc <= -3 ? 2 : (oc == -2 ? 1 : 0);
        funcButtons[4].lit = oc > 0; funcButtons[4].blink = oc >= 3 ? 2 : (oc == 2 ? 1 : 0);
        for (int i = 0; i < 4; ++i) steps[(size_t) i].base = theme::padRose;
        const int b = proc.currentBank;
        if (b == SE02Processor::BankD) { steps[0].lit = true; steps[0].blink = true; }
        else steps[(size_t) (b == SE02Processor::BankUser ? 3 : b)].lit = true;
        if (playKeys)
        {
            static const bool black[12] = { false, true, false, true, false, false, true, false, true, false, true, false };
            for (int i = 4; i < 16; ++i) { steps[(size_t) i].base = black[i - 4] ? theme::padOlive.darker (0.3f) : theme::padOlive; steps[(size_t) i].lit = stepNote[(size_t) i] > 0; }
        }
        manual.lit = proc.manualMode;
        return;
    }

    if (mode == SE02Processor::ModeSeq)
    {
        if (seqFunc >= 0) funcButtons[(size_t) seqFunc].lit = true;
        if (state == UiState::StepNote) { funcButtons[0].lit = true; funcButtons[0].blink = 1; }
        if (proc.rtRecording.load()) { funcButtons[4].lit = true; funcButtons[4].blink = 1; }
        const juce::SpinLock::ScopedLockType l (proc.seqLock);
        const auto& pt = proc.seq.pattern;
        for (int i = 0; i < 16; ++i)
        {
            const auto& st = pt.steps[(size_t) i];
            auto& b = steps[(size_t) i];
            switch (seqFunc)
            {
                case 2: b.lit = st.glide; break;
                case 3: b.lit = st.prm >= 0; break;
                case 4:
                    b.lit = (i <= 5 && pt.scale == i) || (i >= 8 && i <= 11 && pt.direction == i - 8);
                    b.cursor = (performEdit == 8 && i == 7) || (performEdit == i + 1 && i >= 13);
                    b.base = (i <= 5) ? theme::padRose : ((i >= 8 && i <= 11) ? theme::padOlive : theme::padBlue);
                    break;
                default: b.lit = st.on; break;
            }
            if (seqFunc != 4 && (i + 1 < pt.first || i + 1 > pt.last)) b.dim = true;
        }
        if (state == UiState::StepNote) { steps[(size_t) stepCursor].cursor = true; steps[(size_t) stepCursor].blink = true; steps[(size_t) stepCursor].lit = true; }
        if (proc.isSeqRunning())
        {
            const int s = proc.seqStep();
            if (s >= 0 && s < 16) steps[(size_t) s].playing = true;
            manual.lit = true;
        }
        return;
    }

    // SONG
    {
        const juce::SpinLock::ScopedLockType l (proc.seqLock);
        if (songEditing)
        {
            funcButtons[0].lit = true;
            funcButtons[1].lit = songSub != SubPatch;
            funcButtons[1].blink = songSub == SubRepeat ? 1 : 0;
            funcButtons[2].lit = songSub == SubPatch;
            const int n = (int) proc.songEdit.parts.size();
            for (int i = 0; i < 16; ++i) { steps[(size_t) i].dim = i >= n; }
            if (songCursor < 16) steps[(size_t) songCursor].cursor = true;
            if (songSub == SubPatch)
            {
                for (int i = 0; i < 4; ++i) steps[(size_t) i].base = theme::padRose;
                if (songCursor < n)
                {
                    const int b = proc.songEdit.parts[(size_t) songCursor].bank;
                    if (b == SE02Processor::BankD) { steps[0].lit = true; steps[0].blink = true; }
                    else steps[(size_t) (b == SE02Processor::BankUser ? 3 : b)].lit = true;
                }
            }
        }
        else
            steps[(size_t) juce::jlimit (0, 15, proc.currentSong)].lit = true;
        if (proc.isSongRunning())
        {
            manual.lit = true;
            const int s = proc.seqStep();
            if (! songEditing && s >= 0 && s < 16) steps[(size_t) s].playing = true;
        }
    }
}

juce::String PanelComponent::computeDisplay (bool& dot, bool& blink)
{
    const auto now = juce::Time::getMillisecondCounter();
    dot = false; blink = false;
    if (now < tempUntil) return tempText;
    const int mode = proc.mode.load();
    switch (state)
    {
        case UiState::WriteSelect:  blink = true; return num3 (writeDest);
        case UiState::WriteConfirm: blink = true; return "Sur";
        case UiState::ClearConfirm: blink = true; return "Sur";
        case UiState::TuneArm:      blink = true; return "tUn";
        case UiState::PatchSetup:
        case UiState::SeqSetup:
        case UiState::SongSetup:    return setupParam == 0 ? "SEt" : setupValueText();
        case UiState::StepNote:
        {
            const juce::SpinLock::ScopedLockType l (proc.seqLock);
            return num3 (proc.seq.pattern.steps[(size_t) stepCursor].note);
        }
        default: break;
    }
    if (mode == SE02Processor::ModePatch)
    {
        dot = proc.isEdited();
        blink = dot;
        return patchDisplay();
    }
    if (mode == SE02Processor::ModeSeq)
    {
        if (proc.rtRecording.load()) return "rEc";
        const int q = proc.queuedPattern.load();
        if (q >= 0) { blink = true; return num3 (q + 1); }
        return num3 (proc.currentPattern + 1);
    }
    // SONG
    const juce::SpinLock::ScopedLockType l (proc.seqLock);
    if (songEditing)
    {
        const auto& parts = proc.songEdit.parts;
        if (songCursor >= (int) parts.size()) return "---";
        const auto& p = parts[(size_t) songCursor];
        if (songSub == SubPattern) return num3 (p.pattern);
        if (songSub == SubRepeat) return num3 (p.repeats);
        if (p.manual) return "---";
        static const char* bn[] = { "A", "b", "C", "d", "U" };
        return juce::String (bn[juce::jlimit (0, 4, p.bank)]) + juce::String (p.patch).paddedLeft (' ', 2).substring (0, 2);
    }
    if (proc.isSongRunning()) return "P" + juce::String (proc.songPart.load() + 1).paddedLeft (' ', 2);
    return num3 (proc.currentSong + 1);
}

void PanelComponent::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();
#if SE02_DEV_SNAPSHOT
    static int frames = 0;
    ++frames;
    if (frames == 8 && juce::SystemStats::getEnvironmentVariable ("SE02_SNAPSHOT_PRESETS", {}).isNotEmpty() && onTogglePresets) onTogglePresets();
    if (frames == 20)
    {
        auto path = juce::SystemStats::getEnvironmentVariable ("SE02_SNAPSHOT", {});
        if (path.isNotEmpty())
        {
            if (juce::SystemStats::getEnvironmentVariable ("SE02_SNAPSHOT_SEQ", {}).isNotEmpty())
            {
                proc.mode = SE02Processor::ModeSeq; modeChanged(); seqFunc = 0; press (stepKey (2), true);
            }
            if (juce::SystemStats::getEnvironmentVariable ("SE02_SNAPSHOT_SETUP", {}).isNotEmpty()) setup->setVisible (true);
            updateLights();
            juce::Component* target = this;
            if (juce::SystemStats::getEnvironmentVariable ("SE02_SNAPSHOT_PRESETS", {}).isNotEmpty() && getParentComponent() != nullptr)
                target = getParentComponent();
            auto img = target->createComponentSnapshot (target->getLocalBounds(), true, 1.0f);
            juce::File f (path);
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
            os.flush();
            std::exit (0);
        }
    }
#endif
#if SE02_DEV_SNAPSHOT
    if (juce::SystemStats::getEnvironmentVariable ("SE02_SELFTEST", {}).isNotEmpty() && frames == 5)
    {
        int fails = 0;
        auto check = [&] (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++fails; };
        auto tap = [&] (int k) { press (k, false); release (k); };
        auto latch = [&] (int k) { press (k, true); };
        auto unlatch = [&] (int k) { release (k); };
        auto st = [&] (int i) { return stepKey (i); };
        auto setMode = [&] (int m) { proc.mode = m; modeChanged(); };

        {
            juce::Array<juce::File> fl;
            auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory);
            for (int i = 128; i >= 1; --i) fl.add (dir.getChildFile ("SE02_PATCH" + juce::String (i) + ".PRM"));
            fl.add (dir.getChildFile ("My Bass.PRM"));
            SE02Processor::sortPatchFiles (fl);
            check (fl[18].getFileName() == "SE02_PATCH19.PRM" && fl[39].getFileName() == "SE02_PATCH40.PRM"
                   && fl[127].getFileName() == "SE02_PATCH128.PRM" && fl[128].getFileName() == "My Bass.PRM",
                   "hardware backup files sort by patch number (slot 19 = PATCH19, 40 = PATCH40)");
            check (SE02Processor::hardwareSlot (dir.getChildFile ("SE02_PATCH019.PRM")) == 19, "slot parsed from file name");
        }
        setMode (0);
        proc.setRaw (P_COM_OCT, 0); proc.setRaw (P_COM_TRNS, 0); proc.setRaw (P_COM_TRNS_SW, 0);
        tap (K_F4); check (proc.getRaw (P_COM_OCT) == 1, "OCT+ tap -> +1");
        tap (K_F4); tap (K_F4); check (proc.getRaw (P_COM_OCT) == 3, "OCT+ x3 -> +3 (fast blink)");
        latch (K_F4); press (K_F3, false); release (K_F3); unlatch (K_F4);
        check (proc.getRaw (P_COM_OCT) == 0, "OCT+ held + OCT- -> reset 0");
        latch (K_F2); tap (K_F4); tap (K_F4); check (proc.getRaw (P_COM_TRNS) == 2, "TRANSPOSE held + OCT+ x2 -> +2");
        valueStep (3); check (proc.getRaw (P_COM_TRNS) == 5, "TRANSPOSE held + VALUE -> +5");
        latch (K_F3); tap (K_F4); unlatch (K_F3);
        check (proc.getRaw (P_COM_TRNS) == 0, "TRANSPOSE + OCT- + OCT+ -> transpose reset");
        unlatch (K_F2); check (proc.getRaw (P_COM_TRNS_SW) == 0, "releasing TRANSPOSE after combo does not toggle");
        tap (K_F2); check (proc.getRaw (P_COM_TRNS_SW) == 1, "TRANSPOSE tap -> on");
        tap (K_F2);
        tap (K_F1); check (playKeys, "PLAY tap -> keyboard"); tap (K_F1);
        latch (K_F0); tap (K_F1); unlatch (K_F0);
        check (state == UiState::PatchSetup && ! playKeys && ! proc.compareActive, "COMP held + PLAY -> PATCH SETUP (no side effects)");
        const int bend = proc.getRaw (P_COM_BENDRANGE);
        tap (st (0)); valueStep (2); check (proc.getRaw (P_COM_BENDRANGE) == bend + 2, "SETUP [1] + VALUE -> bend range");
        tap (st (6)); valueStep (5); check (proc.getRaw (P_COM_PWM_RATE) == 5, "SETUP [7] PWM rate");
        proc.setRaw (P_FLT_CUTOFF, 17);
        tap (st (8)); valuePush(); check (state == UiState::ClearConfirm, "SETUP [9] + push -> confirm");
        valuePush(); check (proc.patchName == "INIT" && proc.getRaw (P_FLT_CUTOFF) == paramDef (P_FLT_CUTOFF).defV, "confirm -> Clear Patch");
        latch (K_F0); tap (K_F1); unlatch (K_F0); exitPressed(); check (state == UiState::None, "EXIT leaves setup");
        proc.selectPatch (0, 1);
        tap (st (0)); check (proc.currentBank == SE02Processor::BankD, "A pressed again -> bank D");
        tap (st (0)); check (proc.currentBank == SE02Processor::BankA, "A once more -> bank A");
        tap (st (5)); tap (st (4)); tap (st (6)); // 1 0 2 -> patch 102 (does not exist)
        check (proc.currentPatchNumber != 102, "numeric entry of missing patch is ignored");
        tap (st (4)); tap (st (4)); tap (st (7)); check (proc.currentPatchNumber == 3, "numeric entry 003 -> patch 3");
        latch (K_F2); valuePush(); unlatch (K_F2); check (state == UiState::TuneArm, "TRANSPOSE + push VALUE -> pitch calibration prompt");
        valuePush(); check (state == UiState::None, "push -> calibration done");
        const int userBefore = proc.bankList (SE02Processor::BankUser).size();
        valuePush(); check (state == UiState::WriteSelect && writeKind == WritePatch, "push VALUE -> Write (dest blinks)");
        valuePush(); valuePush(); check (proc.bankList (SE02Processor::BankUser).size() == userBefore + 1, "push, push -> patch written to USER");
        check (proc.currentBank == SE02Processor::BankUser, "written patch is selected");

        setMode (1);
        { const juce::SpinLock::ScopedLockType l (proc.seqLock); proc.seq.pattern = SeqPattern::demo(); }
        tap (K_F0); check (seqFunc == 0, "NOTE tap selects NOTE");
        tap (st (2)); check (! proc.seq.pattern.steps[2].on, "NOTE: step tap toggles note off");
        tap (st (2)); check (proc.seq.pattern.steps[2].on, "NOTE: step tap toggles note on");
        const int n2 = proc.seq.pattern.steps[2].note;
        latch (st (2)); valueStep (2); unlatch (st (2));
        check (proc.seq.pattern.steps[2].note == n2 + 2 && proc.seq.pattern.steps[2].on, "hold step + VALUE -> note (no toggle on release)");
        latch (K_F0); valueStep (1); unlatch (K_F0);
        { bool all = true; for (auto& x : proc.seq.pattern.steps) if (x.on && x.note != proc.seq.pattern.steps[0].note) all = false; check (all, "hold NOTE + VALUE -> same note on lit steps"); }
        check (seqFunc == 0, "NOTE stays selected after NOTE+VALUE");
        tap (K_F1); latch (st (5)); for (int i = 0; i < 80; ++i) valueStep (1); unlatch (st (5));
        check (proc.seq.pattern.steps[5].gate == 101, "GATE: hold step + VALUE up to TIE");
        tap (K_F2); tap (st (4)); check (proc.seq.pattern.steps[4].glide, "GLIDE: step tap toggles glide");
        tap (K_F3); latch (st (1)); latch (st (3)); proc.setRaw (P_FLT_CUTOFF, 77); paramTouched (P_FLT_CUTOFF); unlatch (st (1)); unlatch (st (3));
        check (proc.seq.pattern.prmParam == P_FLT_CUTOFF && proc.seq.pattern.steps[1].prm == 77 && proc.seq.pattern.steps[3].prm == 77, "PRM: hold steps + knob -> motion");
        latch (K_F3); tap (st (1)); unlatch (K_F3); check (proc.seq.pattern.steps[1].prm == -1 && proc.seq.pattern.steps[3].prm == 77, "PRM held + step -> erase that step");
        check (seqFunc == 3, "PRM stays selected after PRM combos");
        latch (K_F3); valueStep (1); unlatch (K_F3); check (proc.seq.pattern.steps[3].prm == -1, "PRM held + VALUE -> erase all");
        tap (K_F4); tap (st (1)); check (proc.seq.pattern.scale == 1, "PERFORM [2] -> 1/8");
        tap (st (9)); check (proc.seq.pattern.direction == 1, "PERFORM [10] -> backward");
        tap (st (15)); valueStep (10); check (proc.seq.pattern.tempo == 130, "PERFORM [16] + VALUE -> tempo");
        tap (st (7)); valueStep (-20); check (proc.seq.pattern.shuffle == -20, "PERFORM [8] + VALUE -> shuffle");
        tap (st (14)); valueStep (-4); check (proc.seq.pattern.last == 12, "PERFORM [15] + VALUE -> last step");
        latch (K_F4); tap (K_F0); unlatch (K_F4); check (state == UiState::StepNote && stepCursor == 0, "PERFORM + NOTE -> STEP NOTE");
        valueStep (3); check (stepCursor == 3, "STEP NOTE: VALUE moves position");
        tap (st (6)); check (stepCursor == 6 && ! proc.seq.pattern.steps[6].on, "STEP NOTE: step press deletes + moves");
        tap (K_F0); check (state == UiState::None, "NOTE ends STEP NOTE");
        latch (K_F0); tap (K_F1); unlatch (K_F0); check (state == UiState::SeqSetup, "NOTE + GATE -> SEQ SETUP");
        tap (st (2)); valueStep (2); check (proc.seq.pattern.keyTrigger == 2, "SEQ SETUP [3] -> key trigger trn");
        valueStep (-2);
        tap (st (1)); valueStep (-1); check (proc.seq.pattern.sync == 0, "SEQ SETUP [2] -> sync Int");
        tap (st (8)); valuePush(); valuePush();
        { bool empty = true; for (auto& x : proc.seq.pattern.steps) if (x.on) empty = false; check (empty && state == UiState::None, "SEQ SETUP [9] + push + push -> Clear Pattern"); }
        { const juce::SpinLock::ScopedLockType l (proc.seqLock); proc.seq.pattern = SeqPattern::demo(); proc.seq.pattern.tempo = 99; }
        valuePush(); tap (st (4)); tap (st (4)); tap (st (9)); // dest 005
        check (writeDest == 5, "pattern write: numeric keys choose destination");
        valuePush(); valuePush(); check (proc.patterns[4].tempo == 99 && proc.currentPattern == 4, "pattern written to 5");
        seqFunc = -1; tap (st (4)); tap (st (4)); tap (st (5)); check (proc.currentPattern == 0, "numeric 001 selects pattern 1");
        valueStep (4); check (proc.currentPattern == 4, "VALUE selects pattern");
        latch (K_F4); tap (K_MANUAL); unlatch (K_F4); check (proc.rtRecording.load() && proc.isSeqRunning(), "PERFORM + START/STOP -> realtime recording");
        valueStep (-1); check (proc.metronomeLevel.load() == 2, "REC: VALUE -> metronome level");
        tap (K_MANUAL); check (! proc.rtRecording.load() && ! proc.isSeqRunning(), "START/STOP ends recording");
        tap (K_MANUAL); check (proc.isSeqRunning(), "START/STOP plays"); tap (K_MANUAL);

        setMode (2);
        tap (st (2)); check (proc.currentSong == 2, "SONG: [3] selects song 3");
        tap (K_F0); check (songEditing && proc.songEdit.parts.size() == 1, "EDIT -> edit (one part)");
        tap (st (4)); tap (st (4)); tap (st (9)); check (proc.songEdit.parts[0].pattern == 5, "numeric keys -> part pattern");
        tap (K_F1); check (songSub == SubRepeat, "PTN -> repeats (blink)");
        tap (st (4)); tap (st (4)); tap (st (7)); check (proc.songEdit.parts[0].repeats == 3, "numeric keys -> repeats");
        tap (K_F2); tap (st (2)); tap (st (4)); tap (st (4)); tap (st (6));
        check (proc.songEdit.parts[0].bank == 2 && proc.songEdit.parts[0].patch == 2, "PATCH: bank C + number -> part patch");
        tap (K_F3); check (proc.songEdit.parts.size() == 2, "INS inserts a part");
        tap (K_F4); check (proc.songEdit.parts.size() == 1, "DEL deletes a part");
        latch (K_F0); tap (K_F1); unlatch (K_F0); check (state == UiState::SongSetup && songEditing, "EDIT + PTN -> SONG SETUP");
        tap (st (2)); valueStep (10); check (proc.songEdit.tempo == 130, "SONG SETUP [3] tempo");
        tap (st (4)); valueStep (1); check (proc.songEdit.loop, "SONG SETUP [5] loop on");
        exitPressed();
        valuePush(); tap (st (9)); valuePush(); valuePush(); check (proc.songs[9].parts.size() == 1 && proc.songs[9].tempo == 130, "song write to [10]");
        tap (K_MANUAL); check (proc.songEdit.parts[0].manual, "song PATCH edit: MANUAL picks manual sound for the part");
        tap (K_F0); check (! songEditing, "EDIT leaves edit");
        tap (K_MANUAL); check (proc.isSongRunning(), "START/STOP plays song"); tap (K_MANUAL); check (! proc.isSongRunning(), "START/STOP stops song");
        latch (K_F0); tap (K_F1); unlatch (K_F0); tap (st (8)); valuePush(); valuePush(); check (proc.songEdit.parts.empty(), "SONG SETUP [9] -> Clear Song");

        std::printf ("SELFTEST %s (%d failures)\n", fails == 0 ? "OK" : "FAILED", fails);
        std::fflush (stdout);
        std::exit (fails == 0 ? 0 : 1);
    }
#endif
    modeChanged();

    // digit entry timeout -> commit
    if (digitEntry.isNotEmpty() && now - digitTime > 1200)
    {
        const int v = digitEntry.getIntValue();
        digitEntry.clear();
        if (digitCommit) digitCommit (v);
    }

    // notes played on a keyboard: NOTE entry for held steps, STEP NOTE mode
    int n;
    while (proc.popPlayedNote (n))
    {
        if (proc.mode.load() != SE02Processor::ModeSeq) continue;
        const juce::SpinLock::ScopedLockType l (proc.seqLock);
        auto& pt = proc.seq.pattern;
        if (state == UiState::StepNote)
        {
            pt.steps[(size_t) stepCursor].note = n;
            pt.steps[(size_t) stepCursor].on = true;
            if (++stepCursor >= 16) { stepCursor = 15; state = UiState::None; showTemp ("End"); }
        }
        else if (seqFunc == 0 && heldSteps() != 0)
        {
            const uint32_t hs = heldSteps();
            for (int i = 0; i < 16; ++i)
                if ((hs >> i) & 1u) { pt.steps[(size_t) i].note = n; pt.steps[(size_t) i].on = true; markUsed (stepKey (i)); }
            showTemp (num3 (n));
        }
    }

    updateLights();
    bool dot, blink;
    auto txt = computeDisplay (dot, blink);
    if (blink && ((now / 350) & 1)) txt = "   ";
    display.setText (txt, dot);

    for (auto& b : funcButtons) b.repaint();
    for (auto& s : steps) s.repaint();
    manual.repaint();
    if (loadBtn.lit != presetsOpen) { loadBtn.lit = presetsOpen; loadBtn.repaint(); }
    repaint (gateLedPos.expanded (6));
    repaint (tempoLedPos.expanded (4));
    repaint (nameDisplay);
    if (setup->isVisible()) setup->repaint();
    if (proc.patchName != lastName) { lastName = proc.patchName; repaint (nameDisplay); }
    // legends follow the mode / PERFORM state
    static int lastLegend = -1;
    const int legend = proc.mode.load() * 10 + seqFunc + 1;
    if (legend != lastLegend) { lastLegend = legend; repaint (0, 370, W, 120); }
}

// =====================================================================================
// Editor
// =====================================================================================
SE02Editor::SE02Editor (SE02Processor& p) : AudioProcessorEditor (&p), panel (p), browser (p)
{
    addAndMakeVisible (panel);
    addChildComponent (browser);
    panel.onTogglePresets = [this] { togglePresets(); };
    browser.onClose = [this] { if (browser.isVisible()) togglePresets(); };
    setResizable (true, true);
    applyLayout (false);
}

void SE02Editor::applyLayout (bool keepWidth)
{
    const int totalH = PanelComponent::H + (browser.isVisible() ? PresetBrowser::H : 0);
    const double ratio = (double) PanelComponent::W / totalH;
    const int w = keepWidth ? getWidth() : 1272;
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (ratio);
        c->setSizeLimits (795, (int) (795 / ratio), 3180, (int) (3180 / ratio));
    }
    setSize (w, (int) std::lround (w / ratio));
}

void SE02Editor::togglePresets()
{
    browser.setVisible (! browser.isVisible());
    panel.presetsOpen = browser.isVisible();
    applyLayout (true);
}

void SE02Editor::resized()
{
    const float s = (float) getWidth() / (float) PanelComponent::W;
    panel.setTransform (juce::AffineTransform::scale (s));
    panel.setBounds (0, 0, PanelComponent::W, PanelComponent::H);
    browser.setTransform (juce::AffineTransform::scale (s));
    browser.setBounds (0, PanelComponent::H, PanelComponent::W, PresetBrowser::H);
}

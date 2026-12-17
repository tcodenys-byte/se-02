// SE-02 emulation - editor
// Developed by byte.
#include "PluginEditor.h"

using namespace se02;

static constexpr int kLift = 10;

// =====================================================================================
// Setup overlay (PATCH SETUP / SEQ SETUP parameters, normally reached via button combos)
// =====================================================================================
class SetupOverlay : public juce::Component
{
public:
    SetupOverlay (SE02Processor& p, PanelLookAndFeel& lnf) : proc (p)
    {
        const int ids[] = { P_COM_BENDRANGE, P_COM_MOD_SENS, P_COM_AFT_SENS1, P_COM_AFT_SENS2, P_COM_DYNAMICS,
                            P_COM_VOLUME, P_COM_PWM_RATE, P_COM_PWM_DEPTH, P_COM_OCT, P_COM_TRNS, P_MASTER_VOLUME };
        const char* names[] = { "BEND RANGE", "MOD WHEEL", "AT > LFO", "AT > CUTOFF", "VELO > CONTOUR",
                                "PATCH VOL", "PWM LFO RATE", "PWM LFO DEPTH", "OCTAVE", "TRANSPOSE", "MASTER VOL" };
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
        keyTrig.addItemList ({ "KEY TRIG OFF", "KEY TRIG ON", "KEY TRIG TRN" }, 1);
        seqSync.addItemList ({ "SEQ SYNC: INT", "SEQ SYNC: HOST" }, 1);
        for (auto* c : { &keyTrig, &seqSync })
        {
            c->setLookAndFeel (&lnf);
            c->setColour (juce::ComboBox::backgroundColourId, theme::display);
            c->setColour (juce::ComboBox::textColourId, theme::displayText);
            c->setColour (juce::ComboBox::outlineColourId, theme::sectionLine);
            c->setColour (juce::ComboBox::arrowColourId, theme::displayText);
            addAndMakeVisible (*c);
        }
        keyTrig.setSelectedItemIndex (proc.seq.pattern.keyTrigger, juce::dontSendNotification);
        seqSync.setSelectedItemIndex (proc.seq.pattern.sync, juce::dontSendNotification);
        keyTrig.onChange = [this] { const juce::SpinLock::ScopedLockType l (proc.seqLock); proc.seq.pattern.keyTrigger = keyTrig.getSelectedItemIndex(); };
        seqSync.onChange = [this] { const juce::SpinLock::ScopedLockType l (proc.seqLock); proc.seq.pattern.sync = seqSync.getSelectedItemIndex(); };

        for (auto* b : { &folderBtn, &rescanBtn, &closeBtn })
        {
            b->textInside = true;
            addAndMakeVisible (*b);
        }
        folderBtn.text = "PATCH FOLDER";
        rescanBtn.text = "RESCAN";
        closeBtn.text = "CLOSE";
        folderBtn.onClick = [this] (const juce::ModifierKeys&) { proc.userFolder (SE02Processor::BankUser).getParentDirectory().startAsProcess(); };
        rescanBtn.onClick = [this] (const juce::ModifierKeys&) { proc.rescanBanks(); };
        closeBtn.onClick = [this] (const juce::ModifierKeys&) { setVisible (false); };
    }
    ~SetupOverlay() override
    {
        for (auto* k : knobs) k->setLookAndFeel (nullptr);
        keyTrig.setLookAndFeel (nullptr);
        seqSync.setLookAndFeel (nullptr);
    }
    void resized() override
    {
        const int x0 = 50, dx = 100;
        for (int i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds (x0 + dx * (i % 11) - 32, 78, 64, 64);
        keyTrig.setBounds (40, 170, 170, 26);
        seqSync.setBounds (220, 170, 170, 26);
        folderBtn.setBounds (getWidth() - 470, 166, 140, 34);
        rescanBtn.setBounds (getWidth() - 320, 166, 140, 34);
        closeBtn.setBounds (getWidth() - 170, 166, 140, 34);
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
        g.setFont (theme::label (15.0f));
        g.drawText ("PATCH SETUP", 20, 10, 300, 24, juce::Justification::left);
        g.setFont (theme::label (11.0f, false));
        g.setColour (theme::panel.withAlpha (0.6f));
        g.drawText ("Hardware: [COMP]+[PLAY] then [1]-[8] + VALUE. Put .PRM files in Documents/byte/SE-02/<Bank A|Bank B|Bank C|User>",
                    240, 12, getWidth() - 260, 20, juce::Justification::left);
        g.setFont (theme::label (10.0f));
        for (int i = 0; i < knobs.size(); ++i)
        {
            auto b = knobs[i]->getBounds();
            g.setColour (theme::panel);
            g.drawText (labels[i], b.getCentreX() - 50, b.getY() - 22, 100, 14, juce::Justification::centred);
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
    juce::ComboBox keyTrig, seqSync;
    LedButton folderBtn, rescanBtn, closeBtn;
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
        k->onValueChange = [this, pid] { paramTouched (pid); };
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
    addAndMakeVisible (valueKnob);
    writeArea = { 40, 452, 64, 16 };
    tempoLedPos = { 116, 413, 10, 10 };
    gateLedPos = { 932, 263 - kLift, 10, 10 };

    modeSwitchOwned = std::make_unique<SlideSwitch> (3);
    modeSwitch = modeSwitchOwned.get();
    modeSwitch->setBounds (175 - 10, 420 - 26, 20, 52);
    modeSwitch->setIndex (2 - proc.mode.load());
    modeSwitch->onChange = [this] (int idx) {
        proc.mode = 2 - idx;
        seqFunc = -1; selectedSteps = 0; performEdit = -1; playKeys = false;
        if (proc.mode.load() != SE02Processor::ModeSeq) proc.setSeqRunning (false);
        showTemp (proc.mode.load() == 0 ? "PAT" : (proc.mode.load() == 1 ? "SEQ" : "SNG"));
    };
    addAndMakeVisible (*modeSwitch);

    const int fx[] = { 228, 280, 332, 384, 436 };
    for (int i = 0; i < 5; ++i)
    {
        funcButtons[(size_t) i].setBounds (fx[i] - 18, 420 - 20, 36, 40);
        funcButtons[(size_t) i].onClick = [this, i] (const juce::ModifierKeys& m) { functionButton (i, m); };
        addAndMakeVisible (funcButtons[(size_t) i]);
    }
    const int sx[] = { 502, 555, 607, 659, 711, 763, 815, 867, 1066, 1118, 1170, 1222, 1274, 1327, 1379, 1431 };
    for (int i = 0; i < 16; ++i)
    {
        auto& b = steps[(size_t) i];
        b.setBounds (sx[i] - 19, 420 - 21, 38, 42);
        b.onDown = [this, i] (const juce::MouseEvent& e) { stepDown (i, e); };
        b.onUp = [this, i] (const juce::MouseEvent& e) { stepUp (i, e); };
        addAndMakeVisible (b);
    }
    display.setBounds (905, 393, 130, 54);
    addAndMakeVisible (display);
    manual.setBounds (1500 - 18, 420 - 20, 36, 40);
    manual.onClick = [this] (const juce::ModifierKeys&) { manualButton(); };
    addAndMakeVisible (manual);

    // ------------------------------------------------------------- bottom bar
    nameDisplay = { 940, 518, 238, 54 };
    prevPatch.setBounds (888, 518, 46, 54);  prevPatch.text = "<";
    nextPatch.setBounds (1184, 518, 46, 54); nextPatch.text = ">";
    initBtn.setBounds (1238, 518, 88, 54);  initBtn.text = "INIT"; initBtn.textColour = theme::orangeLit;
    saveBtn.setBounds (1330, 518, 72, 54);  saveBtn.text = "SAVE";
    loadBtn.setBounds (1406, 518, 72, 54);  loadBtn.text = "LOAD";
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
    saveBtn.onClick = [this] (const juce::ModifierKeys&) { writePatch(); };
    loadBtn.onClick = [this] (const juce::ModifierKeys&) { loadPatchDialog(); };
    setupBtn.onClick = [this] (const juce::ModifierKeys&) { setup->setVisible (! setup->isVisible()); setup->toFront (false); };

    setup = std::make_unique<SetupOverlay> (proc, lnf);
    setup->setBounds (160, 70, 1130, 230);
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
    const char* ptop[] = { "A", "B", "C", "USER", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "-", "+" };
    const char* pbot[] = { "1/16", "1/8", "1/4", "1/16T", "1/8T", "1/4T", "", "SHUFFLE", "\xe2\x86\x92", "\xe2\x86\x90", "\xe2\x86\x94", "RND", "", "FIRST", "LAST", "TEMPO" };
    for (int i = 0; i < 16; ++i)
    {
        lab (juce::CharPointer_UTF8 (ptop[i]), sx[i], 384, mode == 0);
        lab (juce::String (i + 1), sx[i], 458, mode == 1);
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
    static const char* bankNames[] = { "A", "B", "C", "U" };
    const juce::String top = juce::String (bankNames[juce::jlimit (0, 3, proc.currentBank)]) + "-"
                           + juce::String (proc.currentPatchNumber).paddedLeft ('0', 3)
                           + (proc.isEdited() ? "  *EDITED" : "")
                           + (proc.compareActive ? "  COMP" : "");
    g.drawText (top, nd.reduced (10.0f, 6.0f).removeFromTop (16.0f), juce::Justification::centredLeft);
    g.setFont (theme::mono (20.0f));
    g.drawText (proc.patchName, nd.reduced (10.0f, 6.0f).removeFromBottom (26.0f), juce::Justification::centredLeft);
}

// ------------------------------------------------------------------ interaction
juce::String PanelComponent::noteName (int n) const
{
    return juce::String (n).paddedLeft (' ', 3);
}

juce::String PanelComponent::patchDisplay() const
{
    if (proc.manualMode) return "---";
    return juce::String (proc.currentPatchNumber).paddedLeft (' ', 3);
}

void PanelComponent::showTemp (const juce::String& s, int ms)
{
    tempText = s;
    tempUntil = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
}

void PanelComponent::paramTouched (int param)
{
    const int v = proc.getRaw (param);
    showTemp (juce::String (v).paddedLeft (' ', 3));

    // PRM motion recording: selected steps take the value of the touched control
    if (proc.mode.load() == SE02Processor::ModeSeq && seqFunc == 3 && selectedSteps != 0 && storedInPrm (param))
    {
        const juce::SpinLock::ScopedLockType l (proc.seqLock);
        auto& pt = proc.seq.pattern;
        if (pt.prmParam != param)
        {
            for (auto& st : pt.steps) st.prm = -1;
            pt.prmParam = param;
        }
        for (int i = 0; i < 16; ++i)
            if (selectedSteps & (1u << i)) pt.steps[(size_t) i].prm = v;
    }
}

void PanelComponent::functionButton (int idx, const juce::ModifierKeys& m)
{
    const int mode = proc.mode.load();
    if (mode == SE02Processor::ModeSeq)
    {
        seqFunc = (seqFunc == idx) ? -1 : idx;
        selectedSteps = 0;
        performEdit = -1;
        const char* t[] = { "nOt", "GAt", "GLd", "Prn", "PEr" };
        if (seqFunc >= 0) showTemp (t[seqFunc]);
        return;
    }
    if (mode == SE02Processor::ModeSong) { showTemp ("n-A"); return; }

    switch (idx)
    {
        case 0: proc.toggleCompare(); showTemp (proc.compareActive ? "CnP" : "EdT"); break;
        case 1: playKeys = ! playKeys; break;
        case 2:
            proc.setRaw (P_COM_TRNS_SW, proc.getRaw (P_COM_TRNS_SW) ? 0 : 1);
            showTemp (juce::String (proc.getRaw (P_COM_TRNS)).paddedLeft (' ', 3));
            break;
        case 3:
        case 4:
        {
            const int d = idx == 3 ? -1 : 1;
            if (m.isShiftDown())  // [TRANSPOSE] held + OCT on the hardware
            {
                proc.setRaw (P_COM_TRNS, proc.getRaw (P_COM_TRNS) + d);
                proc.setRaw (P_COM_TRNS_SW, 1);
                showTemp (juce::String (proc.getRaw (P_COM_TRNS)).paddedLeft (' ', 3));
            }
            else if (m.isPopupMenu()) { proc.setRaw (P_COM_OCT, 0); showTemp ("  0"); }
            else
            {
                proc.setRaw (P_COM_OCT, proc.getRaw (P_COM_OCT) + d);
                showTemp (juce::String (proc.getRaw (P_COM_OCT)).paddedLeft (' ', 3));
            }
            break;
        }
        default: break;
    }
}

void PanelComponent::stepDown (int idx, const juce::MouseEvent& e)
{
    const int mode = proc.mode.load();
    if (mode == SE02Processor::ModePatch)
    {
        if (playKeys && idx >= 4)
        {
            heldPanelNote = 48 + (idx - 4) + 12 * proc.getRaw (P_COM_OCT);
            proc.panelNoteOn (heldPanelNote);
            return;
        }
        if (idx < 4)
        {
            pendingBank = idx;
            digitEntry.clear();
            if (! proc.selectPatch (idx, juce::jmin (proc.currentPatchNumber, juce::jmax (1, proc.bankList (idx).size()))))
            {
                proc.currentBank = idx;
                showTemp ("---");
            }
            else showTemp (patchDisplay());
            return;
        }
        if (idx >= 4 && idx <= 13)
        {
            digitEntry += juce::String (idx - 4);
            digitTime = juce::Time::getMillisecondCounter();
            showTemp (digitEntry.paddedLeft (' ', 3), 1500);
            if (digitEntry.length() >= 3)
            {
                proc.selectPatch (proc.currentBank, digitEntry.getIntValue());
                digitEntry.clear();
            }
            return;
        }
        valueStep (idx == 14 ? -1 : 1);
        return;
    }
    if (mode != SE02Processor::ModeSeq) return;

    const juce::SpinLock::ScopedLockType l (proc.seqLock);
    auto& pt = proc.seq.pattern;
    auto& st = pt.steps[(size_t) idx];
    const uint32_t bit = 1u << idx;
    switch (seqFunc)
    {
        case 0: // NOTE
            if (e.mods.isPopupMenu()) { st.on = ! st.on; break; }
            selectedSteps = e.mods.isShiftDown() ? (selectedSteps ^ bit) : bit;
            if (! st.on) st.on = true;
            proc.lastPlayedNote = -1;
            proc.panelNoteOn (st.note);
            heldPanelNote = st.note;
            showTemp (noteName (st.note));
            break;
        case 1: // GATE
            if (e.mods.isPopupMenu()) { st.on = ! st.on; break; }
            selectedSteps = e.mods.isShiftDown() ? (selectedSteps ^ bit) : bit;
            showTemp (st.gate > 100 ? "TIE" : juce::String (st.gate).paddedLeft (' ', 3));
            break;
        case 2: // GLIDE
            st.glide = ! st.glide;
            break;
        case 3: // PRM
            if (e.mods.isPopupMenu()) { st.prm = -1; showTemp ("OFF"); break; }
            selectedSteps = e.mods.isShiftDown() ? (selectedSteps ^ bit) : bit;
            showTemp (st.prm >= 0 ? juce::String (st.prm).paddedLeft (' ', 3) : "OFF");
            break;
        case 4: // PERFORM
            if (idx <= 5) { pt.scale = idx; showTemp ("SCL"); }
            else if (idx == 7) { performEdit = 8; showTemp (juce::String (pt.shuffle).paddedLeft (' ', 3)); }
            else if (idx >= 8 && idx <= 11) { pt.direction = idx - 8; showTemp ("DIR"); }
            else if (idx == 13) { performEdit = 14; showTemp (juce::String (pt.first).paddedLeft (' ', 3)); }
            else if (idx == 14) { performEdit = 15; showTemp (juce::String (pt.last).paddedLeft (' ', 3)); }
            else if (idx == 15) { performEdit = 16; showTemp (juce::String (pt.tempo).paddedLeft (' ', 3)); }
            break;
        default: // no function: toggle note on/off
            st.on = ! st.on;
            break;
    }
}

void PanelComponent::stepUp (int, const juce::MouseEvent&)
{
    if (heldPanelNote >= 0) { proc.panelNoteOff (heldPanelNote); heldPanelNote = -1; }
}

void PanelComponent::valueStep (int d)
{
    const int mode = proc.mode.load();
    if (mode == SE02Processor::ModePatch)
    {
        if (proc.getRaw (P_COM_TRNS_SW) == 1 && playKeys == false && funcButtons[2].lit && juce::ModifierKeys::currentModifiers.isShiftDown())
        {
            proc.setRaw (P_COM_TRNS, proc.getRaw (P_COM_TRNS) + d);
            showTemp (juce::String (proc.getRaw (P_COM_TRNS)).paddedLeft (' ', 3));
            return;
        }
        const int n = proc.bankList (proc.currentBank).size();
        if (n == 0) { showTemp ("---"); return; }
        int num = juce::jlimit (1, n, proc.currentPatchNumber + d);
        proc.selectPatch (proc.currentBank, num);
        showTemp (patchDisplay());
        return;
    }
    if (mode != SE02Processor::ModeSeq) return;
    const juce::SpinLock::ScopedLockType l (proc.seqLock);
    auto& pt = proc.seq.pattern;
    if (seqFunc == 4)
    {
        if (performEdit == 8)  { pt.shuffle = juce::jlimit (-50, 50, pt.shuffle + d); showTemp (juce::String (pt.shuffle).paddedLeft (' ', 3)); }
        if (performEdit == 14) { pt.first = juce::jlimit (1, 16, pt.first + d); showTemp (juce::String (pt.first).paddedLeft (' ', 3)); }
        if (performEdit == 15) { pt.last = juce::jlimit (1, 16, pt.last + d); showTemp (juce::String (pt.last).paddedLeft (' ', 3)); }
        if (performEdit == 16) { pt.tempo = juce::jlimit (40, 300, pt.tempo + d); showTemp (juce::String (pt.tempo).paddedLeft (' ', 3)); }
        return;
    }
    if (selectedSteps == 0) return;
    for (int i = 0; i < 16; ++i)
    {
        if (! (selectedSteps & (1u << i))) continue;
        auto& st = pt.steps[(size_t) i];
        if (seqFunc == 0) { st.note = juce::jlimit (0, 127, st.note + d); st.on = true; showTemp (noteName (st.note)); }
        if (seqFunc == 1) { st.gate = juce::jlimit (10, 101, st.gate + d); showTemp (st.gate > 100 ? "TIE" : juce::String (st.gate).paddedLeft (' ', 3)); }
        if (seqFunc == 3 && pt.prmParam >= 0)
        {
            const auto& def = paramDef (pt.prmParam);
            st.prm = juce::jlimit (def.minV, def.maxV, (st.prm < 0 ? proc.getRaw (pt.prmParam) : st.prm) + d);
            showTemp (juce::String (st.prm).paddedLeft (' ', 3));
        }
    }
}

void PanelComponent::manualButton()
{
    const int mode = proc.mode.load();
    if (mode == SE02Processor::ModeSeq)
    {
        proc.setSeqRunning (! proc.isSeqRunning());
        return;
    }
    proc.manualMode = ! proc.manualMode;
}

void PanelComponent::writePatch()
{
    auto* w = new juce::AlertWindow ("WRITE PATCH", "Save the current panel as a .PRM in the USER bank", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.patchName, "Name (16 chars)");
    w->addButton ("WRITE", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("SAVE AS...", 2);
    w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r) {
        const auto name = w->getTextEditorContents ("name").substring (0, 16).trim();
        if (r == 1 && name.isNotEmpty())
        {
            auto f = proc.userFolder (SE02Processor::BankUser).getChildFile (juce::File::createLegalFileName (name) + ".PRM");
            proc.savePrmFile (f, name);
            const auto& list = proc.bankList (SE02Processor::BankUser);
            for (int i = 0; i < list.size(); ++i)
                if (list[i].file == f) { proc.currentBank = SE02Processor::BankUser; proc.currentPatchNumber = i + 1; }
            showTemp ("Wrt");
        }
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
                              if (f.existsAsFile())
                              {
                                  if (proc.loadPrmFile (f)) showTemp ("Ld ");
                                  else showTemp ("Err");
                              }
                          });
}

void PanelComponent::updateLights()
{
    const int mode = proc.mode.load();
    modeSwitch->setIndex (2 - mode);
    for (auto& b : funcButtons) { b.lit = false; b.blink = false; }
    for (auto& s : steps) { s.lit = false; s.cursor = false; s.playing = false; s.base = theme::padBlue; }
    manual.lit = false;

    if (mode == SE02Processor::ModePatch)
    {
        funcButtons[0].lit = proc.compareActive;
        funcButtons[1].lit = playKeys;
        funcButtons[2].lit = proc.getRaw (P_COM_TRNS_SW) == 1;
        const int oc = proc.getRaw (P_COM_OCT);
        funcButtons[3].lit = oc < 0; funcButtons[3].blink = oc < -1;
        funcButtons[4].lit = oc > 0; funcButtons[4].blink = oc > 1;
        for (int i = 0; i < 4; ++i) steps[(size_t) i].base = theme::padRose;
        steps[(size_t) juce::jlimit (0, 3, proc.currentBank)].lit = true;
        if (playKeys)
        {
            static const bool black[12] = { false, true, false, true, false, false, true, false, true, false, true, false };
            for (int i = 4; i < 16; ++i) steps[(size_t) i].base = black[i - 4] ? theme::padOlive.darker (0.25f) : theme::padOlive;
        }
        manual.lit = proc.manualMode;
    }
    else if (mode == SE02Processor::ModeSeq)
    {
        if (seqFunc >= 0) funcButtons[(size_t) seqFunc].lit = true;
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
            if (seqFunc <= 3 && (selectedSteps & (1u << i))) b.cursor = true;
            const bool inRange = i + 1 >= pt.first && i + 1 <= pt.last;
            if (! inRange && seqFunc != 4) b.base = theme::padBlue.darker (0.35f);
        }
        if (proc.isSeqRunning())
        {
            const int s = proc.seqStep();
            if (s >= 0 && s < 16) steps[(size_t) s].playing = true;
            manual.lit = true;
        }
    }
    else
    {
        manual.lit = false;
    }
}

void PanelComponent::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();
#if SE02_DEV_SNAPSHOT
    // developer hook: SE02_SNAPSHOT=/path/out.png renders the panel and quits
    static int frames = 0;
    if (++frames == 20)
    {
        auto path = juce::SystemStats::getEnvironmentVariable ("SE02_SNAPSHOT", {});
        if (path.isNotEmpty())
        {
            if (juce::SystemStats::getEnvironmentVariable ("SE02_SNAPSHOT_SEQ", {}).isNotEmpty())
            {
                proc.mode = SE02Processor::ModeSeq; seqFunc = 0; selectedSteps = 1u << 2; proc.setSeqRunning (true);
                updateLights();
            }
            if (juce::SystemStats::getEnvironmentVariable ("SE02_SNAPSHOT_SETUP", {}).isNotEmpty()) setup->setVisible (true);
            auto img = createComponentSnapshot (getLocalBounds(), true, 1.0f);
            juce::File f (path);
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
            os.flush();
            std::exit (0);
        }
    }
#endif

    // digit entry timeout -> load
    if (digitEntry.isNotEmpty() && now - digitTime > 1200)
    {
        proc.selectPatch (proc.currentBank, digitEntry.getIntValue());
        digitEntry.clear();
    }

    // NOTE mode: play a key to enter a note into the selected step(s)
    if (proc.mode.load() == SE02Processor::ModeSeq && seqFunc == 0 && selectedSteps != 0)
    {
        const int n = proc.lastPlayedNote.exchange (-1);
        if (n >= 0)
        {
            const juce::SpinLock::ScopedLockType l (proc.seqLock);
            for (int i = 0; i < 16; ++i)
                if (selectedSteps & (1u << i)) { proc.seq.pattern.steps[(size_t) i].note = n; proc.seq.pattern.steps[(size_t) i].on = true; }
            showTemp (noteName (n));
        }
    }

    updateLights();

    // display
    juce::String txt;
    bool dot = false;
    if (now < tempUntil) txt = tempText;
    else if (proc.mode.load() == SE02Processor::ModePatch) { txt = patchDisplay(); dot = proc.isEdited(); }
    else if (proc.mode.load() == SE02Processor::ModeSeq)
        txt = proc.isSeqRunning() ? juce::String (proc.seqStep() + 1).paddedLeft (' ', 3) : "P 1";
    else txt = "SNG";
    const bool blinkOff = dot && ((now / 400) & 1);
    display.setText (blinkOff ? juce::String ("   ") : txt, dot);

    for (auto& b : funcButtons) b.repaint();
    for (auto& s : steps) s.repaint();
    manual.repaint();
    repaint (gateLedPos.expanded (6));
    repaint (tempoLedPos.expanded (4));
    repaint (nameDisplay);
    if (setup->isVisible()) setup->repaint();
    if (proc.patchName != lastName) { lastName = proc.patchName; repaint (nameDisplay); }
}

// =====================================================================================
// Editor
// =====================================================================================
SE02Editor::SE02Editor (SE02Processor& p) : AudioProcessorEditor (&p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    const double ratio = (double) PanelComponent::W / PanelComponent::H;
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (ratio);
        c->setSizeLimits (795, 295, 3180, 1180);
    }
    setSize (1272, 472);
}

void SE02Editor::resized()
{
    const float s = (float) getWidth() / (float) PanelComponent::W;
    panel.setTransform (juce::AffineTransform::scale (s));
    panel.setBounds (0, 0, PanelComponent::W, PanelComponent::H);
}

// SE-02 emulation - plugin processor
// Developed by byte.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"

using namespace se02;

// ------------------------------------------------------------------ XML helpers
static void patternToXml (const SeqPattern& pt, juce::XmlElement& x)
{
    x.setAttribute ("prmParam", pt.prmParam);
    x.setAttribute ("scale", pt.scale);
    x.setAttribute ("shuffle", pt.shuffle);
    x.setAttribute ("direction", pt.direction);
    x.setAttribute ("first", pt.first);
    x.setAttribute ("last", pt.last);
    x.setAttribute ("tempo", pt.tempo);
    x.setAttribute ("dest", pt.dest);
    x.setAttribute ("sync", pt.sync);
    x.setAttribute ("keyTrigger", pt.keyTrigger);
    for (int i = 0; i < 16; ++i)
    {
        auto* st = x.createNewChildElement ("Step");
        const auto& s = pt.steps[(size_t) i];
        st->setAttribute ("note", s.note);
        st->setAttribute ("on", s.on);
        st->setAttribute ("gate", s.gate);
        st->setAttribute ("glide", s.glide);
        st->setAttribute ("prm", s.prm);
    }
}

static SeqPattern patternFromXml (const juce::XmlElement& x)
{
    SeqPattern pt;
    pt.prmParam = x.getIntAttribute ("prmParam", -1);
    pt.scale = x.getIntAttribute ("scale", 0);
    pt.shuffle = x.getIntAttribute ("shuffle", 0);
    pt.direction = x.getIntAttribute ("direction", 0);
    pt.first = x.getIntAttribute ("first", 1);
    pt.last = x.getIntAttribute ("last", 16);
    pt.tempo = x.getIntAttribute ("tempo", 120);
    pt.dest = x.getIntAttribute ("dest", 0);
    pt.sync = x.getIntAttribute ("sync", 1);
    pt.keyTrigger = x.getIntAttribute ("keyTrigger", 0);
    int i = 0;
    for (auto* st : x.getChildWithTagNameIterator ("Step"))
    {
        if (i >= 16) break;
        auto& s = pt.steps[(size_t) i++];
        s.note = st->getIntAttribute ("note", 48);
        s.on = st->getBoolAttribute ("on", false);
        s.gate = st->getIntAttribute ("gate", 50);
        s.glide = st->getBoolAttribute ("glide", false);
        s.prm = st->getIntAttribute ("prm", -1);
    }
    return pt;
}

static void songToXml (const Song& s, juce::XmlElement& x)
{
    x.setAttribute ("dest", s.dest);
    x.setAttribute ("sync", s.sync);
    x.setAttribute ("tempo", s.tempo);
    x.setAttribute ("keyTrigger", s.keyTrigger);
    x.setAttribute ("loop", s.loop);
    for (auto& p : s.parts)
    {
        auto* e = x.createNewChildElement ("Part");
        e->setAttribute ("pattern", p.pattern);
        e->setAttribute ("repeats", p.repeats);
        e->setAttribute ("bank", p.bank);
        e->setAttribute ("patch", p.patch);
        e->setAttribute ("manual", p.manual);
    }
}

static Song songFromXml (const juce::XmlElement& x)
{
    Song s;
    s.dest = x.getIntAttribute ("dest", 0);
    s.sync = x.getIntAttribute ("sync", 1);
    s.tempo = x.getIntAttribute ("tempo", 120);
    s.keyTrigger = x.getIntAttribute ("keyTrigger", 0);
    s.loop = x.getBoolAttribute ("loop", false);
    for (auto* e : x.getChildWithTagNameIterator ("Part"))
    {
        if (s.parts.size() >= 16) break;
        SongPart p;
        p.pattern = e->getIntAttribute ("pattern", 1);
        p.repeats = e->getIntAttribute ("repeats", 1);
        p.bank = e->getIntAttribute ("bank", 0);
        p.patch = e->getIntAttribute ("patch", 1);
        p.manual = e->getBoolAttribute ("manual", false);
        s.parts.push_back (p);
    }
    return s;
}

// ------------------------------------------------------------------ construction
juce::AudioProcessorValueTreeState::ParameterLayout SE02Processor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < P_COUNT; ++i)
    {
        const auto& d = paramDef (i);
        if (d.choices != nullptr)
        {
            auto labels = juce::StringArray::fromTokens (d.choices, "|", "");
            layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { d.id, 1 }, d.name, labels, d.defV - d.minV));
        }
        else
            layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { d.id, 1 }, d.name, d.minV, d.maxV, d.defV));
    }
    return layout;
}

SE02Processor::SE02Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SE02", createLayout())
{
    for (int i = 0; i < P_COUNT; ++i)
        paramPtrs[(size_t) i] = apvts.getParameter (paramDef (i).id);
    ccToParam.fill (-1);
    for (int i = 0; i < P_COUNT; ++i)
        if (paramDef (i).cc >= 0) ccToParam[(size_t) paramDef (i).cc] = i;

    patterns[0] = SeqPattern::demo();
    loadMemory();
    seq.pattern = patterns[0];
    seq.onCycleStart = [this] { onCycleStart(); };

    rescanBanks();
    if (! selectPatch (BankA, 1)) initPatch();
    startTimerHz (30);
}

SE02Processor::~SE02Processor() { stopTimer(); }

bool SE02Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono();
}

void SE02Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSr = sampleRate;
    applyParamsToEngine();
    engine.prepare (sampleRate, samplesPerBlock);
}

int SE02Processor::getRaw (int i) const
{
    const auto& d = paramDef (i);
    auto* p = paramPtrs[(size_t) i];
    const int plain = (int) std::lround (p->convertFrom0to1 (p->getValue()));
    return d.choices ? d.minV + plain : plain;
}

void SE02Processor::setRaw (int i, int raw)
{
    const auto& d = paramDef (i);
    raw = juce::jlimit (d.minV, d.maxV, raw);
    auto* p = paramPtrs[(size_t) i];
    const float plain = d.choices ? (float) (raw - d.minV) : (float) raw;
    p->setValueNotifyingHost (p->convertTo0to1 (plain));
}

void SE02Processor::applyParamsToEngine()
{
    for (int i = 0; i < P_COUNT; ++i)
        engine.setParam (i, (float) getRaw (i));
}

// ------------------------------------------------------------------ MIDI
void SE02Processor::handleCC (int cc, int value)
{
    if (cc == 1) { engine.setModWheel (value / 127.0f); return; }
    if (cc == 64) { engine.setSustainPedal (value >= 64); return; }
    if (cc == 123 || cc == 120) { engine.allNotesOff(); return; }
    const int idx = ccToParam[(size_t) juce::jlimit (0, 127, cc)];
    if (idx < 0) return;
    const auto& d = paramDef (idx);
    int raw;
    const int range = d.maxV - d.minV;
    if (range >= 200) raw = juce::jlimit (0, 255, value * 2 + (value >> 6));
    else if (d.minV < 0) raw = d.minV + (int) std::lround (value / 127.0 * range);
    else if (range <= 8) raw = juce::jlimit (d.minV, d.maxV, d.minV + value * (range + 1) / 128);
    else raw = juce::jlimit (d.minV, d.maxV, value);
    auto* p = paramPtrs[(size_t) idx];
    const float plain = d.choices ? (float) (raw - d.minV) : (float) raw;
    p->setValueNotifyingHost (p->convertTo0to1 (plain));
    engine.setParam (idx, (float) raw);
}

void SE02Processor::pushPlayedNote (int n)
{
    int s1, n1, s2, n2;
    noteFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) noteFifoData[(size_t) s1] = n;
    else if (n2 > 0) noteFifoData[(size_t) s2] = n;
    noteFifo.finishedWrite (n1 + n2);
}

bool SE02Processor::popPlayedNote (int& note)
{
    int s1, n1, s2, n2;
    noteFifo.prepareToRead (1, s1, n1, s2, n2);
    if (n1 + n2 == 0) return false;
    note = n1 > 0 ? noteFifoData[(size_t) s1] : noteFifoData[(size_t) s2];
    noteFifo.finishedRead (n1 + n2);
    return true;
}

void SE02Processor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        const int n = m.getNoteNumber();
        pushPlayedNote (n);
        lastPlayedNote = n;
        const juce::SpinLock::ScopedLockType l (seqLock);
        if (rtRecording.load() && seq.isRunning())
        {
            // quantise to the nearest step
            const int cur = seq.currentStep();
            const int idx = cur < 0 ? juce::jmax (0, seq.pattern.first - 1)
                                    : (seq.stepPhase() < 0.5 ? cur : seq.followingStep());
            auto& st = seq.pattern.steps[(size_t) juce::jlimit (0, 15, idx)];
            st.note = n;
            st.on = true;
        }
        const int md = mode.load();
        if ((md == ModeSeq || md == ModeSong) && sysMidiKeyTrigger && seq.keyDown (n)) return;
        engine.noteOn (n, m.getFloatVelocity());
    }
    else if (m.isNoteOff())
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        const int md = mode.load();
        if ((md == ModeSeq || md == ModeSong) && sysMidiKeyTrigger && seq.keyUp (m.getNoteNumber())) return;
        engine.noteOff (m.getNoteNumber());
    }
    else if (m.isPitchWheel())
        engine.setPitchBend ((m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isChannelPressure())
        engine.setAftertouch (m.getChannelPressureValue() / 127.0f);
    else if (m.isAftertouch())
        engine.setAftertouch (m.getAfterTouchValue() / 127.0f);
    else if (m.isController())
        handleCC (m.getControllerNumber(), m.getControllerValue());
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        engine.allNotesOff();
    else if (m.isProgramChange())
    {
        const int prg = m.getProgramChangeNumber() + 1;
        juce::MessageManager::callAsync ([this, prg] { selectPatch (currentBank, prg); });
    }
}

void SE02Processor::panelNoteOn (int note)
{
    const juce::ScopedLock l (panelMidiLock);
    panelMidi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
}

void SE02Processor::panelNoteOff (int note)
{
    const juce::ScopedLock l (panelMidiLock);
    panelMidi.addEvent (juce::MidiMessage::noteOff (1, note), 0);
}

// ------------------------------------------------------------------ sequencer / song plumbing
void SE02Processor::onCycleStart()
{
    // audio thread, seqLock held
    if (songRunning.load())
    {
        if (songEdit.parts.empty()) return;
        int part = songPart.load();
        const auto& cur = songEdit.parts[(size_t) juce::jlimit (0, (int) songEdit.parts.size() - 1, part)];
        if (++songRepeat < juce::jmax (1, cur.repeats)) return;
        songRepeat = 0;
        ++part;
        if (part >= (int) songEdit.parts.size())
        {
            if (! songEdit.loop)
            {
                songRunning = false;
                SeqPattern silent = seq.pattern;
                for (auto& s : silent.steps) s.on = false;
                seq.pattern = silent;
                seq.setRunning (false);
                return;
            }
            part = 0;
        }
        songPart = part;
        loadSongPart (part, true);
        return;
    }
    const int q = queuedPattern.exchange (-1);
    if (q >= 0 && q < 128)
    {
        currentPattern = q;
        seq.pattern = patterns[(size_t) q];
        pendingPatternPatch = q;
    }
}

void SE02Processor::loadSongPart (int part, bool fromAudioThread)
{
    if (part < 0 || part >= (int) songEdit.parts.size()) return;
    const auto& p = songEdit.parts[(size_t) part];
    seq.pattern = patterns[(size_t) juce::jlimit (0, 127, p.pattern - 1)];
    if (fromAudioThread) pendingSongPart = part;
    else if (! p.manual) selectPatch (p.bank, p.patch);
}

void SE02Processor::timerCallback()
{
    const int pp = pendingPatternPatch.exchange (-1);
    if (pp >= 0 && patternPatch[(size_t) pp].isNotEmpty())
        loadPrmText (patternPatch[(size_t) pp], "PATTERN " + juce::String (pp + 1));
    const int sp = pendingSongPart.exchange (-1);
    if (sp >= 0)
    {
        SongPart p;
        {
            const juce::SpinLock::ScopedLockType l (seqLock);
            if (sp < (int) songEdit.parts.size()) p = songEdit.parts[(size_t) sp];
        }
        if (! p.manual) selectPatch (p.bank, p.patch);
    }
}

void SE02Processor::setSeqRunning (bool r)
{
    const juce::SpinLock::ScopedLockType l (seqLock);
    seq.tempoOverride = 0;
    seq.keyTrigOverride = -1;
    seq.syncOverride = sysSync == 0 ? -1 : (sysSync == 1 ? 0 : 1);
    seq.setRunning (r);
    if (! r) { rtRecording = false; seq.metronome = 0; }
}

void SE02Processor::setSongRunning (bool r)
{
    if (r)
    {
        {
            const juce::SpinLock::ScopedLockType l (seqLock);
            if (songEdit.parts.empty()) return;
            songPart = 0;
            songRepeat = 0;
            seq.tempoOverride = songEdit.tempo;
            seq.keyTrigOverride = songEdit.keyTrigger;
            seq.syncOverride = sysSync == 0 ? songEdit.sync : (sysSync == 1 ? 0 : 1);
            loadSongPart (0, true);
            songRunning = true;
            seq.setRunning (true);
        }
    }
    else
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        songRunning = false;
        seq.setRunning (false);
        seq.tempoOverride = 0;
        seq.keyTrigOverride = -1;
        seq.syncOverride = -1;
    }
}

void SE02Processor::selectPattern (int index)
{
    index = juce::jlimit (0, 127, index);
    if (seq.isRunning()) { queuedPattern = index; return; }  // starts when the current one finishes
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        currentPattern = index;
        seq.pattern = patterns[(size_t) index];
    }
    if (patternPatch[(size_t) index].isNotEmpty())
        loadPrmText (patternPatch[(size_t) index], "PATTERN " + juce::String (index + 1));
}

void SE02Processor::writePattern (int index)
{
    index = juce::jlimit (0, 127, index);
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        patterns[(size_t) index] = seq.pattern;
    }
    patternPatch[(size_t) index] = juce::String (writePrm (currentToPatch()));
    currentPattern = index;
    saveMemory();
}

void SE02Processor::clearPattern()
{
    const juce::SpinLock::ScopedLockType l (seqLock);
    seq.pattern = SeqPattern {};
}

void SE02Processor::selectSong (int index)
{
    index = juce::jlimit (0, 15, index);
    const bool wasRunning = songRunning.load();
    if (wasRunning) setSongRunning (false);
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        currentSong = index;
        songEdit = songs[(size_t) index];
    }
    if (wasRunning) setSongRunning (true);
}

void SE02Processor::writeSong (int index)
{
    index = juce::jlimit (0, 15, index);
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        songs[(size_t) index] = songEdit;
    }
    currentSong = index;
    saveMemory();
}

void SE02Processor::clearSong()
{
    const juce::SpinLock::ScopedLockType l (seqLock);
    songEdit = Song {};
}

void SE02Processor::startRealtimeRecording()
{
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        seq.metronome = metronomeLevel.load();
    }
    rtRecording = true;
    if (! seq.isRunning())
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        seq.tempoOverride = 0;
        seq.syncOverride = sysSync == 0 ? -1 : (sysSync == 1 ? 0 : 1);
        seq.setRunning (true);
    }
}

void SE02Processor::stopRealtimeRecording()
{
    rtRecording = false;
    const juce::SpinLock::ScopedLockType l (seqLock);
    seq.metronome = 0;
    seq.setRunning (false);
}

void SE02Processor::recordParamAtCurrentStep (int param, int value)
{
    const juce::SpinLock::ScopedLockType l (seqLock);
    auto& pt = seq.pattern;
    const int cur = seq.currentStep();
    if (cur < 0) return;
    if (pt.prmParam != param)
    {
        for (auto& st : pt.steps) st.prm = -1;
        pt.prmParam = param;
    }
    pt.steps[(size_t) cur].prm = value;
}

// ------------------------------------------------------------------ audio
void SE02Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    applyParamsToEngine();

    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) ppq = *q;
            playing = pos->getIsPlaying();
        }
    engine.setTempo (bpm);
    engine.syncLfoToBeat (ppq, playing);

    // panel keys first (always channel-independent)
    {
        const juce::ScopedLock l (panelMidiLock);
        for (const auto meta : panelMidi) handleMidi (meta.getMessage());
        panelMidi.clear();
    }

    struct Ev { int offset; SeqEvent e; };
    juce::Array<Ev> seqEvents;
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        if (mode.load() != ModePatch)
            seq.process (numSamples, currentSr, bpm, playing, ppq,
                         [&] (int off, const SeqEvent& e) { seqEvents.add ({ off, e }); });
    }

    const float clickGain = 0.06f * (float) metronomeLevel.load();
    const float clickDecay = std::exp (-1.0f / (0.012f * (float) currentSr));
    auto renderClick = [&] (float* o, int n) {
        if (clickEnv < 1.0e-4f) return;
        for (int i = 0; i < n; ++i)
        {
            o[i] += std::sin (clickPhase) * clickEnv * clickGain;
            clickPhase += juce::MathConstants<float>::twoPi * clickFreq / (float) currentSr;
            if (clickPhase > juce::MathConstants<float>::twoPi) clickPhase -= juce::MathConstants<float>::twoPi;
            clickEnv *= clickDecay;
        }
    };

    auto* out = buffer.getWritePointer (0);
    int pos = 0;
    auto midiIt = midi.begin();
    int seqIdx = 0;
    auto accept = [&] (const juce::MidiMessage& m) {
        return sysMidiChannel == 0 || m.getChannel() == 0 || m.getChannel() == sysMidiChannel;
    };
    while (pos < numSamples)
    {
        int next = numSamples;
        if (midiIt != midi.end()) next = std::min (next, juce::jmax (pos, (*midiIt).samplePosition));
        if (seqIdx < seqEvents.size()) next = std::min (next, juce::jmax (pos, seqEvents[seqIdx].offset));
        if (next > pos)
        {
            engine.process (out + pos, next - pos);
            renderClick (out + pos, next - pos);
            pos = next;
        }
        while (midiIt != midi.end() && (*midiIt).samplePosition <= pos)
        {
            const auto msg = (*midiIt).getMessage();
            if (accept (msg)) handleMidi (msg);
            ++midiIt;
        }
        while (seqIdx < seqEvents.size() && seqEvents[seqIdx].offset <= pos)
        {
            const auto& e = seqEvents[seqIdx].e;
            switch (e.type)
            {
                case SeqEvent::NoteOn:    engine.noteOn (e.note, 0.8f, e.glide, e.tie); break;
                case SeqEvent::NoteOff:   engine.noteOff (e.note); break;
                case SeqEvent::ParamSet:  engine.setParamOverride (e.param, (float) e.value); break;
                case SeqEvent::ParamClear: if (e.param >= 0) engine.setParamOverride (e.param, -1.0f); else engine.clearOverrides(); break;
                case SeqEvent::Click:     clickEnv = 1.0f; clickPhase = 0.0f; clickFreq = e.value == 2 ? 1600.0f : 1000.0f; break;
            }
            ++seqIdx;
        }
        if (midiIt == midi.end() && seqIdx >= seqEvents.size() && pos < numSamples)
        {
            engine.process (out + pos, numSamples - pos);
            renderClick (out + pos, numSamples - pos);
            pos = numSamples;
        }
    }

    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);

    gateLed = engine.isGateOn();
    lfoLed = engine.lfoValueForLed();
    midi.clear();
}

// ------------------------------------------------------------------ patches
juce::File SE02Processor::rootFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("byte").getChildFile ("SE-02");
}

juce::File SE02Processor::userFolder (int bank) const
{
    static const char* names[] = { "Bank A", "Bank B", "Bank C", "Bank D", "User" };
    return rootFolder().getChildFile (names[juce::jlimit (0, NumBanks - 1, bank)]);
}

int SE02Processor::hardwareSlot (const juce::File& f)
{
    // hardware backup names: SE02_PATCH<n>.PRM (also tolerates "SE02 PATCH 12", "patch012")
    auto nm = f.getFileNameWithoutExtension().toUpperCase().removeCharacters (" _-");
    const int at = nm.lastIndexOf ("PATCH");
    if (at < 0) return -1;
    auto digits = nm.substring (at + 5);
    if (digits.isEmpty() || ! digits.containsOnly ("0123456789")) return -1;
    return digits.getIntValue();
}

void SE02Processor::sortPatchFiles (juce::Array<juce::File>& files)
{
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) {
        const int sa = hardwareSlot (a), sb = hardwareSlot (b);
        if (sa >= 0 || sb >= 0)
        {
            if (sa < 0) return false;
            if (sb < 0) return true;
            if (sa != sb) return sa < sb;
        }
        return a.getFileName().compareNatural (b.getFileName()) < 0;
    });
}

void SE02Processor::rescanBanks()
{
    for (auto& b : banks) b.clear();
    // Bank A uses the built-in factory set only when its folder holds no .PRM files
    const bool bankAHasFiles = ! userFolder (BankA).findChildFiles (juce::File::findFiles, false, "*.PRM;*.prm").isEmpty();
    for (int i = 0; i < BinaryData::namedResourceListSize && ! bankAHasFiles; ++i)
    {
        juce::String fn = BinaryData::originalFilenames[i];
        if (! fn.endsWithIgnoreCase (".PRM")) continue;
        int size = 0;
        if (auto* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size))
        {
            PatchRef r;
            r.embedded = juce::String::fromUTF8 (data, size);
            se02::Patch p;
            parsePrm (r.embedded.toStdString(), p);
            r.name = p.name;
            banks[BankA].add (r);
        }
    }
    for (int b = 0; b < NumBanks; ++b)
    {
        auto dir = userFolder (b);
        dir.createDirectory();
        auto files = dir.findChildFiles (juce::File::findFiles, false, "*.PRM;*.prm");
        sortPatchFiles (files);
        for (auto& f : files)
        {
            PatchRef r;
            r.file = f;
            se02::Patch p;
            if (parsePrm (f.loadFileAsString().toStdString(), p)) r.name = p.name;
            else r.name = f.getFileNameWithoutExtension();
            banks[(size_t) b].add (r);
        }
    }
}

se02::Patch SE02Processor::currentToPatch() const
{
    se02::Patch p;
    p.name = patchName.toStdString();
    for (int i = 0; i < P_COUNT; ++i)
        if (storedInPrm (i)) p.values[i] = getRaw (i);
    return p;
}

void SE02Processor::applyPatch (const se02::Patch& p)
{
    for (int i = 0; i < P_COUNT; ++i)
    {
        if (! storedInPrm (i)) continue;
        auto it = p.values.find (i);
        setRaw (i, it != p.values.end() ? it->second : paramDef (i).defV);
    }
    patchName = p.name;
}

bool SE02Processor::loadPrmText (const juce::String& text, const juce::String& fallbackName)
{
    se02::Patch p;
    if (! parsePrm (text.toStdString(), p)) return false;
    if (p.name.empty()) p.name = fallbackName.toStdString();
    applyPatch (p);
    savedPatch = p;
    compareActive = false;
    manualMode = false;
    return true;
}

bool SE02Processor::loadPrmFile (const juce::File& f)
{
    const bool ok = loadPrmText (f.loadFileAsString(), f.getFileNameWithoutExtension());
    if (ok) { lastLoadedFile = f; lastFactoryIndex = -1; }
    return ok;
}

bool SE02Processor::loadFromBrowser (const juce::File& f)
{
    for (int b = 0; b < NumBanks; ++b)
    {
        const auto& list = banks[(size_t) b];
        for (int i = 0; i < list.size(); ++i)
            if (list[i].file == f) return selectPatch (b, i + 1);
    }
    return loadPrmFile (f);
}

bool SE02Processor::selectPatch (int bank, int number)
{
    bank = juce::jlimit (0, NumBanks - 1, bank);
    const auto& list = banks[(size_t) bank];
    if (number < 1 || number > list.size()) return false;
    const auto& r = list.getReference (number - 1);
    const bool ok = r.embedded.isNotEmpty() ? loadPrmText (r.embedded, r.name) : loadPrmFile (r.file);
    if (ok && r.embedded.isNotEmpty()) lastLoadedFile = juce::File();
    if (ok) lastFactoryIndex = -1;
    if (ok) { currentBank = bank; currentPatchNumber = number; }
    return ok;
}

bool SE02Processor::savePrmFile (const juce::File& f, const juce::String& name)
{
    patchName = name.substring (0, 16);
    auto p = currentToPatch();
    const bool ok = f.replaceWithText (juce::String (writePrm (p)), false, false, "\r\n");
    if (ok) { savedPatch = p; rescanBanks(); }
    return ok;
}

bool SE02Processor::writeUserSlot (int slot, const juce::String& name)
{
    // USER bank slots are the files of the User folder in name order. Writing to an
    // existing slot replaces that file. A new slot gets a numbered name so it sorts in place.
    const auto& list = banks[BankUser];
    juce::File target;
    if (slot >= 1 && slot <= list.size()) target = list[slot - 1].file;
    else
    {
        slot = list.size() + 1;
        target = userFolder (BankUser).getChildFile (juce::String (slot).paddedLeft ('0', 3) + " "
                                                     + juce::File::createLegalFileName (name.trim()) + ".PRM");
    }
    if (! savePrmFile (target, name)) return false;
    const auto& nl = banks[BankUser];
    for (int i = 0; i < nl.size(); ++i)
        if (nl[i].file == target) { currentBank = BankUser; currentPatchNumber = i + 1; }
    return true;
}

void SE02Processor::initPatch()
{
    se02::Patch p;
    p.name = "INIT";
    for (int i = 0; i < P_COUNT; ++i) if (storedInPrm (i)) p.values[i] = paramDef (i).defV;
    applyPatch (p);
    savedPatch = p;
}

bool SE02Processor::isEdited() const
{
    const auto cur = currentToPatch();
    for (auto& kv : cur.values)
    {
        auto it = savedPatch.values.find (kv.first);
        const int sv = it != savedPatch.values.end() ? it->second : paramDef (kv.first).defV;
        if (sv != kv.second) return true;
    }
    return false;
}

void SE02Processor::toggleCompare()
{
    if (! compareActive)
    {
        compareStash = currentToPatch();
        const auto nm = patchName;
        applyPatch (savedPatch);
        patchName = nm;
        compareActive = true;
    }
    else
    {
        applyPatch (compareStash);
        compareActive = false;
    }
}

// ------------------------------------------------------------------ global memory (patterns, songs, system)
void SE02Processor::loadMemory()
{
    auto f = rootFolder().getChildFile ("Memory.xml");
    std::unique_ptr<juce::XmlElement> x (juce::XmlDocument::parse (f));
    if (x == nullptr) return;
    if (auto* ps = x->getChildByName ("Patterns"))
        for (auto* e : ps->getChildWithTagNameIterator ("Pattern"))
        {
            const int i = e->getIntAttribute ("index", -1);
            if (i < 0 || i >= 128) continue;
            patterns[(size_t) i] = patternFromXml (*e);
            patternPatch[(size_t) i] = e->getStringAttribute ("patch");
        }
    if (auto* ss = x->getChildByName ("Songs"))
        for (auto* e : ss->getChildWithTagNameIterator ("Song"))
        {
            const int i = e->getIntAttribute ("index", -1);
            if (i >= 0 && i < 16) songs[(size_t) i] = songFromXml (*e);
        }
    if (auto* sy = x->getChildByName ("System"))
    {
        sysMidiChannel = sy->getIntAttribute ("midiChannel", 0);
        sysMidiKeyTrigger = sy->getBoolAttribute ("midiKeyTrigger", true);
        sysSync = sy->getIntAttribute ("sync", 0);
    }
}

void SE02Processor::saveMemory()
{
    juce::XmlElement x ("SE02Memory");
    auto* ps = x.createNewChildElement ("Patterns");
    for (int i = 0; i < 128; ++i)
    {
        auto* e = ps->createNewChildElement ("Pattern");
        e->setAttribute ("index", i);
        patternToXml (patterns[(size_t) i], *e);
        e->setAttribute ("patch", patternPatch[(size_t) i]);
    }
    auto* ss = x.createNewChildElement ("Songs");
    for (int i = 0; i < 16; ++i)
    {
        auto* e = ss->createNewChildElement ("Song");
        e->setAttribute ("index", i);
        songToXml (songs[(size_t) i], *e);
    }
    auto* sy = x.createNewChildElement ("System");
    sy->setAttribute ("midiChannel", sysMidiChannel);
    sy->setAttribute ("midiKeyTrigger", sysMidiKeyTrigger);
    sy->setAttribute ("sync", sysSync);
    rootFolder().createDirectory();
    x.writeTo (rootFolder().getChildFile ("Memory.xml"));
}

void SE02Processor::saveSystem() { saveMemory(); }

void SE02Processor::factoryReset()
{
    setSongRunning (false);
    setSeqRunning (false);
    for (auto& p : patterns) p = SeqPattern {};
    patterns[0] = SeqPattern::demo();
    for (auto& s : patternPatch) s.clear();
    for (auto& s : songs) s = Song {};
    sysMidiChannel = 0; sysMidiKeyTrigger = true; sysSync = 0;
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        seq.pattern = patterns[0];
        songEdit = Song {};
    }
    currentPattern = 0;
    currentSong = 0;
    saveMemory();
    if (! selectPatch (BankA, 1)) initPatch();
}

bool SE02Processor::backupTo (const juce::File& dir)
{
    auto dest = dir.getChildFile ("SE-02 Backup " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S"));
    saveMemory();
    return rootFolder().copyDirectoryTo (dest);
}

bool SE02Processor::restoreFrom (const juce::File& dir)
{
    if (! dir.getChildFile ("Memory.xml").existsAsFile() && ! dir.getChildFile ("User").isDirectory()) return false;
    const bool ok = dir.copyDirectoryTo (rootFolder());
    for (auto& p : patterns) p = SeqPattern {};
    for (auto& s : patternPatch) s.clear();
    for (auto& s : songs) s = Song {};
    loadMemory();
    rescanBanks();
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        seq.pattern = patterns[(size_t) currentPattern];
        songEdit = songs[(size_t) currentSong];
    }
    return ok;
}

// ------------------------------------------------------------------ state
void SE02Processor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    auto* meta = xml->createNewChildElement ("SE02Meta");
    meta->setAttribute ("name", patchName);
    meta->setAttribute ("bank", currentBank);
    meta->setAttribute ("number", currentPatchNumber);
    meta->setAttribute ("mode", mode.load());
    meta->setAttribute ("saved", juce::String (writePrm (savedPatch)));
    meta->setAttribute ("pattern", currentPattern);
    meta->setAttribute ("song", currentSong);

    const juce::SpinLock::ScopedLockType l (seqLock);
    patternToXml (seq.pattern, *xml->createNewChildElement ("SE02Seq"));
    songToXml (songEdit, *xml->createNewChildElement ("SE02Song"));
    copyXmlToBinary (*xml, dest);
}

void SE02Processor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml == nullptr) return;
    if (auto* meta = xml->getChildByName ("SE02Meta"))
    {
        patchName = meta->getStringAttribute ("name", "INIT");
        currentBank = meta->getIntAttribute ("bank", 0);
        currentPatchNumber = meta->getIntAttribute ("number", 1);
        mode = meta->getIntAttribute ("mode", 0);
        currentPattern = juce::jlimit (0, 127, meta->getIntAttribute ("pattern", 0));
        currentSong = juce::jlimit (0, 15, meta->getIntAttribute ("song", 0));
        se02::Patch p;
        if (parsePrm (meta->getStringAttribute ("saved").toStdString(), p)) savedPatch = p;
    }
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        if (auto* sx = xml->getChildByName ("SE02Seq")) seq.pattern = patternFromXml (*sx);
        if (auto* so = xml->getChildByName ("SE02Song")) songEdit = songFromXml (*so);
    }
    xml->deleteAllChildElementsWithTagName ("SE02Meta");
    xml->deleteAllChildElementsWithTagName ("SE02Seq");
    xml->deleteAllChildElementsWithTagName ("SE02Song");
    if (xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* SE02Processor::createEditor() { return new SE02Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SE02Processor(); }

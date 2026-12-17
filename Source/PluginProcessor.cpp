// SE-02 emulation - plugin processor
// Developed by byte.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"

using namespace se02;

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
        {
            layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { d.id, 1 }, d.name, d.minV, d.maxV, d.defV));
        }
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

    rescanBanks();
    if (! selectPatch (BankA, 1)) initPatch();
}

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
    // parameter updates from MIDI go through the host-visible parameter
    auto* p = paramPtrs[(size_t) idx];
    const float plain = d.choices ? (float) (raw - d.minV) : (float) raw;
    p->setValueNotifyingHost (p->convertTo0to1 (plain));
    engine.setParam (idx, (float) raw);
}

void SE02Processor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        if (mode.load() == ModeSeq && seq.keyDown (m.getNoteNumber())) return;
        engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
        lastPlayedNote = m.getNoteNumber();
    }
    else if (m.isNoteOff())
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        if (mode.load() == ModeSeq && seq.keyUp (m.getNoteNumber())) return;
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

void SE02Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    applyParamsToEngine();

    // host transport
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

    {
        const juce::ScopedLock l (panelMidiLock);
        if (! panelMidi.isEmpty())
        {
            midi.addEvents (panelMidi, 0, -1, 0);
            panelMidi.clear();
        }
    }

    // collect sequencer events
    struct Ev { int offset; SeqEvent e; };
    juce::Array<Ev> seqEvents;
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        if (mode.load() == ModeSeq)
            seq.process (numSamples, currentSr, bpm, playing, ppq,
                         [&] (int off, const SeqEvent& e) { seqEvents.add ({ off, e }); });
    }

    auto* out = buffer.getWritePointer (0);
    int pos = 0;
    auto midiIt = midi.begin();
    int seqIdx = 0;
    while (pos < numSamples)
    {
        int next = numSamples;
        if (midiIt != midi.end()) next = std::min (next, juce::jmax (pos, (*midiIt).samplePosition));
        if (seqIdx < seqEvents.size()) next = std::min (next, juce::jmax (pos, seqEvents[seqIdx].offset));
        if (next > pos)
        {
            engine.process (out + pos, next - pos);
            pos = next;
        }
        while (midiIt != midi.end() && (*midiIt).samplePosition <= pos)
        {
            handleMidi ((*midiIt).getMessage());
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
            }
            ++seqIdx;
        }
        if (midiIt == midi.end() && seqIdx >= seqEvents.size() && pos < numSamples)
        {
            engine.process (out + pos, numSamples - pos);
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
juce::File SE02Processor::userFolder (int bank) const
{
    auto root = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("byte").getChildFile ("SE-02");
    static const char* names[] = { "Bank A", "Bank B", "Bank C", "User" };
    return root.getChildFile (names[juce::jlimit (0, 3, bank)]);
}

void SE02Processor::rescanBanks()
{
    for (auto& b : banks) b.clear();
    // bank A: embedded factory set first
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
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
        files.sort();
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
    return loadPrmText (f.loadFileAsString(), f.getFileNameWithoutExtension());
}

bool SE02Processor::selectPatch (int bank, int number)
{
    bank = juce::jlimit (0, NumBanks - 1, bank);
    const auto& list = banks[(size_t) bank];
    if (number < 1 || number > list.size()) return false;
    const auto& r = list.getReference (number - 1);
    const bool ok = r.embedded.isNotEmpty() ? loadPrmText (r.embedded, r.name) : loadPrmFile (r.file);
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
    auto saved = juce::String (writePrm (savedPatch));
    meta->setAttribute ("saved", saved);

    auto* sx = xml->createNewChildElement ("SE02Seq");
    const juce::SpinLock::ScopedLockType l (seqLock);
    const auto& pt = seq.pattern;
    sx->setAttribute ("prmParam", pt.prmParam);
    sx->setAttribute ("scale", pt.scale);
    sx->setAttribute ("shuffle", pt.shuffle);
    sx->setAttribute ("direction", pt.direction);
    sx->setAttribute ("first", pt.first);
    sx->setAttribute ("last", pt.last);
    sx->setAttribute ("tempo", pt.tempo);
    sx->setAttribute ("keyTrigger", pt.keyTrigger);
    sx->setAttribute ("sync", pt.sync);
    for (int i = 0; i < 16; ++i)
    {
        auto* st = sx->createNewChildElement ("Step");
        const auto& s = pt.steps[(size_t) i];
        st->setAttribute ("note", s.note);
        st->setAttribute ("on", s.on);
        st->setAttribute ("gate", s.gate);
        st->setAttribute ("glide", s.glide);
        st->setAttribute ("prm", s.prm);
    }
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
        se02::Patch p;
        if (parsePrm (meta->getStringAttribute ("saved").toStdString(), p)) savedPatch = p;
    }
    if (auto* sx = xml->getChildByName ("SE02Seq"))
    {
        const juce::SpinLock::ScopedLockType l (seqLock);
        auto& pt = seq.pattern;
        pt.prmParam = sx->getIntAttribute ("prmParam", -1);
        pt.scale = sx->getIntAttribute ("scale", 0);
        pt.shuffle = sx->getIntAttribute ("shuffle", 0);
        pt.direction = sx->getIntAttribute ("direction", 0);
        pt.first = sx->getIntAttribute ("first", 1);
        pt.last = sx->getIntAttribute ("last", 16);
        pt.tempo = sx->getIntAttribute ("tempo", 120);
        pt.keyTrigger = sx->getIntAttribute ("keyTrigger", 0);
        pt.sync = sx->getIntAttribute ("sync", 1);
        int i = 0;
        for (auto* st : sx->getChildWithTagNameIterator ("Step"))
        {
            if (i >= 16) break;
            auto& s = pt.steps[(size_t) i++];
            s.note = st->getIntAttribute ("note", 48);
            s.on = st->getBoolAttribute ("on", true);
            s.gate = st->getIntAttribute ("gate", 50);
            s.glide = st->getBoolAttribute ("glide", false);
            s.prm = st->getIntAttribute ("prm", -1);
        }
    }
    xml->deleteAllChildElementsWithTagName ("SE02Meta");
    xml->deleteAllChildElementsWithTagName ("SE02Seq");
    if (xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* SE02Processor::createEditor() { return new SE02Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SE02Processor(); }

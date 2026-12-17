#include "PluginProcessor.h"

#if ! RK61_HEADLESS
 #include "PluginEditor.h"
#endif

namespace rk61
{
PluginProcessor::PluginProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "RK61_STATE", createParameterLayout())
{
    auto get = [this] (const juce::String& id)
    {
        auto* p = apvts.getRawParameterValue (id);
        jassert (p != nullptr);   // un ID mal escrito se detecta aquí en Debug
        return p;
    };

    masterGainDb = get (ParamIDs::masterGain);
    velCurve     = get (ParamIDs::velCurve);
    pbRange      = get (ParamIDs::pitchBendRange);
    voiceMode    = get (ParamIDs::voiceMode);
    glideTime    = get (ParamIDs::glideTime);
    glideMode    = get (ParamIDs::glideMode);

    macro1 = get (ParamIDs::macro1);
    macro2 = get (ParamIDs::macro2);
    for (int i = 0; i < numModSlots; ++i)
    {
        modPointers[(size_t) i].source      = get (ParamIDs::modSlot (i, ParamIDs::M::source));
        modPointers[(size_t) i].destination = get (ParamIDs::modSlot (i, ParamIDs::M::destination));
        modPointers[(size_t) i].amount      = get (ParamIDs::modSlot (i, ParamIDs::M::amount));
    }

    fxPointers.chorusOn = get (ParamIDs::chorusOn);       fxPointers.chorusMode = get (ParamIDs::chorusMode);
    fxPointers.chorusMix = get (ParamIDs::chorusMix);
    fxPointers.modRate = get (ParamIDs::modRate);         fxPointers.modFeedback = get (ParamIDs::modFeedback);
    fxPointers.delayOn = get (ParamIDs::delayOn);         fxPointers.delayTime = get (ParamIDs::delayTime);
    fxPointers.delayFeedback = get (ParamIDs::delayFeedback); fxPointers.delayMix = get (ParamIDs::delayMix);
    fxPointers.reverbOn = get (ParamIDs::reverbOn);       fxPointers.reverbSize = get (ParamIDs::reverbSize);
    fxPointers.reverbDecay = get (ParamIDs::reverbDecay); fxPointers.reverbTone = get (ParamIDs::reverbTone);
    fxPointers.reverbMix = get (ParamIDs::reverbMix);
    fxPointers.eqLow = get (ParamIDs::eqLow);             fxPointers.eqMid = get (ParamIDs::eqMid);
    fxPointers.eqHigh = get (ParamIDs::eqHigh);
    fxPointers.leslieOn = get (ParamIDs::leslieOn);       fxPointers.leslieSpeed = get (ParamIDs::leslieSpeed);
    fxPointers.leslieDrive = get (ParamIDs::leslieDrive); fxPointers.leslieMix = get (ParamIDs::leslieMix);
    fxPointers.drive = get (ParamIDs::drive);

    for (int i = 0; i < maxPartials; ++i)
    {
        namespace P = ParamIDs::P;
        auto id = [i] (const char* suffix) { return ParamIDs::partial (i, suffix); };
        auto& pp = partialPointers[(size_t) i];

        pp.active = get (id (P::active));         pp.level = get (id (P::level));
        pp.pan = get (id (P::pan));               pp.tune = get (id (P::tune));
        pp.fine = get (id (P::fine));
        pp.wave = get (id (P::oscWave));          pp.pulseWidth = get (id (P::pulseWidth));
        pp.unison = get (id (P::unison));         pp.detune = get (id (P::detune));
        pp.spread = get (id (P::spread));         pp.sync = get (id (P::sync));
        pp.fltType = get (id (P::fltType));       pp.cutoff = get (id (P::fltCutoff));
        pp.resonance = get (id (P::fltRes));      pp.fltEnv = get (id (P::fltEnv));
        pp.keyTrack = get (id (P::fltKey));       pp.fltVel = get (id (P::fltVel));
        pp.fltA = get (id (P::fltAttack));        pp.fltD = get (id (P::fltDecay));
        pp.fltS = get (id (P::fltSustain));       pp.fltR = get (id (P::fltRelease));
        pp.ampA = get (id (P::ampAttack));        pp.ampD = get (id (P::ampDecay));
        pp.ampS = get (id (P::ampSustain));       pp.ampR = get (id (P::ampRelease));
        pp.ampVel = get (id (P::ampVel));
        pp.lfoWave = get (id (P::lfoWave));       pp.lfoRate = get (id (P::lfoRate));
        pp.lfoDepth = get (id (P::lfoDepth));     pp.lfoDest = get (id (P::lfoDest));
        pp.lfoDelay = get (id (P::lfoDelay));     pp.lfoWheel = get (id (P::lfoWheel));
        pp.mode = get (id (P::mode));             pp.pnHard = get (id (P::pnHard));
        pp.pnDecay = get (id (P::pnDecay));       pp.pnDetune = get (id (P::pnDetune));
        pp.pnInharm = get (id (P::pnInharm));     pp.pnThump = get (id (P::pnThump));
        pp.pnBody = get (id (P::pnBody));         pp.pnWidth = get (id (P::pnWidth));
        pp.pnReso = get (id (P::pnReso));         pp.pnRoom = get (id (P::pnRoom));
        pp.pnRevMix = get (id (P::pnRevMix));     pp.pnRevLen = get (id (P::pnRevLen));
        pp.fmAlg = get (id (P::fmAlg));           pp.fmFb = get (id (P::fmFb));
        pp.fmKey = get (id (P::fmKey));
        pp.epType = get (id (P::epType));         pp.epBell = get (id (P::epBell));
        pp.epBark = get (id (P::epBark));         pp.epTone = get (id (P::epTone));
        pp.epDecay = get (id (P::epDecay));       pp.epTremRate = get (id (P::epTremRate));
        pp.epTremDepth = get (id (P::epTremDepth));
        pp.stPick = get (id (P::stPick));         pp.stPos = get (id (P::stPos));
        pp.stDamp = get (id (P::stDamp));         pp.stDecay = get (id (P::stDecay));
        pp.stStiff = get (id (P::stStiff));       pp.stNoise = get (id (P::stNoise));
        pp.mdType = get (id (P::mdType));         pp.mdHard = get (id (P::mdHard));
        pp.mdDecay = get (id (P::mdDecay));       pp.mdDamp = get (id (P::mdDamp));
        pp.mdPos = get (id (P::mdPos));           pp.mdMotRate = get (id (P::mdMotRate));
        pp.mdMotDepth = get (id (P::mdMotDepth));
        for (int d = 0; d < 9; ++d)
            pp.ogDb[(size_t) d] = get (ParamIDs::partial (i, P::ogDrawbar (d)));
        pp.ogPerc = get (id (P::ogPerc));         pp.ogPercFast = get (id (P::ogPercFast));
        pp.ogClick = get (id (P::ogClick));       pp.ogVib = get (id (P::ogVib));
        for (int op = 0; op < 4; ++op)
        {
            auto fid = [&] (const char* s) { return ParamIDs::partial (i, P::fmOp (op, s)); };
            auto& o = pp.fmOps[(size_t) op];
            o.ratio = get (fid (P::FM::ratio));   o.level = get (fid (P::FM::level));   o.vel = get (fid (P::FM::vel));
            o.a = get (fid (P::FM::attack));      o.d = get (fid (P::FM::decay));
            o.s = get (fid (P::FM::sustain));     o.r = get (fid (P::FM::release));
        }
    }
    // MIDI Learn (D-076): tabla de parámetros y mapa guardado del usuario.
    for (auto* base : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (base);
            ranged != nullptr && (int) mappable.size() < MidiLearnMap::maxParams)
        {
            mapIndex[ranged->getParameterID()] = (int) mappable.size();
            mappable.push_back (ranged);
        }
    voiceManager.setLearnMap (&midiMap);
    if (persistMidiMap)
        if (auto xml = juce::XmlDocument::parse (getMidiMapFile()))
            loadMidiMapXml (*xml);
    midiMap.takeDirty();

    startTimerHz (20);
}

int PluginProcessor::getMapIndex (const juce::String& paramId) const
{
    const auto it = mapIndex.find (paramId);
    return it == mapIndex.end() ? -1 : it->second;
}

juce::File PluginProcessor::getMidiMapFile()
{
    return PresetManager::getUserPresetFolder().getParentDirectory().getChildFile ("midi_map.xml");
}

std::unique_ptr<juce::XmlElement> PluginProcessor::createMidiMapXml() const
{
    auto xml = std::make_unique<juce::XmlElement> ("RK61MidiMap");
    xml->setAttribute ("version", 1);
    for (int key = 0; key < MidiLearnMap::numSlots; ++key)
    {
        const int index = midiMap.getSlot (key);
        if (index >= 0 && index < (int) mappable.size())
        {
            auto* e = xml->createNewChildElement ("Map");
            e->setAttribute ("channel", key / 128 + 1);
            e->setAttribute ("cc", key % 128);
            e->setAttribute ("param", mappable[(size_t) index]->getParameterID());
        }
    }
    return xml;
}

void PluginProcessor::loadMidiMapXml (const juce::XmlElement& xml)
{
    if (! xml.hasTagName ("RK61MidiMap"))
        return;
    midiMap.clearAll();
    for (auto* e : xml.getChildWithTagNameIterator ("Map"))
        if (const int index = getMapIndex (e->getStringAttribute ("param")); index >= 0)
            midiMap.set (e->getIntAttribute ("channel"), e->getIntAttribute ("cc"), index);
}

void PluginProcessor::saveMidiMapFile() const
{
    if (! persistMidiMap)
        return;
    const auto file = getMidiMapFile();
    file.getParentDirectory().createDirectory();
    if (auto xml = createMidiMapXml())
        xml->writeTo (file);
}

namespace
{
    // Botones de categoría del GO:KEYS 3 (D-059). Cada uno manda el Program Change de su categoría
    // de sonidos internos; se reconoce por el tramo (banco LSB × 128 + programa, programa desde 0).
    enum class KeyButton { None, Piano, EPiano, Strings, Synth, Other };

    KeyButton classifyButton (int value) noexcept
    {
        constexpr int b96 = 96 * 128, b97 = 97 * 128;
        if (value >= b96 && value <= b96 + 20)        return KeyButton::Piano;     // 96:1–21
        if (value >= b96 + 21 && value <= b96 + 38)   return KeyButton::EPiano;    // 96:22–39
        if (value >= b96 + 39 && value <= b96 + 52)   return KeyButton::Strings;   // 96:40–53
        if (value >= b96 + 53 && value <= b97 + 68)   return KeyButton::Synth;     // 96:54–97:69
        if (value >= b97 + 69 && value <= b97 + 127)  return KeyButton::Other;     // 97:70…
        return KeyButton::None;
    }

    // Lo que manda cada botón al pulsarlo (el primer sonido de su categoría en el teclado).
    bool isButtonStart (int value) noexcept
    {
        constexpr int b96 = 96 * 128, b97 = 97 * 128;
        return value == b96 || value == b96 + 21 || value == b96 + 39 || value == b96 + 53 || value == b97 + 69;
    }
}

void PluginProcessor::pollProgramChange()
{
    // El dial y las flechas del GO:KEYS 3 mandan el número del sonido interno del teclado, que no
    // tiene que ver con el banco del RK-61. Un paso de ±1 es el dial: preset siguiente o anterior.
    // Un salto mayor (o repetir el mismo número) es un botón de categoría (D-059):
    //   Piano   → Piano → Keys → Organ        E.Piano → E.Piano → Mallet
    //   Strings → Pad → Strings → Brass → Poly → Lead → Pluck → Bass
    //   (pulsarlo otra vez pasa a la siguiente categoría de su grupo)
    //   Synth   → Reverb on/off                Other   → Leslie on/off
    // La clasificación se hace mensaje a mensaje en VoiceManager; aquí solo se actúa (hilo de mensajes).
    // El primer Program Change solo sincroniza, salvo que sea justo el de un botón.
    auto& mon = voiceManager.getMonitor();
    if (const int steps = mon.dialSteps.exchange (0); steps != 0)
        presetManager.loadAdjacent (steps);

    // MIDI Learn (D-076): aplica los CC asignados y guarda el mapa si cambió.
    midiMap.drainPending ((int) mappable.size(), [this] (int index, int value)
    {
        mappable[(size_t) index]->setValueNotifyingHost ((float) value / 127.0f);
    });
    if (midiMap.takeDirty())
        saveMidiMapFile();

    // CC74 (brillo) y CC71 (resonancia) → Macro 1 y Macro 2 (D-075). Solo se aplica un valor nuevo, así que cargar
    // un preset no se pisa mientras no se toque el knob.
    for (auto [cc, id] : { std::pair<std::atomic<int>*, const char*> { &mon.cc74, ParamIDs::macro1 },
                           std::pair<std::atomic<int>*, const char*> { &mon.cc71, ParamIDs::macro2 } })
        if (const int v = cc->exchange (-1); v >= 0)
            if (auto* p = apvts.getParameter (id))
                p->setValueNotifyingHost ((float) v / 127.0f);

    const int counter = mon.buttonCounter.load (std::memory_order_acquire);
    if (counter == lastProgramCounter)
        return;
    const bool first = lastProgramCounter == 0 && lastProgram < 0;
    lastProgramCounter = counter;
    const int program = mon.buttonValue.load();
    lastProgram = program;
    if (first && ! isButtonStart (program))
        return;   // primer mensaje: solo sincroniza

    auto toggle = [this] (const char* id)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
    };
    auto cycle = [this] (std::initializer_list<const char*> group)
    {
        // Si ya estamos en una categoría del grupo, pasar a la siguiente; si no, a la primera.
        const juce::StringArray cats (group.begin(), (int) group.size());
        const auto& bank = presetManager.getBank();
        const int cur = presetManager.getCurrentIndex();
        const int at = cur >= 0 ? cats.indexOf (bank[cur].category) : -1;
        const int start = at < 0 ? 0 : at + 1;
        for (int k = 0; k < cats.size(); ++k)            // salta categorías vacías
            if (presetManager.loadFirstOfCategory (cats[(start + k) % cats.size()]))
                return;
    };

    switch (classifyButton (program))
    {
        case KeyButton::Piano:   cycle ({ "Piano", "Keys", "Organ" }); break;
        case KeyButton::EPiano:  cycle ({ "E.Piano", "Mallet" }); break;
        case KeyButton::Strings: cycle ({ "Pad", "Strings", "Brass", "Hits", "Poly", "Lead", "Pluck", "Bass" }); break;   // cambiado por el usuario
        case KeyButton::Synth:   toggle (ParamIDs::reverbOn); break;
        case KeyButton::Other:   toggle (ParamIDs::leslieOn); break;
        case KeyButton::None:    break;
    }
}

void PluginProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    voiceManager.prepare (sampleRate, juce::jmax (samplesPerBlock, 512));
    soundedNote.fill (-1);
    masterGain.reset (sampleRate, 0.02);
    limiter.prepare (sampleRate, getTotalNumOutputChannels());
    setLatencySamples (limiter.getLatencySamples());   // el DAW compensa los 1,5 ms
    outputMeter.prepare (sampleRate);
    masterFx.prepare (sampleRate);
    // Los envíos cubren el bloque entero; si un anfitrión manda bloques mayores, se trocean abajo.
    sendReso.assign ((size_t) juce::jmax (samplesPerBlock, 4096), 0.0f);
    sendRoom.assign (sendReso.size(), 0.0f);
    pianoSpace.prepare (sampleRate, (int) sendReso.size());
    masterGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (masterGainDb->load(), -60.0f));
    updateParameters();
}

void PluginProcessor::releaseResources()
{
    voiceManager.reset();
    limiter.reset();
    outputMeter.reset();
    masterFx.reset();
    pianoSpace.reset();
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void PluginProcessor::updateParameters()
{
    GlobalSettings g;
    g.velocityCurve  = (VelocityCurve) juce::roundToInt (velCurve->load());
    g.pitchBendRange = juce::roundToInt (pbRange->load());
    g.voiceMode      = (VoiceMode) juce::roundToInt (voiceMode->load());
    g.glideTimeMs    = glideTime->load();
    g.glideMode      = (GlideMode) juce::roundToInt (glideMode->load());
    voiceManager.setGlobalSettings (g);

    for (int i = 0; i < maxPartials; ++i)
    {
        const auto& src = partialPointers[(size_t) i];
        auto& p = voiceParams.partials[(size_t) i];

        p.active      = src.active->load() > 0.5f;
        p.levelGain   = juce::Decibels::decibelsToGain (src.level->load(), -60.0f);
        p.pan         = src.pan->load();
        p.tuneSemis   = src.tune->load() + src.fine->load() / 100.0f;

        p.wave        = (dsp::Waveform) juce::roundToInt (src.wave->load());
        p.pulseWidth  = src.pulseWidth->load();
        p.unison      = juce::roundToInt (src.unison->load());
        p.detuneCents = src.detune->load();
        p.spread      = src.spread->load();
        p.syncSemis   = src.sync->load();

        p.filterType      = (dsp::FilterType) juce::roundToInt (src.fltType->load());
        p.cutoffHz        = src.cutoff->load();
        p.resonance       = src.resonance->load();
        p.filterEnvAmount = src.fltEnv->load();
        p.keyTrack        = src.keyTrack->load();
        p.velToCutoff     = src.fltVel->load();
        p.fltAttackMs  = src.fltA->load();  p.fltDecayMs = src.fltD->load();
        p.fltSustain   = src.fltS->load();  p.fltReleaseMs = src.fltR->load();

        p.ampAttackMs  = src.ampA->load();  p.ampDecayMs = src.ampD->load();
        p.ampSustain   = src.ampS->load();  p.ampReleaseMs = src.ampR->load();
        p.velToLevel   = src.ampVel->load();

        p.lfoWave    = (dsp::LfoWave) juce::roundToInt (src.lfoWave->load());
        p.lfoRateHz  = src.lfoRate->load();
        p.lfoDepth   = src.lfoDepth->load();
        p.lfoDest    = (LfoDest) juce::roundToInt (src.lfoDest->load());
        p.lfoDelayMs = src.lfoDelay->load();
        p.lfoWheel   = src.lfoWheel->load();

        p.mode       = (PartialMode) juce::roundToInt (src.mode->load());
        p.piano.hardness      = src.pnHard->load();
        p.piano.decayScale    = src.pnDecay->load();
        p.piano.detuneCents   = src.pnDetune->load();
        p.piano.inharmonicity = src.pnInharm->load();
        p.piano.thump         = src.pnThump->load();
        p.piano.body          = src.pnBody->load();
        p.piano.width         = src.pnWidth->load();
        p.piano.reverseMix    = src.pnRevMix->load();
        p.piano.reverseLength = src.pnRevLen->load();
        p.pianoReso           = src.pnReso->load();
        p.pianoRoom           = src.pnRoom->load();

        p.ep.type       = juce::roundToInt (src.epType->load());
        p.ep.bell       = src.epBell->load();
        p.ep.bark       = src.epBark->load();
        p.ep.tone       = src.epTone->load();
        p.ep.decayScale = src.epDecay->load();
        p.ep.tremRateHz = src.epTremRate->load();
        p.ep.tremDepth  = src.epTremDepth->load();
        p.ep.tremPhase  = epTremPhase[(size_t) i];

        p.str.pick       = src.stPick->load();
        p.str.position   = src.stPos->load();
        p.str.damping    = src.stDamp->load();
        p.str.decayScale = src.stDecay->load();
        p.str.stiffness  = src.stStiff->load();
        p.str.noise      = src.stNoise->load();

        p.md.type        = juce::roundToInt (src.mdType->load());
        p.md.hardness    = src.mdHard->load();
        p.md.decayScale  = src.mdDecay->load();
        p.md.damping     = src.mdDamp->load();
        p.md.position    = src.mdPos->load();
        p.md.motorRateHz = src.mdMotRate->load();
        p.md.motorDepth  = src.mdMotDepth->load();
        p.md.motorPhase  = mdMotorPhase[(size_t) i];

        for (size_t d = 0; d < 9; ++d)
            p.organ.drawbars[d] = src.ogDb[d]->load();
        p.organ.percussion   = juce::roundToInt (src.ogPerc->load());
        p.organ.percFast     = src.ogPercFast->load() > 0.5f;
        p.organ.click        = src.ogClick->load();
        p.organ.vibrato      = juce::roundToInt (src.ogVib->load());
        p.organ.scannerPhase = ogScannerPhase;

        p.fm.algorithm = juce::roundToInt (src.fmAlg->load());
        p.fm.feedback  = src.fmFb->load();
        p.fm.keyScale  = src.fmKey->load();
        for (size_t op = 0; op < 4; ++op)
        {
            const auto& s = src.fmOps[op];
            auto& d = p.fm.op[op];
            d.ratio = s.ratio->load();  d.level = s.level->load();  d.velSens = s.vel->load();
            d.attackMs = s.a->load();   d.decayMs = s.d->load();
            d.sustain = s.s->load();    d.releaseMs = s.r->load();
        }
    }
    voiceParams.mod.macro1 = macro1->load();
    voiceParams.mod.macro2 = macro2->load();
    for (int i = 0; i < numModSlots; ++i)
    {
        auto& slot = voiceParams.mod.slots[(size_t) i];
        slot.source      = (ModSource) juce::roundToInt (modPointers[(size_t) i].source->load());
        slot.destination = (ModDest) juce::roundToInt (modPointers[(size_t) i].destination->load());
        slot.amount      = modPointers[(size_t) i].amount->load();
    }
    voiceManager.setVoiceParams (voiceParams);

    MasterFxParams fx;
    fx.chorusOn      = fxPointers.chorusOn->load() > 0.5f;
    fx.chorusMode    = (fx::Chorus::Mode) juce::roundToInt (fxPointers.chorusMode->load());
    fx.chorusMix     = fxPointers.chorusMix->load();
    fx.modRateHz     = fxPointers.modRate->load();
    fx.modFeedback   = fxPointers.modFeedback->load();
    fx.delayOn       = fxPointers.delayOn->load() > 0.5f;
    fx.delayTimeMs   = fxPointers.delayTime->load();
    fx.delayFeedback = fxPointers.delayFeedback->load();
    fx.delayMix      = fxPointers.delayMix->load();
    fx.reverbOn      = fxPointers.reverbOn->load() > 0.5f;
    fx.reverbSize    = fxPointers.reverbSize->load();
    fx.reverbDecay   = fxPointers.reverbDecay->load();
    fx.reverbTone    = fxPointers.reverbTone->load();
    fx.reverbMix     = fxPointers.reverbMix->load();
    // Leslie: Lento / Rápido / con la rueda (mitad hacia arriba = rápido).
    fx.leslieOn    = fxPointers.leslieOn->load() > 0.5f;
    {
        const int speed = juce::roundToInt (fxPointers.leslieSpeed->load());
        fx.leslieFast = speed == 1 || (speed == 2 && voiceManager.getMonitor().modWheel.load() >= 64);
    }
    fx.leslieDrive = fxPointers.leslieDrive->load();
    fx.leslieMix   = fxPointers.leslieMix->load();
    fx.drive         = fxPointers.drive->load();
    fx.eqLowDb       = fxPointers.eqLow->load();
    fx.eqMidDb       = fxPointers.eqMid->load();
    fx.eqHighDb      = fxPointers.eqHigh->load();
    masterFx.setParameters (fx);

    masterGain.setTargetValue (juce::Decibels::decibelsToGain (masterGainDb->load(), -60.0f));
}

// Teclado en pantalla: notas de la cola y último valor de la rueda de pitch bend.
void PluginProcessor::drainUiEvents()
{
    const int bend = uiPitchBendPending.exchange (-1, std::memory_order_relaxed);
    if (bend >= 0)
        handleIncomingMidi (juce::MidiMessage::pitchWheel (1, bend));

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    uiFifo.prepareToRead (uiFifo.getNumReady(), start1, size1, start2, size2);
    for (int i = 0; i < size1 + size2; ++i)
    {
        const auto& e = uiEvents[(size_t) (i < size1 ? start1 + i : start2 + (i - size1))];
        handleIncomingMidi (e.on ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) juce::jlimit (1, 127, e.velocity))
                                 : juce::MidiMessage::noteOff (1, e.note));
    }
    uiFifo.finishedRead (size1 + size2);
}

// Transposición por octavas: la nota se desplaza al pulsarla y se suelta con el mismo desplazamiento.
void PluginProcessor::handleIncomingMidi (const juce::MidiMessage& m)
{
    if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        soundedNote.fill (-1);
        heldNotesLo.store (0, std::memory_order_relaxed);
        heldNotesHi.store (0, std::memory_order_relaxed);
    }

    if (m.isNoteOn())
    {
        const int n = m.getNoteNumber();
        setNoteHeld (n, true);
        const int out = n + 12 * transposeOctaves.load (std::memory_order_relaxed);
        if (out < 0 || out > 127)
        {
            soundedNote[(size_t) n] = -2;            // fuera de rango: no suena
            return;
        }
        soundedNote[(size_t) n] = out;
        voiceManager.handleMidiMessage (out == n ? m : juce::MidiMessage::noteOn (m.getChannel(), out, m.getVelocity()));
        return;
    }

    if (m.isNoteOff())
    {
        const int n = m.getNoteNumber();
        setNoteHeld (n, false);
        const int out = soundedNote[(size_t) n];
        soundedNote[(size_t) n] = -1;
        if (out == -2)
            return;                                   // su nota de inicio se descartó
        voiceManager.handleMidiMessage (out < 0 || out == n ? m : juce::MidiMessage::noteOff (m.getChannel(), out, m.getVelocity()));
        return;
    }

    voiceManager.handleMidiMessage (m);
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    buffer.clear();

    if (panicRequested.exchange (false))
    {
        voiceManager.panic();
        pianoSpace.reset();
        soundedNote.fill (-1);
        heldNotesLo.store (0, std::memory_order_relaxed);
        heldNotesHi.store (0, std::memory_order_relaxed);
    }

    updateParameters();

    // Avanza la fase global del trémolo del E.Piano (las notas nuevas arrancan desde ella).
    if (const double sr = getSampleRate(); sr > 0.0)
        for (int i = 0; i < maxPartials; ++i)
        {
            auto& ph = epTremPhase[(size_t) i];
            ph += (double) voiceParams.partials[(size_t) i].ep.tremRateHz * numSamples / sr;
            ph -= std::floor (ph);
            if (i == 0)
            {
                ogScannerPhase += 6.86 * numSamples / sr;
                ogScannerPhase -= std::floor (ogScannerPhase);
            }
            auto& mp = mdMotorPhase[(size_t) i];
            mp += (double) voiceParams.partials[(size_t) i].md.motorRateHz * numSamples / sr;
            mp -= std::floor (mp);
        }

    // Envíos al espacio del piano (solo si caben: sendReso se dimensiona en prepareToPlay).
    const bool sends = (size_t) numSamples <= sendReso.size();
    float* resoPtr = sends ? sendReso.data() : nullptr;
    float* roomPtr = sends ? sendRoom.data() : nullptr;
    if (sends)
    {
        std::fill (sendReso.begin(), sendReso.begin() + numSamples, 0.0f);
        std::fill (sendRoom.begin(), sendRoom.begin() + numSamples, 0.0f);
    }

    // Notas y pitch bend del teclado en pantalla: entran al principio del bloque.
    drainUiEvents();

    // MIDI con precisión de muestra: se renderiza hasta cada evento y se aplica.
    int position = 0;
    for (const auto metadata : midi)
    {
        const int eventPos = juce::jlimit (0, numSamples, metadata.samplePosition);

        if (eventPos > position)
        {
            voiceManager.renderNextBlock (buffer, position, eventPos - position, resoPtr, roomPtr);
            position = eventPos;
        }

        handleIncomingMidi (metadata.getMessage());
    }

    if (position < numSamples)
        voiceManager.renderNextBlock (buffer, position, numSamples - position, resoPtr, roomPtr);

    // Espacio del piano: resonancia por simpatía / del pedal y sala (Fase 12).
    if (sends && buffer.getNumChannels() > 1)
        pianoSpace.process (sendReso.data(), sendRoom.data(), buffer.getWritePointer (0), buffer.getWritePointer (1),
                            numSamples, voiceManager.getPedal(),
                            [this] (int note) { return voiceManager.isKeyHeld (note); });

    // Efectos master: Chorus → Delay → Reverb → EQ.
    masterFx.process (buffer, numSamples);

    // Volumen general suavizado.
    masterGain.applyGain (buffer, numSamples);

    // Limitador de seguridad con look-ahead (techo -0,3 dBFS). Ajustes y medidor en la Fase 3.
    limiter.process (buffer.getWritePointer (0),
                     buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr, numSamples);

    // Reducción máxima del limitador desde la última lectura de la UI.
    const float blockMinGain = limiter.getLastMinGain();
    float current = limiterMinGain.load (std::memory_order_relaxed);
    while (blockMinGain < current && ! limiterMinGain.compare_exchange_weak (current, blockMinGain, std::memory_order_relaxed)) {}

    // Medidor de salida: pico y LUFS (ITU-R BS.1770).
    outputMeter.process (buffer.getReadPointer (0),
                         buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : nullptr, numSamples);

    scope.push (buffer.getReadPointer (0), buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : nullptr, numSamples);

    voiceManager.getMonitor().activeVoices = voiceManager.getActiveVoiceCount();
}

// -------------------------------------------------------------------------------------
//  Editor
// -------------------------------------------------------------------------------------
juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
   #if RK61_HEADLESS
    return nullptr;
   #else
    return new PluginEditor (*this);
   #endif
}

bool PluginProcessor::hasEditor() const
{
   #if RK61_HEADLESS
    return false;
   #else
    return true;
   #endif
}

// -------------------------------------------------------------------------------------
//  Estado (DAW) — mismo formato que los presets
// -------------------------------------------------------------------------------------
void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = presetManager.createStateXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        presetManager.applyStateXml (*xml);
}
}

#if ! RK61_HEADLESS
// Punto de entrada que usan los wrappers de JUCE (Standalone / VST3).
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new rk61::PluginProcessor();
}
#endif

#include "PartialEditorComponent.h"
#include "ThemeColors.h"
#include <BinaryData.h>

namespace rk61
{
namespace P = ParamIDs::P;
using Size = StealthKnob::Size;

PartialEditorComponent::PartialEditorComponent (PluginProcessor& p)
    : processor (p), filterCurve (p), envView (p), waveView (p)
{
    addAndMakeVisible (filterCurve);
    addAndMakeVisible (envView);
    addAndMakeVisible (waveView);
    setPartial (0);
}

juce::RangedAudioParameter& PartialEditorComponent::param (const juce::String& suffix) const
{
    auto* prm = processor.getState().getParameter (ParamIDs::partial (partial, suffix));
    jassert (prm != nullptr);
    return *prm;
}

StealthKnob& PartialEditorComponent::knob (const juce::String& suffix, const juce::String& label, Size size)
{
    auto k = std::make_unique<StealthKnob> (param (suffix), label, size);
    auto& ref = *k;
    addAndMakeVisible (ref);
    owned.push_back (std::move (k));
    return ref;
}

StealthCombo& PartialEditorComponent::combo (const juce::String& suffix)
{
    auto c = std::make_unique<StealthCombo> (param (suffix));
    auto& ref = *c;
    addAndMakeVisible (ref);
    owned.push_back (std::move (c));
    return ref;
}

void PartialEditorComponent::refreshVisuals()
{
    if (filterCurve.isVisible()) filterCurve.refresh();
    if (envView.isVisible())     envView.refresh();
    if (waveView.isVisible())    waveView.refresh();
}

void PartialEditorComponent::setPartial (int index)
{
    partial = juce::jlimit (0, maxPartials - 1, index);
    filterCurve.setPartial (partial);
    envView.setPartial (partial);
    waveView.setPartial (partial);

    waveWatch.reset();
    unisonWatch.reset();
    modeWatch.reset();
    owned.clear();
    oscKnobs.clear(); pianoKnobs.clear(); epKnobs.clear(); strKnobs.clear(); mdKnobs.clear(); ogDrawbars.clear(); fmGlobal.clear(); filterKnobs.clear(); ampEnv.clear(); filterEnv.clear(); lfoKnobs.clear();
    for (auto& v : fmOps)
        v.clear();

    // OSCILLATOR / PIANO
    engine = &combo (P::mode);
    wave = &combo (P::oscWave);
    oscKnobs = { &knob (P::tune, "Tune"), &knob (P::fine, "Fine"), &knob (P::pan, "Pan"),
                 &knob (P::unison, "Unison"), &knob (P::detune, "Detune"), &knob (P::spread, "Spread"),
                 &knob (P::pulseWidth, "Pulse W"), &knob (P::sync, "Sync") };
    pianoKnobs = { &knob (P::pnHard, "Hardness"), &knob (P::pnDecay, "Decay"), &knob (P::pnBody, "Body"),
                   &knob (P::pnDetune, "Strings"), &knob (P::pnInharm, "Inharm"), &knob (P::pnThump, "Hammer"),
                   &knob (P::pnWidth, "Width"),
                   // Fase 12 (D-061): espacio del piano y Reverse (estos dos, pequeños en línea).
                   &knob (P::pnReso, "Resonance"), &knob (P::pnRoom, "Room"),
                   &knob (P::pnRevMix, "Reverse", Size::Inline), &knob (P::pnRevLen, "Length", Size::Inline) };

    // E.Piano (Fase 7)
    epType = &combo (P::epType);
    epKnobs = { &knob (P::epBell, "Bell"), &knob (P::epBark, "Bark"), &knob (P::epTone, "Tone"),
                &knob (P::epDecay, "Decay"), &knob (P::epTremRate, "Trem Rate"), &knob (P::epTremDepth, "Trem Depth") };

    // String (Fase 9)
    strKnobs = { &knob (P::stPick, "Pick"), &knob (P::stPos, "Position"), &knob (P::stDamp, "Damping"),
                 &knob (P::stDecay, "Decay"), &knob (P::stStiff, "Stiff"), &knob (P::stNoise, "Noise") };

    // Modal (Fase 11)
    mdType = &combo (P::mdType);
    mdKnobs = { &knob (P::mdHard, "Mallet"), &knob (P::mdDecay, "Decay"), &knob (P::mdDamp, "Damping"),
                &knob (P::mdPos, "Position"), &knob (P::mdMotRate, "Motor Rate"), &knob (P::mdMotDepth, "Motor") };

    // Organ (Fase 11b)
    {
        static const char* feet[9] = { "16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'" };
        using T = StealthDrawbar::Tone;
        const T tones[9] = { T::Brown, T::Brown, T::White, T::White, T::Black, T::White, T::Black, T::Black, T::White };
        for (int d = 0; d < 9; ++d)
        {
            auto bar = std::make_unique<StealthDrawbar> (param (P::ogDrawbar (d)), feet[d], tones[d]);
            ogDrawbars.push_back (bar.get());
            addAndMakeVisible (*bar);
            owned.push_back (std::move (bar));
        }
        ogPerc = &combo (P::ogPerc);
        ogVib = &combo (P::ogVib);
        auto fast = std::make_unique<StealthToggle> (param (P::ogPercFast), "Fast");
        ogPercFast = fast.get();
        addAndMakeVisible (*fast);
        owned.push_back (std::move (fast));
        ogClick = &knob (P::ogClick, "Click", Size::Tiny);
    }

    // FM (Fase 6)
    fmAlgorithm = &combo (P::fmAlg);
    fmGlobal = { &knob (P::fmFb, "Feedback", Size::Tiny), &knob (P::fmKey, "Key Scl", Size::Tiny) };
    for (int o = 0; o < 4; ++o)
    {
        namespace FM = P::FM;
        fmOps[(size_t) o] = { &knob (P::fmOp (o, FM::ratio), "Ratio", Size::Tiny), &knob (P::fmOp (o, FM::level), "Level", Size::Tiny),
                              &knob (P::fmOp (o, FM::vel), "Vel", Size::Tiny), &knob (P::fmOp (o, FM::attack), "A", Size::Tiny),
                              &knob (P::fmOp (o, FM::decay), "D", Size::Tiny), &knob (P::fmOp (o, FM::sustain), "S", Size::Tiny),
                              &knob (P::fmOp (o, FM::release), "R", Size::Tiny) };
    }

    // FILTER
    filterType = &combo (P::fltType);
    cutoff     = &knob (P::fltCutoff, "Cutoff", Size::Large);
    resonance  = &knob (P::fltRes, "Resonance", Size::Large);
    filterKnobs = { &knob (P::fltEnv, "Env Amt"), &knob (P::fltKey, "Key Trk"), &knob (P::fltVel, "Vel > Cut") };

    // ENVELOPES
    ampEnv    = { &knob (P::ampAttack, "A"), &knob (P::ampDecay, "D"), &knob (P::ampSustain, "S"),
                  &knob (P::ampRelease, "R"), &knob (P::ampVel, "Vel > Lvl") };
    filterEnv = { &knob (P::fltAttack, "A"), &knob (P::fltDecay, "D"), &knob (P::fltSustain, "S"), &knob (P::fltRelease, "R") };

    // LFO
    lfoWave = &combo (P::lfoWave);
    lfoDest = &combo (P::lfoDest);
    lfoKnobs = { &knob (P::lfoRate, "Rate"), &knob (P::lfoDepth, "Depth"), &knob (P::lfoDelay, "Delay"),
                 &knob (P::lfoWheel, "Wheel > LFO") };

    waveWatch = std::make_unique<juce::ParameterAttachment> (param (P::oscWave), [this] (float v)
    {
        currentWave = juce::roundToInt (v);
        updateEnablement();
    });
    unisonWatch = std::make_unique<juce::ParameterAttachment> (param (P::unison), [this] (float v)
    {
        currentUnison = juce::roundToInt (v);
        updateEnablement();
    });
    modeWatch = std::make_unique<juce::ParameterAttachment> (param (P::mode), [this] (float v)
    {
        currentMode = juce::roundToInt (v);
        updateEnablement();
        resized();
        repaint();
    });
    waveWatch->sendInitialUpdate();
    unisonWatch->sendInitialUpdate();
    modeWatch->sendInitialUpdate();

    resized();
    repaint();
}

void PartialEditorComponent::updateEnablement()
{
    if (oscKnobs.size() < 8 || pianoKnobs.size() < 11 || epKnobs.size() < 6 || strKnobs.size() < 6 || mdKnobs.size() < 6 || ampEnv.size() < 5)
        return;

    const bool piano = currentMode == (int) PartialMode::Piano;
    const bool fm = currentMode == (int) PartialMode::FM;
    const bool ep = currentMode == (int) PartialMode::EPiano;
    const bool str = currentMode == (int) PartialMode::String;
    const bool md = currentMode == (int) PartialMode::Modal;
    const bool og = currentMode == (int) PartialMode::Organ;
    const bool analog = ! piano && ! fm && ! ep && ! str && ! md && ! og;

    // Visibilidad según el motor.
    wave->setVisible (analog);
    for (int i = 3; i < 8; ++i)
        oscKnobs[(size_t) i]->setVisible (analog);
    epType->setVisible (ep);
    for (auto* k : epKnobs)
        k->setVisible (ep);
    for (auto* k : strKnobs)
        k->setVisible (str);
    mdType->setVisible (md);
    for (auto* k : mdKnobs)
        k->setVisible (md);
    for (auto* d : ogDrawbars)
        d->setVisible (og);
    ogPerc->setVisible (og);
    ogVib->setVisible (og);
    ogPercFast->setVisible (og);
    ogClick->setVisible (og);
    for (auto* k : pianoKnobs)
        k->setVisible (piano);
    fmAlgorithm->setVisible (fm);
    for (auto* k : fmGlobal)
        k->setVisible (fm);
    for (auto& ops : fmOps)
        for (auto* k : ops)
            k->setVisible (fm);
    for (auto* k : ampEnv)
        k->setVisible (! fm && ! og);
    filterCurve.setVisible (! fm && ! og);
    envView.setVisible (! fm && ! og);
    waveView.setVisible (! fm && ! og);

    // En modo Piano la caída la pone el modelo: Decay y Sustain de la envolvente no actúan.
    ampEnv[1]->setEnabled (analog || fm || og);
    ampEnv[2]->setEnabled (analog || fm || og);

    const bool noise = currentWave == (int) dsp::Waveform::Noise;
    oscKnobs[6]->setEnabled (currentWave == (int) dsp::Waveform::Square || currentWave >= (int) dsp::Waveform::PdSaw);   // Pulse W (en PD es la cantidad)
    oscKnobs[3]->setEnabled (! noise);                                          // Unison
    oscKnobs[4]->setEnabled (! noise && currentUnison > 1);                     // Detune
    oscKnobs[5]->setEnabled (! noise && currentUnison > 1);                     // Spread
    oscKnobs[7]->setEnabled (! noise);                                          // Sync
    for (int i = 3; i < 8; ++i)
        oscKnobs[(size_t) i]->repaint();
    ampEnv[1]->repaint();
    ampEnv[2]->repaint();
}

bool PartialEditorComponent::isWidePanelMode() const noexcept
{
    return currentMode == (int) PartialMode::FM || currentMode == (int) PartialMode::Organ;
}

void PartialEditorComponent::paint (juce::Graphics& g)
{
    using namespace Theme;
    const auto n = " " + juce::String (partial + 1);
    const bool fm = isWidePanelMode();
    const bool og = currentMode == (int) PartialMode::Organ;
    const juce::String titles[4] = { (currentMode == (int) PartialMode::Piano ? "Piano" : (currentMode == (int) PartialMode::EPiano ? "E.Piano" : (currentMode == (int) PartialMode::String ? "String" : (currentMode == (int) PartialMode::Modal ? "Modal" : "Oscillator")))) + n, "Filter (TVF)" + n, "Envelopes" + n, "LFO" + n };

    if (fm)
    {
        drawPanel (g, columns[0].getUnion (columns[1]), (og ? "Organ" : "FM") + n);
        drawPanel (g, columns[2], titles[1]);
        drawPanel (g, columns[3], titles[3]);
    }
    else
        for (int i = 0; i < 4; ++i)
            drawPanel (g, columns[(size_t) i], titles[i]);

    g.setFont (labelFont());
    g.setColour (textMuted);
    if (og)
    {
        g.drawText ("PERCUSSION", ogPercLabel, juce::Justification::centredLeft);
        g.drawText ("VIB / CHORUS", ogVibLabel, juce::Justification::centredLeft);
    }
    else if (fm)
        for (int o = 0; o < 4; ++o)
            g.drawText ("OP " + juce::String (o + 1) + (o == 3 ? " FB" : ""), fmOpLabels[(size_t) o], juce::Justification::centredLeft);
    if (! fm)
        g.drawText ("AMP", ampTitle, juce::Justification::centredLeft);
    g.drawText ("FILTER ENV", filterEnvTitle, juce::Justification::centredLeft);
    g.drawText ("WAVE", lfoWaveLabel, juce::Justification::centredLeft);
    g.drawText ("DESTINATION", lfoDestLabel, juce::Justification::centredLeft);

    // Logo manuscrito de Rubikeys (UI-03) en bajorrelieve, en el hueco libre del panel LFO:
    // sombra arriba, brillo abajo y cuerpo tono sobre tono.
    if (! lfoLogoArea.isEmpty())
    {
        const auto logo = juce::ImageCache::getFromMemory (BinaryData::rubikeys_logo_png, BinaryData::rubikeys_logo_pngSize);
        if (logo.isValid())
        {
            const auto box = lfoLogoArea.reduced (6, 4).withSizeKeepingCentre (lfoLogoArea.getWidth() - 12,
                                                                                juce::jmax (0, juce::jmin (46, lfoLogoArea.getHeight() - 8))).toFloat();
            auto draw = [&g, &logo] (juce::Rectangle<float> b, juce::Colour c)
            {
                g.setColour (c);
                g.drawImage (logo, b, juce::RectanglePlacement::centred, true);
            };
            draw (box.translated (0.0f, -1.0f), juce::Colours::black.withAlpha (0.65f));
            draw (box.translated (0.0f, 1.0f), borderHighlight);
            draw (box, brandEngraved);
        }
    }

    // Línea separadora entre envolventes
    if (! fm)
    {
        g.setColour (borderSubtle);
        g.drawHorizontalLine (filterEnvTitle.getY() - 6, (float) filterEnvTitle.getX(), (float) filterEnvTitle.getRight());
    }
}

void PartialEditorComponent::resized()
{
    auto r = getLocalBounds();
    const int w = (r.getWidth() - Theme::gap * 3) / 4;
    for (auto& c : columns)
    {
        c = r.removeFromLeft (w);
        r.removeFromLeft (Theme::gap);
    }

    // Contenido de cada columna (descontando título del panel: 12 + 14 + 6)
    auto content = [] (juce::Rectangle<int> col) { return col.reduced (Theme::padding).withTrimmedTop (20); };

    auto placeRow = [] (juce::Rectangle<int> row, const std::vector<StealthKnob*>& knobs, int perRow)
    {
        if (knobs.empty()) return;
        const int kw = knobs.front()->getWidth(), kh = knobs.front()->getHeight();
        const int spacing = juce::jmax (0, (row.getWidth() - perRow * kw) / juce::jmax (1, perRow - 1));
        for (size_t i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds (row.getX() + (int) i * (kw + spacing), row.getY(), kw, kh);
    };

    if (wave == nullptr)
        return;

    // Reparte 'rows' filas de perillas en la altura disponible (con un hueco máximo).
    auto rowHeightFor = [] (juce::Rectangle<int> area, int rows)
    {
        const int kh = StealthKnob::heightFor (Size::Small);
        return kh + juce::jmin (30, (area.getHeight() - rows * kh) / juce::jmax (1, rows));
    };

    if (currentMode == (int) PartialMode::Organ)
    {
        // Panel ancho: arriba Engine, Vibrato/Chorus, Percusión (+ Fast), Click, Tune/Fine/Pan; debajo, los 9 drawbars.
        {
            auto c = content (columns[0].getUnion (columns[1]));
            auto labels = c.removeFromTop (12);
            auto top = c.removeFromTop (StealthKnob::heightFor (Size::Small));
            const int cy = top.getY() + 4;
            engine->setBounds (top.getX(), cy, 92, 26);
            ogVibLabel = { top.getX() + 100, labels.getY(), 78, 12 };
            ogVib->setBounds (top.getX() + 100, cy, 74, 26);
            ogPercLabel = { top.getX() + 182, labels.getY(), 128, 12 };
            ogPerc->setBounds (top.getX() + 182, cy, 64, 26);
            ogPercFast->setBounds (top.getX() + 252, cy, 58, 26);
            const std::vector<StealthKnob*> g = { ogClick, oscKnobs[0], oscKnobs[1], oscKnobs[2] };
            const int x0 = top.getX() + 318, span = top.getRight() - x0;
            const int step = span / (int) g.size();
            for (size_t i = 0; i < g.size(); ++i)
            {
                const int kwi = g[i]->getWidth(), h = g[i]->getHeight();
                g[i]->setBounds (x0 + (int) i * step + (step - kwi) / 2, top.getY() + (top.getHeight() - h) / 2 - 6, kwi, h);
            }
            c.removeFromTop (6);
            const int barW = 40, spacing = (c.getWidth() - 9 * barW) / 8;
            for (size_t d = 0; d < ogDrawbars.size(); ++d)
                ogDrawbars[d]->setBounds (c.getX() + (int) d * (barW + spacing), c.getY(), barW, c.getHeight());
        }

        // Filtro + su envolvente en la columna 3 (igual que en FM).
        {
            auto c = content (columns[2]);
            filterType->setBounds (c.removeFromTop (26));
            c.removeFromTop (4);
            auto big = c.removeFromTop (StealthKnob::heightFor (Size::Large));
            const int lw = StealthKnob::widthFor (Size::Large), lh = StealthKnob::heightFor (Size::Large);
            cutoff->setBounds (big.getX() + big.getWidth() / 4 - lw / 2, big.getY(), lw, lh);
            resonance->setBounds (big.getX() + big.getWidth() * 3 / 4 - lw / 2, big.getY(), lw, lh);
            c.removeFromTop (4);
            placeRow (c.removeFromTop (StealthKnob::heightFor (Size::Small)), filterKnobs, 3);
            c.removeFromTop (4);
            filterEnvTitle = c.removeFromTop (12);
            c.removeFromTop (2);
            placeRow (c.removeFromTop (StealthKnob::heightFor (Size::Small)), filterEnv, 4);
        }
    }
    else if (currentMode == (int) PartialMode::FM)
    {
        // Panel ancho (columnas 1-2): arriba Engine, Algoritmo y controles globales; debajo, una fila por operador.
        {
            auto c = content (columns[0].getUnion (columns[1]));
            auto top = c.removeFromTop (StealthKnob::heightFor (Size::Tiny));
            const int cy = top.getY() + (top.getHeight() - 26) / 2;
            engine->setBounds (top.getX(), cy, 96, 26);
            fmAlgorithm->setBounds (top.getX() + 104, cy, 150, 26);
            const std::vector<StealthKnob*> g = { fmGlobal[0], fmGlobal[1], oscKnobs[0], oscKnobs[1], oscKnobs[2] };
            const int kw = StealthKnob::widthFor (Size::Tiny);
            const int x0 = top.getX() + 270, span = top.getRight() - x0;
            const int step = (span - kw) / (int) (g.size() - 1);
            for (size_t i = 0; i < g.size(); ++i)
            {
                const int kwi = g[i]->getWidth(), h = g[i]->getHeight();     // Tune/Fine/Pan son Small, Feedback/Key Scl Tiny
                g[i]->setBounds (x0 + (int) i * step + (kw - kwi) / 2, top.getY() + (top.getHeight() - h) / 2 - 2, kwi, h);
            }
            c.removeFromTop (4);

            const int rowH = juce::jmin (StealthKnob::heightFor (Size::Tiny) + 4, c.getHeight() / 4);
            const int labelW = 52;
            for (size_t o = 0; o < 4; ++o)
            {
                auto row = c.removeFromTop (rowH);
                fmOpLabels[o] = row.removeFromLeft (labelW);
                auto& ops = fmOps[o];
                const int step2 = (row.getWidth() - kw) / (int) (ops.size() - 1);
                for (size_t i = 0; i < ops.size(); ++i)
                    ops[i]->setBounds (row.getX() + (int) i * step2, row.getY(), kw, StealthKnob::heightFor (Size::Tiny));
            }
        }

        // Filtro + su envolvente en la columna 3.
        {
            auto c = content (columns[2]);
            filterType->setBounds (c.removeFromTop (26));
            c.removeFromTop (4);
            auto big = c.removeFromTop (StealthKnob::heightFor (Size::Large));
            const int lw = StealthKnob::widthFor (Size::Large), lh = StealthKnob::heightFor (Size::Large);
            cutoff->setBounds (big.getX() + big.getWidth() / 4 - lw / 2, big.getY(), lw, lh);
            resonance->setBounds (big.getX() + big.getWidth() * 3 / 4 - lw / 2, big.getY(), lw, lh);
            c.removeFromTop (4);
            placeRow (c.removeFromTop (StealthKnob::heightFor (Size::Small)), filterKnobs, 3);
            c.removeFromTop (4);
            filterEnvTitle = c.removeFromTop (12);
            c.removeFromTop (2);
            placeRow (c.removeFromTop (StealthKnob::heightFor (Size::Small)), filterEnv, 4);
        }
    }
    else
    {
        // --- OSCILLATOR / PIANO ---
        {
            auto c = content (columns[0]);

            if (currentMode == (int) PartialMode::Piano)
            {
                // El visor va junto al selector de motor (no hay segundo desplegable).
                auto top = c.removeFromTop (34);
                { const int cw = top.getWidth() * 11 / 20; engine->setBounds (top.removeFromLeft (cw).withSizeKeepingCentre (cw, 26)); }
                top.removeFromLeft (8);
                waveView.setBounds (top);
                c.removeFromTop (6);
                // Tune Fine Pan / Hardness Decay Body / Strings Inharm Hammer / Width Resonance Room
                // y abajo, en línea: Reverse (mezcla) y Length.
                auto revRow = c.removeFromBottom (StealthKnob::heightFor (Size::Inline) + 2);
                const int kh = juce::jmin (c.getHeight() / 4, juce::jmax (StealthKnob::heightFor (Size::Small), c.getHeight() / 4));
                placeRow (c.removeFromTop (kh), { oscKnobs[0], oscKnobs[1], oscKnobs[2] }, 3);
                placeRow (c.removeFromTop (kh), { pianoKnobs[0], pianoKnobs[1], pianoKnobs[2] }, 3);
                placeRow (c.removeFromTop (kh), { pianoKnobs[3], pianoKnobs[4], pianoKnobs[5] }, 3);
                placeRow (c.removeFromTop (kh), { pianoKnobs[6], pianoKnobs[7], pianoKnobs[8] }, 3);
                pianoKnobs[9]->setBounds (revRow.removeFromLeft (revRow.getWidth() / 2));
                pianoKnobs[10]->setBounds (revRow);
            }
            else if (currentMode == (int) PartialMode::String)
            {
                // Engine + visor / Tune Fine Pan / Pick Position Damping / Decay Stiff Noise
                auto top = c.removeFromTop (34);
                { const int cw = top.getWidth() * 11 / 20; engine->setBounds (top.removeFromLeft (cw).withSizeKeepingCentre (cw, 26)); }
                top.removeFromLeft (8);
                waveView.setBounds (top);
                c.removeFromTop (10);
                const int kh = rowHeightFor (c, 3);
                placeRow (c.removeFromTop (kh), { oscKnobs[0], oscKnobs[1], oscKnobs[2] }, 3);
                placeRow (c.removeFromTop (kh), { strKnobs[0], strKnobs[1], strKnobs[2] }, 3);
                placeRow (c.removeFromTop (kh), { strKnobs[3], strKnobs[4], strKnobs[5] }, 3);
            }
            else if (currentMode == (int) PartialMode::Modal)
            {
                // Type + visor / Tune Fine Pan / Mallet Decay Damping / Position Motor Rate Motor
                engine->setBounds (c.removeFromTop (26));
                c.removeFromTop (6);
                auto row = c.removeFromTop (34);
                { const int cw = row.getWidth() * 11 / 20; mdType->setBounds (row.removeFromLeft (cw).withSizeKeepingCentre (cw, 26)); }
                row.removeFromLeft (8);
                waveView.setBounds (row);
                c.removeFromTop (4);
                const int kh = rowHeightFor (c, 3);
                placeRow (c.removeFromTop (kh), { oscKnobs[0], oscKnobs[1], oscKnobs[2] }, 3);
                placeRow (c.removeFromTop (kh), { mdKnobs[0], mdKnobs[1], mdKnobs[2] }, 3);
                placeRow (c.removeFromTop (kh), { mdKnobs[3], mdKnobs[4], mdKnobs[5] }, 3);
            }
            else if (currentMode == (int) PartialMode::EPiano)
            {
                // Type + visor / Tune Fine Pan / Bell Bark Tone / Decay Trem Rate Trem Depth
                engine->setBounds (c.removeFromTop (26));
                c.removeFromTop (6);
                auto row = c.removeFromTop (34);
                { const int cw = row.getWidth() * 11 / 20; epType->setBounds (row.removeFromLeft (cw).withSizeKeepingCentre (cw, 26)); }
                row.removeFromLeft (8);
                waveView.setBounds (row);
                c.removeFromTop (4);
                const int kh = rowHeightFor (c, 3);
                placeRow (c.removeFromTop (kh), { oscKnobs[0], oscKnobs[1], oscKnobs[2] }, 3);
                placeRow (c.removeFromTop (kh), { epKnobs[0], epKnobs[1], epKnobs[2] }, 3);
                placeRow (c.removeFromTop (kh), { epKnobs[3], epKnobs[4], epKnobs[5] }, 3);
            }
            else
            {
                engine->setBounds (c.removeFromTop (26));
                c.removeFromTop (6);
                auto row = c.removeFromTop (34);
                { const int cw = row.getWidth() * 11 / 20; wave->setBounds (row.removeFromLeft (cw).withSizeKeepingCentre (cw, 26)); }
                row.removeFromLeft (8);
                waveView.setBounds (row);
                c.removeFromTop (4);
                const int kh = rowHeightFor (c, 3);
                placeRow (c.removeFromTop (kh), { oscKnobs[0], oscKnobs[1], oscKnobs[2] }, 3);
                placeRow (c.removeFromTop (kh), { oscKnobs[3], oscKnobs[4], oscKnobs[5] }, 3);
                placeRow (c.removeFromTop (kh), { oscKnobs[6], oscKnobs[7] }, 3);
            }
        }

        // --- FILTER ---
        {
            auto c = content (columns[1]);
            filterType->setBounds (c.removeFromTop (26));
            c.removeFromTop (6);
            const int smallH = StealthKnob::heightFor (Size::Small), largeH = StealthKnob::heightFor (Size::Large);
            filterCurve.setBounds (c.removeFromTop (juce::jmax (40, c.getHeight() - largeH - smallH - 12)));
            c.removeFromTop (6);
            auto big = c.removeFromTop (largeH);
            const int lw = StealthKnob::widthFor (Size::Large), lh = largeH;
            cutoff->setBounds (big.getX() + big.getWidth() / 4 - lw / 2, big.getY(), lw, lh);
            resonance->setBounds (big.getX() + big.getWidth() * 3 / 4 - lw / 2, big.getY(), lw, lh);
            c.removeFromTop (6);
            placeRow (c.removeFromTop (StealthKnob::heightFor (Size::Small)), filterKnobs, 3);
        }

        // --- ENVELOPES ---
        {
            auto c = content (columns[2]);
            ampTitle = c.removeFromTop (14);
            c.removeFromTop (6);
            placeRow (c.removeFromTop (StealthKnob::heightFor (Size::Small) + 10), { ampEnv[0], ampEnv[1], ampEnv[2], ampEnv[3] }, 4);
            {
                // Vel > Lvl a la izquierda; a la derecha, el dibujo de las envolventes AMP y FILTER.
                auto row = c.removeFromTop (StealthKnob::heightFor (Size::Small) + 22);
                const int kw = StealthKnob::widthFor (Size::Small);
                ampEnv[4]->setBounds (row.getX(), row.getY() + 4, kw, StealthKnob::heightFor (Size::Small));
                row.removeFromLeft (kw + 10);
                envView.setBounds (row.reduced (0, 2));
            }
            c.removeFromTop (8);
            filterEnvTitle = c.removeFromTop (14);
            c.removeFromTop (4);
            placeRow (c.removeFromTop (StealthKnob::heightFor (Size::Small)), filterEnv, 4);
        }
    }

    // --- LFO ---
    {
        auto c = content (columns[3]);
        auto labels = c.removeFromTop (12);
        lfoWaveLabel = labels.removeFromLeft (labels.getWidth() / 2);
        lfoDestLabel = labels.withTrimmedLeft (4);
        auto combos = c.removeFromTop (26);
        lfoWave->setBounds (combos.removeFromLeft (combos.getWidth() / 2 - 4));
        combos.removeFromLeft (8);
        lfoDest->setBounds (combos);
        c.removeFromTop (16);
        const int kh = rowHeightFor (c, 3);
        placeRow (c.removeFromTop (kh), { lfoKnobs[0], lfoKnobs[1], lfoKnobs[2] }, 3);
        placeRow (c.removeFromTop (kh), { lfoKnobs[3] }, 3);
        lfoLogoArea = c;   // lo que queda libre abajo: aquí va el logo de Rubikeys
    }
}
}

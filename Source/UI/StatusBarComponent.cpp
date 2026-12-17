#include "StatusBarComponent.h"
#include "ThemeColors.h"

namespace rk61
{
StatusBarComponent::StatusBarComponent (PluginProcessor& p) : processor (p) {}

void StatusBarComponent::refresh()
{
    auto& mon = processor.getMidiMonitor();
    voices = mon.activeVoices.load();
    note = mon.lastNote.load();
    velocity = mon.lastVelocity.load();
    pedal = mon.pedal.load();
    bend = mon.pitchBend.load();
    mod = mon.modWheel.load();
    program = mon.program.load();
    lastOther = mon.lastOther.load();
    noteChannel = mon.lastNoteChannel.load();
    const int pc = mon.programCounter.load();
    if (pc != lastProgramCounter) { lastProgramCounter = pc; programFlash = 1.0f; }
    else                           programFlash = juce::jmax (0.0f, programFlash - 0.04f);

    const int events = mon.eventCounter.load();
    if (events != lastEvents) { lastEvents = events; midiLed = 1.0f; }
    else                       midiLed = juce::jmax (0.0f, midiLed - 0.12f);

    auto& meter = processor.getOutputMeter();
    const float peakDb = dsp::LoudnessMeter::gainToDb (meter.takePeak());
    if (peakDb >= peakHoldDb || --peakHoldFrames <= 0)
    {
        peakHoldDb = peakDb;
        peakHoldFrames = 45;   // retención ≈ 1,5 s
    }
    momentary = meter.getMomentaryLufs();
    shortTerm = meter.getShortTermLufs();

    const float gr = processor.takeLimiterReductionDb();
    limiterDb = juce::jmax (0.0f, gr, limiterDb - 0.5f) + 0.0f;   // +0 evita mostrar "-0.0"
    limiterFrames = gr > 0.1f ? 10 : juce::jmax (0, limiterFrames - 1);

    repaint();
}

void StatusBarComponent::paint (juce::Graphics& g)
{
    using namespace Theme;
    auto r = getLocalBounds();
    g.setColour (bgSlot.withAlpha (0.85f));
    g.fillRoundedRectangle (r.toFloat(), 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 3.0f, 1.0f);
    g.setColour (borderHighlight.withAlpha (0.4f));
    g.drawHorizontalLine (r.getBottom() - 1, 4.0f, (float) r.getRight() - 4.0f);

    r.reduce (10, 0);
    auto fmt = [] (float v) { return v <= -99.0f ? juce::String ("--.-") : juce::String (v, 1); };

    auto item = [&g, &r] (const juce::String& title, const juce::String& value, int width, bool highlight = false)
    {
        auto a = r.removeFromLeft (width);
        g.setFont (labelFont());
        g.setColour (textMuted);
        const int tw = juce::roundToInt (juce::GlyphArrangement::getStringWidth (labelFont(), title)) + 6;
        g.drawText (title, a.removeFromLeft (tw), juce::Justification::centredLeft);
        g.setFont (valueFont());
        g.setColour (highlight ? textPrimary : textSecondary);
        g.drawText (value, a, juce::Justification::centredLeft);
    };

    // LED de actividad MIDI
    auto led = r.removeFromLeft (12).withSizeKeepingCentre (8, 8).toFloat();
    g.setColour (bgSlot);
    g.fillEllipse (led);
    g.setColour (accentPrimary.withAlpha (midiLed * 0.35f));
    g.fillEllipse (led.expanded (2.0f));
    g.setColour (accentPrimary.withAlpha (midiLed));
    g.fillEllipse (led);
    r.removeFromLeft (6);

    item ("MIDI", "", 34);
    item ("VOICES", juce::String (voices) + "/" + juce::String (maxVoices), 82, voices > 0);
    item ("NOTE", note < 0 ? juce::String ("--") : juce::MidiMessage::getMidiNoteName (note, true, true, 4)
                                                   + " v" + juce::String (velocity) + " ch" + juce::String (noteChannel), 122);

    // Pedal con mini barra (se ve el medio pedal)
    {
        auto a = r.removeFromLeft (96);
        g.setFont (labelFont());
        g.setColour (textMuted);
        g.drawText ("PEDAL", a.removeFromLeft (40), juce::Justification::centredLeft);
        auto bar = a.removeFromLeft (48).withSizeKeepingCentre (48, 6).toFloat();
        g.setColour (bgSlot);
        g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (accentPrimary.withMultipliedBrightness (0.85f));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * pedal), 2.0f);
    }

    item ("BEND", (bend >= 0.0f ? "+" : "") + juce::String (bend, 2), 86);
    item ("MOD", mod < 0 ? juce::String ("--") : juce::String (mod), 66);
    // Program Change recibido (dial / flechas del teclado): número de programa 1–128, resaltado al llegar.
    item ("PROG", program < 0 ? juce::String ("--") : juce::String (program % 128 + 1), 70, programFlash > 0.0f);
    // Diagnóstico (D-059): último mensaje que llega y el RK-61 no usa aún. "ch1 CC91 64" o "ch1 PC 96:72" (banco:programa).
    {
        juce::String text ("--");
        const int kind = (lastOther >> 24) & 0xff, ch = (lastOther >> 16) & 0xff, num = (lastOther >> 8) & 0xff, val = lastOther & 0xff;
        if (kind == 1) text = "ch" + juce::String (ch) + " CC" + juce::String (num) + " " + juce::String (val);
        if (kind == 2) text = "ch" + juce::String (ch) + " PC " + juce::String (num) + ":" + juce::String (val + 1);
        item ("LAST", text, 140);
    }

    // Salida (alineada a la derecha)
    auto right = r;
    r = right.removeFromRight (420);
    item ("PEAK", fmt (peakHoldDb) + " dB", 100, peakHoldDb > -1.0f);
    item ("M", fmt (momentary), 62);
    item ("S", fmt (shortTerm) + " LUFS", 104);
    {
        auto a = r;
        auto ledArea = a.removeFromRight (12).withSizeKeepingCentre (8, 8).toFloat();
        drawLed (g, ledArea, limiterFrames > 0);
        item ("LIM", juce::String (limiterDb, 1) + " dB", a.getWidth() - 14, limiterFrames > 0);
    }
}
}

#pragma once

#include "../PluginProcessor.h"

namespace rk61
{
// =====================================================================================
//  StatusBarComponent — una línea con el monitor MIDI y el medidor de salida:
//    ● MIDI  Voces 3/32 · Nota C4 v100 · Pedal ▮▮▯ · Bend +0.00 · Mod 64 · Pico −8.2 · M −14.1 · S −15.0 LUFS · LIM 0.0
//  refresh() lo llama el editor a 30 Hz.
// =====================================================================================
class StatusBarComponent : public juce::Component
{
public:
    explicit StatusBarComponent (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void refresh();

private:
    PluginProcessor& processor;

    int voices = 0, note = -1, velocity = 0, mod = -1, lastEvents = 0;
    int program = -1, lastProgramCounter = 0, lastOther = 0, noteChannel = 0;
    float programFlash = 0.0f;   // se ilumina al llegar un Program Change
    float pedal = 0.0f, bend = 0.0f, midiLed = 0.0f;
    float peakHoldDb = -100.0f, momentary = -100.0f, shortTerm = -100.0f, limiterDb = 0.0f;
    int peakHoldFrames = 0, limiterFrames = 0;
};
}

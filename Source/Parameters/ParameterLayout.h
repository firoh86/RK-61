#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ParameterIDs.h"

namespace rk61
{
    // Crea la definición completa de parámetros del APVTS.
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}

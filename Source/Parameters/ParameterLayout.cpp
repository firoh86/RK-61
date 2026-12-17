#include "ParameterLayout.h"

namespace rk61
{
namespace
{
    using FloatAttr = juce::AudioParameterFloatAttributes;
    using Group = juce::AudioProcessorParameterGroup;

    // Rango con asimetría (skew) para tiempos y frecuencias: más resolución abajo.
    juce::NormalisableRange<float> skewedRange (float min, float max, float centre)
    {
        juce::NormalisableRange<float> r (min, max);
        r.setSkewForCentre (centre);
        return r;
    }

    // El texto del valor ya incluye la unidad (no se usa withLabel para no duplicarla).
    FloatAttr msAttr()
    {
        return FloatAttr().withStringFromValueFunction ([] (float v, int)
        {
            return v < 1000.0f ? juce::String (v, v < 10.0f ? 1 : 0) + " ms"
                               : juce::String (v / 1000.0f, 2) + " s";
        });
    }

    FloatAttr dbAttr()
    {
        return FloatAttr().withStringFromValueFunction ([] (float v, int)
        {
            return v <= -59.9f ? juce::String ("-inf dB") : juce::String (v, 1) + " dB";
        });
    }

    FloatAttr percentAttr()
    {
        return FloatAttr().withStringFromValueFunction ([] (float v, int)
        { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; });
    }

    FloatAttr bipolarPercentAttr()
    {
        return FloatAttr().withStringFromValueFunction ([] (float v, int)
        {
            const int p = juce::roundToInt (v * 100.0f);
            return (p > 0 ? "+" : "") + juce::String (p) + " %";
        });
    }

    FloatAttr hzAttr()
    {
        return FloatAttr().withStringFromValueFunction ([] (float v, int)
        {
            return v < 1000.0f ? juce::String (v, v < 10.0f ? 2 : (v < 100.0f ? 1 : 0)) + " Hz"
                               : juce::String (v / 1000.0f, 2) + " kHz";
        });
    }

    FloatAttr centsAttr()
    {
        return FloatAttr().withStringFromValueFunction ([] (float v, int)
        { return juce::String (v, 1) + " ct"; });
    }

    FloatAttr panAttr()
    {
        return FloatAttr().withStringFromValueFunction ([] (float v, int)
        {
            const int p = juce::roundToInt (std::abs (v) * 100.0f);
            return p == 0 ? juce::String ("C") : (v < 0.0f ? "L" : "R") + juce::String (p);
        });
    }

    template <typename Param, typename... Args>
    void addTo (Group& group, Args&&... args)
    {
        group.addChild (std::make_unique<Param> (std::forward<Args> (args)...));
    }

    std::unique_ptr<Group> createPartialGroup (int index)
    {
        namespace P = ParamIDs::P;
        using juce::ParameterID;

        const auto n = juce::String (index + 1);
        auto id   = [index] (const char* suffix) { return ParameterID { ParamIDs::partial (index, suffix), 1 }; };
        auto name = [n] (const char* text) { return "P" + n + " " + juce::String::fromUTF8 (text); };

        auto g = std::make_unique<Group> ("partial" + n, "Partial " + n, " | ");

        // --- Parcial ---
        addTo<juce::AudioParameterBool>  (*g, id (P::active), name ("Active"), index == 0);
        addTo<juce::AudioParameterFloat> (*g, id (P::level), name ("Level"),
                                          juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f), 0.0f, dbAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::pan), name ("Pan"),
                                          juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f, panAttr());
        addTo<juce::AudioParameterInt>   (*g, id (P::tune), name ("Tune"), -24, 24, 0,
                                          juce::AudioParameterIntAttributes().withLabel ("st"));
        addTo<juce::AudioParameterFloat> (*g, id (P::fine), name ("Fine"),
                                          juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, centsAttr());

        // --- Motor y piano (Fase 5) ---
        addTo<juce::AudioParameterChoice> (*g, id (P::mode), name ("Engine"),
                                           juce::StringArray { "Analog", "Piano", "FM", "E.Piano", "String", "Modal", "Organ" }, 0);
        addTo<juce::AudioParameterFloat> (*g, id (P::pnHard), name ("Piano Hardness"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::pnDecay), name ("Piano Decay"),
                                          skewedRange (0.25f, 3.0f, 1.0f), 1.0f,
                                          FloatAttr().withStringFromValueFunction ([] (float v, int)
                                          { return juce::String (v, 2) + "x"; }));
        addTo<juce::AudioParameterFloat> (*g, id (P::pnDetune), name ("Piano Detune"),
                                          juce::NormalisableRange<float> (0.0f, 6.0f, 0.01f), 1.2f, centsAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::pnInharm), name ("Piano Inharmonicity"),
                                          juce::NormalisableRange<float> (0.0f, 2.0f, 0.01f), 1.0f,
                                          FloatAttr().withStringFromValueFunction ([] (float v, int)
                                          { return juce::String (v, 2) + "x"; }));
        addTo<juce::AudioParameterFloat> (*g, id (P::pnThump), name ("Piano Hammer Noise"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.4f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::pnBody), name ("Piano Body"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.4f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::pnWidth), name ("Piano Width"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.4f, percentAttr());
        // Fase 12 (D-061): a 0 por defecto, así los presets anteriores suenan igual.
        addTo<juce::AudioParameterFloat> (*g, id (P::pnReso), name ("Piano Resonance"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::pnRoom), name ("Piano Room"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::pnRevMix), name ("Piano Reverse Mix"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::pnRevLen), name ("Piano Reverse Length"),
                                          juce::NormalisableRange<float> (0.3f, 3.5f, 0.01f, 0.6f), 1.5f,
                                          FloatAttr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + " s"; }));

        // --- Piano eléctrico (Fase 7) ---
        addTo<juce::AudioParameterChoice> (*g, id (P::epType), name ("EP Type"), juce::StringArray { "Tine", "Reed" }, 0);
        addTo<juce::AudioParameterFloat> (*g, id (P::epBell), name ("EP Bell"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.4f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::epBark), name ("EP Bark"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.35f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::epTone), name ("EP Tone"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::epDecay), name ("EP Decay"),
                                          skewedRange (0.25f, 3.0f, 1.0f), 1.0f,
                                          FloatAttr().withStringFromValueFunction ([] (float v, int)
                                          { return juce::String (v, 2) + "x"; }));
        addTo<juce::AudioParameterFloat> (*g, id (P::epTremRate), name ("EP Tremolo Rate"),
                                          juce::NormalisableRange<float> (1.0f, 10.0f, 0.01f), 4.5f,
                                          FloatAttr().withStringFromValueFunction ([] (float v, int)
                                          { return juce::String (v, 2) + " Hz"; }));
        addTo<juce::AudioParameterFloat> (*g, id (P::epTremDepth), name ("EP Tremolo Depth"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());

        // --- Cuerda pulsada (Fase 9) ---
        addTo<juce::AudioParameterFloat> (*g, id (P::stPick), name ("String Pick"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::stPos), name ("String Position"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.25f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::stDamp), name ("String Damping"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.4f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::stDecay), name ("String Decay"),
                                          skewedRange (0.25f, 3.0f, 1.0f), 1.0f,
                                          FloatAttr().withStringFromValueFunction ([] (float v, int)
                                          { return juce::String (v, 2) + "x"; }));
        addTo<juce::AudioParameterFloat> (*g, id (P::stStiff), name ("String Stiffness"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.2f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::stNoise), name ("String Noise"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.3f, percentAttr());

        // --- Percusión afinada (Fase 11) ---
        addTo<juce::AudioParameterChoice> (*g, id (P::mdType), name ("Modal Type"), juce::StringArray { "Vibraphone", "Marimba", "Bell" }, 0);
        addTo<juce::AudioParameterFloat> (*g, id (P::mdHard), name ("Modal Mallet Hardness"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::mdDecay), name ("Modal Decay"),
                                          skewedRange (0.25f, 3.0f, 1.0f), 1.0f,
                                          FloatAttr().withStringFromValueFunction ([] (float v, int)
                                          { return juce::String (v, 2) + "x"; }));
        addTo<juce::AudioParameterFloat> (*g, id (P::mdDamp), name ("Modal Damping"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.3f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::mdPos), name ("Modal Strike Position"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.3f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::mdMotRate), name ("Modal Motor Rate"),
                                          juce::NormalisableRange<float> (1.0f, 10.0f, 0.01f), 5.0f,
                                          FloatAttr().withStringFromValueFunction ([] (float v, int)
                                          { return juce::String (v, 2) + " Hz"; }));
        addTo<juce::AudioParameterFloat> (*g, id (P::mdMotDepth), name ("Modal Motor Depth"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());

        // --- Órgano (Fase 11b) ---
        {
            static const char* feet[9] = { "16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'" };
            const float defaults[9] = { 8, 8, 8, 0, 0, 0, 0, 0, 0 };
            for (int d = 0; d < 9; ++d)
                addTo<juce::AudioParameterFloat> (*g, ParameterID { ParamIDs::partial (index, P::ogDrawbar (d)), 1 },
                                                  name ((juce::String ("Organ Drawbar ") + feet[d]).toRawUTF8()),
                                                  juce::NormalisableRange<float> (0.0f, 8.0f, 1.0f), defaults[d],
                                                  FloatAttr().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)); }));
            addTo<juce::AudioParameterChoice> (*g, id (P::ogPerc), name ("Organ Percussion"), juce::StringArray { "Off", "2nd", "3rd" }, 0);
            addTo<juce::AudioParameterBool>   (*g, id (P::ogPercFast), name ("Organ Percussion Fast"), true);
            addTo<juce::AudioParameterFloat>  (*g, id (P::ogClick), name ("Organ Key Click"),
                                               juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.4f, percentAttr());
            addTo<juce::AudioParameterChoice> (*g, id (P::ogVib), name ("Organ Vibrato/Chorus"),
                                               juce::StringArray { "Off", "V1", "V2", "V3", "C1", "C2", "C3" }, 0);
        }

        // --- FM (Fase 6) ---
        {
            auto ratioRange = juce::NormalisableRange<float> (0.25f, 16.0f, 0.25f);
            ratioRange.setSkewForCentre (2.0f);
            auto ratioAttr = FloatAttr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + "x"; });
            auto fid = [index] (const juce::String& s) { return ParameterID { ParamIDs::partial (index, s), 1 }; };

            addTo<juce::AudioParameterChoice> (*g, id (P::fmAlg), name ("FM Algorithm"),
                                               juce::StringArray { "4>3>2>1", "4>3 + 2>1", "(4>3, 2)>1", "4, 3, 2>1", "4>3 + 2 + 1" }, 1);
            addTo<juce::AudioParameterFloat> (*g, id (P::fmFb), name ("FM Feedback"),
                                              juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());
            addTo<juce::AudioParameterFloat> (*g, id (P::fmKey), name ("FM Key Scale"),
                                              juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());

            for (int op = 0; op < 4; ++op)
            {
                const auto o = "Op" + juce::String (op + 1) + " ";
                auto oid = [&] (const char* s) { return fid (P::fmOp (op, s)); };
                const float defLevel = op == 0 ? 0.8f : (op == 1 ? 0.35f : 0.0f);

                addTo<juce::AudioParameterFloat> (*g, oid (P::FM::ratio), name ((o + "Ratio").toRawUTF8()), ratioRange, 1.0f, ratioAttr);
                addTo<juce::AudioParameterFloat> (*g, oid (P::FM::level), name ((o + "Level").toRawUTF8()),
                                                  juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), defLevel, percentAttr());
                addTo<juce::AudioParameterFloat> (*g, oid (P::FM::vel), name ((o + "Velocity").toRawUTF8()),
                                                  juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, percentAttr());
                addTo<juce::AudioParameterFloat> (*g, oid (P::FM::attack), name ((o + "Attack").toRawUTF8()),
                                                  skewedRange (0.5f, 10000.0f, 300.0f), 1.0f, msAttr());
                addTo<juce::AudioParameterFloat> (*g, oid (P::FM::decay), name ((o + "Decay").toRawUTF8()),
                                                  skewedRange (1.0f, 20000.0f, 600.0f), 800.0f, msAttr());
                addTo<juce::AudioParameterFloat> (*g, oid (P::FM::sustain), name ((o + "Sustain").toRawUTF8()),
                                                  juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.4f, percentAttr());
                addTo<juce::AudioParameterFloat> (*g, oid (P::FM::release), name ((o + "Release").toRawUTF8()),
                                                  skewedRange (1.0f, 20000.0f, 600.0f), 300.0f, msAttr());
            }
        }

        // --- Oscilador y unison ---
        addTo<juce::AudioParameterChoice> (*g, id (P::oscWave), name ("Osc Wave"),
                                           juce::StringArray { "Saw", "Square", "Triangle", "Sine", "Noise", "PD Saw", "PD Pulse", "PD Reso" }, 0);
        addTo<juce::AudioParameterFloat> (*g, id (P::pulseWidth), name ("Pulse Width"),
                                          juce::NormalisableRange<float> (0.05f, 0.95f, 0.001f), 0.5f, percentAttr());
        addTo<juce::AudioParameterInt>   (*g, id (P::unison), name ("Unison"), 1, maxUnison, 1);
        addTo<juce::AudioParameterFloat> (*g, id (P::detune), name ("Detune"),
                                          skewedRange (0.0f, 100.0f, 20.0f), 15.0f, centsAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::spread), name ("Stereo Spread"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, percentAttr());
        // Hard sync (D-068): 0 = sin efecto; el timbre se barre subiendo el ratio del esclavo (o con la matriz).
        addTo<juce::AudioParameterFloat> (*g, id (P::sync), name ("Osc Sync"),
                                          juce::NormalisableRange<float> (0.0f, 36.0f, 0.01f), 0.0f,
                                          FloatAttr().withStringFromValueFunction ([] (float v, int) { return v < 0.05f ? juce::String ("Off") : "+" + juce::String (v, 1) + " st"; }));

        // --- Filtro ---
        addTo<juce::AudioParameterChoice> (*g, id (P::fltType), name ("Filter Type"),
                                           juce::StringArray { "LP24", "LP12", "HP", "BP", "Notch", "Vowel" }, 0);
        addTo<juce::AudioParameterFloat> (*g, id (P::fltCutoff), name ("Cutoff"),
                                          skewedRange (20.0f, 20000.0f, 1000.0f), 8000.0f, hzAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::fltRes), name ("Resonance"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.15f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::fltEnv), name ("Filter Env Amount"),
                                          juce::NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f, bipolarPercentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::fltKey), name ("Key Track"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::fltVel), name ("Velocity > Cutoff"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::fltAttack), name ("Filter Attack"),
                                          skewedRange (0.5f, 10000.0f, 300.0f), 5.0f, msAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::fltDecay), name ("Filter Decay"),
                                          skewedRange (1.0f, 20000.0f, 600.0f), 600.0f, msAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::fltSustain), name ("Filter Sustain"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::fltRelease), name ("Filter Release"),
                                          skewedRange (1.0f, 20000.0f, 600.0f), 400.0f, msAttr());

        // --- Amplitud ---
        addTo<juce::AudioParameterFloat> (*g, id (P::ampAttack), name ("Amp Attack"),
                                          skewedRange (0.5f, 10000.0f, 300.0f), 2.0f, msAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::ampDecay), name ("Amp Decay"),
                                          skewedRange (1.0f, 20000.0f, 600.0f), 800.0f, msAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::ampSustain), name ("Amp Sustain"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.6f, percentAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::ampRelease), name ("Amp Release"),
                                          skewedRange (1.0f, 20000.0f, 600.0f), 350.0f, msAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::ampVel), name ("Velocity > Level"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f, percentAttr());

        // --- LFO ---
        addTo<juce::AudioParameterChoice> (*g, id (P::lfoWave), name ("LFO Wave"),
                                           juce::StringArray { "Sine", "Triangle", "Saw", "Square", "S&H" }, 0);
        addTo<juce::AudioParameterFloat> (*g, id (P::lfoRate), name ("LFO Rate"),
                                          skewedRange (0.05f, 20.0f, 3.0f), 5.0f, hzAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::lfoDepth), name ("LFO Depth"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());
        addTo<juce::AudioParameterChoice> (*g, id (P::lfoDest), name ("LFO Destination"),
                                           juce::StringArray { "Pitch", "Cutoff", "PWM", "Pan", "Amp" }, 0);
        addTo<juce::AudioParameterFloat> (*g, id (P::lfoDelay), name ("LFO Delay"),
                                          skewedRange (0.0f, 5000.0f, 500.0f), 0.0f, msAttr());
        addTo<juce::AudioParameterFloat> (*g, id (P::lfoWheel), name ("Wheel > LFO"),
                                          juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());
        return g;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    using juce::ParameterID;

    // ---- Globales -------------------------------------------------------------------
    auto global = std::make_unique<Group> ("global", "Global", " | ");

    // Hasta +12 dB, con 0 dB hacia las tres cuartas partes del giro (antes, al 91 %, parecía el tope).
    // Los presets y el estado guardan dB reales: cambiar el rango no los desajusta.
    addTo<juce::AudioParameterFloat> (*global, ParameterID { ParamIDs::masterGain, 1 }, "Master Gain",
                                      juce::NormalisableRange<float> (-60.0f, 12.0f, 0.1f, 1.578f), 0.0f, dbAttr());
    addTo<juce::AudioParameterChoice> (*global, ParameterID { ParamIDs::velCurve, 1 }, "Velocity Curve",
                                       juce::StringArray { "Soft", "Normal", "Hard" }, 1);
    addTo<juce::AudioParameterInt> (*global, ParameterID { ParamIDs::pitchBendRange, 1 }, "Pitch Bend Range",
                                    1, 12, 2, juce::AudioParameterIntAttributes().withLabel ("st"));
    addTo<juce::AudioParameterChoice> (*global, ParameterID { ParamIDs::voiceMode, 1 }, "Voice Mode",
                                       juce::StringArray { "Poly", "Mono" }, 0);
    addTo<juce::AudioParameterFloat> (*global, ParameterID { ParamIDs::glideTime, 1 }, "Glide Time",
                                      skewedRange (0.0f, 2000.0f, 200.0f), 0.0f, msAttr());
    addTo<juce::AudioParameterChoice> (*global, ParameterID { ParamIDs::glideMode, 1 }, "Glide Mode",
                                       juce::StringArray { "Always", "Legato" }, 1);
    layout.add (std::move (global));

    // ---- Parciales 1..4 -------------------------------------------------------------
    for (int i = 0; i < maxPartials; ++i)
        layout.add (createPartialGroup (i));

    // ---- Modulación: macros + matriz de 4 ranuras (Fase 4) ---------------------------
    auto mod = std::make_unique<Group> ("modulation", "Modulation", " | ");
    addTo<juce::AudioParameterFloat> (*mod, ParameterID { ParamIDs::macro1, 1 }, "Macro 1",
                                      juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());
    addTo<juce::AudioParameterFloat> (*mod, ParameterID { ParamIDs::macro2, 1 }, "Macro 2",
                                      juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());
    for (int i = 0; i < numModSlots; ++i)
    {
        const auto n = juce::String (i + 1);
        addTo<juce::AudioParameterChoice> (*mod, ParameterID { ParamIDs::modSlot (i, ParamIDs::M::source), 1 }, "Mod " + n + " Source",
                                           juce::StringArray { "Off", "Velocity", "Key", "LFO", "Filter Env", "Macro 1", "Macro 2", "Mod Wheel" }, 0);
        addTo<juce::AudioParameterChoice> (*mod, ParameterID { ParamIDs::modSlot (i, ParamIDs::M::destination), 1 }, "Mod " + n + " Destination",
                                           juce::StringArray { "Cutoff", "Pitch", "Level", "Pan", "PWM", "Timbre", "Sync" }, 0);
        addTo<juce::AudioParameterFloat> (*mod, ParameterID { ParamIDs::modSlot (i, ParamIDs::M::amount), 1 }, "Mod " + n + " Amount",
                                          juce::NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f, bipolarPercentAttr());
    }
    layout.add (std::move (mod));

    // ---- Efectos master (Fase 3) ----------------------------------------------------
    auto fxg = std::make_unique<Group> ("masterfx", "Master FX", " | ");
    auto eqAttr = []
    {
        return FloatAttr().withStringFromValueFunction ([] (float v, int)
        { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; });
    };
    auto secondsAttr = []
    {
        return FloatAttr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + " s"; });
    };

    addTo<juce::AudioParameterBool>   (*fxg, ParameterID { ParamIDs::chorusOn, 1 }, "Chorus On", false);
    addTo<juce::AudioParameterChoice> (*fxg, ParameterID { ParamIDs::chorusMode, 1 }, "Chorus Mode",
                                       juce::StringArray { "Chorus I", "Chorus II", "Chorus I+II", "Phaser", "Flanger" }, 0);
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::chorusMix, 1 }, "Chorus Mix",
                                       juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, percentAttr());
    // Solo para Phaser y Flanger (D-067); en los modos de chorus los mandos están ocultos.
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::modRate, 1 }, "Mod Rate",
                                       skewedRange (0.05f, 8.0f, 0.6f), 0.4f, hzAttr());
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::modFeedback, 1 }, "Mod Feedback",
                                       juce::NormalisableRange<float> (0.0f, 0.9f, 0.001f), 0.5f, percentAttr());

    addTo<juce::AudioParameterBool>   (*fxg, ParameterID { ParamIDs::delayOn, 1 }, "Delay On", false);
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::delayTime, 1 }, "Delay Time",
                                       skewedRange (10.0f, 2000.0f, 350.0f), 375.0f, msAttr());
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::delayFeedback, 1 }, "Delay Feedback",
                                       juce::NormalisableRange<float> (0.0f, 0.95f, 0.001f), 0.35f, percentAttr());
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::delayMix, 1 }, "Delay Mix",
                                       juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.25f, percentAttr());

    addTo<juce::AudioParameterBool>   (*fxg, ParameterID { ParamIDs::reverbOn, 1 }, "Reverb On", false);
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::reverbSize, 1 }, "Reverb Size",
                                       juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, percentAttr());
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::reverbDecay, 1 }, "Reverb Decay",
                                       skewedRange (0.3f, 10.0f, 2.0f), 2.0f, secondsAttr());
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::reverbTone, 1 }, "Reverb Tone",
                                       juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.6f, percentAttr());
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::reverbMix, 1 }, "Reverb Mix",
                                       juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.2f, percentAttr());

    addTo<juce::AudioParameterBool>   (*fxg, ParameterID { ParamIDs::leslieOn, 1 }, "Leslie On", false);
    addTo<juce::AudioParameterChoice> (*fxg, ParameterID { ParamIDs::leslieSpeed, 1 }, "Leslie Speed",
                                       juce::StringArray { "Slow", "Fast", "Wheel" }, 2);
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::leslieDrive, 1 }, "Leslie Drive",
                                       juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.2f, percentAttr());
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::leslieMix, 1 }, "Leslie Mix",
                                       juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f, percentAttr());

    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::eqLow, 1 }, "EQ Low (120 Hz)",
                                       juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, eqAttr());
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::eqMid, 1 }, "EQ Mid (1 kHz)",
                                       juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, eqAttr());
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::eqHigh, 1 }, "EQ High (8 kHz)",
                                       juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, eqAttr());
    // Drive del master (D-072): 0 = apagado (sin coste); va antes del Leslie.
    addTo<juce::AudioParameterFloat>  (*fxg, ParameterID { ParamIDs::drive, 1 }, "Master Drive",
                                       juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, percentAttr());
    layout.add (std::move (fxg));

    return layout;
}
}

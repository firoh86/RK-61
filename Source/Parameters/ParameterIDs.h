#pragma once

#include <juce_core/juce_core.h>

// =====================================================================================
//  Rubikeys RK-61 — Identificadores de parámetros (APVTS)
//
//  REGLA: un ID publicado NUNCA se renombra ni se reutiliza con otro significado.
//  Los presets (.zpreset) y las sesiones del DAW guardan los parámetros por su ID.
//  Si un parámetro deja de usarse, se marca como obsoleto aquí y en PARAMETROS.md.
//
//  Convención: minúsculas_con_guiones_bajos. Los parámetros de parcial se forman como
//  "pN_sufijo" (N = 1..4) con ParamIDs::partial (indice, sufijo).
// =====================================================================================

namespace rk61::ParamIDs
{
    // ---- Globales -------------------------------------------------------------------
    inline constexpr const char* masterGain     = "master_gain";   // dB
    inline constexpr const char* velCurve       = "vel_curve";     // Soft / Normal / Hard
    inline constexpr const char* pitchBendRange = "pb_range";      // semitonos
    inline constexpr const char* voiceMode      = "voice_mode";    // Poly / Mono
    inline constexpr const char* glideTime      = "glide_time";    // ms
    inline constexpr const char* glideMode      = "glide_mode";    // Always / Legato

    // ---- Efectos master (Fase 3) ------------------------------------------------------
    inline constexpr const char* chorusOn       = "fx_chorus_on";
    inline constexpr const char* chorusMode     = "fx_chorus_mode";    // I / II / I+II / Phaser / Flanger
    inline constexpr const char* chorusMix      = "fx_chorus_mix";     // 0..1
    inline constexpr const char* modRate        = "fx_mod_rate";       // Hz (Phaser / Flanger, D-067)
    inline constexpr const char* modFeedback    = "fx_mod_fdbk";       // 0..0,9 (Phaser / Flanger)
    inline constexpr const char* delayOn        = "fx_delay_on";
    inline constexpr const char* delayTime      = "fx_delay_time";     // ms
    inline constexpr const char* delayFeedback  = "fx_delay_feedback"; // 0..0,95
    inline constexpr const char* delayMix       = "fx_delay_mix";      // 0..1
    inline constexpr const char* reverbOn       = "fx_reverb_on";
    inline constexpr const char* reverbSize     = "fx_reverb_size";    // 0..1
    inline constexpr const char* reverbDecay    = "fx_reverb_decay";   // s (RT60)
    inline constexpr const char* reverbTone     = "fx_reverb_tone";    // 0..1 (oscura ↔ brillante)
    inline constexpr const char* reverbMix      = "fx_reverb_mix";     // 0..1
    inline constexpr const char* leslieOn       = "fx_leslie_on";      // Fase 11b
    inline constexpr const char* leslieSpeed    = "fx_leslie_speed";   // Slow / Fast / Wheel
    inline constexpr const char* leslieDrive    = "fx_leslie_drive";   // 0..1  previo de válvulas
    inline constexpr const char* leslieMix      = "fx_leslie_mix";     // 0..1
    inline constexpr const char* eqLow          = "fx_eq_low";         // dB (120 Hz)
    inline constexpr const char* eqMid          = "fx_eq_mid";         // dB (1 kHz)
    inline constexpr const char* eqHigh         = "fx_eq_high";        // dB (8 kHz)
    inline constexpr const char* drive          = "fx_drive";          // 0..1  saturación del master (D-072)

    // ---- Modulación (Fase 4) -----------------------------------------------------------
    inline constexpr const char* macro1         = "macro_1";       // 0..1
    inline constexpr const char* macro2         = "macro_2";       // 0..1
    // Ranuras de la matriz: "mod_N_src" / "mod_N_dst" / "mod_N_amt" (N = 1..4) con modSlot().
    namespace M
    {
        inline constexpr const char* source      = "src";
        inline constexpr const char* destination = "dst";
        inline constexpr const char* amount      = "amt";
    }

    // ---- Sufijos de parcial (pN_…) ---------------------------------------------------
    namespace P
    {
        inline constexpr const char* active      = "active";       // bool
        inline constexpr const char* level       = "level";        // dB
        inline constexpr const char* pan         = "pan";          // -1..1
        inline constexpr const char* tune        = "tune";         // semitonos
        inline constexpr const char* fine        = "fine";         // cents

        // Motor del parcial (Fase 5): Analog / Piano. Los controles "pn_*" solo actúan en modo Piano.
        inline constexpr const char* mode        = "mode";         // Analog / Piano / FM / E.Piano / String / Modal / Organ
        inline constexpr const char* pnHard      = "pn_hard";      // 0..1  dureza del martillo
        inline constexpr const char* pnDecay     = "pn_decay";     // 0.25..3  escala de caída
        inline constexpr const char* pnDetune    = "pn_detune";    // cents entre cuerdas
        inline constexpr const char* pnInharm    = "pn_inharm";    // 0..2  inarmonicidad
        inline constexpr const char* pnThump     = "pn_thump";     // 0..1  ruido de martillo
        inline constexpr const char* pnBody      = "pn_body";      // 0..1  cuerpo
        inline constexpr const char* pnWidth     = "pn_width";     // 0..1  anchura estéreo
        // Fase 12 (D-061): espacio del piano y Reverse.
        inline constexpr const char* pnReso      = "pn_reso";      // 0..1  resonancia por simpatía / del pedal (envío)
        inline constexpr const char* pnRoom      = "pn_room";      // 0..1  sala: cerca ↔ lejos (envío)
        inline constexpr const char* pnRevMix    = "pn_rev_mix";   // 0..1  normal ↔ al revés
        inline constexpr const char* pnRevLen    = "pn_rev_len";   // 0,3..3,5 s  duración del crecimiento

        // Piano eléctrico (Fase 7): solo actúan en modo E.Piano.
        inline constexpr const char* epType      = "ep_type";      // Tine / Reed
        inline constexpr const char* epBell      = "ep_bell";      // 0..1  ding del ataque
        inline constexpr const char* epBark      = "ep_bark";      // 0..1  saturación de la pastilla
        inline constexpr const char* epTone      = "ep_tone";      // 0..1  voicing de la pastilla
        inline constexpr const char* epDecay     = "ep_decay";     // 0.25..3  escala de caída
        inline constexpr const char* epTremRate  = "ep_trem_rate"; // Hz
        inline constexpr const char* epTremDepth = "ep_trem_depth";// 0..1

        // Cuerda pulsada (Fase 9): solo actúan en modo String.
        inline constexpr const char* stPick      = "st_pick";      // 0..1  dedo ↔ púa
        inline constexpr const char* stPos       = "st_pos";       // 0..1  punto de pulsación
        inline constexpr const char* stDamp      = "st_damp";      // 0..1  pérdida de agudos
        inline constexpr const char* stDecay     = "st_decay";     // 0.25..3  escala de caída
        inline constexpr const char* stStiff     = "st_stiff";     // 0..1  rigidez (dispersión)
        inline constexpr const char* stNoise     = "st_noise";     // 0..1  golpe del dedo/púa

        // Percusión afinada (Fase 11): solo actúan en modo Modal.
        inline constexpr const char* mdType      = "md_type";      // Vibraphone / Marimba / Bell
        inline constexpr const char* mdHard      = "md_hard";      // 0..1  dureza de la baqueta
        inline constexpr const char* mdDecay     = "md_decay";     // 0.25..3  escala de caída
        inline constexpr const char* mdDamp      = "md_damp";      // 0..1  los modos altos caen antes
        inline constexpr const char* mdPos       = "md_pos";       // 0..1  punto de golpe
        inline constexpr const char* mdMotRate   = "md_mot_rate";  // Hz  motor (trémolo)
        inline constexpr const char* mdMotDepth  = "md_mot_depth"; // 0..1

        // Órgano (Fase 11b): drawbars "og_db1".."og_db9" (16′ 5⅓′ 8′ 4′ 2⅔′ 2′ 1⅗′ 1⅓′ 1′), 0..8.
        inline juce::String ogDrawbar (int index) { return "og_db" + juce::String (index + 1); }
        inline constexpr const char* ogPerc      = "og_perc";      // Off / 2nd / 3rd
        inline constexpr const char* ogPercFast  = "og_perc_fast"; // bool: caída rápida
        inline constexpr const char* ogClick     = "og_click";     // 0..1
        inline constexpr const char* ogVib       = "og_vib";       // Off / V1 / V2 / V3 / C1 / C2 / C3

        // FM (Fase 6): 4 operadores. Globales del parcial: fm_alg, fm_fb, fm_key.
        // Por operador (N = 1..4): fmOp (N-1, FM::ratio) → "fmN_ratio", etc.
        inline constexpr const char* fmAlg       = "fm_alg";       // algoritmo 1..5
        inline constexpr const char* fmFb        = "fm_fb";        // 0..1  feedback del operador 4
        inline constexpr const char* fmKey       = "fm_key";       // 0..1  escala por tecla del índice
        namespace FM
        {
            inline constexpr const char* ratio   = "ratio";       // 0.25..16
            inline constexpr const char* level   = "level";       // 0..1
            inline constexpr const char* vel     = "vel";         // 0..1
            inline constexpr const char* attack  = "a";           // ms
            inline constexpr const char* decay   = "d";           // ms
            inline constexpr const char* sustain = "s";           // 0..1
            inline constexpr const char* release = "r";           // ms
        }
        inline juce::String fmOp (int op, const char* suffix) { return "fm" + juce::String (op + 1) + "_" + suffix; }

        inline constexpr const char* oscWave     = "osc_wave";     // Saw/Square/Triangle/Sine/Noise
        inline constexpr const char* pulseWidth  = "pwm";          // 0.05..0.95
        inline constexpr const char* unison      = "unison";       // 1..7
        inline constexpr const char* detune      = "detune";       // cents
        inline constexpr const char* spread      = "spread";       // 0..1
        inline constexpr const char* sync        = "sync";         // 0..36 semitonos: hard sync, esclavo por encima del maestro (D-068)

        inline constexpr const char* fltType     = "flt_type";     // LP24/LP12/HP
        inline constexpr const char* fltCutoff   = "flt_cutoff";   // Hz
        inline constexpr const char* fltRes      = "flt_res";      // 0..1
        inline constexpr const char* fltEnv      = "flt_env";      // -1..1 (×7 octavas)
        inline constexpr const char* fltKey      = "flt_key";      // 0..1
        inline constexpr const char* fltVel      = "flt_vel";      // 0..1 (×4 octavas)
        inline constexpr const char* fltAttack   = "flt_attack";   // ms
        inline constexpr const char* fltDecay    = "flt_decay";    // ms
        inline constexpr const char* fltSustain  = "flt_sustain";  // 0..1
        inline constexpr const char* fltRelease  = "flt_release";  // ms

        inline constexpr const char* ampAttack   = "amp_attack";   // ms
        inline constexpr const char* ampDecay    = "amp_decay";    // ms
        inline constexpr const char* ampSustain  = "amp_sustain";  // 0..1
        inline constexpr const char* ampRelease  = "amp_release";  // ms
        inline constexpr const char* ampVel      = "amp_vel";      // 0..1

        inline constexpr const char* lfoWave     = "lfo_wave";     // Sine/Triangle/Saw/Square/S&H
        inline constexpr const char* lfoRate     = "lfo_rate";     // Hz
        inline constexpr const char* lfoDepth    = "lfo_depth";    // 0..1
        inline constexpr const char* lfoDest     = "lfo_dest";     // Pitch/Cutoff/PWM/Pan/Amp
        inline constexpr const char* lfoDelay    = "lfo_delay";    // ms (fundido de entrada)
        inline constexpr const char* lfoWheel    = "lfo_wheel";    // 0..1: la rueda de modulación añade profundidad al LFO
    }

    // ID de una ranura de la matriz: modSlot (0, M::amount) → "mod_1_amt".
    inline juce::String modSlot (int index, const char* suffix)
    {
        return "mod_" + juce::String (index + 1) + "_" + suffix;
    }

    // ID completo de un parámetro de parcial: partial (0, P::level) → "p1_level".
    inline juce::String partial (int index, const char* suffix)
    {
        return "p" + juce::String (index + 1) + "_" + suffix;
    }
    inline juce::String partial (int index, const juce::String& suffix)
    {
        return "p" + juce::String (index + 1) + "_" + suffix;
    }
}

namespace rk61
{
    // Versión del formato de preset / estado. Subir al cambiar la estructura y
    // añadir la migración correspondiente en PresetManager.
    inline constexpr int presetFormatVersion = 1;

    // Valores de los parámetros de elección (el orden es parte del formato: no reordenar).
    enum class VelocityCurve { Soft = 0, Normal = 1, Hard = 2 };
    enum class VoiceMode     { Poly = 0, Mono = 1 };
    enum class GlideMode     { Always = 0, Legato = 1 };
    enum class PartialMode   { Analog = 0, Piano = 1, FM = 2, EPiano = 3, String = 4, Modal = 5, Organ = 6 };   // Fases 5 y 6; nuevos motores se añaden al final
    enum class LfoDest       { Pitch = 0, Cutoff = 1, PWM = 2, Pan = 3, Amp = 4 };

    // Matriz de modulación. Nuevas fuentes/destinos se AÑADEN al final (no reordenar).
    enum class ModSource { Off = 0, Velocity, Key, Lfo, FilterEnv, Macro1, Macro2, ModWheel };
    enum class ModDest   { Cutoff = 0, Pitch, Level, Pan, PWM, Timbre, Sync };   // Timbre: índice FM, brillo de la cuerda, modos altos en Modal, drawbars agudos en Organ (D-047)
    inline constexpr int numModSlots = 4;

    inline constexpr int maxVoices = 32;
    inline constexpr int maxPartials = 4;
    inline constexpr int maxUnison = 7;
}

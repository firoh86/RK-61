#include "Visualizers.h"
#include "ThemeColors.h"

#include <complex>
#include <functional>

namespace rk61
{
namespace P = ParamIDs::P;

// -------------------------------------------------------------------------------------
//  Curva del filtro
// -------------------------------------------------------------------------------------
void FilterCurveView::refresh()
{
    const float t = get (P::fltType), c = get (P::fltCutoff), r = get (P::fltRes);
    const std::equal_to<float> same;
    if (! same (t, type) || ! same (c, cutoff) || ! same (r, resonance))
    {
        type = t; cutoff = c; resonance = r;
        repaint();
    }
}

void FilterCurveView::paint (juce::Graphics& g)
{
    using namespace Theme;
    const auto area = getLocalBounds().toFloat();
    drawScreen (g, area, 6, 4);

    // Misma topología que SvfFilter: k = 1/Q = 2 − 1,96·res; LP24 = etapa resonante + etapa con k = 1,3.
    const double k1 = 2.0 - 1.96 * juce::jlimit (0.0, 1.0, (double) resonance), k2 = 1.3;
    const int ft = juce::roundToInt (type);
    auto magnitudeDb = [&] (double f)
    {
        if (ft == (int) dsp::FilterType::Vowel)
        {
            // Tres pasos banda en paralelo en los formantes de la vocal (mismos valores que SvfFilter).
            double fm[3];
            dsp::SvfFilter::vowelFormants (cutoff, fm);
            const double res = juce::jlimit (0.0, 1.0, (double) resonance);
            std::complex<double> sum (0.0, 0.0);
            for (int n = 0; n < 3; ++n)
            {
                const double kk = (1.0 / dsp::SvfFilter::vowelQ[n]) * (1.5 - 1.1 * res), w = f / fm[n];
                sum += dsp::SvfFilter::vowelGain[n] * std::complex<double> (0.0, kk * w) / std::complex<double> (1.0 - w * w, kk * w);
            }
            return 20.0 * std::log10 (juce::jmax (1.0e-6, std::abs (sum)));
        }
        const double w = f / juce::jmax (16.0, (double) cutoff);
        // num: LP = 1 · HP = −w² · BP = k·w (ganancia 1 en el centro) · Notch = 1 − w²
        auto stage = [w] (double k, int kind)
        {
            const std::complex<double> den (1.0 - w * w, k * w);
            const std::complex<double> num = kind == 1 ? std::complex<double> (-w * w, 0.0)
                                           : kind == 2 ? std::complex<double> (0.0, k * w)
                                           : kind == 3 ? std::complex<double> (1.0 - w * w, 0.0)
                                                       : std::complex<double> (1.0, 0.0);
            return std::abs (num / den);
        };
        const int kind = ft == (int) dsp::FilterType::HP ? 1 : ft == (int) dsp::FilterType::BP ? 2 : ft == (int) dsp::FilterType::Notch ? 3 : 0;
        double h = stage (k1, kind);
        if (ft == (int) dsp::FilterType::LP24)
            h *= stage (k2, 0);
        return 20.0 * std::log10 (juce::jmax (1.0e-6, h));
    };

    constexpr double fMin = 20.0, fMax = 20000.0, dbTop = 24.0, dbBottom = -36.0;
    const auto plot = area.reduced (2.0f, 3.0f);
    auto yFor = [&] (double db) { return plot.getY() + (float) ((dbTop - juce::jlimit (dbBottom, dbTop, db)) / (dbTop - dbBottom)) * plot.getHeight(); };

    // Línea de 0 dB
    g.setColour (screenGrid.brighter (0.3f));
    g.drawHorizontalLine ((int) yFor (0.0), plot.getX(), plot.getRight());

    juce::Path p;
    const int steps = juce::jmax (40, (int) plot.getWidth());
    for (int i = 0; i <= steps; ++i)
    {
        const double f = fMin * std::pow (fMax / fMin, (double) i / steps);
        const float x = plot.getX() + plot.getWidth() * (float) i / (float) steps;
        const float y = yFor (magnitudeDb (f));
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    strokeTrace (g, p, true, plot.getBottom());

    // Punto en la frecuencia de corte
    const float xc = plot.getX() + plot.getWidth() * (float) (std::log (juce::jlimit (fMin, fMax, (double) cutoff) / fMin) / std::log (fMax / fMin));
    g.setColour (accentPrimary);
    g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ xc, yFor (magnitudeDb (juce::jlimit (fMin, fMax, (double) cutoff))) }));
}

// -------------------------------------------------------------------------------------
//  Envolventes
// -------------------------------------------------------------------------------------
void EnvelopeView::refresh()
{
    const std::array<float, 10> v { get (P::ampAttack), get (P::ampDecay), get (P::ampSustain), get (P::ampRelease),
                                    get (P::fltAttack), get (P::fltDecay), get (P::fltSustain), get (P::fltRelease),
                                    get (P::mode), get (P::fltEnv) };
    if (v != cache)
    {
        cache = v;
        repaint();
    }
}

void EnvelopeView::paint (juce::Graphics& g)
{
    using namespace Theme;
    const auto area = getLocalBounds().toFloat();
    drawScreen (g, area, 6, 3);
    const auto plot = area.reduced (5.0f, 5.0f);

    // En Piano y E.Piano la envolvente de amplitud solo sostiene y suelta (D-035, D-043).
    const int mode = juce::roundToInt (cache[8]);
    const bool gateOnly = mode == (int) PartialMode::Piano || mode == (int) PartialMode::EPiano || mode == (int) PartialMode::String || mode == (int) PartialMode::Modal;

    // Escala de tiempo comprimida (raíz) para que un ataque de 1 ms y un release de 5 s se vean a la vez.
    auto seg = [] (float ms) { return std::sqrt (juce::jmax (0.0f, ms)); };
    const float holdW = seg (300.0f);
    auto widthOf = [&] (float a, float d, float r) { return seg (a) + seg (d) + holdW + seg (r); };
    const float ampD = gateOnly ? 0.0f : cache[1];
    const float total = juce::jmax (widthOf (cache[0], ampD, cache[3]), widthOf (cache[4], cache[5], cache[7]));

    auto build = [&] (float a, float d, float s, float r)
    {
        juce::Path p;
        const float sx = plot.getWidth() / total;
        float x = plot.getX();
        const float y0 = plot.getBottom(), yTop = plot.getY();
        const float ys = y0 - (y0 - yTop) * juce::jlimit (0.0f, 1.0f, s);
        p.startNewSubPath (x, y0);
        x += seg (a) * sx; p.lineTo (x, yTop);
        const float xd = x + seg (d) * sx;
        // caída exponencial aproximada con una curva
        p.quadraticTo (x + (xd - x) * 0.25f, ys, xd, ys);
        x = xd + holdW * sx; p.lineTo (x, ys);
        const float xr = x + seg (r) * sx;
        p.quadraticTo (x + (xr - x) * 0.25f, y0, xr, y0);
        return p;
    };

    // Filtro (tenue, solo si la envolvente de filtro actúa)
    if (std::abs (cache[9]) > 0.001f)
    {
        g.setColour (accentPrimary.withAlpha (0.4f));
        g.strokePath (build (cache[4], cache[5], cache[6], cache[7]),
                      juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Amplitud
    const auto amp = build (cache[0], ampD, gateOnly ? 1.0f : cache[2], cache[3]);
    strokeTrace (g, amp, true, plot.getBottom());

    g.setFont (sans (8.5f, true, 0.6f));
    g.setColour (accentPrimary.withAlpha (0.9f));
    g.drawText ("AMP", area.reduced (6.0f, 3.0f), juce::Justification::topRight);
    if (std::abs (cache[9]) > 0.001f)
    {
        g.setColour (accentPrimary.withAlpha (0.45f));
        g.drawText ("FLT", area.reduced (6.0f, 3.0f).withTrimmedTop (10.0f), juce::Justification::topRight);
    }
}

// -------------------------------------------------------------------------------------
//  Forma de onda / osciloscopio
// -------------------------------------------------------------------------------------
void WaveView::refresh()
{
    const int mode = juce::roundToInt (get (P::mode));
    live = mode != (int) PartialMode::Analog;

    if (live)
    {
        processor.getScope().copyLatest (scope.data(), (int) scope.size());
        repaint();
        return;
    }

    const std::array<float, 5> v { get (P::oscWave), get (P::pulseWidth), get (P::unison), get (P::detune), (float) mode };
    if (v != cache)
    {
        cache = v;
        repaint();
    }
}

void WaveView::paint (juce::Graphics& g)
{
    using namespace Theme;
    const auto area = getLocalBounds().toFloat();
    drawScreen (g, area, 4, 2);
    const auto plot = area.reduced (4.0f, 4.0f);
    const float mid = plot.getCentreY(), amp = plot.getHeight() * 0.42f;

    if (live)
    {
        // Disparo en el primer cruce ascendente de la primera mitad; ventana de 12 ms.
        const int window = 576, n = (int) scope.size();
        int start = n - window - 1;
        for (int i = n - window - 2; i > n / 4; --i)
            if (scope[(size_t) i - 1] <= 0.0f && scope[(size_t) i] > 0.0f) { start = i; break; }

        float peak = 1.0e-4f;
        for (int i = 0; i < window; ++i)
            peak = juce::jmax (peak, std::abs (scope[(size_t) (start + i)]));
        // Ganancia automática con caída lenta (la traza no "salta").
        const float target = 1.0f / juce::jmax (0.02f, peak);
        scopeGain = target < scopeGain ? target : scopeGain + (target - scopeGain) * 0.1f;

        juce::Path p;
        for (int i = 0; i < window; ++i)
        {
            const float x = plot.getX() + plot.getWidth() * (float) i / (float) (window - 1);
            const float y = mid - amp * juce::jlimit (-1.0f, 1.0f, scope[(size_t) (start + i)] * scopeGain);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        strokeTrace (g, p, false, plot.getBottom());
        g.setFont (sans (8.5f, true, 0.6f));
        g.setColour (accentPrimary.withAlpha (0.6f));
        g.drawText ("OUT", area.reduced (5.0f, 2.0f), juce::Justification::topRight);
        return;
    }

    // Onda analógica: dos ciclos; con unison, copias tenues ligeramente desplazadas.
    const auto wave = (dsp::Waveform) juce::roundToInt (cache[0]);
    const float pw = cache[1];
    const int voices = juce::jlimit (1, 7, juce::roundToInt (cache[2]));
    auto shape = [wave, pw] (float ph)   // ph en 0..1
    {
        switch (wave)
        {
            case dsp::Waveform::Saw:      return 1.0f - 2.0f * ph;
            case dsp::Waveform::Square:   return ph < pw ? 1.0f : -1.0f;
            case dsp::Waveform::Triangle: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
            case dsp::Waveform::Sine:     return std::sin (juce::MathConstants<float>::twoPi * ph);
            case dsp::Waveform::Noise:    break;
            case dsp::Waveform::PdSaw:
            case dsp::Waveform::PdPulse:
            case dsp::Waveform::PdReso:   return dsp::pdWave (wave, ph, (pw - 0.05f) / 0.9f, 0.002);
        }
        return 0.0f;
    };

    auto trace = [&] (float offset)
    {
        juce::Path p;
        const int steps = (int) plot.getWidth() * 2;
        juce::Random rnd (7);
        for (int i = 0; i <= steps; ++i)
        {
            float ph = 2.0f * (float) i / (float) steps + offset;
            ph -= std::floor (ph);
            const float v = wave == dsp::Waveform::Noise ? rnd.nextFloat() * 2.0f - 1.0f : shape (ph);
            const float x = plot.getX() + plot.getWidth() * (float) i / (float) steps;
            if (i == 0) p.startNewSubPath (x, mid - amp * v); else p.lineTo (x, mid - amp * v);
        }
        return p;
    };

    if (voices > 1 && wave != dsp::Waveform::Noise)
    {
        const float spread = juce::jlimit (0.0f, 0.15f, cache[3] / 300.0f + 0.02f);
        for (int k = 1; k < voices; ++k)
        {
            g.setColour (accentPrimary.withAlpha (0.22f));
            g.strokePath (trace (spread * (float) k / (float) (voices - 1)), juce::PathStrokeType (1.0f));
        }
    }
    strokeTrace (g, trace (0.0f), false, plot.getBottom());
}
}

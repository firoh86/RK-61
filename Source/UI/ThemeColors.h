#pragma once

#include <juce_graphics/juce_graphics.h>

// =====================================================================================
//  Rubikeys RK-61 — Paleta y tipografía (UI_DESIGN_SPEC.md + D-004/D-009, revisada en D-044)
//
//  Chasis carmesí (#B92D42 oscurecido) con textura de grafito; paneles de grafito con bisel.
//  El cian accentPrimary es el único color de estado: LEDs, arcos de las perillas, faders,
//  visores y selección. No se usa para texto pequeño.
// =====================================================================================
namespace rk61::Theme
{
    // ---- Colores ----------------------------------------------------------------------
    // Colores ajustados al diseño final (propuesta del usuario)
    inline const juce::Colour chassis         { 0xff8a1c2e };   // carmesí más profundo (menos chillón)
    inline const juce::Colour bgCanvas        { 0xff891f36 };   // chasis: carmesí oscuro mate
    inline const juce::Colour bgCanvasEdge    { 0xad140408 };   // viñeta exterior casi negra
    inline const juce::Colour bgPanel         { 0xff201d20 };   // grafito muy oscuro (casi negro)
    inline const juce::Colour bgElevated      { 0xff1c1b1d };   // botones goma negra y cuerpo de perillas
    inline const juce::Colour bgElevatedOn    { 0xff28272a };   // estado hover/activo
    inline const juce::Colour bgSlot          { 0xff161617 };   // huecos y ranuras negras
    inline const juce::Colour borderSubtle    { 0xff262427 };   // bordes discretos sin tinte rojo
    inline const juce::Colour borderHighlight { 0xff333234 };   // biseles metálicos suaves
    inline const juce::Colour brandEngraved   { 0xff7c7a7e };   // cuerpo del logo Rubikeys y de "RK-61" (antes ≈ 0xff5d5c5f)

    inline const juce::Colour textPrimary     { 0xfff9fafb };
    inline const juce::Colour textSecondary   { 0xff8a919c };
    inline const juce::Colour textMuted       { 0xff4c525b };

    inline const juce::Colour accentSteel     { 0x599298a0 };
    inline const juce::Colour accentPrimary   { 0xff42b7ff };   // cian vibrante: único color de estado (D-044)
    inline const juce::Colour accentPrimaryDim = accentPrimary.withMultipliedBrightness (0.55f);
    inline const juce::Colour lcdBack         { 0xff007ecc };   // visor del preset (LCD)
    inline const juce::Colour lcdText         { 0xfff4f5f6 };   // texto del visor: negro (antes 0xff092227)
    inline const juce::Colour screenBack      { 0xff16181d };   // pantallas de filtro y envolventes casi negras
    inline const juce::Colour screenGrid      { 0xff2a3741 };   // rejilla muy sutil

    // ---- Textura ---------------------------------------------------------------------------
    // Grano de grafito: imagen de ruido gris generada una vez y repetida en mosaico (sin coste por frame).
    inline const juce::Image& grainTexture()
    {
        static const juce::Image img = []
        {
            juce::Image im (juce::Image::ARGB, 128, 128, true);
            juce::Random rnd (0x52b1);
            for (int y = 0; y < 128; ++y)
                for (int x = 0; x < 128; ++x)
                {
                    const float v = rnd.nextFloat();
                    const auto grey = (juce::uint8) (v > 0.5f ? 255 : 0);
                    im.setPixelAt (x, y, juce::Colour (grey, grey, grey, (juce::uint8) (rnd.nextFloat() * 20.0f)));
                }
            return im;
        }();
        return img;
    }

        // Tamaño del grano: 1.0 = un píxel de diseño; 0.5 = la mitad (más fino).
    inline constexpr float grainScale = 0.5f;

    inline void fillGrain (juce::Graphics& g, juce::Rectangle<int> area, float opacity = 1.0f)
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (area);
        g.setFillType (juce::FillType (grainTexture(), juce::AffineTransform::scale (grainScale)));
        g.setOpacity (opacity);
        g.fillRect (area);
    }

    // Fondo del chasis: carmesí con viñeta y grano de grafito.
    inline void drawChassis (juce::Graphics& g, juce::Rectangle<int> area)
    {
        const auto r = area.toFloat();
        g.setGradientFill (juce::ColourGradient (bgCanvas.brighter (0.1f), r.getCentreX(), r.getY() + r.getHeight() * 0.35f,
                                                 bgCanvasEdge, r.getX(), r.getBottom(), true));
        g.fillRect (area);
        fillGrain (g, area, 1.0f);
    }

    // ---- Medidas (px a escala 100 %) ---------------------------------------------------
    inline constexpr int baseWidth  = 1316;   // 16:9 con el teclado en pantalla recogido (740 × 16/9)
    inline constexpr int baseHeight = 740;
    inline constexpr double maxAspect = 16.0 / 9.0;   // en pantalla completa el contenido se ensancha hasta 16:9
    inline constexpr int margin  = 14;
    inline constexpr int gap     = 10;
    inline constexpr int padding = 12;

    // ---- Tipografía ---------------------------------------------------------------------
    // Sans técnica para etiquetas y títulos; monoespaciada para valores (no "bailan").
    inline juce::String sansName()
    {
       #if JUCE_WINDOWS
        return "Bahnschrift";
       #else
        return juce::Font::getDefaultSansSerifFontName();
       #endif
    }

    inline juce::String monoName()
    {
       #if JUCE_WINDOWS
        return "Consolas";
       #else
        return juce::Font::getDefaultMonospacedFontName();
       #endif
    }

    // tracking en px → factor de kerning relativo a la altura
    inline juce::Font sans (float size, bool bold = false, float trackingPx = 0.0f)
    {
        juce::Font f (juce::FontOptions (sansName(), size, bold ? juce::Font::bold : juce::Font::plain));
        return f.withExtraKerningFactor (trackingPx / size);
    }

    inline juce::Font mono (float size)
    {
        return juce::Font (juce::FontOptions (monoName(), size, juce::Font::plain)).withExtraKerningFactor (0.2f / size);
    }

    inline juce::Font brandFont()    { return sans (15.0f, true, 1.5f); }
    inline juce::Font sectionFont()  { return sans (11.0f, true, 1.2f); }
    inline juce::Font labelFont()    { return sans (10.0f, false, 0.6f); }
    inline juce::Font valueFont()    { return mono (10.5f); }
    inline juce::Font presetFont()   { return sans (12.0f, false, 0.3f); }

    // ---- Dibujo común -------------------------------------------------------------------
    // Panel/módulo de grafito: sombra, fondo con grano, bisel (brillo arriba, sombra abajo) y título.
    inline juce::Rectangle<int> drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title = {})
    {
        const auto rf = r.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (rf.translated (0.0f, 2.0f), 5.0f);
        g.setGradientFill (juce::ColourGradient (bgPanel.brighter (0.06f), rf.getX(), rf.getY(),
                                                 bgPanel.darker (0.25f), rf.getX(), rf.getBottom(), false));
        g.fillRoundedRectangle (rf, 5.0f);
        {
            juce::Graphics::ScopedSaveState save (g);
            juce::Path clip;
            clip.addRoundedRectangle (rf, 5.0f);
            g.reduceClipRegion (clip);
            fillGrain (g, r, 0.8f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (rf.reduced (0.5f), 5.0f, 1.0f);
        // Bisel superior: dos líneas de luz que se apagan hacia los lados.
        g.setGradientFill (juce::ColourGradient (borderHighlight.brighter (0.35f), rf.getCentreX(), rf.getY(),
                                                 borderHighlight.withAlpha (0.0f), rf.getX(), rf.getY(), true));
        g.fillRect (rf.getX() + 5.0f, rf.getY() + 1.0f, rf.getWidth() - 10.0f, 1.0f);
        g.setColour (borderHighlight.withAlpha (0.35f));
        g.fillRect (rf.getX() + 5.0f, rf.getY() + 2.0f, rf.getWidth() - 10.0f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.fillRect (rf.getX() + 5.0f, rf.getBottom() - 2.0f, rf.getWidth() - 10.0f, 1.0f);

        auto inner = r.reduced (padding);
        if (title.isNotEmpty())
        {
            g.setFont (sectionFont());
            g.setColour (textSecondary);
            g.drawText (title.toUpperCase(), inner.removeFromTop (14), juce::Justification::centredLeft);
            inner.removeFromTop (6);
        }
        return inner;
    }

    // Tecla tipo keycap (D-009): cara superior + faldón inferior más oscuro + filo iluminado.
    inline void drawKeycap (juce::Graphics& g, juce::Rectangle<float> r, bool selected, bool hover, bool pressed, bool underline = true)
    {
        const float skirt = pressed ? 1.0f : 3.0f;
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (r, 4.0f);                                     // faldón / sombra

        auto face = r.withTrimmedBottom (skirt).withTrimmedTop (pressed ? 2.0f : 0.0f);
        const auto top = selected ? bgElevatedOn : (hover ? bgElevated.brighter (0.04f) : bgElevated);
        g.setGradientFill (juce::ColourGradient (top.brighter (0.02f), face.getX(), face.getY(),
                                                 top.darker (0.18f), face.getX(), face.getBottom(), false));
        g.fillRoundedRectangle (face, 4.0f);

        g.setColour (selected ? accentPrimary.withAlpha (0.65f) : juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (face.reduced (0.5f), 4.0f, 1.0f);
        g.setColour (borderHighlight.withAlpha (selected ? 0.7f : 0.35f));   // brillo mate suave
        g.drawHorizontalLine ((int) face.getY() + 1, face.getX() + 4.0f, face.getRight() - 4.0f);

        if (selected && underline)   // barra de selección (los parciales no la usan: basta el borde y la capa)
        {
            g.setColour (accentPrimary);
            g.fillRoundedRectangle (face.getX() + 10.0f, face.getBottom() - 3.0f, face.getWidth() - 20.0f, 2.0f, 1.0f);
        }
    }

    // Visor gráfico: hueco oscuro con rejilla tenue (curva de filtro, envolventes, forma de onda).
    inline void drawScreen (juce::Graphics& g, juce::Rectangle<float> r, int vLines = 8, int hLines = 4)
    {
        g.setColour (screenBack);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (screenGrid);
        for (int i = 1; i < vLines; ++i)
            g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / (float) vLines), r.getY() + 1.0f, r.getBottom() - 1.0f);
        for (int i = 1; i < hLines; ++i)
            g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / (float) hLines), r.getX() + 1.0f, r.getRight() - 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        g.setColour (borderHighlight.withAlpha (0.4f));
        g.drawHorizontalLine ((int) r.getBottom(), r.getX() + 3.0f, r.getRight() - 3.0f);
    }

    // Traza cian con halo, para los visores.
    inline void strokeTrace (juce::Graphics& g, const juce::Path& p, bool fillUnder, float bottom)
    {
        if (fillUnder)
        {
            auto area = p;
            area.lineTo (area.getCurrentPosition().x, bottom);
            area.lineTo (p.getBounds().getX(), bottom);
            area.closeSubPath();
            g.setGradientFill (juce::ColourGradient (accentPrimary.withAlpha (0.35f), 0.0f, p.getBounds().getY(),
                                                     accentPrimary.withAlpha (0.03f), 0.0f, bottom, false));
            g.fillPath (area);
        }
        g.setColour (accentPrimary.withAlpha (0.25f));
        g.strokePath (p, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accentPrimary);
        g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // LED redondo: cian encendido, hueco oscuro apagado.
    inline void drawLed (juce::Graphics& g, juce::Rectangle<float> r, bool on)
    {
        g.setColour (bgSlot);
        g.fillEllipse (r);
        g.setColour (borderSubtle);
        g.drawEllipse (r.reduced (0.5f), 1.0f);
        if (on)
        {
            g.setColour (accentPrimary.withAlpha (0.35f));
            g.fillEllipse (r.expanded (2.0f));
            g.setColour (accentPrimary);
            g.fillEllipse (r.reduced (1.5f));
        }
    }
}

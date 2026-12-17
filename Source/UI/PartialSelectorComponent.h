#pragma once

#include "../PluginProcessor.h"
#include "StealthControls.h"

namespace rk61
{
// =====================================================================================
//  PartialSelectorComponent (44 px) — 4 teclas tipo keycap (D-009), una por parcial.
//   · LED = Active (clic en el LED lo enciende/apaga).
//   · Clic en la tecla = seleccionar el parcial que se edita abajo.
//   · Barra LEVEL = nivel del parcial.
//   · Clic derecho = Copiar / Pegar / Init del parcial (D-012).
// =====================================================================================
class PartialSelectorComponent : public juce::Component
{
public:
    PartialSelectorComponent (PluginProcessor&, std::function<void (int)> onSelect);
    ~PartialSelectorComponent() override;

    void setSelected (int index);
    int  getSelected() const noexcept { return selected; }
    void resized() override;

private:
    class PartialKey;

    void showContextMenu (int index);
    void copyPartial (int index);
    void pastePartial (int index);
    void initPartial (int index);

    PluginProcessor& processor;
    std::function<void (int)> onSelectPartial;
    std::vector<std::unique_ptr<PartialKey>> keys;
    int selected = 0;

    // Portapapeles de parcial: sufijo de parámetro → valor normalizado.
    static std::vector<std::pair<juce::String, float>>& clipboard();
};
}

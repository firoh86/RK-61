#pragma once

#include <functional>
#include <string>

namespace rk61::recipe
{
// =====================================================================================
//  Exportar la receta de un preset como JSON legible.
//
//  Escribe el mismo JSON que «rk61_preset.py to-json» (modo exacto): nombres en vez de
//  índices, unidades reales y solo lo que difiere del valor por defecto. Al pasarlo por
//  «rk61_preset.py to-preset» se obtiene de nuevo el mismo preset.
//
//  C++ estándar, sin JUCE: también lo usa la prueba de RubiConversor (compara con el conversor).
//  La tabla de parámetros está en RecipeTable.h, generada por rk61_preset.py.
// =====================================================================================

// valueOf(id) devuelve el valor guardado del parámetro (unidades reales, el de getRawParameterValue).
std::string toJson (const std::string& name, const std::string& category,
                    const std::function<float (const char* id)>& valueOf);
}

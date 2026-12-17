#pragma once

#include <array>
#include <atomic>

namespace rk61
{
// =====================================================================================
//  MidiLearnMap — asignación de CC (con su canal) a parámetros, "MIDI Learn" (D-076).
//
//   · Hilo de audio: handleController() mira si el CC está asignado y deja el valor 0…127
//     en `pending`; si hay un aprendizaje en curso, asigna el primer CC que llegue.
//     Solo usa atómicos: sin reservas, sin locks.
//   · Hilo de mensajes: arranca o cancela el aprendizaje, borra, consulta, y cada 50 ms recoge
//     los valores pendientes (drainPending) para aplicarlos a los parámetros.
//   · Un CC (con su canal) mueve un solo parámetro, y un parámetro tiene un solo CC.
//   · Índices de parámetro: posición en la tabla que construye el procesador.
// =====================================================================================
class MidiLearnMap
{
public:
    static constexpr int maxParams = 1024;
    static constexpr int numSlots  = 16 * 128;

    MidiLearnMap()
    {
        for (auto& s : slots)   s.store (-1, std::memory_order_relaxed);
        for (auto& p : pending) p.store (-1, std::memory_order_relaxed);
    }

    // CC con función propia (rueda, pedal, banco, datos RPN/NRPN, modos de canal): no se asignan.
    static bool isReserved (int cc) noexcept
    {
        return cc == 0 || cc == 1 || cc == 6 || cc == 32 || cc == 38 || cc == 64 || (cc >= 98 && cc <= 101) || cc >= 120;
    }

    // ---- Hilo de audio ------------------------------------------------------------------
    // Devuelve true si el mensaje se usó (aprendido o asignado).
    bool handleController (int channel, int cc, int value) noexcept
    {
        if (channel < 1 || channel > 16 || cc < 0 || cc > 127 || isReserved (cc))
            return false;

        const int key = (channel - 1) * 128 + cc;
        const int target = learnTarget.load (std::memory_order_relaxed);
        if (target >= 0)
        {
            assign (key, target);
            learnTarget.store (-1, std::memory_order_relaxed);
            dirty.store (true, std::memory_order_relaxed);
            return true;
        }

        const int index = slots[(size_t) key].load (std::memory_order_relaxed);
        if (index < 0 || index >= maxParams)
            return false;
        pending[(size_t) index].store (value, std::memory_order_relaxed);
        return true;
    }

    // ---- Hilo de mensajes ---------------------------------------------------------------
    void startLearn (int paramIndex) noexcept   { learnTarget.store (paramIndex, std::memory_order_relaxed); }
    void cancelLearn() noexcept                 { learnTarget.store (-1, std::memory_order_relaxed); }
    bool isLearning (int paramIndex) const noexcept { return paramIndex >= 0 && learnTarget.load (std::memory_order_relaxed) == paramIndex; }
    bool isLearningAny() const noexcept         { return learnTarget.load (std::memory_order_relaxed) >= 0; }

    // Canal (1…16) y CC del parámetro; false si no tiene.
    bool findBinding (int paramIndex, int& channel, int& cc) const noexcept
    {
        for (int key = 0; key < numSlots; ++key)
            if (slots[(size_t) key].load (std::memory_order_relaxed) == paramIndex)
            {
                channel = key / 128 + 1;
                cc = key % 128;
                return true;
            }
        return false;
    }

    int  getSlot (int key) const noexcept       { return slots[(size_t) key].load (std::memory_order_relaxed); }

    void set (int channel, int cc, int paramIndex) noexcept   // al cargar el archivo
    {
        if (channel >= 1 && channel <= 16 && cc >= 0 && cc <= 127 && ! isReserved (cc) && paramIndex >= 0 && paramIndex < maxParams)
            assign ((channel - 1) * 128 + cc, paramIndex);
    }

    void clear (int paramIndex) noexcept
    {
        for (auto& s : slots)
            if (s.load (std::memory_order_relaxed) == paramIndex)
                s.store (-1, std::memory_order_relaxed);
        dirty.store (true, std::memory_order_relaxed);
    }

    void clearAll() noexcept
    {
        for (auto& s : slots)
            s.store (-1, std::memory_order_relaxed);
        dirty.store (true, std::memory_order_relaxed);
    }

    // Recoge los valores que llegaron desde el último aviso y los entrega como (parámetro, 0…127).
    template <typename Fn>
    void drainPending (int numParams, Fn&& apply)
    {
        for (int i = 0; i < numParams && i < maxParams; ++i)
            if (pending[(size_t) i].load (std::memory_order_relaxed) >= 0)
                if (const int v = pending[(size_t) i].exchange (-1, std::memory_order_relaxed); v >= 0)
                    apply (i, v);
    }

    bool takeDirty() noexcept                   { return dirty.exchange (false, std::memory_order_relaxed); }

private:
    void assign (int key, int paramIndex) noexcept
    {
        for (auto& s : slots)                   // un parámetro, un solo CC
            if (s.load (std::memory_order_relaxed) == paramIndex)
                s.store (-1, std::memory_order_relaxed);
        slots[(size_t) key].store (paramIndex, std::memory_order_relaxed);
    }

    std::array<std::atomic<int>, (size_t) numSlots>  slots;     // canal × 128 + CC → índice de parámetro (−1 = nada)
    std::array<std::atomic<int>, (size_t) maxParams> pending;   // último valor 0…127 por parámetro (−1 = nada)
    std::atomic<int>  learnTarget { -1 };
    std::atomic<bool> dirty { false };
};
}

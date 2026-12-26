#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include <utility>

// Generatore "intelligente" di patch FM per famiglie timbriche psytrance.
// Usato sia per i preset factory (seed fissi) sia per lo Smart Random (seed casuale).
namespace SmartGen
{
    using KV = std::vector<std::pair<juce::String, float>>;

    struct Patch
    {
        juce::String category, name;
        KV values;
        std::vector<int> deg, gate, acc, tie;
        std::vector<float> lane;
        std::vector<int> lfo;     // forme LFO (indici shapePreset)
    };

    juce::StringArray families();
    Patch make (int family, juce::uint32 seed, int variant);
    const std::vector<Patch>& factory();   // Init + tutte le famiglie x varianti
}

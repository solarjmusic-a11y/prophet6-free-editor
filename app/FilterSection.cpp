#include "FilterSection.h"

FilterSection::FilterSection(const visage::Font& f, EditCallback edit)
    : EnvelopeSection(f, std::move(edit), 78),
      lpCutoff(45, "Frequency", f), lpResonance(46, "Resonance", f), lpEnvAmount(77, "Env Amount", f),
      lpKeyboard(47, "Keyboard", f), lpVelocity(48, "Velocity", f),
      hpCutoff(49, "Frequency", f), hpResonance(50, "Resonance", f), hpEnvAmount(82, "Env Amount", f),
      hpKeyboard(51, "Keyboard", f), hpVelocity(52, "Velocity", f) {
    setRows({{"Low-pass filter", {&lpCutoff, &lpResonance, &lpEnvAmount, &lpKeyboard, &lpVelocity}},
             {"High-pass filter", {&hpCutoff, &hpResonance, &hpEnvAmount, &hpKeyboard, &hpVelocity}}},
            "Filter envelope");
}

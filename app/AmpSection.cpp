#include "AmpSection.h"

AmpSection::AmpSection(const visage::Font& f, EditCallback edit)
    : EnvelopeSection(f, std::move(edit), 67),
      voiceVolume(62, "Voice Volume", f), panSpread(63, "Pan Spread", f),
      envAmount(66, "Env Amount", f), velocity(71, "Velocity", f) {
    setRows({{"Amplifier", {&voiceVolume, &panSpread, &envAmount, &velocity}}}, "Amp envelope");
}

#include "ModSection.h"

ModSection::ModSection(const visage::Font& f, EditCallback edit)
    : GridSection(f, std::move(edit), 3, 10),
      lfoFreq(88, "Frequency", f), lfoAmount(89, "Amount", f), lfoShape(90, "Shape", f), lfoSync(91, "Sync", f),
      lfoToFreq1(93, "Freq 1", f), lfoToFreq2(94, "Freq 2", f), lfoToPw(95, "PW 1+2", f),
      lfoToLpf(97, "Low-pass", f), lfoToHpf(98, "High-pass", f), lfoToAmp(96, "Amp", f),
      pmodEnv(143, "Filter Env", f), pmodOsc2(144, "Osc 2", f),
      pmodToFreq1(145, "Freq 1", f), pmodToShape1(146, "Shape 1", f), pmodToPw1(147, "PW 1", f),
      pmodToLpf(148, "Low-pass", f), pmodToHpf(149, "High-pass", f),
      atAmount(109, "Amount", f),
      atToFreq1(110, "Freq 1", f), atToFreq2(111, "Freq 2", f), atToLpf(112, "Low-pass", f),
      atToHpf(113, "High-pass", f), atToAmp(114, "Amp", f), atToLfo(115, "LFO", f) {
    setGroups({{"LFO", 0, 0, {&lfoFreq, &lfoAmount, &lfoShape, &lfoSync}},
               {"LFO destinations", 0, 4, {&lfoToFreq1, &lfoToFreq2, &lfoToPw, &lfoToLpf, &lfoToHpf, &lfoToAmp}},
               {"Poly Mod", 1, 0, {&pmodEnv, &pmodOsc2}},
               {"Poly Mod destinations", 1, 2, {&pmodToFreq1, &pmodToShape1, &pmodToPw1, &pmodToLpf, &pmodToHpf}},
               {"Aftertouch", 2, 0, {&atAmount}},
               {"Aftertouch destinations", 2, 1, {&atToFreq1, &atToFreq2, &atToLpf, &atToHpf, &atToAmp, &atToLfo}}});
}

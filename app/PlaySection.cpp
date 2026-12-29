#include "PlaySection.h"

PlaySection::PlaySection(const visage::Font& f, EditCallback edit)
    : GridSection(f, std::move(edit), 2, 5),
      unisonOn(156, "On", f), unisonMode(157, "Mode", f),
      keyMode(158, "Key Mode", f), bendRange(31, "Bend Range", f),
      arpOn(160, "On", f), arpMode(161, "Mode", f), arpRange(162, "Range", f), arpTimeSig(163, "Value", f),
      bpm(167, "BPM", f) {
    setGroups({{"Unison", 0, 0, {&unisonOn, &unisonMode}},
               {"Keyboard", 0, 2, {&keyMode, &bendRange}},
               {"Arpeggiator", 1, 0, {&arpOn, &arpMode, &arpRange, &arpTimeSig}},
               {"Clock", 1, 4, {&bpm}}});
}

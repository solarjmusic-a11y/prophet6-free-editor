#include "SoundPanel.h"

namespace {
int valueOf(const p6::Program& sound, int nrpn) {
    return sound.data.at(static_cast<std::size_t>(p6::findParameter(nrpn)->offset));
}
} // namespace

SoundPanel::SoundPanel(const visage::Font& f, std::function<bool(p6::ParameterChange)> edit)
    : font(f), cutoff(45, "Frequency", f), resonance(46, "Resonance", f), envAmount(77, "Env Amount", f),
      keyboard(47, "Keyboard", f), velocity(48, "Velocity", f), attack(78, "Attack", f), decay(79, "Decay", f),
      sustain(80, "Sustain", f), release(81, "Release", f),
      controls{{45, &cutoff}, {46, &resonance}, {77, &envAmount}, {47, &keyboard}, {48, &velocity},
               {78, &attack}, {79, &decay}, {80, &sustain}, {81, &release}} {
    for (const auto& [nrpn, control] : controls) {
        control->onEdit = edit;
        addChild(control);
    }
    addChild(envelope);
}

void SoundPanel::show(const std::optional<p6::Program>& sound) {
    for (const auto& [nrpn, control] : controls)
        control->show(sound ? std::optional(valueOf(*sound, nrpn)) : std::nullopt);
    if (sound) envelope.show(EnvelopeView::Shape{valueOf(*sound, 78), valueOf(*sound, 79), valueOf(*sound, 80), valueOf(*sound, 81)});
    else envelope.show(std::nullopt);
}

void SoundPanel::draw(visage::Canvas& canvas) {
    const float title = height() * 0.08f;
    canvas.setColor(0xff22262c);
    canvas.roundedRectangle(0, 0, width(), height(), 6);
    canvas.setColor(0xffd8dce0);
    canvas.text("Low-pass filter", font.withSize(std::max(6.0f, title * 0.8f)), visage::Font::kLeft, title / 2, title * 0.3f, width(), title);
}

void SoundPanel::resized() {
    const float gap = height() * 0.05f, top = height() * 0.14f, row = (height() - top - 2 * gap) / 2;
    const float w = (width() - gap) / 6 - gap;
    const auto place = [&](visage::Frame& f, int column, int line, int columns = 1) {
        f.setBounds(gap + static_cast<float>(column) * (w + gap), top + static_cast<float>(line) * (row + gap),
                    static_cast<float>(columns) * (w + gap) - gap, row);
    };
    place(cutoff, 0, 0);
    place(resonance, 1, 0);
    place(envAmount, 2, 0);
    place(keyboard, 3, 0);
    place(velocity, 4, 0);
    place(attack, 0, 1);
    place(decay, 1, 1);
    place(sustain, 2, 1);
    place(release, 3, 1);
    place(envelope, 4, 1, 2);
}

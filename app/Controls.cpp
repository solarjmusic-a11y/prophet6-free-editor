#include "Controls.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {
constexpr unsigned kText = 0xffd8dce0, kDimText = 0xff8a929b, kTrack = 0xff3a4048, kBody = 0xff2b3037, kAccent = 0xffff9a3c;
constexpr float kPi = 3.14159265f, kHalfTurn = 0.75f * kPi; // a knob turns 135 degrees to each side
constexpr float kNoSoundAlpha = 0.35f;

const p6::Parameter& known(int nrpn) {
    const auto* p = p6::findParameter(nrpn);
    if (p == nullptr) throw std::invalid_argument("unknown parameter");
    return *p;
}
} // namespace

Control::Control(int nrpn, std::string text, const visage::Font& f) : parameter(known(nrpn)), label(std::move(text)), font(f) {
    setAlphaTransparency(kNoSoundAlpha);
}

void Control::show(std::optional<int> newValue) {
    if (value == newValue) return;
    value = newValue;
    setAlphaTransparency(value ? 1.0f : kNoSoundAlpha);
    redraw();
}

void Control::showFrom(const std::optional<p6::Program>& sound) {
    if (sound && parameter.offset >= 0) show(sound->data.at(static_cast<std::size_t>(parameter.offset)));
    else show(std::nullopt);
}

bool Control::change(int newValue) {
    if (!value) return false;
    newValue = std::clamp(newValue, parameter.min, parameter.max);
    if (newValue == *value) return true;
    if (!onEdit || !onEdit({parameter.nrpn, newValue})) return false;
    value = newValue;
    redraw();
    return true;
}

void Control::step(int by) {
    if (value) change(*value + by);
}

visage::Font Control::fontFor(float lineHeight) const { return font.withSize(std::max(6.0f, lineHeight * 0.75f)); }

void Control::drawLabel(visage::Canvas& canvas) const {
    canvas.setColor(kText);
    canvas.text(label, fontFor(labelHeight()), visage::Font::kCenter, 0, height() - labelHeight(), width(), labelHeight());
}

Knob::Knob(int nrpn, std::string text, const visage::Font& f) : Control(nrpn, std::move(text), f) {
    editor.setJustification(visage::Font::kCenter);
    editor.setMaxCharacters(12);
    editor.setSelectOnFocus(true);
    editor.onEnterKey() += [this] { finishTyping(true); };
    editor.onEscapeKey() += [this] { finishTyping(false); };
    editor.onFocusChange() += [this](bool focused, bool) { if (!focused) finishTyping(false); };
    addChild(editor, false);
}

void Knob::show(std::optional<int> newValue) {
    if (dragging && newValue && newValue != value) drag.start(*newValue); // turned on the synth meanwhile
    if (!newValue) {
        dragging = false;
        finishTyping(false);
    }
    Control::show(newValue);
}

void Knob::resized() {
    editor.setFont(fontFor(labelHeight()));
    editor.setBounds(0, valueTop(), width(), labelHeight());
}

void Knob::draw(visage::Canvas& canvas) {
    const float size = std::min(width(), valueTop()) * 0.95f, x = (width() - size) / 2, y = valueTop() - size, thick = size * 0.09f;
    const float top = -kPi / 2; // twelve o'clock
    const float range = static_cast<float>(parameter.max - parameter.min);
    const auto angle = [&](int v) { return kHalfTurn * (2 * static_cast<float>(v - parameter.min) / range - 1); };

    canvas.setColor(kTrack);
    canvas.roundedArc(x, y, size, thick, top, kHalfTurn);
    canvas.setColor(kBody);
    canvas.circle(x + size * 0.17f, y + size * 0.17f, size * 0.66f);
    if (value) {
        const float to = angle(*value), from = p6::isBipolar(parameter) ? 0.0f : -kHalfTurn;
        canvas.setColor(kAccent);
        if (to != from) canvas.roundedArc(x, y, size, thick, top + (from + to) / 2, std::abs(to - from) / 2);
        const float cx = x + size / 2, cy = y + size / 2, dx = std::cos(top + to) * size, dy = std::sin(top + to) * size;
        canvas.setColor(kText);
        canvas.segment(cx + dx * 0.14f, cy + dy * 0.14f, cx + dx * 0.29f, cy + dy * 0.29f, size * 0.06f, true);
        canvas.setColor(kDimText);
        if (!editor.isVisible())
            canvas.text(p6::valueText(parameter, *value), fontFor(labelHeight()), visage::Font::kCenter, 0, valueTop(), width(), labelHeight());
    }
    drawLabel(canvas);
}

void Knob::mouseDown(const visage::MouseEvent& e) {
    if (!value || !e.isLeftButton()) return;
    finishTyping(false);
    if (e.position.y >= valueTop()) {
        if (e.position.y < valueTop() + labelHeight()) startTyping();
        return;
    }
    if (e.repeatClickCount() == 2) {
        change(p6::defaultValue(parameter));
        return;
    }
    dragging = true;
    last = e.position;
    drag.start(*value);
}

void Knob::mouseDrag(const visage::MouseEvent& e) {
    if (!dragging) return;
    const float pixels = (e.position.x - last.x) - (e.position.y - last.y);
    last = e.position;
    change(drag.move(parameter, pixels, e.isShiftDown()));
}

void Knob::mouseUp(const visage::MouseEvent&) { dragging = false; }

bool Knob::mouseWheel(const visage::MouseEvent& e) {
    if (!value || dragging || editor.isVisible()) return value.has_value();
    if (e.hasWheelMomentum()) return true; // stop when the fingers stop
    wheel += e.precise_wheel_delta_y;
    const auto steps = static_cast<int>(wheel);
    wheel -= static_cast<float>(steps);
    if (steps != 0) step(steps);
    return true;
}

void Knob::startTyping() {
    editor.setText(p6::valueText(parameter, *value));
    editor.setVisible(true);
    editor.requestKeyboardFocus();
    editor.selectAll();
    redraw();
}

void Knob::finishTyping(bool accept) {
    if (!editor.isVisible()) return;
    const auto typed = p6::parseValue(parameter, editor.text().toUtf8());
    editor.setVisible(false); // first: this can take the focus away and bring us back here
    if (accept && typed) change(*typed);
    redraw();
}

void Switch::draw(visage::Canvas& canvas) {
    const bool on = value.value_or(0) != 0;
    const float size = std::min(width(), height() - labelHeight()) * 0.5f, x = (width() - size) / 2;
    const float y = (height() - labelHeight() - size) / 2;
    canvas.setColor(on ? kAccent : kBody);
    canvas.roundedRectangle(x, y, size, size, size * 0.2f);
    canvas.setColor(on ? kAccent : kTrack);
    canvas.roundedRectangleBorder(x, y, size, size, size * 0.2f, std::max(1.0f, size * 0.06f));
    drawLabel(canvas);
}

void Switch::mouseDown(const visage::MouseEvent& e) {
    if (value && e.isLeftButton()) change(*value ? 0 : 1);
}

// A menu opened for one sound must not change the next one.
void Selector::show(std::optional<int> newValue) {
    if (!newValue && !menuAlive.expired()) menu->exit(); // from now on it ignores clicks
    Control::show(newValue);
}

void Selector::draw(visage::Canvas& canvas) {
    const float h = std::min(labelHeight() * 1.6f, height() - labelHeight()), y = (height() - labelHeight() - h) / 2;
    canvas.setColor(kBody);
    canvas.roundedRectangle(0, y, width(), h, h * 0.2f);
    canvas.setColor(kText);
    if (value) canvas.text(p6::valueText(parameter, *value), fontFor(labelHeight()), visage::Font::kCenter, 0, y, width(), h);
    drawLabel(canvas);
}

void Selector::mouseDown(const visage::MouseEvent& e) {
    if (!value || !e.isLeftButton()) return;
    if (!menuAlive.expired()) menu->exit();
    visage::PopupMenu options;
    for (int v = parameter.min; v <= parameter.max; ++v)
        options.addOption(v, p6::valueText(parameter, v)).select(v == *value);
    options.onSelection() = [this](int v) { change(v); };
    auto frame = std::make_unique<visage::PopupMenuFrame>(options);
    menu = frame.get();
    menuAlive = menu->aliveToken();
    menu->show(std::move(frame), this, {visage::PopupMenu::kNotSet, visage::PopupMenu::kNotSet});
}

EnvelopeView::EnvelopeView() { setAlphaTransparency(kNoSoundAlpha); }

void EnvelopeView::show(std::optional<Shape> newShape) {
    if (shape == newShape) return;
    shape = newShape;
    setAlphaTransparency(shape ? 1.0f : kNoSoundAlpha);
    redraw();
}

void EnvelopeView::draw(visage::Canvas& canvas) {
    canvas.setColor(kBody);
    canvas.roundedRectangle(0, 0, width(), height(), height() * 0.06f);
    if (!shape) return;
    const float margin = height() * 0.1f, w = width() - 2 * margin, h = height() - 2 * margin;
    // Each stage gets up to a quarter of the width; the last quarter holds the sustain level.
    const auto stage = [w](int v) { return w / 4 * static_cast<float>(v) / 127; };
    const float base = margin + h, sustain = base - h * static_cast<float>(shape->sustain) / 127;
    const float x0 = margin, x1 = x0 + stage(shape->attack), x2 = x1 + stage(shape->decay), x3 = x2 + w / 4,
                x4 = x3 + stage(shape->release);
    const float thick = std::max(1.5f, height() * 0.025f);
    canvas.setColor(kAccent);
    canvas.segment(x0, base, x1, margin, thick, true);
    canvas.segment(x1, margin, x2, sustain, thick, true);
    canvas.segment(x2, sustain, x3, sustain, thick, true);
    canvas.segment(x3, sustain, x4, base, thick, true);
}

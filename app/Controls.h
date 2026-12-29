#pragma once
#include "p6/Nrpn.h"
#include "p6/Program.h"
#include "p6/Values.h"
#include <algorithm>
#include <visage/ui.h>
#include <visage/widgets.h>

// A control for one parameter. It shows what it is told with show(), and asks
// onEdit before it changes anything itself. Every size follows from its bounds.
class Control : public visage::Frame {
public:
    Control(int nrpn, std::string label, const visage::Font& font);

    std::function<bool(p6::ParameterChange)> onEdit; // false: not possible now, keep the old value

    virtual void show(std::optional<int> newValue); // empty: no sound, so nothing to change
    void showFrom(const std::optional<p6::Program>& sound); // this parameter's value in it
    std::optional<int> shown() const { return value; }
    int nrpn() const { return parameter.nrpn; }

protected:
    bool change(int newValue);
    void step(int by);
    float labelHeight() const { return 0.2f * std::min(width(), height()); } // the longest label must fit
    void drawLabel(visage::Canvas& canvas) const;
    visage::Font fontFor(float lineHeight) const;

    const p6::Parameter& parameter;
    const std::string label;
    const visage::Font font;
    std::optional<int> value;
};

// Drag up or right to increase, with Shift for fine steps. The mouse wheel moves
// one step at a time. Double-click resets. Click the number to type a value.
class Knob : public Control {
public:
    Knob(int nrpn, std::string label, const visage::Font& font);

    void show(std::optional<int> newValue) override;
    void draw(visage::Canvas& canvas) override;
    void resized() override;
    void mouseDown(const visage::MouseEvent& e) override;
    void mouseDrag(const visage::MouseEvent& e) override;
    void mouseUp(const visage::MouseEvent& e) override;
    bool mouseWheel(const visage::MouseEvent& e) override;

    visage::TextEditor& entry() { return editor; }

private:
    float valueTop() const { return height() - 2 * labelHeight(); }
    void startTyping();
    void finishTyping(bool accept);

    p6::ValueDrag drag;
    visage::Point last;
    bool dragging = false;
    float wheel = 0;
    visage::TextEditor editor;
};

// Click to turn on or off.
class Switch : public Control {
public:
    using Control::Control;
    void draw(visage::Canvas& canvas) override;
    void mouseDown(const visage::MouseEvent& e) override;
};

// Click to choose from a menu of named values.
class Selector : public Control {
public:
    using Control::Control;
    void show(std::optional<int> newValue) override;
    void draw(visage::Canvas& canvas) override;
    void mouseDown(const visage::MouseEvent& e) override;
private:
    visage::PopupMenuFrame* menu = nullptr; // belongs to the window; valid while menuAlive is
    std::weak_ptr<bool> menuAlive;
};

// Draws an envelope. Changed with the knobs next to it.
class EnvelopeView : public visage::Frame {
public:
    struct Shape {
        int attack = 0, decay = 0, sustain = 0, release = 0; // 0-127
        bool operator==(const Shape&) const = default;
    };
    EnvelopeView();
    void show(std::optional<Shape> newShape);
    std::optional<Shape> shown() const { return shape; }
    void draw(visage::Canvas& canvas) override;
private:
    std::optional<Shape> shape;
};

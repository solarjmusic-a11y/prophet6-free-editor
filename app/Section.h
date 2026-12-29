#pragma once
#include "Controls.h"
#include <utility>
#include <vector>

// One tab's worth of controls. Subclasses register their controls with add()
// and arrange them in resized().
class Section : public visage::Frame {
public:
    using EditCallback = std::function<bool(p6::ParameterChange)>;

    explicit Section(EditCallback edit);

    virtual void show(const std::optional<p6::Program>& sound);
    Control* control(int nrpn) const;

protected:
    void add(Control& control);
    static int valueOf(const p6::Program& sound, int nrpn);

private:
    EditCallback edit;
    std::vector<std::pair<int, Control*>> controls;
};

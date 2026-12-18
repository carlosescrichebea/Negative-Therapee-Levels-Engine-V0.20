/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "toolpanel.h"
#include "rtengine/procparams.h"

class PointCurveEditor;
enum class PointCurveEdit;
class PointCurves final : public ToolParamBlock, public FoldableToolPanel {
    rtengine::procparams::PointCurvesParams state;
    PointCurveEditor* editor;
    Gtk::ToggleButton* channels[4];
    Gtk::SpinButton *input, *output;
    Gtk::Button *reset, *resetAll;
    int channel = 0;
    bool updating = false;
    bool editPending = false, enabledBeforeEdit = false;
    rtengine::ProcEvent editEvent, enableEvent;
    void syncPoint();
    void changed(PointCurveEdit phase);
    void selectChannel(int index);
public:
    static const Glib::ustring TOOL_NAME;
    PointCurves();
    void read(const rtengine::procparams::ProcParams*, const ParamsEdited* = nullptr) override;
    void write(rtengine::procparams::ProcParams*, ParamsEdited* = nullptr) override;
    void enabledChanged() override;
};

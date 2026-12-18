/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "toolpanel.h"
#include "widgets/basic/adjuster.h"

class ToneCurve;
class TonePad;
class NegativeLevels;

class PrintTone final : public ToolParamBlock, public FoldableToolPanel, public AdjusterListener
{
    ToneCurve& source;
    NegativeLevels* automaticSource;
    TonePad* pad;
    Adjuster* saturation;
    Gtk::Button* reset;
    Gtk::Button* automatic;
    Gtk::Label *brightnessValue, *contrastValue;
    void sync();
    void syncAutomatic();
public:
    static const Glib::ustring TOOL_NAME;
    explicit PrintTone(ToneCurve& source, NegativeLevels* automaticSource = nullptr);
    void read(const rtengine::procparams::ProcParams*, const ParamsEdited* = nullptr) override;
    // ToneCurve alone writes the shared parameters, independent of panel order.
    void write(rtengine::procparams::ProcParams*, ParamsEdited* = nullptr) override {}
    void setDefaults(const rtengine::procparams::ProcParams*, const ParamsEdited* = nullptr) override;
    void adjusterChanged(Adjuster*, double) override;
};

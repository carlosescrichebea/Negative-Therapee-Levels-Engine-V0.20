/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "toolpanel.h"
class NegativeLevels;
class TonePad;
class MyComboBoxText;

class PrintColor final : public ToolParamBlock, public FoldableToolPanel
{
    NegativeLevels& source;
    TonePad* pad;
    MyComboBoxText* range;
    Gtk::Label *temperature, *tint;
    Gtk::Button* reset;
    Gtk::Button* automatic;
    bool updating = false, applying = false;
    int shownRange = 1;
    unsigned generation = 0;
    void sync();
public:
    static const Glib::ustring TOOL_NAME;
    explicit PrintColor(NegativeLevels& source);
    void read(const rtengine::procparams::ProcParams*, const ParamsEdited* = nullptr) override;
    void write(rtengine::procparams::ProcParams*, ParamsEdited* = nullptr) override {}
};

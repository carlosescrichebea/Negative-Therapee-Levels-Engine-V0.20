/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "printcolor.h"
#include "negativelevels.h"
#include "negativeuicomponents.h"
#include "widgets/basic/tonepad.h"

const Glib::ustring PrintColor::TOOL_NAME = "printcolor";

PrintColor::PrintColor(NegativeLevels& source) : FoldableToolPanel(this, TOOL_NAME, M("TP_PRINTCOLOR_LABEL")), source(source)
{
    getExpander()->set_valign(Gtk::ALIGN_START);
    set_spacing(RTScalable::scalePixelSize(6));
    range = Gtk::manage(new MyComboBoxText());
    range->set_name("print-color-range");
    for (auto key : {"TP_RGBLEVELS_SELECT_BLACKS", "TP_RGBLEVELS_GAMMA", "TP_RGBLEVELS_SELECT_WHITES"}) range->append(M(key));
    range->get_accessible()->set_name(M("TP_PRINTCOLOR_RANGE"));
    range->set_tooltip_text(M("TP_PRINTCOLOR_RANGE_TOOLTIP"));
    range->signal_changed().connect([this]() {
        if (!updating) this->source.setColorRange(range->get_active_row_number());
    });
    pack_start(*range, Gtk::PACK_SHRINK);
    pad = Gtk::manage(new TonePad());
    pad->setColorMode();
    pad->set_tooltip_text(M("TP_PRINTCOLOR_TOOLTIP"));
    pad->get_accessible()->set_name(M("TP_PRINTCOLOR_LABEL"));
    pad->changed = [this](int v, int h, bool commit) {
        applying = true;
        this->source.setColorPosition(v, h, commit);
        applying = false;
    };
    pad->resetRequested = [this]() { this->source.resetColorRange(); };
    pack_start(*pad, Gtk::PACK_SHRINK);
    auto values = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(8)));
    temperature = Gtk::manage(new Gtk::Label());
    tint = Gtk::manage(new Gtk::Label());
    temperature->set_xalign(0.); tint->set_xalign(1.);
    values->pack_start(*temperature, Gtk::PACK_EXPAND_WIDGET);
    values->pack_start(*tint, Gtk::PACK_EXPAND_WIDGET);
    values->get_style_context()->add_class("dim-label");
    pack_start(*values, Gtk::PACK_SHRINK, RTScalable::scalePixelSize(2));
    reset = Gtk::manage(new Gtk::Button(M("TP_PRINTCOLOR_RESET")));
    NegativeUI::button(*reset, "undo-small");
    reset->signal_clicked().connect([this]() { pad->stop(); this->source.resetColorRange(); });
    automatic = NegativeUI::automaticActions(*this, *reset, "print-color-auto", "TP_RGBLEVELS_AUTO_WB");
    automatic->signal_clicked().connect([this]() { pad->stop(); this->source.applyAutoRGBBalance(); });
    source.colorControlsChanged.connect(sigc::mem_fun(*this, &PrintColor::sync));
    show_all_children();
    sync();
}

void PrintColor::sync()
{
    updating = true;
    const int selected = source.getColorRange();
    const unsigned currentGeneration = source.getColorGeneration();
    if (selected != shownRange || currentGeneration != generation) pad->stop();
    shownRange = selected; generation = currentGeneration;
    range->set_active(selected);
    const auto point = source.getColorPosition();
    const bool editable = source.canEditColor();
    if (!editable) pad->stop();
    // Histogram/preview callbacks can arrive while a newer mouse position is
    // awaiting its delayed RGB update. Let the pointer own the position until
    // release, then reflect the quantized native values. Profile/range changes
    // above still cancel the gesture immediately.
    if (!pad->isDragging()) pad->setValues(point[0], point[1], applying);
    pad->set_sensitive(editable);
    reset->set_sensitive(editable);
    automatic->set_sensitive(source.canAutoRGBBalance());
    temperature->set_text(M("TP_WBALANCE_TEMPERATURE") + ": " + std::to_string((point[0] - point[1]) / 2));
    tint->set_text(M("TP_PRINTCOLOR_TINT") + ": " + std::to_string(-(point[0] + point[1]) / 2));
    pad->get_accessible()->set_description(temperature->get_text() + "; " + tint->get_text());
    updating = false;
}

void PrintColor::read(const rtengine::procparams::ProcParams*, const ParamsEdited*)
{
    pad->stop();
    sync();
}

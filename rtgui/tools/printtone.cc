/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "printtone.h"
#include "tonecurve.h"
#include "negativelevels.h"
#include "widgets/basic/tonepad.h"
#include "negativeuicomponents.h"
#include "rtengine/procparams.h"

const Glib::ustring PrintTone::TOOL_NAME = "printtone";

PrintTone::PrintTone(ToneCurve& source, NegativeLevels* automaticSource) :
    FoldableToolPanel(this, TOOL_NAME, M("TP_PRINTTONE_LABEL")), source(source), automaticSource(automaticSource)
{
    getExpander()->set_valign(Gtk::ALIGN_START);
    set_spacing(RTScalable::scalePixelSize(6));
    pad = Gtk::manage(new TonePad());
    pad->set_tooltip_text(M("TP_PRINTTONE_TOOLTIP"));
    pad->get_accessible()->set_name(M("TP_PRINTTONE_LABEL"));
    pad->changed = [this](int b, int c, bool commit) { this->source.setPrintTone(b, c, commit); };
    pack_start(*pad, Gtk::PACK_SHRINK);
    auto values = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(8)));
    brightnessValue = Gtk::manage(new Gtk::Label());
    contrastValue = Gtk::manage(new Gtk::Label());
    brightnessValue->set_xalign(0.);
    contrastValue->set_xalign(1.);
    values->pack_start(*brightnessValue, Gtk::PACK_EXPAND_WIDGET);
    values->pack_start(*contrastValue, Gtk::PACK_EXPAND_WIDGET);
    values->get_style_context()->add_class("dim-label");
    pack_start(*values, Gtk::PACK_SHRINK, RTScalable::scalePixelSize(2));
    saturation = Gtk::manage(new Adjuster(M("TP_EXPOSURE_SATURATION"), -100, 100, 1, 0));
    saturation->set_name("print-tone-saturation");
    saturation->setLogScale(2, 0, true);
    saturation->setSaturationGradient();
    saturation->setAdjusterListener(this);
    pack_start(*saturation, Gtk::PACK_SHRINK);
    reset = Gtk::manage(new Gtk::Button(M("TP_PRINTTONE_RESET")));
    NegativeUI::button(*reset, "undo-small");
    reset->signal_clicked().connect([this]() { this->source.setPrintTone(0, 0, true); });
    automatic = NegativeUI::automaticActions(*this, *reset, "print-tone-auto", "TP_RGBLEVELS_AUTO_BRIGHTNESS");
    automatic->signal_clicked().connect([this]() {
        if (this->automaticSource && this->source.canEditPrintTone()) {
            pad->stop();
            this->automaticSource->applyAutoBrightness();
        }
    });
    source.printToneChanged.connect(sigc::mem_fun(*this, &PrintTone::sync));
    if (automaticSource) automaticSource->colorControlsChanged.connect(sigc::mem_fun(*this, &PrintTone::syncAutomatic));
    show_all_children();
    sync();
}

void PrintTone::sync()
{
    const auto values = source.getPrintTone();
    pad->setValues(values[0], values[1]);
    pad->set_sensitive(source.canEditPrintTone());
    reset->set_sensitive(source.canEditPrintTone());
    syncAutomatic();
    saturation->setValue(values[2]);
    saturation->setEnabled(source.canEditPrintTone());
    brightnessValue->set_text(M("TP_EXPOSURE_BRIGHTNESS") + ": " + std::to_string(values[0]));
    contrastValue->set_text(M("TP_EXPOSURE_CONTRAST") + ": " + std::to_string(values[1]));
    pad->get_accessible()->set_description(brightnessValue->get_text() + "; " + contrastValue->get_text());
}

void PrintTone::syncAutomatic()
{
    // Histogram readiness is independent of the tone values: refreshing the
    // button must not reposition/cancel a mouse gesture awaiting its next frame.
    automatic->set_sensitive(source.canEditPrintTone() && automaticSource && automaticSource->canAutoBrightness());
}

void PrintTone::read(const rtengine::procparams::ProcParams*, const ParamsEdited*)
{
    pad->stop();
    sync();
}

void PrintTone::setDefaults(const rtengine::procparams::ProcParams* pp, const ParamsEdited*)
{
    saturation->setDefault(pp->toneCurve.saturation);
}

void PrintTone::adjusterChanged(Adjuster*, double value)
{
    source.setPrintSaturation(value);
}

/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pointcurves.h"
#include "widgets/curves/pointcurveeditor.h"
#include "negativeuicomponents.h"
#include "paramsedited.h"
#include "eventmapper.h"
#include "rtengine/refreshmap.h"

const Glib::ustring PointCurves::TOOL_NAME = "pointcurves";

PointCurves::PointCurves() : FoldableToolPanel(this, TOOL_NAME, M("TP_POINTCURVES_LABEL"), false, true)
{
    getExpander()->set_valign(Gtk::ALIGN_START);
    editEvent = ProcEventMapper::getInstance()->newEvent(RGBCURVE, "TP_POINTCURVES_LABEL");
    enableEvent = ProcEventMapper::getInstance()->newEvent(RGBCURVE, "HISTORY_MSG_POINTCURVES_ENABLED");
    auto toolbar = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(4)));
    const char* labels[] = {"RGB", "R", "G", "B"};
    const char* names[] = {"TP_POINTCURVES_MASTER", "TP_RGBCURVES_RED", "TP_RGBCURVES_GREEN", "TP_RGBCURVES_BLUE"};
    const char* icons[] = {"circle-gray-small", "circle-red-small", "circle-green-small", "circle-blue-small"};
    for (int c = 0; c < 4; ++c) {
        channels[c] = Gtk::manage(new Gtk::ToggleButton(labels[c]));
        NegativeUI::button(*channels[c], icons[c]);
        channels[c]->set_tooltip_text(M(names[c]));
        channels[c]->get_accessible()->set_name(M(names[c]));
        toolbar->pack_start(*channels[c], Gtk::PACK_EXPAND_WIDGET);
        channels[c]->signal_clicked().connect([this, c]() { if (!updating) selectChannel(c); });
    }
    pack_start(*toolbar, Gtk::PACK_SHRINK);
    editor = Gtk::manage(new PointCurveEditor());
    editor->set_tooltip_text(M("TP_POINTCURVES_TOOLTIP"));
    editor->get_accessible()->set_name(M("TP_POINTCURVES_LABEL"));
    editor->edited = [this](PointCurveEdit phase) { changed(phase); };
    pack_start(*editor, Gtk::PACK_SHRINK, RTScalable::scalePixelSize(5));
    auto values = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(5)));
    input = Gtk::manage(new Gtk::SpinButton(1., 1));
    output = Gtk::manage(new Gtk::SpinButton(1., 1));
    int axis = 0;
    for (auto spin : {input, output}) {
        const auto label = M(axis++ ? "TP_POINTCURVES_OUTPUT" : "TP_POINTCURVES_INPUT");
        auto text = Gtk::manage(new Gtk::Label(label));
        values->pack_start(*text, Gtk::PACK_SHRINK);
        spin->set_range(0., 255.); spin->set_increments(1., 10.); spin->set_width_chars(5);
        spin->get_accessible()->set_name(label);
        values->pack_start(*spin, Gtk::PACK_EXPAND_WIDGET);
        spin->signal_value_changed().connect([this]() {
            if (!updating) editor->setPoint(input->get_value() / 255., output->get_value() / 255.);
        });
    }
    pack_start(*values, Gtk::PACK_SHRINK);
    auto buttons = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(5)));
    buttons->set_homogeneous(true);
    reset = Gtk::manage(new Gtk::Button(M("TP_POINTCURVES_RESET_CHANNEL")));
    resetAll = Gtk::manage(new Gtk::Button(M("TP_POINTCURVES_RESET_ALL")));
    for (auto button : {reset, resetAll}) {
        NegativeUI::button(*button, "undo-small"); buttons->pack_start(*button, Gtk::PACK_EXPAND_WIDGET);
    }
    reset->signal_clicked().connect([this]() {
        editor->setCurve(rtengine::procparams::PointCurvesParams().curves[channel], channel); changed(PointCurveEdit::Commit);
    });
    resetAll->signal_clicked().connect([this]() {
        const auto neutral = rtengine::procparams::PointCurvesParams().curves;
        if (state.curves == neutral) return;
        state.curves = neutral;
        editPending = true;
        editor->setCurve(state.curves[channel], channel); changed(PointCurveEdit::Commit);
    });
    pack_start(*buttons, Gtk::PACK_SHRINK, RTScalable::scalePixelSize(5));
    show_all_children(); selectChannel(0);
}

void PointCurves::selectChannel(int index)
{
    updating = true; channel = index;
    for (int c = 0; c < 4; ++c) channels[c]->set_active(c == channel);
    editor->setCurve(state.curves[channel], channel);
    updating = false; syncPoint();
}

void PointCurves::syncPoint()
{
    updating = true;
    double x = 0., y = 0.; const bool selected = editor->getPoint(x, y);
    input->set_sensitive(selected); output->set_sensitive(selected);
    input->set_value(x * 255.); output->set_value(y * 255.);
    updating = false;
}

void PointCurves::changed(PointCurveEdit phase)
{
    if (updating) return;
    syncPoint();
    if (phase == PointCurveEdit::Selection) return;
    const bool curveChanged = state.curves[channel] != editor->getCurve();
    if (phase == PointCurveEdit::Cancel) {
        const bool refresh = curveChanged || (editPending && getEnabled() != enabledBeforeEdit);
        state.curves[channel] = editor->getCurve();
        if (editPending) setEnabled(enabledBeforeEdit);
        editPending = false;
        if (refresh && listener) listener->panelChanged(editEvent, "");
        return;
    }
    if (!curveChanged && !editPending) return;
    if (!editPending) enabledBeforeEdit = getEnabled();
    const bool commit = phase == PointCurveEdit::Commit;
    editPending = !commit;
    state.curves[channel] = editor->getCurve();
    set_inconsistent(false);
    if (!getEnabled()) { disableListener(); setEnabled(true); enableListener(); }
    // Preview remains throttled, but only the completed gesture enters History.
    if (listener) listener->panelChanged(editEvent, commit ? M("HISTORY_CUSTOMCURVE") : Glib::ustring());
}

void PointCurves::read(const rtengine::procparams::ProcParams* pp, const ParamsEdited* edited)
{
    disableListener(); state = pp->pointCurves;
    editPending = false;
    for (auto& curve : state.curves) curve = rtengine::safePointCurve(curve);
    setEnabled(state.enabled);
    set_inconsistent(multiImage && edited && !edited->pointCurves);
    selectChannel(channel); enableListener();
}

void PointCurves::write(rtengine::procparams::ProcParams* pp, ParamsEdited* edited)
{
    state.enabled = getEnabled(); pp->pointCurves = state;
    if (edited) edited->pointCurves = !get_inconsistent();
}

void PointCurves::enabledChanged()
{
    if (listener) listener->panelChanged(enableEvent, M(get_inconsistent() ? "GENERAL_UNCHANGED"
        : getEnabled() ? "GENERAL_ENABLED" : "GENERAL_DISABLED"));
}

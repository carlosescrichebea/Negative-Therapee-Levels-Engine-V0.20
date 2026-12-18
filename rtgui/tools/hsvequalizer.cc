/*
 *  This file is part of RawTherapee.
 *
 *  RawTherapee is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  RawTherapee is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with RawTherapee.  If not, see <https://www.gnu.org/licenses/>.
 *
 *  2010 Ilya Popov <ilia_popov@rambler.ru>
 */
#include "hsvequalizer.h"

#include <algorithm>
#include <cmath>

#include "eventmapper.h"
#include "options.h"
#include "rtimage.h"
#include "widgets/curves/curveeditor.h"
#include "widgets/curves/curveeditorgroup.h"

#include "rtengine/color.h"
#include "rtengine/curves.h"
#include "rtengine/colormixerspace.h"
#include "rtengine/iccstore.h"
#include "rtengine/procparams.h"

using namespace rtengine;
using namespace rtengine::procparams;

const Glib::ustring HSVEqualizer::TOOL_NAME = "hsvequalizer";

namespace {
// HSV hue centers, ordered around the periodic curve. Red wraps across 0/1.
constexpr double mixerHues[] = {0., 1./12., 1./6., 1./3., 1./2., 2./3., 3./4., 11./12.};
const char* const mixerColors[] = {
    "TP_COLORMIXER_RED", "TP_COLORMIXER_ORANGE", "TP_COLORMIXER_YELLOW", "TP_COLORMIXER_GREEN",
    "TP_COLORMIXER_AQUA", "TP_COLORMIXER_BLUE", "TP_COLORMIXER_PURPLE", "TP_COLORMIXER_MAGENTA"
};
// Hue: +/-30 degrees. Saturation and value use the native HSV curve range.
constexpr double mixerScales[] = {1./2400., 1./200., 1./200.};

std::vector<double> mixerCurve(const double* values, int channel)
{
    std::vector<double> curve{FCT_MinMaxCPoints};
    for (int i = 0; i < 8; ++i) {
        curve.insert(curve.end(), {mixerHues[i], 0.5 + values[i] * mixerScales[channel], 0.35, 0.35});
    }
    return curve;
}

bool readMixerCurve(const std::vector<double>& curve, double* values, int channel)
{
    std::fill(values, values + 8, 0.);
    if (curve.size() == 1 && curve[0] == FCT_Linear) {
        return true;
    }
    if (curve.size() != 33 || curve[0] != FCT_MinMaxCPoints) {
        return false;
    }
    for (int i = 0; i < 8; ++i) {
        const int k = 1 + 4 * i;
        const double value = (curve[k + 1] - 0.5) / mixerScales[channel];
        if (!std::isfinite(value) || std::abs(curve[k] - mixerHues[i]) > 1.e-6
            || std::abs(curve[k + 2] - 0.35) > 1.e-6
            || std::abs(curve[k + 3] - 0.35) > 1.e-6
            || std::abs(value) > 100.0001) {
            return false;
        }
        values[i] = std::max(-100., std::min(100., value));
    }
    return true;
}

std::array<double, 8> mixerWeights(double hue, bool perceptual)
{
    std::array<double, 8> weights{};
    hue -= std::floor(hue);
    for (int i = 0; i < 8; ++i) {
        const double right = i == 7 ? 1. : mixerHues[i + 1];
        if (hue >= mixerHues[i] && hue < right) {
            double blend = (hue - mixerHues[i]) / (right - mixerHues[i]);
            // Yellow-green foliage belongs primarily to Green from about 80°.
            // Keep a continuous overlap and leave pure yellow/green unchanged.
            if (perceptual && i == 2) blend /= blend + 0.5 * (1. - blend);
            const double snapped = blend < 1.e-6 ? 0. : blend > 1. - 1.e-6 ? 1. : blend;
            weights[i] = 1. - snapped;
            weights[(i + 1) % 8] = snapped;
            break;
        }
    }
    return weights;
}
}

//%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%

HSVEqualizer::HSVEqualizer () : FoldableToolPanel(this, TOOL_NAME, M("TP_HSVEQUALIZER_LABEL"), false, true),
    EditSubscriber(ET_PIPETTE), pipetteNotify([this]() { notifyPipetteChange(); }, 40, 80)
{

    setEditID(EUID_ColorMixer, BT_IMAGEFLOAT);
    mixerEvent = ProcEventMapper::getInstance()->newEvent(AUTOEXP, "HISTORY_MSG_COLORMIXER");
    auto pipettes = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, 3));
    pipettes->set_homogeneous(true);
    const char* labels[] = {"TP_COLORMIXER_HUE", "TP_COLORMIXER_SAT", "TP_COLORMIXER_VALUE"};
    const char* tooltips[] = {"TP_COLORMIXER_PICK_HUE", "TP_COLORMIXER_PICK_SAT", "TP_COLORMIXER_PICK_VALUE"};
    for (int c = 0; c < 3; ++c) {
        mixerPipettes[c] = Gtk::manage(new Gtk::ToggleButton(M(labels[c])));
        mixerPipettes[c]->set_image(*Gtk::manage(new RTImage("color-picker-small", Gtk::ICON_SIZE_MENU)));
        mixerPipettes[c]->set_image_position(Gtk::POS_LEFT);
        mixerPipettes[c]->set_always_show_image(true);
        mixerPipettes[c]->set_tooltip_text(M(tooltips[c]));
        mixerPipettes[c]->signal_toggled().connect([this, c]() { pipetteToggled(c); });
        pipettes->pack_start(*mixerPipettes[c], Gtk::PACK_EXPAND_WIDGET);
    }
    pack_start(*pipettes, Gtk::PACK_SHRINK, 4);
    pipetteStatus = Gtk::manage(new Gtk::Label());
    pipetteStatus->set_line_wrap(true);
    pipetteStatus->set_max_width_chars(32);
    pipetteStatus->set_xalign(0.f);
    pipetteStatus->set_no_show_all(true);
    pack_start(*pipetteStatus, Gtk::PACK_SHRINK, 2);
    mixerColor = Gtk::manage(new MyComboBoxText());
    mixerColor->set_tooltip_text(M("TP_COLORMIXER_HINT"));
    for (auto color : mixerColors) {
        mixerColor->append(M(color));
    }
    mixerColor->set_active(0);
    mixerColor->signal_changed().connect(sigc::mem_fun(*this, &HSVEqualizer::showMixerColor));
    pack_start(*mixerColor, Gtk::PACK_SHRINK, 4);
    for (int c = 0; c < 3; ++c) {
        mixerAdjusters[c] = Gtk::manage(new Adjuster(M(labels[c]), -100., 100., 1., 0.));
        mixerAdjusters[c]->setAdjusterListener(this);
        // Commit before the user selects another color; a delayed callback
        // would otherwise apply to the newly selected family.
        mixerAdjusters[c]->setDelay(0);
        pack_start(*mixerAdjusters[c], Gtk::PACK_SHRINK, 2);
    }
    mixerAdjusters[2]->set_tooltip_text(M("TP_COLORMIXER_VALUE_TOOLTIP"));
    mixerStatus = Gtk::manage(new Gtk::Label());
    mixerStatus->set_no_show_all(true);
    mixerStatus->set_line_wrap(true);
    pack_start(*mixerStatus, Gtk::PACK_SHRINK, 4);
    mixerReset = Gtk::manage(new Gtk::Button(M("TP_COLORMIXER_RESET")));
    mixerReset->set_tooltip_text(M("TP_COLORMIXER_RESET_TOOLTIP"));
    mixerReset->signal_clicked().connect(sigc::mem_fun(*this, &HSVEqualizer::resetMixer));
    pack_start(*mixerReset, Gtk::PACK_SHRINK, 4);

    std::vector<GradientMilestone> bottomMilestones;
    float R, G, B;

    // -0.1 rad < Hue < 1.6 rad
    for (int i = 0; i < 7; i++) {
        float x = i / 6.0;
        Color::hsv2rgb01(x, 0.5f, 0.5f, R, G, B);
        bottomMilestones.push_back( GradientMilestone(double(x), double(R), double(G), double(B)) );
    }

    curveEditorG = new CurveEditorGroup (App::get().mut_options().lastHsvCurvesDir, M("TP_HSVEQUALIZER_CHANNEL"));
    curveEditorG->setCurveListener (this);

    hshape = static_cast<FlatCurveEditor*>(curveEditorG->addCurve(CT_Flat, M("TP_HSVEQUALIZER_HUE")));
    hshape->setEditID(EUID_HSV_H, BT_SINGLEPLANE_FLOAT);
    hshape->setBottomBarBgGradient(bottomMilestones);
    //hshape->setLeftBarColorProvider(this);  Not working yet
    hshape->setCurveColorProvider(this, 1);

    sshape = static_cast<FlatCurveEditor*>(curveEditorG->addCurve(CT_Flat, M("TP_HSVEQUALIZER_SAT")));
    sshape->setEditID(EUID_HSV_S, BT_SINGLEPLANE_FLOAT);
    sshape->setBottomBarBgGradient(bottomMilestones);
    //sshape->setLeftBarColorProvider(this);  Not working yet
    sshape->setCurveColorProvider(this, 2);

    vshape = static_cast<FlatCurveEditor*>(curveEditorG->addCurve(CT_Flat, M("TP_HSVEQUALIZER_VAL")));
    vshape->setEditID(EUID_HSV_V, BT_SINGLEPLANE_FLOAT);
    vshape->setBottomBarBgGradient(bottomMilestones);
    //vshape->setLeftBarColorProvider(this);  Not working yet
    vshape->setCurveColorProvider(this, 3);

    // This will add the reset button at the end of the curveType buttons
    curveEditorG->curveListComplete();

    advancedCurves = Gtk::manage(new Gtk::Expander(M("TP_COLORMIXER_ADVANCED")));
    advancedCurves->add(*curveEditorG);
    pack_start (*advancedCurves, Gtk::PACK_SHRINK, 4);
    showMixerColor();

    //curveEditorG->show();
}

//%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%

HSVEqualizer::~HSVEqualizer ()
{
    pipetteNotify.cancel();
    pendingPipetteChange = false;
    switchOffEditMode();
    delete curveEditorG;
}


void HSVEqualizer::read (const ProcParams* pp, const ParamsEdited* pedited)
{
    pipetteNotify.cancel();
    pendingPipetteChange = false;
    switchOffEditMode();
    disableListener ();
    colorManaged = pp->hsvequalizer.colorManaged;
    auto store = ICCStore::getInstance();
    mixerSpace.reset(new ColorMixerSpace(store->workingSpaceMatrix(pp->icm.workingProfile),
                                         store->workingSpaceInverseMatrix(pp->icm.workingProfile)));

    if (pedited) {
        hshape->setUnChanged (!pedited->hsvequalizer.hcurve);
        sshape->setUnChanged (!pedited->hsvequalizer.scurve);
        vshape->setUnChanged (!pedited->hsvequalizer.vcurve);
        set_inconsistent(multiImage && !pedited->hsvequalizer.enabled);
    }

    hshape->setCurve         (pp->hsvequalizer.hcurve);
    sshape->setCurve         (pp->hsvequalizer.scurve);
    vshape->setCurve         (pp->hsvequalizer.vcurve);
    setEnabled(pp->hsvequalizer.enabled);
    syncMixer();

    enableListener ();
}

void HSVEqualizer::setEditProvider (EditDataProvider *provider)
{
    if (provider != getEditProvider()) {
        pipetteNotify.cancel();
        pendingPipetteChange = false;
        switchOffEditMode();
    }
    EditSubscriber::setEditProvider(provider);
    hshape->setEditProvider(provider);
    sshape->setEditProvider(provider);
    vshape->setEditProvider(provider);
}

void HSVEqualizer::autoOpenCurve ()
{
    // Open up the first curve if selected
    bool active = hshape->openIfNonlinear();

    if (!active) {
        active = sshape->openIfNonlinear();
    }

    if (!active) {
        vshape->openIfNonlinear();
    }
}

void HSVEqualizer::write (ProcParams* pp, ParamsEdited* pedited)
{
    pp->hsvequalizer.enabled = getEnabled();
    pp->hsvequalizer.colorManaged = colorManaged;
    pp->hsvequalizer.hcurve = hshape->getCurve ();
    pp->hsvequalizer.scurve = sshape->getCurve ();
    pp->hsvequalizer.vcurve = vshape->getCurve ();

    if (pedited) {

        pedited->hsvequalizer.colorManaged = !batchMode;
        pedited->hsvequalizer.hcurve = !hshape->isUnChanged ();
        pedited->hsvequalizer.scurve = !sshape->isUnChanged ();
        pedited->hsvequalizer.vcurve = !vshape->isUnChanged ();
        pedited->hsvequalizer.enabled = !get_inconsistent();
    }
}

/*
 * Curve listener
 *
 * If more than one curve has been added, the curve listener is automatically
 * set to 'multi=true', and send a pointer of the modified curve in a parameter
 */
void HSVEqualizer::curveChanged (CurveEditor* ce)
{
    switchOffEditMode();
    syncMixer();

    if (listener && getEnabled()) {
        if (ce == hshape) {
            listener->panelChanged (EvHSVEqualizerH, M("HISTORY_CUSTOMCURVE"));
        }

        if (ce == sshape) {
            listener->panelChanged (EvHSVEqualizerS, M("HISTORY_CUSTOMCURVE"));
        }

        if (ce == vshape) {
            listener->panelChanged (EvHSVEqualizerV, M("HISTORY_CUSTOMCURVE"));
        }
    }
}

void HSVEqualizer::colorForValue (double valX, double valY, enum ColorCaller::ElemType elemType, int callerId, ColorCaller* caller)
{

    float r, g, b;

    if (elemType == ColorCaller::CCET_VERTICAL_BAR) {
        valY = 0.5;
    }

    if (callerId == 1) {        // Hue = f(Hue)

        float h = float((valY - 0.5) * 2. + valX);

        if (h > 1.0f) {
            h -= 1.0f;
        } else if (h < 0.0f) {
            h += 1.0f;
        }

        Color::hsv2rgb01(h, 0.5f, 0.5f, r, g, b);
        caller->ccRed = double(r);
        caller->ccGreen = double(g);
        caller->ccBlue = double(b);
    } else if (callerId == 2) { // Saturation = f(Hue)
        Color::hsv2rgb01(float(valX), float(valY), 0.5f, r, g, b);
        caller->ccRed = double(r);
        caller->ccGreen = double(g);
        caller->ccBlue = double(b);
    } else if (callerId == 3) { // Value = f(Hue)
        Color::hsv2rgb01(float(valX), 0.5f, float(valY), r, g, b);
        caller->ccRed = double(r);
        caller->ccGreen = double(g);
        caller->ccBlue = double(b);
    } else {
        printf("Error: no curve displayed!\n");
    }

}

void HSVEqualizer::setBatchMode (bool batchMode)
{
    switchOffEditMode();
    ToolPanel::setBatchMode (batchMode);

    curveEditorG->setBatchMode (batchMode);
    mixerColor->set_sensitive(!batchMode);
    mixerReset->set_sensitive(!batchMode);
    syncMixer();
}

void HSVEqualizer::syncMixer()
{
    FlatCurveEditor* curves[] = {hshape, sshape, vshape};
    bool compatible = true;
    for (int c = 0; c < 3; ++c) {
        mixerCompatible[c] = readMixerCurve(curves[c]->getCurve(), mixerValues[c], c);
        compatible = compatible && mixerCompatible[c];
    }
    mixerStatus->set_text(M(batchMode ? "TP_COLORMIXER_BATCH" :
                            compatible ? "TP_COLORMIXER_HINT" : "TP_COLORMIXER_CUSTOM"));
    mixerStatus->set_visible(batchMode || !compatible);
    if (!compatible || batchMode) {
        advancedCurves->set_expanded(true);
    }
    showMixerColor();
}

void HSVEqualizer::showMixerColor()
{
    const int color = mixerColor->get_active_row_number();
    if (color < 0 || color >= 8) {
        return;
    }
    for (int c = 0; c < 3; ++c) {
        mixerAdjusters[c]->set_sensitive(!batchMode && mixerCompatible[c]);
        mixerPipettes[c]->set_sensitive(getEnabled() && !batchMode && mixerCompatible[c]);
        mixerAdjusters[c]->setValue(mixerCompatible[c] ? mixerValues[c][color] : 0.);
    }
    std::vector<GradientMilestone> hueStops, saturationStops;
    for (int i = 0; i <= 8; ++i) {
        const double position = i / 8.;
        double hue = mixerHues[color] + (position - 0.5) / 6.;
        hue -= std::floor(hue);
        float r, g, b;
        Color::hsv2rgb01(hue, 0.8f, 0.9f, r, g, b);
        hueStops.emplace_back(position, r, g, b);
        Color::hsv2rgb01(mixerHues[color], position, 0.9f, r, g, b);
        saturationStops.emplace_back(position, r, g, b);
    }
    float r, g, b;
    Color::hsv2rgb01(mixerHues[color], 0.75f, 0.9f, r, g, b);
    mixerAdjusters[0]->setSliderGradient(hueStops);
    mixerAdjusters[1]->setSliderGradient(saturationStops);
    mixerAdjusters[2]->setSliderGradient({{0., 0.08, 0.08, 0.08}, {0.5, r, g, b}, {1., 0.95, 0.95, 0.95}});
}

void HSVEqualizer::adjusterChanged(Adjuster* adjuster, double value)
{
    switchOffEditMode();
    const int color = mixerColor->get_active_row_number();
    if (batchMode || color < 0 || color >= 8) {
        return;
    }
    FlatCurveEditor* curves[] = {hshape, sshape, vshape};
    const char* labels[] = {"TP_COLORMIXER_HUE", "TP_COLORMIXER_SAT", "TP_COLORMIXER_VALUE"};
    for (int c = 0; c < 3; ++c) {
        if (adjuster == mixerAdjusters[c] && mixerCompatible[c]) {
            if (value != mixerValues[c][color] && std::all_of(mixerCompatible, mixerCompatible + 3, [](bool v) { return v; })) {
                colorManaged = true;
            }
            mixerValues[c][color] = value;
            disableListener();
            curves[c]->setCurve(mixerCurve(mixerValues[c], c));
            curves[c]->setUnChanged(false);
            enableListener();
            if (listener && getEnabled()) {
                listener->panelChanged(mixerEvent, M(mixerColors[color]) + " / "
                                       + M(labels[c]) + ": " + adjuster->getTextValue());
            }
            break;
        }
    }
}

void HSVEqualizer::resetMixer()
{
    if (batchMode) {
        return;
    }
    switchOffEditMode();
    colorManaged = true;
    disableListener();
    for (auto curve : {hshape, sshape, vshape}) {
        curve->setCurve({FCT_Linear});
        curve->setUnChanged(false);
    }
    syncMixer();
    enableListener();
    if (listener && getEnabled()) {
        listener->panelChanged(mixerEvent, M("GENERAL_RESET"));
    }
}


void HSVEqualizer::enabledChanged()
{
    if (!getEnabled()) switchOffEditMode();
    for (int c = 0; c < 3; ++c) {
        mixerPipettes[c]->set_sensitive(getEnabled() && !batchMode && mixerCompatible[c]);
    }
    if (listener) {
        if (get_inconsistent()) {
            listener->panelChanged (EvHSVEqEnabled, M("GENERAL_UNCHANGED"));
        } else if (getEnabled()) {
            listener->panelChanged (EvHSVEqEnabled, M("GENERAL_ENABLED"));
        } else {
            listener->panelChanged (EvHSVEqEnabled, M("GENERAL_DISABLED"));
        }
    }
}

void HSVEqualizer::pipetteToggled(int channel)
{
    if (changingPipette) return;
    if (!mixerPipettes[channel]->get_active()) {
        if (activePipette == channel) switchOffEditMode();
        return;
    }
    if (!getEditProvider() || !getEnabled() || batchMode || !mixerCompatible[channel]) {
        switchOffEditMode();
        return;
    }
    notifyPipetteChange();
    changingPipette = true;
    for (int c = 0; c < 3; ++c) if (c != channel) mixerPipettes[c]->set_active(false);
    changingPipette = false;
    activePipette = channel;
    dragValid = false;
    action = Action::NONE;
    sampledColorManaged = colorManaged || std::all_of(mixerCompatible, mixerCompatible + 3, [](bool v) { return v; });
    sampledHueCurve.reset(channel > 0 ? new FlatCurve(hshape->getCurve()) : nullptr);
    pipetteStatus->set_text(M("TP_COLORMIXER_PICK_HINT"));
    pipetteStatus->show();
    if (!isCurrentSubscriber()) {
        subscribe();
        getEditProvider()->setPipetteVal1(-1.f);
        getEditProvider()->setPipetteVal2(-1.f);
        getEditProvider()->setPipetteVal3(-1.f);
        if (listener) listener->refreshPreview(mixerEvent);
    }
}

void HSVEqualizer::switchOffEditMode()
{
    notifyPipetteChange();
    action = Action::NONE;
    dragValid = false;
    activePipette = -1;
    sampledHueCurve.reset();
    changingPipette = true;
    for (auto button : mixerPipettes) button->set_active(false);
    changingPipette = false;
    pipetteStatus->hide();
    if (isCurrentSubscriber()) unsubscribe();
}

bool HSVEqualizer::sampleMixerHue(double& hue) const
{
    auto provider = getEditProvider();
    if (!provider || provider->getObject() <= 0) return false;
    float r = provider->getPipetteVal1(), g = provider->getPipetteVal2(), b = provider->getPipetteVal3();
    if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b) || std::max({r, g, b}) <= 0.f) return false;
    if (sampledColorManaged) {
        if (!mixerSpace) return false;
        mixerSpace->toPerceptual(r, g, b);
    }
    float h, s, v;
    Color::rgb2hsvtc(r, g, b, h, s, v);
    if (!std::isfinite(h) || !std::isfinite(s) || s < 0.02f || v <= 0.f) return false;
    h /= 6.f;
    // Saturation/value curves are evaluated after the hue curve in the engine.
    if (sampledHueCurve) {
        h = (sampledHueCurve->getVal(h) - 0.5) * 2.0 + static_cast<double>(h);
        if (h > 1.f) h -= 1.f;
        else if (h < 0.f) h += 1.f;
    }
    hue = h;
    return std::isfinite(hue);
}

CursorShape HSVEqualizer::getCursor(int, int, int) const
{
    return isDragging() ? CSResizeHeight : CSSpotWB;
}

bool HSVEqualizer::mouseOver(int)
{
    if (activePipette < 0 || isDragging()) return false;
    double hue;
    Glib::ustring text = M("TP_COLORMIXER_PICK_HINT");
    if (getEditProvider() && getEditProvider()->getObject() > 0) {
        if (sampleMixerHue(hue)) {
            const auto weights = mixerWeights(hue, sampledColorManaged);
            Glib::ustring colors;
            for (int i = 0; i < 8; ++i) {
                if (weights[i] > 0.001) {
                    if (!colors.empty()) colors += " / ";
                    colors += M(mixerColors[i]);
                }
            }
            text = colors + " — " + M("TP_COLORMIXER_PICK_HINT");
        } else {
            text = M("TP_COLORMIXER_PICK_INVALID");
        }
    }
    if (pipetteStatus->get_text() != text) pipetteStatus->set_text(text);
    return true;
}

bool HSVEqualizer::button1Pressed(int)
{
    if (activePipette < 0 || !getEnabled() || batchMode || !mixerCompatible[activePipette]) return false;
    // Consume the gesture even if the sample is gray or not ready; it must not
    // accidentally pan the image while a targeted adjustment tool is selected.
    action = Action::DRAGGING;
    double hue;
    dragValid = sampleMixerHue(hue);
    if (!dragValid) {
        pipetteStatus->set_text(M("TP_COLORMIXER_PICK_INVALID"));
        return true;
    }
    dragWeights = mixerWeights(hue, sampledColorManaged);
    std::copy(mixerValues[activePipette], mixerValues[activePipette] + 8, dragValues.begin());
    previousDragY = 0;
    dragAmount = 0.;
    const auto primary = std::max_element(dragWeights.begin(), dragWeights.end()) - dragWeights.begin();
    mixerColor->set_active(primary);
    return true;
}

bool HSVEqualizer::drag1(int modifierKey)
{
    if (!dragValid || !isDragging() || activePipette < 0 || !getEditProvider()) return false;
    const int y = getEditProvider()->deltaScreen.y;
    dragAmount -= (y - previousDragY) * ((modifierKey & GDK_SHIFT_MASK) ? 0.05 : 0.5);
    previousDragY = y;
    double minimum = 0., maximum = 0.;
    for (int i = 0; i < 8; ++i) {
        if (dragWeights[i] > 0.) {
            minimum = std::min(minimum, (-100. - dragValues[i]) / dragWeights[i]);
            maximum = std::max(maximum, (100. - dragValues[i]) / dragWeights[i]);
        }
    }
    dragAmount = std::max(minimum, std::min(maximum, dragAmount));
    bool changed = false;
    for (int i = 0; i < 8; ++i) {
        const double value = std::round(std::max(-100., std::min(100., dragValues[i] + dragAmount * dragWeights[i])));
        changed = changed || mixerValues[activePipette][i] != value;
        mixerValues[activePipette][i] = value;
    }
    if (changed) {
        colorManaged = sampledColorManaged;
        FlatCurveEditor* curves[] = {hshape, sshape, vshape};
        disableListener();
        curves[activePipette]->setCurve(mixerCurve(mixerValues[activePipette], activePipette));
        curves[activePipette]->setUnChanged(false);
        showMixerColor();
        enableListener();
        pendingPipetteChange = true;
        pipetteNotify();
    }
    return false;
}

bool HSVEqualizer::button1Released()
{
    notifyPipetteChange();
    action = Action::NONE;
    dragValid = false;
    mouseOver(0);
    return true;
}

void HSVEqualizer::notifyPipetteChange()
{
    pipetteNotify.cancel();
    if (!pendingPipetteChange) return;
    pendingPipetteChange = false;
    if (activePipette < 0 || !listener || !getEnabled() || batchMode) return;
    const char* labels[] = {"TP_COLORMIXER_HUE", "TP_COLORMIXER_SAT", "TP_COLORMIXER_VALUE"};
    const int color = mixerColor->get_active_row_number();
    if (color >= 0 && color < 8) {
        listener->panelChanged(mixerEvent, M(labels[activePipette]) + " / " + M(mixerColors[color])
                               + ": " + mixerAdjusters[activePipette]->getTextValue());
    }
}

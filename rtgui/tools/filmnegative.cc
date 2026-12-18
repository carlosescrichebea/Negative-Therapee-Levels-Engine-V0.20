/*
 *  This file is part of RawTherapee.
 *
 *  Copyright (c) 2019 Alberto Romei <aldrop8@gmail.com>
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
 */
#include <iomanip>

#include "filmnegative.h"

#include "editwidgets.h"
#include "eventmapper.h"
#include "options.h"
#include "widgets/basic/slidercolors.h"
#include "rtimage.h"

#include "rtengine/procparams.h"
#include "rtengine/color.h"
#include "rtengine/negativelevels.h"
#include "negativeareaselection.h"
#include "negativeuicomponents.h"

const Glib::ustring FilmNegative::TOOL_NAME = "filmnegative";

namespace
{

/**
 * Observer to use for displaying the temperature and tint equivalent of the
 * multipliers.
 */
constexpr rtengine::StandardObserver standard_observer = rtengine::ColorTemp::DEFAULT_OBSERVER;

double toAdjuster(double v)
{
    return CLAMP(std::log2(v), 6, 16) - 6;
}

double fromAdjuster(double v)
{
    return std::pow(2, v + 6);
}

Adjuster* createExponentAdjuster(AdjusterListener* listener, const Glib::ustring& label, double minV, double maxV, double step, double defaultVal)
{
    Adjuster* const adj = Gtk::manage(new Adjuster(label, minV, maxV, step, defaultVal));
    adj->setAdjusterListener(listener);
    adj->setLogScale(6, 1, true);

    const auto& options = App::get().options();
    adj->setDelay(std::max(options.adjusterMinDelay, options.adjusterMaxDelay));

    adj->show();
    return adj;
}

Adjuster* createLevelAdjuster(AdjusterListener* listener, const Glib::ustring& label)
{
//    Adjuster* const adj = Gtk::manage(new Adjuster(label, 1.0, 65535.0, 1.0, rtengine::MAXVALF / 24.));
    Adjuster* const adj = Gtk::manage(new Adjuster(label, 0.0, 10.0, 0.01, toAdjuster(rtengine::MAXVALF / 24.)));
    adj->setAdjusterListener(listener);
//    adj->setLogScale(6, 1000.0, true);

    const auto& options = App::get().options();
    adj->setDelay(std::max(options.adjusterMinDelay, options.adjusterMaxDelay));

    adj->show();
    return adj;
}

Adjuster* createBalanceAdjuster(AdjusterListener* listener, const Glib::ustring& label, double minV, double maxV, double defaultVal,
                                const Glib::ustring& leftIcon, const Glib::ustring& rightIcon)
{
    Adjuster* const adj = Gtk::manage(new Adjuster(label, minV, maxV, 0.01, defaultVal,
                                      Gtk::manage(new RTImage(leftIcon)), Gtk::manage(new RTImage(rightIcon))));
    adj->setAdjusterListener(listener);
    adj->setLogScale(9, 0, true);

    const auto& options = App::get().options();
    adj->setDelay(std::max(options.adjusterMinDelay, options.adjusterMaxDelay));

    adj->show();
    return adj;
}


Glib::ustring fmt(const RGB& rgb)
{
    if (rgb.r <= 0.f && rgb.g <= 0.f && rgb.b <= 0.f) {
        return "- - -";
    } else {
        return Glib::ustring::format(std::fixed, std::setprecision(1), rgb.r) + " " +
               Glib::ustring::format(std::fixed, std::setprecision(1), rgb.g) + " " +
               Glib::ustring::format(std::fixed, std::setprecision(1), rgb.b);
    }
}


RGB getFilmNegativeExponents(const RGB &ref1, const RGB &ref2) // , const RGB &clearValsOut, const RGB &denseValsOut)
{
    using rtengine::settings;

    RGB clearVals = ref1;
    RGB denseVals = ref2;

    // Detect which one is the dense spot, based on green channel
    if (clearVals.g < denseVals.g) {
        std::swap(clearVals, denseVals);
        //std::swap(clearValsOut, denseValsOut);
    }

    if (settings->verbose) {
        printf("Clear input values: R=%g G=%g B=%g\n", static_cast<double>(clearVals.r), static_cast<double>(clearVals.g), static_cast<double>(clearVals.b));
        printf("Dense input values: R=%g G=%g B=%g\n", static_cast<double>(denseVals.r), static_cast<double>(denseVals.g), static_cast<double>(denseVals.b));

        // printf("Clear output values: R=%g G=%g B=%g\n", static_cast<double>(clearValsOut.r), static_cast<double>(clearValsOut.g), static_cast<double>(clearValsOut.b));
        // printf("Dense output values: R=%g G=%g B=%g\n", static_cast<double>(denseValsOut.r), static_cast<double>(denseValsOut.g), static_cast<double>(denseValsOut.b));
    }

    const float denseGreenRatio = clearVals.g / denseVals.g;

    // Calculate logarithms in arbitrary base
    const auto logBase =
        [](float base, float num) -> float
        {
            return std::log(num) / std::log(base);
        };

    // const auto ratio =
    //     [](float a, float b) -> float
    //     {
    //         return a > b ? a / b : b / a;
    //     };

    RGB newExps;
    newExps.r = logBase(clearVals.r / denseVals.r, denseGreenRatio);
    newExps.g = 1.f; // logBase(ratio(clearVals.g, denseVals.g), ratio(denseValsOut.g, clearValsOut.g) );
    newExps.b = logBase(clearVals.b / denseVals.b, denseGreenRatio);



    if (settings->verbose) {
        printf("New exponents:  R=%g G=%g B=%g\n", static_cast<double>(newExps.r), static_cast<double>(newExps.g), static_cast<double>(newExps.b));
    }

    // // Re-adjust color balance based on dense spot values and new exponents
    // calcBalance(rtengine::max(static_cast<float>(params->filmNegative.refInput.g), 1.f),
    //     -newExps[0], -newExps[1], -newExps[2],
    //     denseVals[0], denseVals[1], denseVals[2],
    //     rBal, bBal);

    return newExps;

}

void temp2rgb(double outLev, double temp, double green, RGB &refOut)
{
    rtengine::ColorTemp ct = rtengine::ColorTemp(temp, green, 1., "Custom", standard_observer);

    double rm, gm, bm;
    ct.getMultipliers(rm, gm, bm);

    double maxGain = rtengine::max(rm, gm, bm);

    refOut.r = (rm / maxGain) * outLev;
    refOut.g = (gm / maxGain) * outLev;
    refOut.b = (bm / maxGain) * outLev;
}


void rgb2temp(const RGB &refOut, double &outLev, double &temp, double &green)
{
    double maxVal = rtengine::max(refOut.r, refOut.g, refOut.b);

    rtengine::ColorTemp ct = rtengine::ColorTemp(
                                 refOut.r / maxVal,
                                 refOut.g / maxVal,
                                 refOut.b / maxVal,
                                 1.,
                                 standard_observer);

    outLev = maxVal;
    temp = ct.getTemp();
    green = ct.getGreen();
}


}

FilmNegative::FilmNegative() :
    FoldableToolPanel(this, TOOL_NAME, M("TP_FILMNEGATIVE_LABEL"), false, true),
    EditSubscriber(ET_OBJECTS),
    NEUTRAL_TEMP(rtengine::ColorTemp(1., 1., 1., 1., rtengine::ColorTemp::DEFAULT_OBSERVER)),
    evFilmNegativeExponents(ProcEventMapper::getInstance()->newEvent(ALLNORAW, "HISTORY_MSG_FILMNEGATIVE_VALUES")),
    evFilmNegativeEnabled(ProcEventMapper::getInstance()->newEvent(ALLNORAW, "HISTORY_MSG_FILMNEGATIVE_ENABLED")),
    evFilmNegativeRefSpot(ProcEventMapper::getInstance()->newEvent(ALLNORAW, "HISTORY_MSG_FILMNEGATIVE_REF_SPOT")),
    evFilmNegativeBalance(ProcEventMapper::getInstance()->newEvent(ALLNORAW, "HISTORY_MSG_FILMNEGATIVE_BALANCE")),
    evFilmNegativeColorSpace(ProcEventMapper::getInstance()->newEvent(ALLNORAW, "HISTORY_MSG_FILMNEGATIVE_COLORSPACE")),
    evFilmNegativeBorder(ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_FILMNEGATIVE_BORDER")),
    evFilmNegativeArea(ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_FILMNEGATIVE_AREA")),
    evFilmNegativeLevels(ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_FILMNEGATIVE_LEVELS")),
    refInputValues({0.f, 0.f, 0.f}),
    paramsUpgraded(false),
    refLuminance({{0.f, 0.f, 0.f}, 0.f}),
    fnp(nullptr),
    colorSpace(Gtk::manage(new MyComboBoxText())),
    greenExp(createExponentAdjuster(this, M("TP_FILMNEGATIVE_GREEN"), 0.3, 4, 0.01, 1.5)),  // master exponent (green channel)
    redRatio(createExponentAdjuster(this, M("TP_FILMNEGATIVE_RED"), 0.3, 5, 0.01, (2.04 / 1.5))), // ratio of red exponent to master exponent
    blueRatio(createExponentAdjuster(this, M("TP_FILMNEGATIVE_BLUE"), 0.3, 5, 0.01, (1.29 / 1.5))), // ratio of blue exponent to master exponent
    border(Gtk::manage(new Adjuster(M("TP_FILMNEGATIVE_BORDER"), 0., 49., 0.1, 20.))),
    picker(DEFAULT_SPOT_WIDTH, M("TP_FILMNEGATIVE_PICK"), M("TP_FILMNEGATIVE_GUESS_TOOLTIP"), M("TP_FILMNEGATIVE_PICK_SIZE")),
    refInputLabel(Gtk::manage(new Gtk::Label(Glib::ustring::compose(M("TP_FILMNEGATIVE_REF_LABEL"), "- - -")))),
    refPicker(DEFAULT_SPOT_WIDTH, M("TP_FILMNEGATIVE_REF_PICK"), M("TP_FILMNEGATIVE_REF_TOOLTIP"), M("TP_FILMNEGATIVE_REF_SIZE")),
    activePicker(&picker),
    outputLevel(createLevelAdjuster(this, M("TP_FILMNEGATIVE_OUT_LEVEL"))),  // ref level
    greenBalance(createBalanceAdjuster(this, M("TP_FILMNEGATIVE_GREENBALANCE"), -3.0, 3.0, 0.0, "circle-magenta-small", "circle-green-small")),  // green balance
    blueBalance(createBalanceAdjuster(this, M("TP_FILMNEGATIVE_BLUEBALANCE"), -3.0, 3.0, 0.0, "circle-blue-small", "circle-yellow-small"))  // blue balance
{
    const int gap = RTScalable::scalePixelSize(4);
    set_spacing(gap);
    get_style_context()->add_class("negative-workflow");
    getExpander()->set_valign(Gtk::ALIGN_START);
    auto makeSection = [this](const char* title, const char* icon) {
        return NegativeUI::section(*this, title, icon);
    };
    auto makeDetails = [](Gtk::Box* parent, const char* title, const char* icon) {
        return NegativeUI::details(*parent, title, icon);
    };
    auto areaSection = makeSection("TP_FILMNEGATIVE_SECTION_AREA", "crop-small");
    auto inversionSection = makeSection("TP_RGBLEVELS_SECTION_INVERSION", "negative-convert-small");
    auto outputSection = makeSection("TP_FILMNEGATIVE_SECTION_OUTPUT", "circle-multicolor-small");
    auto levelsSection = makeSection("TP_FILMNEGATIVE_LEVELS", "histogram-type-histogram-small");

    outputLevel->setSliderGradient(slidercolors::luminance());
    setExpandAlignProperties(refInputLabel, false, false, Gtk::ALIGN_START, Gtk::ALIGN_CENTER);
    refInputLabel->get_style_context()->add_class("dim-label");

    colorSpace->append(M("TP_FILMNEGATIVE_COLORSPACE_INPUT"));
    colorSpace->append(M("TP_FILMNEGATIVE_COLORSPACE_WORKING"));
    setExpandAlignProperties(colorSpace, true, false, Gtk::ALIGN_FILL, Gtk::ALIGN_CENTER);
    colorSpace->set_tooltip_markup(M("TP_FILMNEGATIVE_COLORSPACE_TOOLTIP"));

    Gtk::Label* csLabel = Gtk::manage(new Gtk::Label(M("TP_FILMNEGATIVE_COLORSPACE")));
    csLabel->set_halign(Gtk::ALIGN_START);
    inversionSection->pack_start(*csLabel, Gtk::PACK_SHRINK);
    inversionSection->pack_start(*colorSpace, Gtk::PACK_SHRINK);
    inversionSection->pack_start(picker, Gtk::PACK_SHRINK);
    auto calibration = makeDetails(inversionSection, "TP_FILMNEGATIVE_CALIBRATION", "gears-small");

    colorSpace->set_active((int)ColorSpace::WORKING);
    colorSpace->signal_changed().connect(sigc::mem_fun(*this, &FilmNegative::colorSpaceChanged));
    colorSpace->show();

    calibration->pack_start(*greenExp, Gtk::PACK_SHRINK);
    calibration->pack_start(*redRatio, Gtk::PACK_SHRINK);
    calibration->pack_start(*blueRatio, Gtk::PACK_SHRINK);
    calibration->pack_start(*refInputLabel, Gtk::PACK_SHRINK);
    border->set_tooltip_text(M("TP_FILMNEGATIVE_BORDER_TOOLTIP"));
    border->setAdjusterListener(this);
    border->setDelay(std::max(App::get().options().adjusterMinDelay, App::get().options().adjusterMaxDelay));
    auto borderRow = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(3)));
    borderRow->pack_start(*border, Gtk::PACK_EXPAND_WIDGET);
    previewArea = Gtk::manage(new Gtk::ToggleButton());
    previewArea->set_name("filmnegative-preview-area");
    previewArea->set_valign(Gtk::ALIGN_CENTER);
    previewArea->set_image(*Gtk::manage(new RTImage("preview-eye-small")));
    previewArea->set_always_show_image(true);
    previewArea->set_tooltip_text(M("TP_RGBLEVELS_PREVIEW_AREA_TOOLTIP"));
    previewArea->get_accessible()->set_name(M("TP_RGBLEVELS_PREVIEW_AREA"));
    previewArea->signal_toggled().connect(sigc::mem_fun(*this, &FilmNegative::previewAreaToggled));
    borderRow->pack_start(*previewArea, Gtk::PACK_SHRINK);
    areaSection->pack_start(*borderRow, Gtk::PACK_SHRINK);
    lockBorder = Gtk::manage(new Gtk::CheckButton(M("TP_RGBLEVELS_LOCK_BORDER")));
    lockBorder->set_tooltip_text(M("TP_RGBLEVELS_LOCK_BORDER_TOOLTIP"));
    lockBorder->set_active(App::get().options().filmNegativeBorderLocked);
    lockBorder->signal_toggled().connect([this]() {
        if (batchMode) return;
        auto& options = App::get().mut_options();
        options.filmNegativeBorderLocked = lockBorder->get_active();
        if (lockBorder->get_active()) options.filmNegativeLockedBorder = border->getValue();
    });
    areaSection->pack_start(*lockBorder, Gtk::PACK_SHRINK);
    areaButton = Gtk::manage(new Gtk::ToggleButton(M("TP_FILMNEGATIVE_AREA")));
    NegativeUI::button(*areaButton, "crosshair-small");
    areaButton->set_tooltip_text(M("TP_FILMNEGATIVE_AREA_TOOLTIP"));
    areaButton->signal_toggled().connect(sigc::mem_fun(*this, &FilmNegative::areaToggled));
    areaSection->pack_start(*areaButton, Gtk::PACK_SHRINK);
    clearAreaButton = Gtk::manage(new Gtk::Button(M("TP_RGBLEVELS_AREA_CLEAR")));
    NegativeUI::button(*clearAreaButton, "remove-small");
    clearAreaButton->set_tooltip_text(M("TP_RGBLEVELS_AREA_CLEAR_TOOLTIP"));
    clearAreaButton->signal_clicked().connect([this]() {
        const bool showPreview = previewArea->get_active();
        switchOffEditMode();
        samplingArea = {{0., 0., 1., 1.}};
        areaFollowsBorder = false;
        areaEdited = true;
        resetBorderScale();
        syncArea();
        previewArea->set_active(showPreview);
        samplingChanged(evFilmNegativeArea, M("TP_FILMNEGATIVE_AREA_FULL"));
    });
    areaSection->pack_start(*clearAreaButton, Gtk::PACK_SHRINK);
    syncArea();
    outputSection->pack_start(*outputLevel, Gtk::PACK_SHRINK);
    outputSection->pack_start(*blueBalance, Gtk::PACK_SHRINK);
    outputSection->pack_start(*greenBalance, Gtk::PACK_SHRINK);
    outputSection->pack_start(refPicker, Gtk::PACK_SHRINK);
    levelsEditor = Gtk::manage(new NegativeLevelsEditor());
    levelsEditor->set_name("filmnegative-levels-editor");
    levelsEditor->set_tooltip_text(M("TP_FILMNEGATIVE_LEVELS_EDITOR_TOOLTIP"));
    levelsEditor->setFixedOutputRange(true);
    levelsEditor->valueChanged = [this](int handle, double value) {
        if (batchMode || !getEnabled() || handle < 0 || handle > 2) return;
        Adjuster* controls[] = {levelBlack, levelGamma, levelWhite};
        controls[handle]->setValue(value);
        controls[handle]->setEditedState(Edited);
        adjusterChanged(controls[handle], value);
    };
    levelsEditor->resetRequested = [this](int handle) { resetLevelHandle(handle); };
    levelsSection->pack_start(*levelsEditor, Gtk::PACK_SHRINK);
    auto levelsActions = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, gap));
    levelsActions->set_homogeneous(true);
    autoLevelsButton = Gtk::manage(new Gtk::Button(M("TP_FILMNEGATIVE_AUTO_LEVELS")));
    NegativeUI::button(*autoLevelsButton, "negative-auto-levels-small", true);
    autoLevelsButton->set_tooltip_text(M("TP_FILMNEGATIVE_AUTO_LEVELS_TOOLTIP"));
    autoLevelsButton->signal_clicked().connect(sigc::mem_fun(*this, &FilmNegative::autoLevelsPressed));
    levelsActions->pack_start(*autoLevelsButton, Gtk::PACK_EXPAND_WIDGET);
    resetLevelsButton = Gtk::manage(new Gtk::Button(M("TP_FILMNEGATIVE_RESET_LEVELS")));
    NegativeUI::button(*resetLevelsButton, "undo-small");
    resetLevelsButton->set_tooltip_text(M("TP_RGBLEVELS_RESET_LEVELS_TOOLTIP"));
    resetLevelsButton->signal_clicked().connect(sigc::mem_fun(*this, &FilmNegative::resetLevelsPressed));
    levelsActions->pack_start(*resetLevelsButton, Gtk::PACK_EXPAND_WIDGET);
    levelsSection->pack_start(*levelsActions, Gtk::PACK_SHRINK);
    auto numericLevels = makeDetails(levelsSection, "TP_FILMNEGATIVE_NUMERIC_LEVELS", "edit-small");
    levelBlack = Gtk::manage(new Adjuster(M("TP_FILMNEGATIVE_LEVEL_BLACK"), 0., 0.9999, 0.0001, 0.));
    levelWhite = Gtk::manage(new Adjuster(M("TP_FILMNEGATIVE_LEVEL_WHITE"), 0.0001, 1., 0.0001, 1.));
    levelGamma = Gtk::manage(new Adjuster(M("TP_FILMNEGATIVE_LEVEL_GAMMA"), 0.1, 10., 0.001, 1.));
    for (auto control : {levelBlack, levelGamma, levelWhite}) {
        control->setAdjusterListener(this);
        control->setDelay(std::max(App::get().options().adjusterMinDelay, App::get().options().adjusterMaxDelay));
        numericLevels->pack_start(*control, Gtk::PACK_SHRINK);
    }
    calibration->show_all();
    numericLevels->show_all();
    levelsStatus = Gtk::manage(new Gtk::Label());
    levelsStatus->set_line_wrap(true);
    levelsSection->pack_start(*levelsStatus, Gtk::PACK_SHRINK);

    picker.add_button_toggled_event(*this, &FilmNegative::editToggled);
    refPicker.add_button_toggled_event(*this, &FilmNegative::refSpotToggled);

    // Editing geometry; create the spot rectangle
    // TODO: Change behaviour to match that of the white balance spot picker (rectangle disappears behind right toolbar)
    areaOutline.filled = false;
    visibleGeometry.push_back(&areaOutline);

    // Stick a dummy rectangle over the whole image in mouseOverGeometry.
    // This is to make sure the getCursor() call is fired everywhere.
    imageHitArea.filled = true;
    areaHitArea.filled = true;
    mouseOverGeometry.push_back(&imageHitArea);
    mouseOverGeometry.push_back(&areaHitArea);
    for (auto& handle : areaHandles) {
        handle.radius = RTScalable::scalePixelSize(5);
        handle.filled = true;
        handle.setActive(false);
        visibleGeometry.push_back(&handle);
        mouseOverGeometry.push_back(&handle);
    }
    syncLevelsEditor();
}

FilmNegative::~FilmNegative()
{
    idle_register.destroy();
}


void FilmNegative::readOutputSliders(RGB &refOut)
{
    temp2rgb(fromAdjuster(outputLevel->getValue()),
             NEUTRAL_TEMP.getTemp() / std::pow(2., blueBalance->getValue()),
             NEUTRAL_TEMP.getGreen() / std::pow(2., greenBalance->getValue()),
             refOut);
}

void FilmNegative::writeOutputSliders(const RGB &refOut)
{
    double outLev, cTemp, green;
    rgb2temp(refOut, outLev, cTemp, green);

    outputLevel->setValue(toAdjuster(outLev));
    blueBalance->setValue(std::log2(NEUTRAL_TEMP.getTemp() / cTemp));
    greenBalance->setValue(std::log2(NEUTRAL_TEMP.getGreen() / green));
}


void FilmNegative::read(const rtengine::procparams::ProcParams* pp, const ParamsEdited* pedited)
{
    ++readGeneration;
    levelsEditor->setHistograms({});
    disableListener();
    switchOffEditMode();
    paramsUpgraded = false;
    samplingArea = rtengine::negativeLevelsArea(pp->filmNegative.area);
    areaFollowsBorder = pp->filmNegative.areaFollowsBorder;
    areaEdited = !pedited || pedited->filmNegative.area;
    syncArea();

    if (pedited) {
        border->setEditedState(pedited->filmNegative.border ? Edited : UnEdited);
        redRatio->setEditedState(pedited->filmNegative.redRatio ? Edited : UnEdited);
        greenExp->setEditedState(pedited->filmNegative.greenExp ? Edited : UnEdited);
        blueRatio->setEditedState(pedited->filmNegative.blueRatio ? Edited : UnEdited);
        outputLevel->setEditedState(pedited->filmNegative.refOutput  ? Edited : UnEdited);
        greenBalance->setEditedState(pedited->filmNegative.refOutput ? Edited : UnEdited);
        blueBalance->setEditedState(pedited->filmNegative.refOutput ? Edited : UnEdited);
        set_inconsistent(multiImage && !pedited->filmNegative.enabled);
    }

    setEnabled(pp->filmNegative.enabled);
    double black = pp->filmNegative.levelBlack, white = pp->filmNegative.levelWhite, gamma = pp->filmNegative.levelGamma;
    rtengine::sanitizeNegativeLevels(black, white, gamma);
    levelBlack->setValue(black);
    levelWhite->setValue(white);
    levelGamma->setValue(gamma);
    for (auto control : {levelBlack, levelWhite, levelGamma}) {
        if (pedited) control->setEditedState(pedited->filmNegative.levels ? Edited : UnEdited);
    }
    levelsStatus->set_text("");
    autoLevelsButton->set_sensitive(pp->filmNegative.enabled && !batchMode);
    resetLevelsButton->set_sensitive(pp->filmNegative.enabled && !batchMode);
    border->setValue(rtengine::negativeLevelsBorder(pp->filmNegative.border));
    resetBorderScale();
    syncLevelsEditor();
    levelsEditor->set_sensitive(getEnabled() && !batchMode);
    lockBorder->set_active(App::get().options().filmNegativeBorderLocked);

    // Reset luminance reference each time params are read
    refLuminance.lum = 0.f;

    colorSpace->set_active(CLAMP((int)pp->filmNegative.colorSpace, 0, 1));
    redRatio->setValue(pp->filmNegative.redRatio);
    greenExp->setValue(pp->filmNegative.greenExp);
    blueRatio->setValue(pp->filmNegative.blueRatio);

    refInputValues = pp->filmNegative.refInput;

    // If reference input values are not set in params, estimated values will be passed in later
    // (after processing) via FilmNegListener
    refInputLabel->set_markup(
        Glib::ustring::compose(M("TP_FILMNEGATIVE_REF_LABEL"), fmt(refInputValues)));

    if (pp->filmNegative.backCompat == BackCompat::CURRENT) {
        outputLevel->show();
        blueBalance->show();
        greenBalance->show();
    } else {
        outputLevel->hide();
        blueBalance->hide();
        greenBalance->hide();
    }

    // If reference output values are not set in params, set the default output
    // chosen for median estimation: gray 1/24th of max
    if (pp->filmNegative.refOutput.r <= 0) {
        float gray = rtengine::MAXVALF / 24.f;
        writeOutputSliders({gray, gray, gray});
    } else {
        writeOutputSliders(pp->filmNegative.refOutput);
    }

    enableListener();
}

void FilmNegative::write(rtengine::procparams::ProcParams* pp, ParamsEdited* pedited)
{
    if (colorSpace->get_active_row_number() != 3) {  // UNCHANGED entry, see setBatchMode
        pp->filmNegative.colorSpace = rtengine::procparams::FilmNegativeParams::ColorSpace(colorSpace->get_active_row_number());
    }

    pp->filmNegative.levelBlack = levelBlack->getValue();
    pp->filmNegative.levelWhite = levelWhite->getValue();
    pp->filmNegative.levelGamma = levelGamma->getValue();
    pp->filmNegative.area = samplingArea;
    pp->filmNegative.areaFollowsBorder = areaFollowsBorder;
    pp->filmNegative.border = border->getValue();
    pp->filmNegative.redRatio = redRatio->getValue();
    pp->filmNegative.greenExp = greenExp->getValue();
    pp->filmNegative.blueRatio = blueRatio->getValue();

    pp->filmNegative.enabled = getEnabled();

    if (pedited) {
        pedited->filmNegative.colorSpace = colorSpace->get_active_row_number() != 3; // UNCHANGED entry, see setBatchMode
        pedited->filmNegative.levels = levelBlack->getEditedState() || levelWhite->getEditedState() || levelGamma->getEditedState();
        pedited->filmNegative.area = areaEdited;
        pedited->filmNegative.border = border->getEditedState();
        pedited->filmNegative.redRatio = redRatio->getEditedState();
        pedited->filmNegative.greenExp = greenExp->getEditedState();
        pedited->filmNegative.blueRatio = blueRatio->getEditedState();
        pedited->filmNegative.refOutput = outputLevel->getEditedState() ||  greenBalance->getEditedState() || blueBalance->getEditedState();
        // In batch mode, make sure refinput is always updated together with the balance sliders
        pedited->filmNegative.refInput = pedited->filmNegative.refOutput || (refInputValues != pp->filmNegative.refInput);
        pedited->filmNegative.enabled = !get_inconsistent();
    }

    pp->filmNegative.refInput = refInputValues;

    readOutputSliders(pp->filmNegative.refOutput);

    if (paramsUpgraded) {
        pp->filmNegative.backCompat = BackCompat::CURRENT;
    }

}

void FilmNegative::setDefaults(const rtengine::procparams::ProcParams* defParams, const ParamsEdited* pedited)
{
    border->setDefault(rtengine::negativeLevelsBorder(defParams->filmNegative.border));
    levelBlack->setDefault(defParams->filmNegative.levelBlack);
    levelWhite->setDefault(defParams->filmNegative.levelWhite);
    levelGamma->setDefault(defParams->filmNegative.levelGamma);
    for (auto control : {levelBlack, levelWhite, levelGamma}) {
        control->setDefaultEditedState(pedited ? (pedited->filmNegative.levels ? Edited : UnEdited) : Irrelevant);
    }
    redRatio->setValue(defParams->filmNegative.redRatio);
    greenExp->setValue(defParams->filmNegative.greenExp);
    blueRatio->setValue(defParams->filmNegative.blueRatio);

    float gray = rtengine::MAXVALF / 24.f;
    writeOutputSliders({gray, gray, gray});

    if (pedited) {
        border->setDefaultEditedState(pedited->filmNegative.border ? Edited : UnEdited);
        redRatio->setDefaultEditedState(pedited->filmNegative.redRatio ? Edited : UnEdited);
        greenExp->setDefaultEditedState(pedited->filmNegative.greenExp ? Edited : UnEdited);
        blueRatio->setDefaultEditedState(pedited->filmNegative.blueRatio ? Edited : UnEdited);

        outputLevel->setDefaultEditedState(pedited->filmNegative.refOutput ? Edited : UnEdited);
        greenBalance->setDefaultEditedState(pedited->filmNegative.refOutput ? Edited : UnEdited);
        blueBalance->setDefaultEditedState(pedited->filmNegative.refOutput ? Edited : UnEdited);
    } else {
        border->setDefaultEditedState(Irrelevant);
        redRatio->setDefaultEditedState(Irrelevant);
        greenExp->setDefaultEditedState(Irrelevant);
        blueRatio->setDefaultEditedState(Irrelevant);
        outputLevel->setDefaultEditedState(Irrelevant);
        greenBalance->setDefaultEditedState(Irrelevant);
        blueBalance->setDefaultEditedState(Irrelevant);
    }
}

void FilmNegative::setBatchMode(bool batchMode)
{
    switchOffEditMode();
    ToolPanel::setBatchMode(batchMode);
    areaButton->set_sensitive(!batchMode);
    previewArea->set_sensitive(!batchMode);
    lockBorder->set_sensitive(!batchMode);
    levelsEditor->set_sensitive(!batchMode && getEnabled());
    clearAreaButton->set_sensitive(!batchMode);
    autoLevelsButton->set_sensitive(!batchMode && getEnabled());
    resetLevelsButton->set_sensitive(!batchMode && getEnabled());
    if (batchMode) for (auto control : {levelBlack, levelWhite, levelGamma}) control->showEditedCB();

    if (batchMode) {
        picker.remove_if_there(this, false);
        refPicker.remove_if_there(this, false);
        colorSpace->append(M("GENERAL_UNCHANGED"));
        colorSpace->set_active_text(M("GENERAL_UNCHANGED"));
        border->showEditedCB();
        redRatio->showEditedCB();
        greenExp->showEditedCB();
        blueRatio->showEditedCB();
        removeIfThere(this, refInputLabel, false);
        removeIfThere(this, outputLevel, false);
        removeIfThere(this, greenBalance, false);
        removeIfThere(this, blueBalance, false);
    }
}

void FilmNegative::adjusterChanged(Adjuster* a, double newval)
{
    if (a == levelBlack || a == levelWhite || a == levelGamma) {
        double black = levelBlack->getValue(), white = levelWhite->getValue(), gamma = levelGamma->getValue();
        if (a == levelWhite) black = std::min(black, white - 0.0001);
        rtengine::sanitizeNegativeLevels(black, white, gamma);
        levelBlack->setValue(black);
        levelWhite->setValue(white);
        levelGamma->setValue(gamma);
        levelsStatus->set_text("");
        syncLevelsEditor();
        if (listener && getEnabled()) listener->panelChanged(evFilmNegativeLevels,
            Glib::ustring::compose("%1 / %2 / %3", black, white, gamma));
        return;
    }
    if (a == border) {
        if (areaFollowsBorder) {
            samplingArea = rtengine::negativeLevelsArea(scaleNegativeArea(borderScaleArea, borderScalePercent, border->getValue()));
            areaEdited = true;
        }
        if (lockBorder->get_active()) App::get().mut_options().filmNegativeLockedBorder = border->getValue();
        syncArea();
        samplingChanged(evFilmNegativeBorder, border->getTextValue());
        return;
    }
    if (listener && getEnabled()) {
        if (a == redRatio || a == greenExp || a == blueRatio) {
            listener->panelChanged(
                evFilmNegativeExponents,
                Glib::ustring::compose(
                    "Ref=%1\nR=%2\nB=%3",
                    greenExp->getValue(),
                    redRatio->getValue(),
                    blueRatio->getValue()
                )
            );
        } else if (a == outputLevel || a == greenBalance || a == blueBalance) {

            // Reset luminance reference when output level/color sliders are changed
            refLuminance.lum = 0.f;

            listener->panelChanged(
                evFilmNegativeBalance,
                Glib::ustring::compose(
                    "Lev=%1 G=%2 B=%3",
                    outputLevel->getValue(),
                    greenBalance->getValue(),
                    blueBalance->getValue()
                )
            );
        }
    }
}

void FilmNegative::enabledChanged()
{
    if (!getEnabled()) switchOffEditMode();
    levelsEditor->set_sensitive(getEnabled() && !batchMode);
    autoLevelsButton->set_sensitive(getEnabled() && !batchMode);
    resetLevelsButton->set_sensitive(getEnabled() && !batchMode);
    if (listener) {
        if (get_inconsistent()) {
            listener->panelChanged(evFilmNegativeEnabled, M("GENERAL_UNCHANGED"));
        } else if (getEnabled()) {
            listener->panelChanged(evFilmNegativeEnabled, M("GENERAL_ENABLED"));
        } else {
            listener->panelChanged(evFilmNegativeEnabled, M("GENERAL_DISABLED"));
        }
    }
}

void FilmNegative::colorSpaceChanged()
{
    if (listener) {
        listener->panelChanged(evFilmNegativeColorSpace, colorSpace->get_active_text());
    }
}

void FilmNegative::filmRefValuesChanged(const RGB &refInput, const RGB &refOutput)
{

    idle_register.add(
        [this, refInput, refOutput]() -> bool {
            refInputValues = refInput;
            paramsUpgraded = true;

            disableListener();

            refInputLabel->set_markup(
                Glib::ustring::compose(M("TP_FILMNEGATIVE_REF_LABEL"), fmt(refInputValues)));

            writeOutputSliders(refOutput);

            outputLevel->show();
            blueBalance->show();
            greenBalance->show();

            enableListener();
            return false;
        }
    );

}

void FilmNegative::setFilmNegProvider(FilmNegProvider* provider)
{
    fnp = provider;
}

void FilmNegative::setEditProvider(EditDataProvider* provider)
{
    EditSubscriber::setEditProvider(provider);
}

CursorShape FilmNegative::getCursor(int objectID, int xPos, int yPos) const
{
    if (!areaButton->get_active() && !previewArea->get_active()) return CSSpotWB;
    if (action == Action::DRAGGING && movingArea) return CSHandClosed;
    const bool selected = previewArea->get_active() || action == Action::DRAGGING
        || (!areaFollowsBorder && samplingArea != std::array<double, 4>{{0., 0., 1., 1.}});
    if (!selected) return CSCrosshair;
    static const CursorShape cursors[] = {CSResizeTopLeft, CSResizeHeight, CSResizeTopRight,
        CSResizeWidth, CSResizeBottomRight, CSResizeHeight, CSResizeBottomLeft, CSResizeWidth};
    if (objectID >= 2 && objectID <= 9) return cursors[objectID - 2];
    return objectID == 1 ? CSHandOpen : CSCrosshair;
}

bool FilmNegative::mouseOver(int modifierKey)
{
    if (!getEditProvider()) return false;
    if (areaButton->get_active() || previewArea->get_active()) {
        if (action != Action::DRAGGING) updateAreaGeometry();
        for (int i = 0; i < 8; ++i)
            areaHandles[i].state = getEditProvider()->getObject() == i + 2 ? Geometry::PRELIGHT : Geometry::NORMAL;
        return true;
    }
    EditDataProvider* const provider = getEditProvider();
    EditRectangle* const spotRect = static_cast<EditRectangle*>(visibleGeometry.at(0));
    spotRect->setXYWH(provider->posImage.x - activePicker->get_spot_half_width(), provider->posImage.y - activePicker->get_spot_half_width() ,activePicker->get_spot_full_width(), activePicker->get_spot_full_width());

    return true;
}

bool FilmNegative::button1Pressed(int modifierKey)
{
    if ((areaButton->get_active() || previewArea->get_active()) && getEditProvider() && !batchMode) {
        dragStart = getEditProvider()->posImage;
        updateAreaGeometry();
        const int object = getEditProvider()->getObject();
        resizeHandle = object >= 2 && object <= 9 && areaHandles[object - 2].isHoverable() ? object - 2 : -1;
        movingArea = object == 1 && areaHitArea.isHoverable();
        dragArea = {{double(areaOutline.topLeft.x), double(areaOutline.topLeft.y),
                     double(areaOutline.bottomRight.x), double(areaOutline.bottomRight.y)}};
        if (resizeHandle < 0 && !movingArea) areaOutline.setXYXY(dragStart, dragStart);
        action = Action::DRAGGING;
        updateAreaGeometry(false);
        return true;
    }
    EditDataProvider* const provider = getEditProvider();

    EditSubscriber::action = EditSubscriber::Action::NONE;

    if (listener) {
        if (picker.get_active()) {

            refSpotCoords.push_back(provider->posImage);

            if (refSpotCoords.size() == 2) {
                // User has selected 2 reference gray spots. Calculating new exponents
                // from channel values and updating parameters.

                RGB ref1, ref2, dummy;

                if (fnp->getFilmNegativeSpot(refSpotCoords[0], picker.get_spot_full_width(), ref1, dummy) &&
                        fnp->getFilmNegativeSpot(refSpotCoords[1], picker.get_spot_full_width(), ref2, dummy)) {

                    disableListener();

                    RGB newExps = getFilmNegativeExponents(ref1, ref2);

                    // Leaving green exponent unchanged, setting red and blue exponents based on
                    // the ratios between newly calculated exponents.
                    redRatio->setValue(newExps.r / newExps.g);
                    blueRatio->setValue(newExps.b / newExps.g);

                    enableListener();

                    if (getEnabled()) {
                        listener->panelChanged(
                            evFilmNegativeExponents,
                            Glib::ustring::compose(
                                "Ref=%1\nR=%2\nB=%3",
                                greenExp->getValue(),
                                redRatio->getValue(),
                                blueRatio->getValue()
                            )
                        );
                    }

                }

                switchOffEditMode();

            }


        } else if (refPicker.get_active()) {

            disableListener();

            // If the luminance reference is not set, copy the current reference input
            // values, and the corresponding output luminance
            if(refLuminance.lum <= 0.f) {
                RGB out;
                readOutputSliders(out);
                refLuminance.input = refInputValues;
                refLuminance.lum = rtengine::Color::rgbLuminance(out.r, out.g, out.b);
            }

            RGB refOut;
            fnp->getFilmNegativeSpot(provider->posImage, refPicker.get_spot_full_width(), refInputValues, refOut);

            // Output luminance of the sampled spot
            float spotLum = rtengine::Color::rgbLuminance(refOut.r, refOut.g, refOut.b);

            float rexp = -(greenExp->getValue() * redRatio->getValue());
            float gexp = -greenExp->getValue();
            float bexp = -(greenExp->getValue() * blueRatio->getValue());

            RGB mult = {
                spotLum / pow_F(rtengine::max(refInputValues.r, 1.f), rexp),
                spotLum / pow_F(rtengine::max(refInputValues.g, 1.f), gexp),
                spotLum / pow_F(rtengine::max(refInputValues.b, 1.f), bexp)
            };

            // Calculate the new luminance of the initial luminance reference spot, by
            // applying current multipliers
            float newRefLum = rtengine::Color::rgbLuminance(
                mult.r * pow_F(rtengine::max(refLuminance.input.r, 1.f), rexp),
                mult.g * pow_F(rtengine::max(refLuminance.input.g, 1.f), gexp),
                mult.b * pow_F(rtengine::max(refLuminance.input.b, 1.f), bexp));

            // Choose a suitable gray value for the sampled spot, so that luminance
            // of the initial reference spot is preserved.
            float gray = spotLum * (refLuminance.lum / newRefLum);

            writeOutputSliders({gray, gray, gray});

            refInputLabel->set_text(
                Glib::ustring::compose(M("TP_FILMNEGATIVE_REF_LABEL"), fmt(refInputValues)));

            enableListener();

            listener->panelChanged(
                evFilmNegativeRefSpot,
                Glib::ustring::compose(
                    "%1, %2, %3",
                    round(refInputValues.r), round(refInputValues.g), round(refInputValues.b)
                )
            );

        }
    }

    return true;
}

bool FilmNegative::button1Released()
{
    if ((areaButton->get_active() || previewArea->get_active()) && getEditProvider()) {
        const bool dragged = action == Action::DRAGGING;
        const bool editedExisting = movingArea || resizeHandle >= 0;
        action = Action::NONE;
        resizeHandle = -1;
        movingArea = false;
        int w, h;
        getEditProvider()->getImageSize(w, h);
        const auto rect = static_cast<EditRectangle*>(visibleGeometry.at(0));
        const std::array<double, 4> rectangle{{double(rect->topLeft.x), double(rect->topLeft.y), double(rect->bottomRight.x), double(rect->bottomRight.y)}};
        if (dragged && (!editedExisting || rectangle != dragArea) && w > 0 && h > 0 && rect->bottomRight.x > rect->topLeft.x && rect->bottomRight.y > rect->topLeft.y) {
            samplingArea = rtengine::negativeLevelsArea({{double(rect->topLeft.x) / w, double(rect->topLeft.y) / h,
                double(rect->bottomRight.x) / w, double(rect->bottomRight.y) / h}});
            areaFollowsBorder = previewArea->get_active() && !areaButton->get_active();
            areaEdited = true;
            resetBorderScale();
            syncArea();
            samplingChanged(evFilmNegativeArea, Glib::ustring::compose("%1, %2 – %3, %4", samplingArea[0], samplingArea[1], samplingArea[2], samplingArea[3]));
        }
        updateAreaGeometry();
        return true;
    }
    EditSubscriber::action = EditSubscriber::Action::NONE;
    return true;
}

bool FilmNegative::button3Pressed(int modifierKey)
{
    EditSubscriber::action = EditSubscriber::Action::NONE;
    switchOffEditMode();
    return true;
}

void FilmNegative::switchOffEditMode()
{
    action = Action::NONE;
    refSpotCoords.clear();
    changingEditMode = true;
    areaButton->set_active(false);
    previewArea->set_active(false);
    picker.set_active(false);
    refPicker.set_active(false);
    changingEditMode = false;
    if (isCurrentSubscriber()) unsubscribe();
    resizeHandle = -1;
    movingArea = false;
    updateAreaGeometry();
}

void FilmNegative::editToggled()
{
    if (changingEditMode) return;
    if (picker.get_active()) areaButton->set_active(false);
    if (picker.get_active()) {

        changingEditMode = true;
        previewArea->set_active(false);
        refPicker.set_active(false);
        changingEditMode = false;
        refSpotCoords.clear();
        activePicker = &picker;

        subscribe();

        int w, h;
        getEditProvider()->getImageSize(w, h);

        // Stick a dummy rectangle over the whole image in mouseOverGeometry.
        // This is to make sure the getCursor() call is fired everywhere.
        EditRectangle* const imgRect = static_cast<EditRectangle*>(mouseOverGeometry.at(0));
        imgRect->setXYWH(0, 0, w, h);
        updateAreaGeometry();
    } else {
        refSpotCoords.clear();
        unsubscribe();
    }
}


void FilmNegative::refSpotToggled()
{
    if (changingEditMode) return;
    if (refPicker.get_active()) areaButton->set_active(false);
    if (refPicker.get_active()) {

        changingEditMode = true;
        previewArea->set_active(false);
        picker.set_active(false);
        changingEditMode = false;
        refSpotCoords.clear();
        activePicker = &refPicker;

        subscribe();

        int w, h;
        getEditProvider()->getImageSize(w, h);

        // Stick a dummy rectangle over the whole image in mouseOverGeometry.
        // This is to make sure the getCursor() call is fired everywhere.
        EditRectangle* const imgRect = static_cast<EditRectangle*>(mouseOverGeometry.at(0));
        imgRect->setXYWH(0, 0, w, h);
        updateAreaGeometry();

    } else {
        refSpotCoords.clear();
        unsubscribe();
    }
}


void FilmNegative::syncArea()
{
    const bool selected = samplingArea != std::array<double, 4>{{0., 0., 1., 1.}};
    areaButton->set_tooltip_text(M("TP_FILMNEGATIVE_AREA_TOOLTIP") + "\n"
        + M(selected ? "TP_FILMNEGATIVE_AREA_SELECTED" : "TP_FILMNEGATIVE_AREA_FULL"));
    border->set_sensitive(!selected || areaFollowsBorder);
    updateAreaGeometry();
}

void FilmNegative::samplingChanged(const rtengine::ProcEvent& event, const Glib::ustring& description)
{
    refInputValues = {};
    refLuminance.lum = 0.f;
    paramsUpgraded = true;
    refInputLabel->set_markup(Glib::ustring::compose(M("TP_FILMNEGATIVE_REF_LABEL"), fmt(refInputValues)));
    if (listener && getEnabled()) listener->panelChanged(event, description);
}

void FilmNegative::areaToggled()
{
    if (changingEditMode) return;
    if (areaButton->get_active()) {
        changingEditMode = true;
        previewArea->set_active(false);
        changingEditMode = false;
    }
    if ((areaButton->get_active() || previewArea->get_active()) && getEditProvider() && !batchMode) {
        changingEditMode = true;
        picker.set_active(false);
        refPicker.set_active(false);
        changingEditMode = false;
        refSpotCoords.clear();
        action = Action::NONE;
        if (!isCurrentSubscriber()) subscribe();
    } else if (isCurrentSubscriber()) {
        action = Action::NONE;
        unsubscribe();
    }
    updateAreaGeometry();
}

void FilmNegative::previewAreaToggled()
{
    if (changingEditMode) return;
    if (previewArea->get_active()) {
        changingEditMode = true;
        areaButton->set_active(false);
        changingEditMode = false;
    }
    areaToggled();
}

void FilmNegative::resetBorderScale()
{
    borderScaleArea = samplingArea;
    borderScalePercent = border->getValue();
}

void FilmNegative::updateAreaGeometry(bool fromState)
{
    if (!getEditProvider()) return;
    int w, h;
    getEditProvider()->getImageSize(w, h);
    const bool editing = (areaButton->get_active() || previewArea->get_active()) && !batchMode;
    const bool pipette = picker.get_active() || refPicker.get_active();
    const bool selected = !areaFollowsBorder && samplingArea != std::array<double, 4>{{0., 0., 1., 1.}};
    const bool visible = isCurrentSubscriber() && editing
        && (previewArea->get_active() || selected || action == Action::DRAGGING);
    imageHitArea.setXYWH(0, 0, w, h);
    imageHitArea.setHoverable(editing || pipette);
    if (fromState && !pipette) {
        const auto rect = rtengine::negativeLevelsSampleRect(w, h, samplingArea, border->getValue(), areaFollowsBorder);
        areaOutline.setXYXY(rect[0], rect[1], rect[2], rect[3]);
    }
    areaOutline.setVisible(visible || (pipette && isCurrentSubscriber()));
    areaOutline.imageSize = rtengine::Coord(w, h);
    areaOutline.shadeOutside = visible;
    areaHitArea.setXYXY(areaOutline.topLeft, areaOutline.bottomRight);
    areaHitArea.setHoverable(visible);
    const int left = areaOutline.topLeft.x, right = areaOutline.bottomRight.x;
    const int top = areaOutline.topLeft.y, bottom = areaOutline.bottomRight.y;
    const int xs[] = {left, (left + right) / 2, right, right, right, (left + right) / 2, left, left};
    const int ys[] = {top, top, top, (top + bottom) / 2, bottom, bottom, bottom, (top + bottom) / 2};
    for (int i = 0; i < 8; ++i) {
        areaHandles[i].center = rtengine::Coord(xs[i], ys[i]);
        areaHandles[i].setActive(visible);
    }
    if (overlayRedraw) overlayRedraw();
}

bool FilmNegative::drag1(int modifiers)
{
    if ((!areaButton->get_active() && !previewArea->get_active()) || !getEditProvider() || action != Action::DRAGGING) return false;
    int w, h;
    getEditProvider()->getImageSize(w, h);
    const auto delta = getEditProvider()->deltaImage;
    const auto end = dragStart + delta;
    const bool centered = modifiers & GDK_MOD1_MASK;
    std::array<double, 4> rect;
    if (movingArea) rect = moveNegativeArea(dragArea, delta.x, delta.y, w, h);
    else if (resizeHandle >= 0) rect = resizeNegativeArea(dragArea, resizeHandle, delta.x, delta.y, w, h, centered);
    else if (centered) {
        const int x = std::max(0, std::min(w, dragStart.x)), y = std::max(0, std::min(h, dragStart.y));
        const int rx = std::min(std::abs(delta.x), std::min(x, w - x));
        const int ry = std::min(std::abs(delta.y), std::min(y, h - y));
        rect = {{double(x - rx), double(y - ry), double(x + rx), double(y + ry)}};
    } else rect = {{double(std::max(0, std::min(w, std::min(dragStart.x, end.x)))),
                    double(std::max(0, std::min(h, std::min(dragStart.y, end.y)))),
                    double(std::max(0, std::min(w, std::max(dragStart.x, end.x)))),
                    double(std::max(0, std::min(h, std::max(dragStart.y, end.y))))}};
    areaOutline.setXYXY(std::round(rect[0]), std::round(rect[1]), std::round(rect[2]), std::round(rect[3]));
    updateAreaGeometry(false);
    return true;
}

void FilmNegative::autoLevelsPressed()
{
    if (!getEnabled() || batchMode || !fnp) return;
    switchOffEditMode();
    double black, white, gamma;
    if (!fnp->getFilmNegativeAutoLevels(black, white, gamma)) {
        levelsStatus->set_text(M("TP_FILMNEGATIVE_LEVELS_NO_RANGE"));
        return;
    }
    rtengine::sanitizeNegativeLevels(black, white, gamma);
    levelBlack->setValue(black);
    levelWhite->setValue(white);
    levelGamma->setValue(gamma);
    syncLevelsEditor();
    for (auto control : {levelBlack, levelWhite, levelGamma}) control->setEditedState(Edited);
    levelsStatus->set_text("");
    if (listener) listener->panelChanged(evFilmNegativeLevels,
        Glib::ustring::compose("%1 / %2 / %3", black, white, gamma));
}

void FilmNegative::resetLevelsPressed()
{
    if (!getEnabled() || batchMode) return;
    levelBlack->setValue(0.);
    levelWhite->setValue(1.);
    levelGamma->setValue(1.);
    syncLevelsEditor();
    for (auto control : {levelBlack, levelWhite, levelGamma}) control->setEditedState(Edited);
    levelsStatus->set_text("");
    if (listener) listener->panelChanged(evFilmNegativeLevels, M("TP_FILMNEGATIVE_RESET_LEVELS"));
}

void FilmNegative::syncLevelsEditor()
{
    levelsEditor->setValues({{levelBlack->getValue(), levelGamma->getValue(), levelWhite->getValue(), 0., 1.}}, 0, true);
}

void FilmNegative::resetLevelHandle(int handle)
{
    if (!getEnabled() || batchMode || handle < 0 || handle > 2) return;
    double black, white, gamma;
    if (!fnp || !fnp->getFilmNegativeAutoLevels(black, white, gamma)) {
        levelsStatus->set_text(M("TP_FILMNEGATIVE_LEVELS_NO_RANGE"));
        return;
    }
    rtengine::sanitizeNegativeLevels(black, white, gamma);
    const std::array<double, 3> automatic{{black, gamma, white}};
    auto value = automatic[handle];
    if (handle == 0) value = std::min(value, levelWhite->getValue() - .0001);
    if (handle == 2) value = std::max(value, levelBlack->getValue() + .0001);
    Adjuster* controls[] = {levelBlack, levelGamma, levelWhite};
    controls[handle]->setValue(value);
    controls[handle]->setEditedState(Edited);
    adjusterChanged(controls[handle], value);
}

void FilmNegative::filmNegativeHistogramChanged(const LUTu& histogram, const rtengine::procparams::FilmNegativeParams& sampling)
{
    auto bins = std::make_shared<std::vector<unsigned>>(histogram.getSize());
    for (unsigned i = 0; i < histogram.getSize(); ++i) (*bins)[i] = histogram[i];
    const auto generation = readGeneration.load();
    idle_register.add([this, bins, sampling, generation]() -> bool {
        if (generation != readGeneration.load() || !getEnabled()
            || sampling.area != samplingArea || sampling.areaFollowsBorder != areaFollowsBorder
            || sampling.border != border->getValue() || sampling.greenExp != greenExp->getValue()
            || sampling.redRatio != redRatio->getValue() || sampling.blueRatio != blueRatio->getValue()
            || int(sampling.colorSpace) != colorSpace->get_active_row_number()) return false;
        std::array<std::vector<unsigned>, 3> histograms;
        histograms[0] = *bins;
        levelsEditor->setHistograms(histograms);
        return false;
    });
}

void FilmNegative::applyLockedBorder(rtengine::procparams::ProcParams& params) const
{
    const auto& options = App::get().options();
    auto& film = params.filmNegative;
    if (!options.filmNegativeBorderLocked || film.enabled || params.negativeLevels.enabled
        || film.refInput.g > 0.f || film.areaFollowsBorder
        || film.area != std::array<double, 4>{{0., 0., 1., 1.}}) return;
    film.border = rtengine::negativeLevelsBorder(options.filmNegativeLockedBorder);
}

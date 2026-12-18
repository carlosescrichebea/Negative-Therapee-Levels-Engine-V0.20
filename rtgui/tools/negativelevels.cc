/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "negativelevels.h"
#include "negativeareaselection.h"
#include "negativeuicomponents.h"
#include "rtengine/negativeautobrightness.h"

#include <stdexcept>

#include "eventmapper.h"
#include "options.h"
#include "widgets/basic/slidercolors.h"
#include "rtengine/negativewhitebalance.h"
#include "rtimage.h"
#include "rtengine/negativelevels.h"
#include "rtengine/negativeconversion.h"
#include "rtengine/negativescannerlook.h"
#include "rtengine/procparams.h"

using namespace rtengine;
using namespace rtengine::procparams;

const Glib::ustring NegativeLevels::TOOL_NAME = "negativelevels";

NegativeLevels::NegativeLevels() : FoldableToolPanel(this, TOOL_NAME, M("TP_RGBLEVELS_LABEL"), false, true), EditSubscriber(ET_OBJECTS)
{
    set_spacing(RTScalable::scalePixelSize(6));
    get_style_context()->add_class("negative-workflow");
    getExpander()->set_valign(Gtk::ALIGN_START);

    changedEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "HISTORY_MSG_NEGATIVELEVELS");
    conversionEvent = ProcEventMapper::getInstance()->newEvent(ALL, "HISTORY_MSG_NEGATIVE_CONVERSION");
    autoEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "HISTORY_MSG_NEGATIVE_AUTO");
    autoWBEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_RGBLEVELS_AUTO_WB");
    resetLevelsEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_RGBLEVELS_RESET_LEVELS");
    areaEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_RGBLEVELS_AREA");
    borderEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_RGBLEVELS_BORDER");
    for (int c = 0; c < 3; ++c) {
        for (int kind = 0; kind < 3; ++kind) {
            controlEvents[c][kind] = ProcEventMapper::getInstance()->newEvent(ALLNORAW,
                "HISTORY_MSG_NEGATIVE_CONTROL_" + std::to_string(c * 3 + kind));
        }
    }

    auto makeSubsection = [](Gtk::Box* parent, const char* title, const char* icon) {
        return NegativeUI::section(*parent, title, icon);
    };
    Gtk::Box* areaSection = NegativeUI::section(*this, "TP_RGBLEVELS_SECTION_AREA", "crop-small");
    Gtk::Box* inversionSection = NegativeUI::section(*this, "TP_RGBLEVELS_SECTION_INVERSION", "negative-convert-small");
    Gtk::Box* brightnessSection = NegativeUI::section(*this, "TP_RGBLEVELS_SECTION_BRIGHTNESS", "negative-auto-small");
    Gtk::Box* colorSection = NegativeUI::section(*this, "TP_RGBLEVELS_SECTION_COLOR", "palette-brush");
    auto automaticToolbar = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(8)));
    brightnessSection->pack_start(*automaticToolbar, Gtk::PACK_SHRINK);
    autoSelectAll = Gtk::manage(new Gtk::CheckButton(M("TP_RGBLEVELS_AUTO_SELECT_ALL")));
    autoSelectAll->set_tooltip_text(M("TP_RGBLEVELS_AUTO_SELECT_ALL_TOOLTIP"));
    automaticToolbar->pack_start(*autoSelectAll, Gtk::PACK_EXPAND_WIDGET);
    auto toneSettings = NegativeUI::details(*brightnessSection, "TP_NEG_UI_AUTO_TONE", "histogram-type-histogram-small");
    auto colorSettings = NegativeUI::details(*brightnessSection, "TP_NEG_UI_AUTO_COLOR", "color-circles");
    auto detailSettings = NegativeUI::details(*brightnessSection, "TP_NEG_UI_DETAIL", "gears-small");
    autoProtectHighlights = Gtk::manage(new Gtk::CheckButton(M("TP_RGBLEVELS_PROTECT_HIGHLIGHTS")));
    autoProtectShadows = Gtk::manage(new Gtk::CheckButton(M("TP_RGBLEVELS_PROTECT_SHADOWS")));
    autoProtectHighlights->set_name("negative-auto-protect-highlights");
    autoProtectShadows->set_name("negative-auto-protect-shadows");
    for (auto check : {autoProtectHighlights, autoProtectShadows}) {
        check->set_tooltip_text(M("TP_RGBLEVELS_PROTECT_AUTO_TOOLTIP"));
    }
    NegativeUI::check(*toneSettings, *autoProtectHighlights, "warning-highlights");
    NegativeUI::check(*toneSettings, *autoProtectShadows, "warning-shadows");
    autoProtectHighlights->signal_toggled().connect([this]() { protectionChanged(true); });
    autoProtectShadows->signal_toggled().connect([this]() { protectionChanged(false); });
    autoBrightness = Gtk::manage(new Gtk::CheckButton(M("TP_RGBLEVELS_AUTO_BRIGHTNESS")));
    autoBrightness->set_tooltip_text(M("TP_RGBLEVELS_AUTO_BRIGHTNESS_TOOLTIP"));
    NegativeUI::check(*toneSettings, *autoBrightness, "wb-sun-small");
    const auto brightnessEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_RGBLEVELS_AUTO_BRIGHTNESS");
    autoBrightness->signal_toggled().connect([this, brightnessEvent]() {
        if (updating || batchMode) return;
        state.autoBrightness = autoBrightness->get_active();
        syncAutoSelection();
        rememberAutoSettings();
        notifyChange(&brightnessEvent);
    });

    autoRGBBalance = Gtk::manage(new Gtk::CheckButton(M("TP_RGBLEVELS_AUTO_WB")));
    autoRGBBalance->set_tooltip_text(M("TP_RGBLEVELS_AUTO_RGB_TOOLTIP"));
    NegativeUI::check(*colorSettings, *autoRGBBalance, "negative-rgb-balance-small");
    const auto rgbEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_RGBLEVELS_AUTO_WB");
    autoRGBBalance->signal_toggled().connect([this, rgbEvent]() {
        if (updating || batchMode) return;
        state.autoRGBBalance = autoRGBBalance->get_active();
        syncAutoSelection();
        rememberAutoSettings();
        notifyChange(&rgbEvent);
    });
    autoPositiveColor = Gtk::manage(new Gtk::CheckButton(M("TP_RGBLEVELS_AUTO_POSITIVE_COLOR")));
    autoPositiveColor->set_name("negative-auto-positive-color");
    autoPositiveColor->set_tooltip_text(M("TP_RGBLEVELS_AUTO_POSITIVE_COLOR_TOOLTIP"));
    NegativeUI::check(*colorSettings, *autoPositiveColor, "negative-positive-color-small");
    const auto positiveColorEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_RGBLEVELS_AUTO_POSITIVE_COLOR");
    autoPositiveColor->signal_toggled().connect([this, positiveColorEvent]() {
        if (updating || batchMode) return;
        state.autoPositiveColor = autoPositiveColor->get_active();
        syncAutoSelection();
        rememberAutoSettings();
        notifyChange(&positiveColorEvent);
    });
    autoFrontier = Gtk::manage(new Gtk::CheckButton(M("TP_RGBLEVELS_AUTO_FRONTIER")));
    autoFrontier->set_tooltip_text(M("TP_RGBLEVELS_AUTO_FRONTIER_TOOLTIP"));
    NegativeUI::check(*colorSettings, *autoFrontier, "negative-scanner-small");
    frontierEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_RGBLEVELS_FRONTIER");
    autoFrontier->signal_toggled().connect([this]() {
        if (updating || batchMode) return;
        state.autoFrontier = autoFrontier->get_active();
        syncAutoSelection();
        rememberAutoSettings();
        notifyChange(&frontierEvent);
    });
    const char* detailNames[] = {"TP_RGBLEVELS_AUTO_MICROCONTRAST", "TP_RGBLEVELS_AUTO_IMPULSE_DENOISE", "TP_RGBLEVELS_AUTO_DENOISE", "TP_SHARPENING_LABEL"};
    const char* detailIcons[] = {"contrastmask-on", "negative-impulse-small", "negative-denoise-small", "detail"};
    autoDetailEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_RGBLEVELS_AUTO_DETAIL");
    for (int i : {3, 0, 1, 2}) {
        autoDetailChecks[i] = Gtk::manage(new Gtk::CheckButton(M(detailNames[i])));
        autoDetailChecks[i]->set_tooltip_text(M("TP_RGBLEVELS_AUTO_DETAIL_TOOLTIP"));
        NegativeUI::check(*detailSettings, *autoDetailChecks[i], detailIcons[i]);
        autoDetailChecks[i]->signal_toggled().connect([this]() {
            if (updating || batchMode) return;
            state.autoMicrocontrast = autoDetailChecks[0]->get_active();
            state.autoImpulseDenoise = autoDetailChecks[1]->get_active();
            state.autoDenoise = autoDetailChecks[2]->get_active();
            state.autoSharpening = autoDetailChecks[3]->get_active();
            syncAutoSelection();
            rememberAutoSettings();
            notifyChange(&autoDetailEvent);
        });
    }

    const auto selectAllEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_RGBLEVELS_AUTO_SELECT_ALL");
    autoSelectAll->signal_toggled().connect([this, selectAllEvent]() {
        if (updating || batchMode) return;
        const bool active = autoSelectAll->get_active();
        updating = true;
        for (auto check : {autoProtectHighlights, autoProtectShadows, protectAutoLevels, autoBrightness, autoRGBBalance, autoPositiveColor, autoFrontier,
                           autoDetailChecks[0], autoDetailChecks[1], autoDetailChecks[2], autoDetailChecks[3]}) {
            check->set_active(active);
        }
        state.protectHighlights = state.protectShadows = active;
        protectAutoLevels->set_inconsistent(false);
        state.autoBrightness = active;
        state.autoRGBBalance = active;
        state.autoPositiveColor = active;
        state.autoFrontier = active;
        state.autoMicrocontrast = active;
        state.autoImpulseDenoise = active;
        state.autoDenoise = active;
        state.autoSharpening = active;
        syncAutoSelection();
        updating = false;
        rememberAutoSettings();
        notifyChange(&selectAllEvent);
    });

    keepAutoSettings = Gtk::manage(new Gtk::CheckButton(M("TP_RGBLEVELS_KEEP_AUTO")));
    keepAutoSettings->set_tooltip_text(M("TP_RGBLEVELS_KEEP_AUTO_TOOLTIP"));
    keepAutoSettings->set_active(App::get().options().negativeLevelsKeepAutoSettings);
    keepAutoSettings->signal_toggled().connect([this]() {
        if (updating || batchMode) return;
        App::get().mut_options().negativeLevelsKeepAutoSettings = keepAutoSettings->get_active();
        rememberAutoSettings();
    });
    automaticToolbar->pack_end(*keepAutoSettings, Gtk::PACK_SHRINK);
    brightnessSection->set_tooltip_text(M("TP_NEG_UI_AUTO_HINT"));

    auto manualInversion = NegativeUI::details(*inversionSection, "TP_NEG_UI_MANUAL", "hand-open");
    auto invert = Gtk::manage(new Gtk::Button(M("TP_RGBLEVELS_INVERT")));
    NegativeUI::button(*invert, "negative-invert-color-small");
    invert->signal_clicked().connect(sigc::mem_fun(*this, &NegativeLevels::invertPressed));
    manualInversion->pack_start(*invert, Gtk::PACK_SHRINK);
    auto invertBW = Gtk::manage(new Gtk::Button(M("TP_RGBLEVELS_INVERT_BW")));
    NegativeUI::button(*invertBW, "negative-invert-bw-small");
    invertBW->signal_clicked().connect([this]() { if (conversionRequested) conversionRequested(true, false); });
    manualInversion->pack_start(*invertBW, Gtk::PACK_SHRINK);
    manualInversion->set_tooltip_text(M("TP_NEG_UI_MANUAL_HINT"));
    auto convertRow = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(5)));
    convertRow->set_homogeneous(true);
    inversionSection->pack_start(*convertRow, Gtk::PACK_SHRINK);
    inversionSection->reorder_child(*convertRow, 0);
    for (bool bw : {false, true}) {
        auto convert = Gtk::manage(new Gtk::Button(M(bw ? "TP_NEG_UI_BW" : "TP_NEG_UI_COLOR")));
        convert->get_accessible()->set_name(M(bw ? "TP_RGBLEVELS_CONVERT_BW" : "TP_RGBLEVELS_CONVERT"));
        NegativeUI::button(*convert, bw ? "circle-gray-small" : "circle-multicolor-small", true);
        convert->set_tooltip_text(M("TP_NEG_UI_CONVERT_HINT"));
        convert->signal_clicked().connect([this, bw]() { if (conversionRequested) conversionRequested(bw, true); });
        convertRow->pack_start(*convert, Gtk::PACK_EXPAND_WIDGET);
    }
    preserveRange = Gtk::manage(new Gtk::CheckButton(M("TP_NEG_UI_PRESERVE_RANGE")));
    preserveRange->set_name("negative-preserve-range");
    preserveRange->set_tooltip_text(M("TP_NEG_UI_PRESERVE_RANGE_TOOLTIP"));
    inversionSection->pack_start(*preserveRange, Gtk::PACK_SHRINK);
    inversionSection->reorder_child(*preserveRange, 1);
    const auto rangeEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_NEG_UI_PRESERVE_RANGE");
    preserveRange->signal_toggled().connect([this, rangeEvent]() {
        if (updating || batchMode) return;
        state.preserveRange = preserveRange->get_active();
        state.autoRequest = nextNegativeInputRequest();
        ++readGeneration;
        histogramReady = false;
        syncAuto();
        notifyChange(&rangeEvent);
    });
    auto resetPhoto = Gtk::manage(new Gtk::Button(M("TP_RGBLEVELS_RESET_PHOTO")));
    NegativeUI::button(*resetPhoto, "refresh-small");
    resetPhoto->set_margin_top(RTScalable::scalePixelSize(6));
    resetPhoto->set_tooltip_text(M("TP_RGBLEVELS_RESET_PHOTO_TOOLTIP"));
    resetPhoto->signal_clicked().connect([this]() {
        if (!batchMode && resetPhotoRequested) resetPhotoRequested();
    });
    inversionSection->pack_start(*resetPhoto, Gtk::PACK_SHRINK);
    areaButton = Gtk::manage(new Gtk::ToggleButton(M("TP_RGBLEVELS_AREA")));
    NegativeUI::button(*areaButton, "crosshair-small");
    areaButton->set_tooltip_text(M("TP_RGBLEVELS_EDIT_AREA_TOOLTIP"));
    areaButton->set_margin_top(RTScalable::scalePixelSize(6));
    areaButton->signal_toggled().connect(sigc::mem_fun(*this, &NegativeLevels::areaToggled));
    areaSection->pack_start(*areaButton, Gtk::PACK_SHRINK);
    auto clearArea = Gtk::manage(new Gtk::Button(M("TP_RGBLEVELS_AREA_CLEAR")));
    NegativeUI::button(*clearArea, "remove-small");
    clearArea->set_tooltip_text(M("TP_RGBLEVELS_AREA_CLEAR_TOOLTIP"));
    clearArea->signal_clicked().connect([this]() {
        const bool showPreview = previewArea->get_active();
        switchOffEditMode();
        state.area = {{0., 0., 1., 1.}};
        state.areaFollowsBorder = false;
        resetBorderScale();
        histogramReady = false;
        syncChannels();
        syncAuto();
        previewArea->set_active(showPreview);
        notifyChange(&areaEvent);
    });
    areaSection->pack_start(*clearArea, Gtk::PACK_SHRINK);
    imageHitArea.filled = true;
    areaHitArea.filled = true;
    visibleGeometry.push_back(&areaOutline);
    mouseOverGeometry.push_back(&imageHitArea);
    mouseOverGeometry.push_back(&areaHitArea);
    for (auto& handle : areaHandles) {
        handle.radius = RTScalable::scalePixelSize(5);
        handle.filled = true;
        handle.radiusInImageSpace = false;
        handle.setActive(false);
        visibleGeometry.push_back(&handle);
        mouseOverGeometry.push_back(&handle);
    }

    border = Gtk::manage(new Adjuster(M("TP_RGBLEVELS_BORDER"), 0., 49., 0.1, 0.));
    border->set_tooltip_text(M("TP_RGBLEVELS_BORDER_TOOLTIP"));
    border->setAdjusterListener(this);
    auto borderRow = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(4)));
    borderRow->pack_start(*border, Gtk::PACK_EXPAND_WIDGET);
    previewArea = Gtk::manage(new Gtk::ToggleButton());
    previewArea->set_valign(Gtk::ALIGN_CENTER);
    previewArea->set_image(*Gtk::manage(new RTImage("preview-eye-small", Gtk::ICON_SIZE_BUTTON)));
    previewArea->get_accessible()->set_name(M("TP_RGBLEVELS_PREVIEW_AREA"));
    previewArea->set_tooltip_text(M("TP_RGBLEVELS_PREVIEW_AREA_TOOLTIP"));
    previewArea->signal_toggled().connect(sigc::mem_fun(*this, &NegativeLevels::previewAreaToggled));
    borderRow->pack_start(*previewArea, Gtk::PACK_SHRINK);
    areaSection->pack_start(*borderRow, Gtk::PACK_SHRINK);
    lockBorder = Gtk::manage(new Gtk::CheckButton(M("TP_RGBLEVELS_LOCK_BORDER")));
    lockBorder->set_tooltip_text(M("TP_RGBLEVELS_LOCK_BORDER_TOOLTIP"));
    lockBorder->set_active(App::get().options().negativeLevelsBorderLocked);
    lockBorder->signal_toggled().connect([this]() {
        if (updating) return;
        auto& options = App::get().mut_options();
        options.negativeLevelsBorderLocked = lockBorder->get_active();
        if (lockBorder->get_active()) options.negativeLevelsLockedBorder = border->getValue();
    });
    areaSection->pack_start(*lockBorder, Gtk::PACK_SHRINK);
    auto rawWBBalance = NegativeUI::details(*colorSection, "TP_RGBLEVELS_RAW_WB", "wb-camera-small", "negative-raw-wb");
    auto rawWBBalanceGrid = Gtk::manage(new Gtk::Grid());
    rawWBBalanceGrid->set_row_spacing(RTScalable::scalePixelSize(2));
    rawWBBalanceGrid->set_column_spacing(RTScalable::scalePixelSize(2));
    rawWBBalanceGrid->set_halign(Gtk::ALIGN_CENTER);
    const char* rawWBIcons[2][3] = {
        {"circle-yellow-small", "circle-green-small", "circle-red-small"},
        {"circle-blue-small", "circle-magenta-small", "circle-cyan-small"}
    };
    const char* rawWBTooltips[2][3] = {
        {"TP_RGBLEVELS_RAW_WB_YELLOW_TOOLTIP", "TP_RGBLEVELS_RAW_WB_GREEN_TOOLTIP", "TP_RGBLEVELS_RAW_WB_RED_TOOLTIP"},
        {"TP_RGBLEVELS_RAW_WB_BLUE_TOOLTIP", "TP_RGBLEVELS_RAW_WB_MAGENTA_TOOLTIP", "TP_RGBLEVELS_RAW_WB_CYAN_TOOLTIP"}
    };
    for (int axis = 0; axis < 3; ++axis) {
        rawWBOffsets[axis] = Gtk::manage(new Gtk::Entry());
        rawWBOffsets[axis]->set_width_chars(6);
        rawWBOffsets[axis]->set_alignment(0.5);
        rawWBOffsets[axis]->set_input_purpose(Gtk::INPUT_PURPOSE_NUMBER);
        rawWBOffsets[axis]->set_tooltip_text(M("TP_RGBLEVELS_RAW_WB_STEPS_TOOLTIP"));
        rawWBOffsets[axis]->signal_activate().connect([this, axis]() { commitRawWBOffset(axis); });
        rawWBOffsets[axis]->signal_focus_out_event().connect([this, axis](GdkEventFocus*) {
            commitRawWBOffset(axis);
            return false;
        });
        rawWBBalanceGrid->attach(*rawWBOffsets[axis], 1, axis, 1, 1);
        for (int side = 0; side < 2; ++side) {
            auto button = Gtk::manage(new Gtk::Button());
            rawWBButtons[side][axis] = button;
            button->set_image(*Gtk::manage(new RTImage(rawWBIcons[side][axis], Gtk::ICON_SIZE_DND)));
            button->set_always_show_image(true);
            const int buttonSize = RTScalable::scalePixelSize(44);
            button->set_size_request(buttonSize, buttonSize);
            button->set_tooltip_text(M(rawWBTooltips[side][axis]));
            button->signal_clicked().connect([this, axis, side]() {
                if (!batchMode && !state.rawWBReferencePending && rawWBOffsetsRequested) {
                    auto offsets = state.rawWBOffsets;
                    const auto limits = state.hasRawWBReference ? negativeWBOffsetLimits(state.rawWBReference, axis) : std::make_pair(-5000, 5000);
                    offsets[axis] = std::max(limits.first, std::min(limits.second, offsets[axis] + (side ? 1 : -1)));
                    if (offsets != state.rawWBOffsets) rawWBOffsetsRequested(offsets, false);
                }
            });
            rawWBBalanceGrid->attach(*button, side ? 2 : 0, axis, 1, 1);
        }
        rawWBPairReset[axis] = Gtk::manage(new Gtk::Button());
        rawWBPairReset[axis]->set_image(*Gtk::manage(new RTImage("undo-small")));
        rawWBPairReset[axis]->set_always_show_image(true);
        rawWBPairReset[axis]->set_tooltip_text(M("TP_RGBLEVELS_RAW_WB_PAIR_RESET_TOOLTIP"));
        rawWBPairReset[axis]->signal_clicked().connect([this, axis]() {
            if (batchMode || state.rawWBReferencePending || !state.hasRawWBReference || !rawWBOffsetsRequested) return;
            auto offsets = state.rawWBOffsets;
            offsets[axis] = 0;
            rawWBOffsetsRequested(offsets, true);
        });
        rawWBBalanceGrid->attach(*rawWBPairReset[axis], 3, axis, 1, 1);
    }
    rawWBReset = Gtk::manage(new Gtk::Button(M("TP_RGBLEVELS_RAW_WB_RESET")));
    rawWBReset->set_tooltip_text(M("TP_RGBLEVELS_RAW_WB_RESET_TOOLTIP"));
    rawWBReset->signal_clicked().connect([this]() {
        if (!batchMode && state.hasRawWBReference && rawWBOffsetsRequested) {
            rawWBOffsetsRequested({{0, 0, 0}}, true);
        }
    });
    rawWBBalanceGrid->attach(*rawWBReset, 0, 3, 4, 1);
    rawWBBalance->pack_start(*rawWBBalanceGrid, Gtk::PACK_SHRINK);

    rawColorControls = NegativeUI::details(*colorSection, "TP_RAW_COLOR_LABEL", "negative-positive-color-small");
    rawColorEnabled = Gtk::manage(new Gtk::CheckButton(M("TP_RAW_COLOR_ENABLE")));
    rawColorEnabled->set_tooltip_text(M("TP_RAW_COLOR_TOOLTIP"));
    rawColorNeutral = Gtk::manage(new Adjuster(M("TP_RAW_COLOR_NEUTRAL"), 0., 100., 1., 50.));
    rawColorCompression = Gtk::manage(new Adjuster(M("TP_RAW_COLOR_COMPRESSION"), 0., 100., 1., 15.));
    rawColorSkinEnabled = Gtk::manage(new Gtk::CheckButton(M("TP_RAW_COLOR_SKIN")));
    rawColorSkinStrength = Gtk::manage(new Adjuster(M("TP_RAW_COLOR_SKIN_STRENGTH"), 0., 150., 1., 50.));
    rawColorSkinEnabled->set_name("positive-color-skin-enabled");
    rawColorSkinStrength->set_name("positive-color-skin-strength");
    rawColorSkinEnabled->set_tooltip_text(M("TP_RAW_COLOR_SKIN_TOOLTIP"));
    rawColorSkinStrength->set_tooltip_text(M("TP_RAW_COLOR_SKIN_TOOLTIP"));
    rawColorNeutral->set_name("raw-color-neutralization");
    rawColorCompression->set_name("raw-color-compression");
    rawColorNeutral->set_tooltip_text(M("TP_RAW_COLOR_NEUTRAL_TOOLTIP"));
    rawColorCompression->set_tooltip_text(M("TP_RAW_COLOR_COMPRESSION_TOOLTIP"));
    rawColorControls->pack_start(*rawColorEnabled, Gtk::PACK_SHRINK);
    rawColorControls->pack_start(*rawColorNeutral, Gtk::PACK_SHRINK);
    rawColorControls->pack_start(*rawColorCompression, Gtk::PACK_SHRINK);
    rawColorControls->pack_start(*rawColorSkinEnabled, Gtk::PACK_SHRINK);
    rawColorControls->pack_start(*rawColorSkinStrength, Gtk::PACK_SHRINK);
    rawColorEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_RAW_COLOR_LABEL");
    rawColorEnabled->signal_toggled().connect(sigc::mem_fun(*this, &NegativeLevels::rawColorChanged));
    rawColorSkinEnabled->signal_toggled().connect(sigc::mem_fun(*this, &NegativeLevels::rawColorChanged));
    rawColorNeutral->setAdjusterListener(this);
    rawColorCompression->setAdjusterListener(this);
    rawColorSkinStrength->setAdjusterListener(this);
    rawColorNeutral->set_sensitive(false);
    rawColorCompression->set_sensitive(false);
    rawColorSkinEnabled->set_sensitive(false);
    rawColorSkinStrength->set_sensitive(false);

    Gtk::Box* levelsSection = makeSubsection(colorSection, "TP_RGBLEVELS_SECTION_LEVELS", "histogram-type-histogram-small");
    histogramChannel = Gtk::manage(new MyComboBoxText());
    for (const auto* name : {"RGB", "TP_RGBCURVES_RED", "TP_RGBCURVES_GREEN", "TP_RGBCURVES_BLUE"})
        histogramChannel->append(std::string(name) == "RGB" ? "RGB" : M(name));
    histogramChannel->set_active(0);
    levelsSection->pack_start(*histogramChannel, Gtk::PACK_SHRINK);
    levelsEditor = Gtk::manage(new NegativeLevelsEditor());
    levelsEditor->set_tooltip_text(M("TP_RGBLEVELS_GRAPH_TOOLTIP"));
    levelsEditor->valueChanged = [this](int handle, double value) { editorChanged(handle, value); };
    levelsEditor->resetRequested = [this](int handle) { resetEditorHandle(handle); };
    levelsSection->pack_start(*levelsEditor, Gtk::PACK_SHRINK);
    autoButton = Gtk::manage(new Gtk::Button(M("TP_NEG_UI_AUTO_LEVELS")));
    autoButton->set_tooltip_text(M("TP_EXPOSURE_AUTOLEVELS"));
    NegativeUI::button(*autoButton, "negative-auto-levels-small", true);
    autoButton->signal_clicked().connect(sigc::mem_fun(*this, &NegativeLevels::autoPressed));
    auto levelActions = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(5)));
    levelActions->set_homogeneous(true);
    levelActions->pack_start(*autoButton, Gtk::PACK_EXPAND_WIDGET);
    resetLevelsButton = Gtk::manage(new Gtk::Button(M("TP_RGBLEVELS_RESET_LEVELS")));
    NegativeUI::button(*resetLevelsButton, "undo-small");
    resetLevelsButton->set_tooltip_text(M("TP_RGBLEVELS_RESET_LEVELS_TOOLTIP"));
    resetLevelsButton->signal_clicked().connect(sigc::mem_fun(*this, &NegativeLevels::resetLevelsPressed));
    levelActions->pack_start(*resetLevelsButton, Gtk::PACK_EXPAND_WIDGET);
    levelsSection->pack_start(*levelActions, Gtk::PACK_SHRINK);
    protectAutoLevels = Gtk::manage(new Gtk::CheckButton(M("TP_RGBLEVELS_PROTECT_AUTO")));
    protectAutoLevels->set_name("negative-protect-auto-levels");
    protectAutoLevels->set_tooltip_text(M("TP_RGBLEVELS_PROTECT_AUTO_TOOLTIP"));
    levelsSection->pack_start(*protectAutoLevels, Gtk::PACK_SHRINK);
    const auto protectEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_RGBLEVELS_PROTECT_AUTO");
    protectAutoLevels->signal_toggled().connect([this, protectEvent]() {
        if (updating || batchMode) return;
        state.protectHighlights = state.protectShadows = protectAutoLevels->get_active();
        updating = true;
        protectAutoLevels->set_inconsistent(false);
        autoProtectHighlights->set_active(state.protectHighlights);
        autoProtectShadows->set_active(state.protectShadows);
        updating = false;
        syncAutoSelection();
        rememberAutoSettings();
        notifyChange(&protectEvent);
    });

    Gtk::Box* rgbBalanceSection = makeSubsection(colorSection, "TP_RGBLEVELS_SECTION_RGB", "negative-rgb-balance-small");
    autoWBButton = Gtk::manage(new Gtk::Button(M("TP_RGBLEVELS_AUTO_WB")));
    NegativeUI::button(*autoWBButton, "wb-auto-small");
    autoWBButton->set_tooltip_text(M("TP_RGBLEVELS_AUTO_WB_TOOLTIP"));
    autoWBButton->signal_clicked().connect(sigc::mem_fun(*this, &NegativeLevels::autoWBPressed));
    rgbBalanceSection->pack_start(*autoWBButton, Gtk::PACK_SHRINK);
    auto pipettes = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(3)));
    pipettes->set_homogeneous(true);
    const char* pipetteNames[] = {"TP_RGBLEVELS_PICK_BLACK", "TP_RGBLEVELS_PICK_MID", "TP_RGBLEVELS_PICK_WHITE"};
    for (int i = 0; i < 3; ++i) {
        pipetteEvents[i] = ProcEventMapper::getInstance()->newEvent(ALLNORAW, pipetteNames[i]);
        pipetteButtons[i] = Gtk::manage(new Gtk::ToggleButton(M(pipetteNames[i])));
        pipetteButtons[i]->set_image(*Gtk::manage(new RTImage("color-picker-small", Gtk::ICON_SIZE_BUTTON)));
        pipetteButtons[i]->set_always_show_image(true);
        pipetteButtons[i]->set_tooltip_text(M("TP_RGBLEVELS_PICK_TOOLTIP"));
        pipetteButtons[i]->signal_toggled().connect([this, i]() { pipetteToggled(i); });
        pipettes->pack_start(*pipetteButtons[i], Gtk::PACK_EXPAND_WIDGET);
    }
    rgbBalanceSection->pack_start(*pipettes, Gtk::PACK_SHRINK);
    pipetteStatus = Gtk::manage(new Gtk::Label());
    pipetteStatus->set_line_wrap(true);
    pipetteStatus->set_no_show_all(true);
    rgbBalanceSection->pack_start(*pipetteStatus, Gtk::PACK_SHRINK);
    auto channelDetails = NegativeUI::details(*rgbBalanceSection, "TP_NEG_UI_CHANNELS", "histogram-type-parade-small");
    outputLow = Gtk::manage(new Adjuster(M("TP_RGBLEVELS_OUTPUT_BLACK"), 0., 0.9999, 0.0001, 0.));
    outputHigh = Gtk::manage(new Adjuster(M("TP_RGBLEVELS_OUTPUT_WHITE"), 0.0001, 1., 0.0001, 1.));
    for (auto control : {outputLow, outputHigh}) {
        control->setAdjusterListener(this);
        channelDetails->pack_start(*control, Gtk::PACK_SHRINK);
    }
    histogramChannel->signal_changed().connect(sigc::mem_fun(*this, &NegativeLevels::syncLevelsEditor));
    colorBalanceEvent = ProcEventMapper::getInstance()->newEvent(ALLNORAW, "TP_PRINTCOLOR_LABEL");
    levelSelector = Gtk::manage(new MyComboBoxText());
    levelSelector->append(M("TP_RGBLEVELS_SELECT_BLACKS"));
    levelSelector->append(M("TP_RGBLEVELS_GAMMA"));
    levelSelector->append(M("TP_RGBLEVELS_SELECT_WHITES"));
    levelSelector->set_active(1);
    levelSelector->set_margin_top(RTScalable::scalePixelSize(8));
    channelDetails->pack_start(*levelSelector, Gtk::PACK_SHRINK);
    const char* names[] = {"TP_RGBCURVES_RED", "TP_RGBCURVES_GREEN", "TP_RGBCURVES_BLUE"};
    for (int c = 0; c < 3; ++c) {
        black[c] = Gtk::manage(new Adjuster(M(names[c]) + " - " + M("TP_RGBLEVELS_BLACK"), 0., 0.9999, 0.0001, 0.));
        gamma[c] = Gtk::manage(new Adjuster(M(names[c]) + " - " + M("TP_RGBLEVELS_GAMMA"), 0.1, 10., 0.01, 1.));
        gamma[c]->set_tooltip_text(M("TP_RGBLEVELS_GAMMA_TOOLTIP"));
        white[c] = Gtk::manage(new Adjuster(M(names[c]) + " - " + M("TP_RGBLEVELS_WHITE"), 0.0001, 1., 0.0001, 1.));
        // Raising either endpoint darkens/removes this channel; gamma does the opposite.
        black[c]->get_style_context()->add_class("negative-levels-endpoint");
        white[c]->get_style_context()->add_class("negative-levels-endpoint");
        for (auto control : {black[c], gamma[c], white[c]}) {
            control->setAdjusterListener(this);
            channelDetails->pack_start(*control, Gtk::PACK_SHRINK);
        }
    }
    for (int kind = 0; kind < 3; ++kind) {
        const double range = kind == 1 ? 9.9 : 1.;
        global[kind] = Gtk::manage(new Adjuster(M("TP_RGBLEVELS_GLOBAL"), -range, range,
            kind == 1 ? 0.01 : 0.0001, 0.));
        global[kind]->set_tooltip_text(M("TP_RGBLEVELS_GLOBAL_TOOLTIP"));
        global[kind]->setAdjusterListener(this);
        global[kind]->get_style_context()->add_class("negative-levels-channel");
        global[kind]->get_style_context()->add_class("negative-levels-mono");
        if (kind != 1) global[kind]->get_style_context()->add_class("negative-levels-endpoint");
        globalEvents[kind] = ProcEventMapper::getInstance()->newEvent(ALLNORAW,
            "HISTORY_MSG_NEGATIVE_GLOBAL_" + std::to_string(kind));
        channelDetails->pack_start(*global[kind], Gtk::PACK_SHRINK);
    }
    auto scannerSection = makeSubsection(colorSection, "TP_RGBLEVELS_SCANNER_LOOK", "negative-scanner-small");
    auto scannerRow = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(4)));
    frontierEnabled = Gtk::manage(new Gtk::CheckButton(M("GENERAL_ENABLE")));
    frontierEnabled->set_name("negative-scanner-look-enabled");
    frontierEnabled->set_tooltip_text(M("TP_RGBLEVELS_FRONTIER_TOOLTIP"));
    scannerRow->pack_start(*frontierEnabled, Gtk::PACK_SHRINK);
    scannerLook = Gtk::manage(new MyComboBoxText());
    scannerLook->set_name("negative-scanner-look");
    scannerLook->get_accessible()->set_name(M("TP_RGBLEVELS_SCANNER_LOOK"));
    for (const auto& look : negativeScannerLooks()) scannerLook->append(look.id, M(look.labelKey));
    scannerLook->set_active_id(state.scannerLook);
    scannerLook->set_tooltip_text(M("TP_RGBLEVELS_SCANNER_SELECT_TOOLTIP"));
    scannerRow->pack_start(*scannerLook, Gtk::PACK_EXPAND_WIDGET);
    scannerSection->pack_start(*scannerRow, Gtk::PACK_SHRINK);
    frontierStrength = Gtk::manage(new Adjuster(M("TP_RGBLEVELS_FRONTIER_STRENGTH"), 0., 100., 1., 25.));
    frontierStrength->set_name("frontier-strength");
    frontierStrength->setAdjusterListener(this);
    scannerSection->pack_start(*frontierStrength, Gtk::PACK_SHRINK);
    frontierEnabled->signal_toggled().connect([this]() {
        if (updating || batchMode) return;
        state.frontierEnabled = frontierEnabled->get_active();
        syncAuto();
        notifyChange(&frontierEvent);
    });
    scannerLook->signal_changed().connect([this]() {
        if (updating || batchMode) return;
        state.scannerLook = scannerLook->get_active_id().raw();
        notifyChange(&frontierEvent);
    });
    levelSelector->signal_changed().connect(sigc::mem_fun(*this, &NegativeLevels::syncChannels));
    set_tooltip_text(M("TP_RGBLEVELS_TOOLTIP"));
    syncAuto();
    show_all_children();
    for (auto content : {manualInversion, toneSettings, colorSettings, detailSettings, rawWBBalance, rawColorControls, channelDetails}) content->show_all();
    syncChannels();
}

NegativeLevels::~NegativeLevels()
{
    idle.destroy();
    if (isCurrentSubscriber()) unsubscribe();
}

void NegativeLevels::syncAuto()
{
    autoProtectHighlights->set_sensitive(!batchMode);
    autoProtectShadows->set_sensitive(!batchMode);
    protectAutoLevels->set_sensitive(!batchMode);
    preserveRange->set_sensitive(!batchMode);
    rawColorControls->set_sensitive(!state.monochrome && !batchMode);
    syncRawWB();
    syncLevelsEditor();
    autoRGBBalance->set_sensitive(!state.monochrome && !batchMode);
    autoPositiveColor->set_sensitive(!state.monochrome && !batchMode);
    autoFrontier->set_sensitive(!state.monochrome && !batchMode);
    frontierEnabled->set_sensitive(!state.monochrome && !batchMode);
    frontierStrength->set_sensitive(frontierEnabled->get_active() && !state.monochrome && !batchMode);
    scannerLook->set_sensitive(!state.monochrome && !batchMode);
    autoWBButton->set_sensitive(getEnabled() && histogramReady && !state.monochrome && !batchMode);
    autoButton->set_sensitive(getEnabled() && histogramReady && !batchMode);
    resetLevelsButton->set_sensitive(getEnabled() && !batchMode);
    for (auto button : pipetteButtons) button->set_sensitive(getEnabled() && !state.monochrome && !batchMode);
}

void NegativeLevels::syncRawWB()
{
    const bool previous = updating;
    updating = true;
    for (int i = 0; i < 3; ++i) {
        const auto limits = state.hasRawWBReference ? negativeWBOffsetLimits(state.rawWBReference, i) : std::make_pair(-5000, 5000);
        rawWBOffsets[i]->set_text(std::to_string(state.rawWBOffsets[i]));
        const bool sensitive = getEnabled() && !batchMode && !state.rawWBReferencePending;
        rawWBOffsets[i]->set_sensitive(sensitive);
        rawWBButtons[0][i]->set_sensitive(sensitive && state.rawWBOffsets[i] > limits.first);
        rawWBButtons[1][i]->set_sensitive(sensitive && state.rawWBOffsets[i] < limits.second);
        rawWBPairReset[i]->set_sensitive(sensitive && state.hasRawWBReference && state.rawWBOffsets[i] != 0);
    }
    rawWBReset->set_sensitive(getEnabled() && !batchMode && state.hasRawWBReference && !state.rawWBReferencePending);
    updating = previous;
}

void NegativeLevels::commitRawWBOffset(int axis)
{
    if (updating) return;
    if (getEnabled() && !batchMode && !state.rawWBReferencePending && rawWBOffsetsRequested) {
        const std::string text = rawWBOffsets[axis]->get_text();
        try {
            std::size_t end;
            const long long value = std::stoll(text, &end);
            if (text.find_first_not_of(" \t\r\n", end) == std::string::npos) {
                const auto limits = state.hasRawWBReference ? negativeWBOffsetLimits(state.rawWBReference, axis) : std::make_pair(-5000, 5000);
                auto offsets = state.rawWBOffsets;
                offsets[axis] = static_cast<int>(std::max<long long>(limits.first, std::min<long long>(limits.second, value)));
                if (offsets != state.rawWBOffsets) rawWBOffsetsRequested(offsets, false);
            }
        } catch (const std::invalid_argument&) {
            // Incomplete or invalid text leaves the applied balance unchanged.
        } catch (const std::out_of_range&) {
            // Integers outside the parser's range are invalid input too.
        }
    }
    syncRawWB();
}

void NegativeLevels::read(const ProcParams* pp, const ParamsEdited* pedited)
{
    colorEditing = colorPending = false;
    for (int i = 0; i < 3; ++i) colorScales[i] = NegativeColorBalance::nominalScale(i);
    disableListener();
    updating = true;
    ++readGeneration;
    rawColorEdited = pedited && pedited->raw.colorNeutralization;
    const auto& rawColor = pp->raw.colorNeutralization;
    const auto amount = [](double value) { return std::isfinite(value) ? std::max(0., std::min(100., value)) : 0.; };
    rawColorEnabled->set_active(rawColor.enabled);
    rawColorNeutral->setValue(amount(rawColor.neutralization));
    rawColorCompression->setValue(amount(rawColor.compression));
    rawColorSkinEnabled->set_active(rawColor.skinEnabled);
    rawColorSkinStrength->setValue(std::isfinite(rawColor.skinStrength) ? std::max(0., std::min(150., rawColor.skinStrength)) : 0.);
    rawColorNeutral->set_sensitive(rawColor.enabled);
    rawColorCompression->set_sensitive(rawColor.enabled);
    rawColorSkinEnabled->set_sensitive(rawColor.enabled);
    rawColorSkinStrength->set_sensitive(rawColor.enabled && rawColor.skinEnabled);
    pendingAuto = false;
    switchOffEditMode();
    const auto& p = pp->negativeLevels;
    state = p;
    autoProtectHighlights->set_active(p.protectHighlights);
    autoProtectShadows->set_active(p.protectShadows);
    protectAutoLevels->set_active(p.protectHighlights && p.protectShadows);
    protectAutoLevels->set_inconsistent(p.protectHighlights != p.protectShadows);
    preserveRange->set_active(p.preserveRange);
    state.scannerLook = negativeScannerLook(p.scannerLook).id;
    scannerLook->set_active_id(state.scannerLook);
    autoFrontier->set_active(p.autoFrontier);
    frontierEnabled->set_active(p.frontierEnabled);
    frontierStrength->setValue(std::isfinite(p.frontierStrength) ? std::max(0., std::min(100., p.frontierStrength)) : 0.);
    autoBrightness->set_active(p.autoBrightness);
    autoDetailChecks[0]->set_active(p.autoMicrocontrast);
    autoDetailChecks[1]->set_active(p.autoImpulseDenoise);
    autoDetailChecks[2]->set_active(p.autoDenoise);
    autoDetailChecks[3]->set_active(p.autoSharpening);
    autoRGBBalance->set_active(p.autoRGBBalance);
    autoPositiveColor->set_active(p.autoPositiveColor);
    syncAutoSelection();
    keepAutoSettings->set_active(App::get().options().negativeLevelsKeepAutoSettings);
    state.area = negativeLevelsArea(state.area);
    for (int c = 0; c < 3; ++c) {
        double unused = 1.;
        sanitizeNegativeLevels(state.outputBlack[c], state.outputWhite[c], unused);
    }
    levelsEditor->setHistograms({});
    edited = !pedited || pedited->negativeLevels;
    set_inconsistent(multiImage && !edited);
    lockBorder->set_active(App::get().options().negativeLevelsBorderLocked);
    setEnabled(p.enabled);
    border->setValue(negativeLevelsBorder(p.border));
    resetBorderScale();
    for (int c = 0; c < 3; ++c) {
        double b = p.black[c], w = p.white[c], g = p.gamma[c];
        sanitizeNegativeLevels(b, w, g);
        black[c]->setValue(b);
        white[c]->setValue(w);
        gamma[c]->setValue(g);
    }
    resetGlobalOffsets();
    syncDefaults();
    syncChannels();
    histogramReady = false;
    updating = false;
    syncAuto();
    enableListener();
}

void NegativeLevels::applyLockedBorder(ProcParams& params) const
{
    const auto& options = App::get().options();
    if (options.negativeLevelsBorderLocked && !batchMode && !params.negativeLevels.areaFollowsBorder) {
        params.negativeLevels.border = negativeLevelsBorder(options.negativeLevelsLockedBorder);
    }
}

void NegativeLevels::write(ProcParams* pp, ParamsEdited* pedited)
{
    pp->raw.colorNeutralization.enabled = rawColorEnabled->get_active();
    pp->raw.colorNeutralization.neutralization = rawColorNeutral->getValue();
    pp->raw.colorNeutralization.compression = rawColorCompression->getValue();
    pp->raw.colorNeutralization.skinEnabled = rawColorSkinEnabled->get_active();
    pp->raw.colorNeutralization.skinStrength = rawColorSkinStrength->getValue();
    auto& p = pp->negativeLevels;
    p = state;
    p.enabled = getEnabled();
    p.border = border->getValue();
    p.frontierEnabled = frontierEnabled->get_active();
    p.frontierStrength = frontierStrength->getValue();

    for (int c = 0; c < 3; ++c) {
        p.black[c] = black[c]->getValue();
        p.white[c] = white[c]->getValue();
        p.gamma[c] = gamma[c]->getValue();
    }
    if (pedited) {
        pedited->negativeLevels = edited;
        pedited->raw.colorNeutralization = rawColorEdited;
    }
}

void NegativeLevels::notifyChange(const ProcEvent* event)
{
    colorEditing = colorPending = false;
    syncLevelsEditor();
    pendingAuto = false;
    edited = true;
    if (listener) {
        listener->panelChanged(event ? *event : changedEvent,
            M(event && *event == conversionEvent
                ? (state.monochrome ? "TP_RGBLEVELS_CONVERT_BW" : "TP_RGBLEVELS_CONVERT")
                : "TP_RGBLEVELS_LABEL"));
    }
}

void NegativeLevels::enabledChanged()
{
    if (!updating && getEnabled() && !state.enabled && !state.hasAuto && !state.hasRawWBReference)
        state.frontierAutoPending = true;
    if (!getEnabled()) switchOffEditMode();
    histogramReady = false;
    syncAuto();
    notifyChange();
}

void NegativeLevels::resetGlobalOffsets()
{
    globalOffset.fill(0.);
    for (auto control : global) control->setValue(0.);
}

void NegativeLevels::rawColorChanged()
{
    if (updating || batchMode) return;
    rawColorNeutral->set_sensitive(rawColorEnabled->get_active());
    rawColorCompression->set_sensitive(rawColorEnabled->get_active());
    rawColorSkinEnabled->set_sensitive(rawColorEnabled->get_active());
    rawColorSkinStrength->set_sensitive(rawColorEnabled->get_active() && rawColorSkinEnabled->get_active());
    rawColorEdited = true;
    pendingAuto = false;
    state.autoRequest = nextNegativeInputRequest();
    ++readGeneration;
    histogramReady = false;
    syncAuto();
    if (listener) listener->panelChanged(rawColorEvent, M("TP_RAW_COLOR_LABEL"));
}

void NegativeLevels::adjusterChanged(Adjuster* adjuster, double value)
{
    if (updating || batchMode) {
        return;
    }
    if (adjuster == rawColorNeutral || adjuster == rawColorCompression || adjuster == rawColorSkinStrength) {
        rawColorChanged();
        return;
    }
    if (adjuster == frontierStrength) {
        state.frontierStrength = frontierStrength->getValue();
        notifyChange(&frontierEvent);
        return;
    }
    if (adjuster == outputLow || adjuster == outputHigh) {
        editorChanged(adjuster == outputLow ? 3 : 4, value);
        return;
    }
    for (int kind = 0; kind < 3; ++kind) {
        if (adjuster != global[kind]) continue;
        auto controls = kind == 0 ? black : kind == 1 ? gamma : white;
        double delta = value - globalOffset[kind];
        double lower = -10., upper = 10.;
        for (int c = 0; c < 3; ++c) {
            const double minimum = kind == 0 ? 0. : kind == 1 ? 0.1 : black[c]->getValue() + 0.0001;
            const double maximum = kind == 0 ? white[c]->getValue() - 0.0001 : kind == 1 ? 10. : 1.;
            lower = std::max(lower, minimum - controls[c]->getValue());
            upper = std::min(upper, maximum - controls[c]->getValue());
        }
        delta = std::max(lower, std::min(upper, delta));
        updating = true;
        for (int c = 0; c < 3; ++c) controls[c]->setValue(controls[c]->getValue() + delta);
        globalOffset[kind] += delta;
        global[kind]->setValue(globalOffset[kind]);
        updating = false;
        if (std::abs(delta) > 1e-10) notifyChange(&globalEvents[kind]);
        return;
    }
    if (adjuster == border) {
        action = Action::NONE;
        if (state.areaFollowsBorder || (previewArea->get_active()
            && state.area != std::array<double, 4>{{0., 0., 1., 1.}})) {
            state.area = negativeLevelsArea(scaleNegativeArea(borderScaleArea, borderScalePercent, border->getValue()));
            state.areaFollowsBorder = true;
        }
        if (lockBorder->get_active()) {
            App::get().mut_options().negativeLevelsLockedBorder = border->getValue();
        }
        histogramReady = false;
        syncChannels();
        updateAreaGeometry();
    }
    updating = true;
    for (int c = 0; c < 3; ++c) {
        if (white[c]->getValue() - black[c]->getValue() < 0.0001) {
            if (adjuster == black[c]) {
                white[c]->setValue(std::min(1., black[c]->getValue() + 0.0001));
            } else {
                black[c]->setValue(std::max(0., white[c]->getValue() - 0.0001));
            }
        }
    }
    updating = false;
    if (adjuster != border) resetGlobalOffsets();
    syncAuto();
    const ProcEvent* event = &borderEvent;
    for (int c = 0; c < 3; ++c) {
        if (adjuster == black[c]) event = &controlEvents[c][0];
        if (adjuster == gamma[c]) event = &controlEvents[c][1];
        if (adjuster == white[c]) event = &controlEvents[c][2];
    }
    notifyChange(event);
}

bool NegativeLevels::applyAutomaticRGBBalance()
{
    std::array<double, 3> b, w, g;
    for (int c = 0; c < 3; ++c) {
        b[c] = black[c]->getValue();
        w[c] = white[c]->getValue();
        g[c] = gamma[c]->getValue();
    }
    if (!autoNegativeWhiteBalance(balanceHistograms, b, w, g, state.outputBlack, state.outputWhite, state.protectShadows && state.hasAuto, state.protectHighlights && state.hasAuto)) return false;
    const bool previous = updating;
    updating = true;
    for (int c = 0; c < 3; ++c) gamma[c]->setValue(g[c]);
    updating = previous;
    return true;
}

void NegativeLevels::autoWBPressed()
{
    if (!histogramReady || !getEnabled() || state.monochrome || batchMode) return;
    if (!applyAutomaticRGBBalance()) {
        pipetteStatus->set_text(M("TP_RGBLEVELS_AUTO_WB_INVALID"));
        pipetteStatus->show();
        return;
    }
    switchOffEditMode();
    resetGlobalOffsets();
    notifyChange(&autoWBEvent);
}

void NegativeLevels::applyAutoBrightness()
{
    if (!canAutoBrightness()) return;
    std::array<double, 3> b, w, g;
    for (int c = 0; c < 3; ++c) {
        b[c] = black[c]->getValue(); w[c] = white[c]->getValue(); g[c] = gamma[c]->getValue();
    }
    int brightness = 0;
    if (!estimateNegativeBrightness(balanceHistograms, b, w, g,
            state.outputBlack, state.outputWhite, state.monochrome, brightness, state.protectShadows && state.hasAuto, state.protectHighlights && state.hasAuto)) {
        pipetteStatus->set_text(M("TP_RGBLEVELS_AUTO_BRIGHTNESS_INVALID"));
        pipetteStatus->show();
        return;
    }
    pendingAuto = false;
    pipetteStatus->hide();
    // The existing callback updates Exposure; record that single change only.
    brightnessRequested(brightness);
    if (listener) listener->panelChanged(EvBrightness, Glib::ustring::format(brightness));
}

void NegativeLevels::applyAutoRGBBalance()
{
    if (!canAutoRGBBalance()) return;
    // The existing RGB Auto balances gamma, regardless of the visible group.
    // Show that group in both linked interfaces before applying the same action.
    setColorRange(1);
    autoWBPressed();
}

void NegativeLevels::autoPressed()
{
    if (!histogramReady || !getEnabled() || batchMode) return;
    ProcParams resolved;
    write(&resolved);
    const auto& options = App::get().options();
    const auto result = resolveNegativeAuto(resolved, balanceHistograms,
        (options.shadowThreshold + 1.) / 255., (options.highlightThreshold - 1.) / 255.);
    if (!result.valid) return;
    updating = true;
    state = resolved.negativeLevels;
    for (int c = 0; c < 3; ++c) {
        black[c]->setValue(state.black[c]);
        white[c]->setValue(state.white[c]);
        gamma[c]->setValue(state.gamma[c]);
    }
    const bool rgbFailed = result.rgbFailed;
    const bool adjustBrightness = result.brightnessAdjusted;
    const int brightness = resolved.toneCurve.brightness;
    frontierEnabled->set_active(state.frontierEnabled);
    frontierStrength->setValue(state.frontierStrength);
    syncAuto();
    resetGlobalOffsets();
    syncDefaults();
    updating = false;
    if (adjustBrightness && brightnessRequested) brightnessRequested(brightness);
    if (detailToolsRequested && (state.autoMicrocontrast || state.autoImpulseDenoise || state.autoDenoise || state.autoSharpening))
        detailToolsRequested({{state.autoMicrocontrast, state.autoImpulseDenoise, state.autoDenoise, state.autoSharpening}});
    Glib::ustring warning;
    if (rgbFailed) warning = M("TP_RGBLEVELS_AUTO_WB_INVALID");
    if (state.autoBrightness && !adjustBrightness) {
        if (!warning.empty()) warning += "\n";
        warning += M("TP_RGBLEVELS_AUTO_BRIGHTNESS_INVALID");
    }
    if (!warning.empty()) {
        pipetteStatus->set_text(warning);
        pipetteStatus->show();
    } else pipetteStatus->hide();
    notifyChange(pendingAuto ? &conversionEvent : &autoEvent);
}

void NegativeLevels::protectionChanged(bool highlights)
{
    if (updating || batchMode) return;
    if (highlights) state.protectHighlights = autoProtectHighlights->get_active();
    else state.protectShadows = autoProtectShadows->get_active();
    updating = true;
    protectAutoLevels->set_active(state.protectHighlights && state.protectShadows);
    protectAutoLevels->set_inconsistent(state.protectHighlights != state.protectShadows);
    updating = false;
    syncAutoSelection();
    rememberAutoSettings();
    notifyChange();
}

void NegativeLevels::syncAutoSelection()
{
    const int selected = state.protectHighlights + state.protectShadows + state.autoBrightness + state.autoRGBBalance + state.autoPositiveColor + state.autoFrontier
        + state.autoMicrocontrast + state.autoImpulseDenoise + state.autoDenoise + state.autoSharpening;
    const bool wasUpdating = updating;
    updating = true;
    const int total = 6 + autoDetailChecks.size();
    autoSelectAll->set_active(selected == total);
    autoSelectAll->set_inconsistent(selected > 0 && selected < total);
    autoSelectAll->set_tooltip_text(Glib::ustring::compose(M("TP_NEG_UI_AUTO_COUNT"), selected, total));
    updating = wasUpdating;
}

void NegativeLevels::rememberAutoSettings()
{
    auto& options = App::get().mut_options();
    if (!options.negativeLevelsKeepAutoSettings) return;
    options.negativeLevelsRememberedProtectHighlights = state.protectHighlights;
    options.negativeLevelsRememberedProtectShadows = state.protectShadows;
    options.negativeLevelsRememberedBrightness = autoBrightness->get_active();
    options.negativeLevelsRememberedRGBBalance = autoRGBBalance->get_active();
    options.negativeLevelsRememberedPositiveColor = autoPositiveColor->get_active();
    options.negativeLevelsRememberedFrontier = autoFrontier->get_active();
    options.negativeLevelsRememberedMicrocontrast = autoDetailChecks[0]->get_active();
    options.negativeLevelsRememberedImpulseDenoise = autoDetailChecks[1]->get_active();
    options.negativeLevelsRememberedDenoise = autoDetailChecks[2]->get_active();
    options.negativeLevelsRememberedSharpening = autoDetailChecks[3]->get_active();
}

void NegativeLevels::applyRememberedAutoSettings(ProcParams& params) const
{
    const auto& options = App::get().options();
    const auto& p = params.negativeLevels;
    const bool converted = p.enabled || p.hasAuto || p.hasRawWBReference || params.filmNegative.enabled;
    if (!batchMode && options.negativeLevelsKeepAutoSettings && !converted) {
        params.negativeLevels.protectHighlights = options.negativeLevelsRememberedProtectHighlights;
        params.negativeLevels.protectShadows = options.negativeLevelsRememberedProtectShadows;
        params.negativeLevels.autoBrightness = options.negativeLevelsRememberedBrightness;
        params.negativeLevels.autoRGBBalance = options.negativeLevelsRememberedRGBBalance;
        params.negativeLevels.autoPositiveColor = options.negativeLevelsRememberedPositiveColor;
        params.negativeLevels.autoFrontier = options.negativeLevelsRememberedFrontier;
        params.negativeLevels.autoMicrocontrast = options.negativeLevelsRememberedMicrocontrast;
        params.negativeLevels.autoImpulseDenoise = options.negativeLevelsRememberedImpulseDenoise;
        params.negativeLevels.autoDenoise = options.negativeLevelsRememberedDenoise;
        params.negativeLevels.autoSharpening = options.negativeLevelsRememberedSharpening;
    }
}

void NegativeLevels::resetLevelsPressed()
{
    if (!getEnabled() || batchMode) return;
    switchOffEditMode();
    updating = true;
    state.outputBlack.fill(0.);
    state.outputWhite.fill(1.);
    state.hasAuto = false;
    state.lastAutoBlack = {{0., 0., 0.}};
    state.lastAutoWhite = {{1., 1., 1.}};
    state.lastAutoGamma = {{1., 1., 1.}};
    for (int c = 0; c < 3; ++c) {
        black[c]->setValue(0.);
        white[c]->setValue(1.);
        gamma[c]->setValue(1.);
    }
    resetGlobalOffsets();
    syncDefaults();
    updating = false;
    syncAuto();
    notifyChange(&resetLevelsEvent);
}

void NegativeLevels::invertPressed()
{
    if (batchMode) {
        return;
    }
    if (conversionRequested) {
        conversionRequested(false, false);
    }
}

void NegativeLevels::setBatchMode(bool batch)
{
    ToolPanel::setBatchMode(batch);
    if (batch) switchOffEditMode();
    set_sensitive(!batch);
}

void NegativeLevels::syncDefaults()
{
    for (int c = 0; c < 3; ++c) {
        double b = state.hasAuto ? state.lastAutoBlack[c] : 0.;
        double w = state.hasAuto ? state.lastAutoWhite[c] : 1.;
        double g = state.hasAuto ? state.lastAutoGamma[c] : 1.;
        sanitizeNegativeLevels(b, w, g);
        black[c]->setResetDefault(b);
        white[c]->setResetDefault(w);
        gamma[c]->setResetDefault(g);
    }
}

void NegativeLevels::syncChannels()
{
    if (colorPending && getColorRange() != colorEditRange) {
        colorEditing = colorPending = false;
        if (listener) listener->panelChanged(colorBalanceEvent, M("TP_PRINTCOLOR_LABEL"));
    }
    for (int kind = 0; kind < 3; ++kind) {
        const bool visible = !state.monochrome && levelSelector->get_active_row_number() == kind;
        global[kind]->setSliderGradient(slidercolors::luminance(kind != 1));
        global[kind]->set_no_show_all(!visible);
        global[kind]->set_visible(visible);
    }
    const char* names[] = {"TP_RGBCURVES_RED", "TP_RGBCURVES_GREEN", "TP_RGBCURVES_BLUE"};
    for (int c = 0; c < 3; ++c) {
        const auto name = M(state.monochrome ? "TP_RGBLEVELS_MONO" : names[c]);
        const char* colors[] = {"red", "green", "blue"};
        auto guide = state.monochrome ? slidercolors::luminance() : slidercolors::channel(colors[c]);
        gamma[c]->setSliderGradient(guide);
        std::reverse(guide.begin(), guide.end());
        for (auto& stop : guide) stop.position = 1. - stop.position;
        black[c]->setSliderGradient(guide);
        white[c]->setSliderGradient(guide);
        black[c]->setLabel(name);
        white[c]->setLabel(name);
        gamma[c]->setLabel(name);
        const char* channelClasses[] = {"negative-levels-red", "negative-levels-green", "negative-levels-blue", "negative-levels-mono"};
        for (auto control : {black[c], white[c], gamma[c]}) {
            const auto style = control->get_style_context();
            style->add_class("negative-levels-channel");
            for (const auto channelClass : channelClasses) {
                style->remove_class(channelClass);
            }
            style->add_class(channelClasses[state.monochrome ? 3 : c]);
            const int selectedLevel = levelSelector->get_active_row_number();
            const bool selected = (selectedLevel == 0 && control == black[c])
                || (selectedLevel == 1 && control == gamma[c])
                || (selectedLevel == 2 && control == white[c]);
            const bool visible = selected && (!state.monochrome || c == 0);
            control->set_no_show_all(!visible);
            control->set_visible(visible);
        }
    }
    const bool selected = state.area != std::array<double, 4>{{0., 0., 1., 1.}};
    areaButton->set_tooltip_text(M("TP_RGBLEVELS_EDIT_AREA_TOOLTIP") + "\n"
        + M(state.areaFollowsBorder ? "TP_RGBLEVELS_AREA_LOCAL_BORDER"
            : selected ? "TP_RGBLEVELS_AREA_SELECTED" : "TP_RGBLEVELS_AREA_FULL"));
    border->set_sensitive(!selected || state.areaFollowsBorder || previewArea->get_active());
    colorControlsChanged.emit();
}

void NegativeLevels::resetBorderScale()
{
    borderScaleArea = state.area;
    borderScalePercent = border->getValue();
}

void NegativeLevels::areaToggled()
{
    if (changingEditMode || updating) return;
    action = Action::NONE;
    if (areaButton->get_active()) {
        changingEditMode = true;
        previewArea->set_active(false);
        activePipette = -1;
        for (auto button : pipetteButtons) button->set_active(false);
        changingEditMode = false;
        pipetteStatus->hide();
    }
    if ((areaButton->get_active() || previewArea->get_active()) && getEditProvider() && !batchMode) {
        if (!isCurrentSubscriber()) subscribe();
    } else if (isCurrentSubscriber()) unsubscribe();
    syncChannels();
    updateAreaGeometry();
}

void NegativeLevels::previewAreaToggled()
{
    if (changingEditMode || updating) return;
    action = Action::NONE;
    if (previewArea->get_active()) {
        changingEditMode = true;
        areaButton->set_active(false);
        activePipette = -1;
        for (auto button : pipetteButtons) button->set_active(false);
        changingEditMode = false;
        pipetteStatus->hide();
    }
    areaToggled();
}

void NegativeLevels::updateAreaGeometry(bool fromState)
{
    if (!getEditProvider()) return;
    int w, h;
    getEditProvider()->getImageSize(w, h);
    const bool editing = (areaButton->get_active() || previewArea->get_active()) && !batchMode;
    const bool manualSelection = !state.areaFollowsBorder
        && state.area != std::array<double, 4>{{0., 0., 1., 1.}};
    const bool visible = activePipette < 0 && isCurrentSubscriber()
        && editing && (previewArea->get_active() || manualSelection || action == Action::DRAGGING);
    imageHitArea.setXYWH(0, 0, w, h);
    imageHitArea.setHoverable(editing || activePipette >= 0);
    if (fromState && activePipette < 0) {
        const auto rect = negativeLevelsSampleRect(w, h, state.area, border->getValue(), state.areaFollowsBorder);
        areaOutline.setXYXY(rect[0], rect[1], rect[2], rect[3]);
    }
    areaOutline.setVisible(visible || activePipette >= 0);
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

CursorShape NegativeLevels::getCursor(int object, int, int) const
{
    if (activePipette >= 0) return CSSpotWB;
    if (!areaButton->get_active() && !previewArea->get_active()) return CSArrow;
    if (action == Action::DRAGGING && movingArea) return CSHandClosed;
    const bool selected = previewArea->get_active() || action == Action::DRAGGING
        || (!state.areaFollowsBorder && state.area != std::array<double, 4>{{0., 0., 1., 1.}});
    if (!selected) return CSCrosshair;
    static const CursorShape cursors[] = {CSResizeTopLeft, CSResizeHeight, CSResizeTopRight,
        CSResizeWidth, CSResizeBottomRight, CSResizeHeight, CSResizeBottomLeft, CSResizeWidth};
    if (object >= 2 && object <= 9) return cursors[object - 2];
    return object == 1 ? CSHandOpen : CSCrosshair;
}

void NegativeLevels::switchOffEditMode()
{
    action = Action::NONE;
    changingEditMode = true;
    activePipette = -1;
    areaButton->set_active(false);
    previewArea->set_active(false);
    resizeHandle = -1;
    movingArea = false;
    for (auto button : pipetteButtons) button->set_active(false);
    changingEditMode = false;
    pipetteStatus->hide();
    if (isCurrentSubscriber()) unsubscribe();
    updateAreaGeometry();
}

void NegativeLevels::pipetteToggled(int index)
{
    if (changingEditMode) return;
    if (!pipetteButtons[index]->get_active()) {
        if (activePipette == index) switchOffEditMode();
        return;
    }
    if (!getEditProvider() || !getEnabled() || state.monochrome || batchMode) {
        switchOffEditMode();
        return;
    }
    changingEditMode = true;
    areaButton->set_active(false);
    previewArea->set_active(false);
    for (auto& handle : areaHandles) handle.setActive(false);
    areaHitArea.setHoverable(false);
    for (int i = 0; i < 3; ++i) if (i != index) pipetteButtons[i]->set_active(false);
    activePipette = index;
    areaOutline.shadeOutside = false;
    changingEditMode = false;
    action = Action::NONE;
    pendingAuto = false;
    levelSelector->set_active(index);
    if (!isCurrentSubscriber()) subscribe();
    int w, h;
    getEditProvider()->getImageSize(w, h);
    imageHitArea.setXYWH(0, 0, w, h);
    imageHitArea.setHoverable(true);
    areaOutline.setVisible(true);
    mouseOver(0);
    pipetteStatus->set_text(M("TP_RGBLEVELS_PICK_HINT"));
    pipetteStatus->show();
}

bool NegativeLevels::mouseOver(int)
{
    if (!getEditProvider()) return false;
    if (activePipette < 0) {
        if (action != Action::DRAGGING) updateAreaGeometry();
        for (int i = 0; i < 8; ++i) areaHandles[i].state = getEditProvider()->getObject() == i + 2 ? Geometry::PRELIGHT : Geometry::NORMAL;
        return areaButton->get_active() || previewArea->get_active();
    }
    const auto point = getEditProvider()->posImage;
    areaOutline.setXYWH(point.x - 4, point.y - 4, 9, 9);
    return true;
}

void NegativeLevels::neutralizeSpot()
{
    if (activePipette < 0 || !getEnabled() || state.monochrome || batchMode || !getEditProvider()) return;
    std::array<double, 3> positive, b, w, g;
    for (int c = 0; c < 3; ++c) {
        b[c] = black[c]->getValue(); w[c] = white[c]->getValue(); g[c] = gamma[c]->getValue();
    }
    if (!sampleRequested || !sampleRequested(getEditProvider()->posImage, positive)
        || !neutralizeNegativeLevels(positive, static_cast<NegativeLevelPoint>(activePipette), b, w, g, state.outputBlack, state.outputWhite, state.protectShadows && state.hasAuto, state.protectHighlights && state.hasAuto)) {
        pipetteStatus->set_text(M("TP_RGBLEVELS_PICK_INVALID"));
        pipetteStatus->show();
        return;
    }
    const int selected = activePipette;
    updating = true;
    for (int c = 0; c < 3; ++c) {
        if (selected == 0) black[c]->setValue(b[c]);
        else if (selected == 1) gamma[c]->setValue(g[c]);
        else white[c]->setValue(w[c]);
    }
    updating = false;
    resetGlobalOffsets();
    switchOffEditMode();
    notifyChange(&pipetteEvents[selected]);
}

bool NegativeLevels::button1Pressed(int)
{
    if (activePipette >= 0) {
        action = Action::NONE;
        neutralizeSpot();
        return true;
    }
    if ((!areaButton->get_active() && !previewArea->get_active()) || !getEditProvider() || batchMode) return false;
    dragStart = getEditProvider()->posImage;
    updateAreaGeometry();
    const int object = getEditProvider()->getObject();
    resizeHandle = object >= 2 && object <= 9 && areaHandles[object - 2].isHoverable() ? object - 2 : -1;
    movingArea = object == 1 && areaHitArea.isHoverable();
    dragArea = {{double(areaOutline.topLeft.x), double(areaOutline.topLeft.y),
                 double(areaOutline.bottomRight.x), double(areaOutline.bottomRight.y)}};
    if (resizeHandle < 0 && !movingArea) areaOutline.setXYXY(dragStart, dragStart);
    action = Action::DRAGGING;
    return true;
}

bool NegativeLevels::drag1(int modifiers)
{
    if ((!areaButton->get_active() && !previewArea->get_active()) || !getEditProvider() || action != Action::DRAGGING) return false;
    int w, h;
    getEditProvider()->getImageSize(w, h);
    const auto delta = getEditProvider()->deltaImage;
    const auto end = dragStart + delta;
    const bool centered = modifiers & GDK_MOD1_MASK;
    std::array<double, 4> rect;
    if (movingArea) {
        rect = moveNegativeArea(dragArea, delta.x, delta.y, w, h);
    } else if (resizeHandle >= 0) {
        rect = resizeNegativeArea(dragArea, resizeHandle, delta.x, delta.y, w, h, centered);
    } else if (centered) {
        const int x = std::max(0, std::min(w, dragStart.x)), y = std::max(0, std::min(h, dragStart.y));
        const int rx = std::min(std::abs(delta.x), std::min(x, w - x));
        const int ry = std::min(std::abs(delta.y), std::min(y, h - y));
        rect = {{double(x - rx), double(y - ry), double(x + rx), double(y + ry)}};
    } else {
        rect = {{double(std::max(0, std::min(w, std::min(dragStart.x, end.x)))),
                 double(std::max(0, std::min(h, std::min(dragStart.y, end.y)))),
                 double(std::max(0, std::min(w, std::max(dragStart.x, end.x)))),
                 double(std::max(0, std::min(h, std::max(dragStart.y, end.y))))}};
    }
    areaOutline.setXYXY(std::round(rect[0]), std::round(rect[1]), std::round(rect[2]), std::round(rect[3]));
    updateAreaGeometry(false);
    return true;
}

bool NegativeLevels::button1Released()
{
    if ((!areaButton->get_active() && !previewArea->get_active()) || !getEditProvider() || action != Action::DRAGGING) return false;
    action = Action::NONE;
    const bool editingExisting = movingArea || resizeHandle >= 0;
    resizeHandle = -1;
    movingArea = false;
    int w, h;
    getEditProvider()->getImageSize(w, h);
    const std::array<double, 4> rectangle{{double(areaOutline.topLeft.x), double(areaOutline.topLeft.y),
        double(areaOutline.bottomRight.x), double(areaOutline.bottomRight.y)}};
    if ((!editingExisting || rectangle != dragArea) && w > 0 && h > 0 && areaOutline.bottomRight.x > areaOutline.topLeft.x
        && areaOutline.bottomRight.y > areaOutline.topLeft.y) {
        const auto previous = state.area;
        const bool previousFollowsBorder = state.areaFollowsBorder;
        state.area = negativeLevelsArea({{double(areaOutline.topLeft.x) / w, double(areaOutline.topLeft.y) / h,
                     double(areaOutline.bottomRight.x) / w, double(areaOutline.bottomRight.y) / h}});
        state.areaFollowsBorder = previewArea->get_active();
        resetBorderScale();
        histogramReady = false;
        syncChannels();
        syncAuto();
        if (state.area != previous || state.areaFollowsBorder != previousFollowsBorder) notifyChange(&areaEvent);
    }
    updateAreaGeometry();
    return true;
}

void NegativeLevels::updateLevelsHistogram(const LUTu* histogram, const NegativeLevelsParams& sampling)
{
    std::array<double, 3> b, w;
    bool ready = true;
    for (int c = 0; c < 3; ++c) {
        const bool valid = negativeLevelBounds(histogram[c], histogram[c].getSize(), b[c], w[c]);
        ready = ready && valid;
    }
    std::array<std::vector<unsigned>, 3> histograms;
    for (int c = 0; c < 3; ++c) {
        histograms[c].resize(histogram[c].getSize());
        for (unsigned i = 0; i < histogram[c].getSize(); ++i) histograms[c][i] = histogram[c][i];
    }
    const unsigned generation = readGeneration.load();
    idle.add([this, b, w, ready, sampling, generation, histograms]() -> bool {
        GThreadLock lock;
        if (generation != readGeneration.load() || std::abs(negativeLevelsBorder(sampling.border) - border->getValue()) > 0.00001
            || negativeLevelsArea(sampling.area) != state.area || sampling.areaFollowsBorder != state.areaFollowsBorder
            || sampling.monochrome != state.monochrome
            || sampling.autoRequest != state.autoRequest || sampling.enabled != getEnabled()) {
            return false;
        }
        if (state.rawWBReferencePending && sampling.hasRawWBReference && !sampling.rawWBReferencePending) {
            state.rawWBReference = sampling.rawWBReference;
            state.hasRawWBReference = true;
            state.rawWBReferencePending = false;
            state.rawWBOffsets = sampling.rawWBOffsets;
        }
        balanceHistograms = histograms;
        auto positiveHistogram = histograms;
        for (auto& channel : positiveHistogram) std::reverse(channel.begin(), channel.end());
        levelsEditor->setHistograms(positiveHistogram);
        autoBlack = b;
        autoWhite = w;
        histogramReady = ready;
        syncAuto();
        if (pendingAuto && ready) autoPressed();
        return false;
    });
}

void NegativeLevels::syncLevelsEditor()
{
    const bool previous = updating;
    updating = true;
    const int selected = histogramChannel->get_active_row_number() - 1;
    const int c = state.monochrome ? 0 : std::max(0, selected);
    levelsEditor->setValues({{black[c]->getValue(), gamma[c]->getValue(), white[c]->getValue(),
        state.outputBlack[c], state.outputWhite[c]}}, state.monochrome ? 0 : selected, state.monochrome);
    levelsEditor->set_sensitive(getEnabled() && !batchMode);
    histogramChannel->set_sensitive(!state.monochrome && !batchMode);
    outputLow->setValue(state.outputBlack[c]); outputHigh->setValue(state.outputWhite[c]);
    updating = previous;
    colorControlsChanged.emit();
}

int NegativeLevels::getColorRange() const
{
    return std::max(0, std::min(2, levelSelector->get_active_row_number()));
}

void NegativeLevels::setColorRange(int range)
{
    levelSelector->set_active(std::max(0, std::min(2, range)));
}

std::array<int, 2> NegativeLevels::getColorPosition()
{
    const int range = getColorRange();
    NegativeColorBalance::Channels b, g, w;
    for (int c = 0; c < 3; ++c) {
        b[c] = black[c]->getValue(); g[c] = gamma[c]->getValue(); w[c] = white[c]->getValue();
    }
    const auto frame = NegativeColorBalance::frame(range, b, g, w, colorScales[range]);
    colorScales[range] = frame.scale;
    return {{int(std::lround(100. * frame.vertical)), int(std::lround(100. * frame.horizontal))}};
}

void NegativeLevels::setColorPosition(int vertical, int horizontal, bool commit)
{
    if (!canEditColor() || updating) return;
    const int range = getColorRange();
    if (!colorEditing || colorEditRange != range) {
        NegativeColorBalance::Channels b, g, w;
        for (int c = 0; c < 3; ++c) {
            b[c] = black[c]->getValue(); g[c] = gamma[c]->getValue(); w[c] = white[c]->getValue();
        }
        colorEditFrame = NegativeColorBalance::frame(range, b, g, w, colorScales[range]);
        colorScales[range] = colorEditFrame.scale;
        colorEditing = true;
        colorEditRange = range;
    }
    const auto values = NegativeColorBalance::apply(colorEditFrame,
        std::max(-100, std::min(100, horizontal)) / 100., std::max(-100, std::min(100, vertical)) / 100.);
    auto controls = range == 0 ? black : range == 1 ? gamma : white;
    bool changed = false;
    updating = true;
    for (int c = 0; c < 3; ++c) {
        const double before = controls[c]->getValue();
        controls[c]->setValue(range == 1 ? std::exp2(values[c]) : -values[c]);
        controls[c]->setEditedState(Edited);
        changed = changed || controls[c]->getValue() != before;
    }
    updating = false;
    colorEditing = !commit;
    if (!changed && (!commit || !colorPending)) {
        colorControlsChanged.emit();
        return;
    }
    colorPending = !commit;
    pendingAuto = false;
    edited = true;
    resetGlobalOffsets();
    syncLevelsEditor();
    if (listener) listener->panelChanged(colorBalanceEvent, commit ? M("TP_PRINTCOLOR_LABEL") : Glib::ustring());
}

void NegativeLevels::resetColorRange()
{
    if (!canEditColor() || updating) return;
    const int range = getColorRange();
    if (range == 1) {
        setColorPosition(0, 0, true);
        return;
    }
    colorEditing = colorPending = false;
    bool changed = false;
    updating = true;
    for (int c = 0; c < 3; ++c) {
        double b = state.hasAuto ? state.lastAutoBlack[c] : 0.;
        double w = state.hasAuto ? state.lastAutoWhite[c] : 1.;
        double g = 1.;
        sanitizeNegativeLevels(b, w, g);
        auto control = range == 0 ? black[c] : white[c];
        const double before = control->getValue();
        // Keep the other group intact, including deliberately edited endpoints.
        const double target = range == 0 ? std::min(b, white[c]->getValue() - .0001)
            : std::max(w, black[c]->getValue() + .0001);
        control->setValue(target);
        control->setEditedState(Edited);
        changed = changed || control->getValue() != before;
    }
    updating = false;
    colorScales[range] = NegativeColorBalance::nominalScale(range);
    resetGlobalOffsets();
    if (changed) notifyChange(&colorBalanceEvent);
    else colorControlsChanged.emit();
}

void NegativeLevels::editorChanged(int handle, double value)
{
    if (updating || batchMode || !getEnabled()) return;
    const int selected = state.monochrome ? 0 : histogramChannel->get_active_row_number() - 1;
    const int reference = std::max(0, selected);
    auto controls = handle == 0 ? black : handle == 1 ? gamma : white;
    const double original = handle < 3 ? controls[reference]->getValue()
        : handle == 3 ? state.outputBlack[reference] : state.outputWhite[reference];
    double delta = value - original;
    const int first = selected < 0 ? 0 : selected, last = selected < 0 ? 3 : selected + 1;
    for (int c = first; c < last; ++c) {
        const double current = handle < 3 ? controls[c]->getValue() : handle == 3 ? state.outputBlack[c] : state.outputWhite[c];
        const double low = handle == 0 || handle == 3 ? 0. : handle == 1 ? 0.1 : handle == 2 ? black[c]->getValue() + 0.0001 : state.outputBlack[c] + 0.0001;
        const double high = handle == 0 ? white[c]->getValue() - 0.0001 : handle == 1 ? 10. : handle == 3 ? state.outputWhite[c] - 0.0001 : 1.;
        delta = std::max(low - current, std::min(high - current, delta));
    }
    updating = true;
    bool modified = false;
    for (int c = first; c < last; ++c) {
        if (handle < 3) {
            const double before = controls[c]->getValue();
            controls[c]->setValue(before + delta);
            modified = modified || before != controls[c]->getValue();
        } else {
            auto& v = handle == 3 ? state.outputBlack[c] : state.outputWhite[c];
            const double before = v;
            v = std::round((v + delta) * 10000.) / 10000.;
            modified = modified || before != v;
        }
    }
    updating = false;
    resetGlobalOffsets();
    syncLevelsEditor();
    if (modified) notifyChange();
}

void NegativeLevels::resetEditorHandle(int handle)
{
    if (updating || batchMode || !getEnabled() || handle < 0 || handle > 4) return;
    const int selected = state.monochrome ? 0 : histogramChannel->get_active_row_number() - 1;
    const int first = std::max(0, selected), last = selected < 0 ? 3 : selected + 1;
    updating = true;
    for (int c = first; c < last; ++c) {
        double b = state.hasAuto ? state.lastAutoBlack[c] : 0.;
        double w = state.hasAuto ? state.lastAutoWhite[c] : 1.;
        double g = state.hasAuto ? state.lastAutoGamma[c] : 1.;
        sanitizeNegativeLevels(b, w, g);
        if (handle == 0) {
            black[c]->setValue(b);
            if (white[c]->getValue() < b + 0.0001) white[c]->setValue(b + 0.0001);
        } else if (handle == 1) {
            gamma[c]->setValue(g);
        } else if (handle == 2) {
            white[c]->setValue(w);
            if (black[c]->getValue() > w - 0.0001) black[c]->setValue(w - 0.0001);
        } else if (handle == 3) {
            state.outputBlack[c] = 0.;
        } else {
            state.outputWhite[c] = 1.;
        }
    }
    updating = false;
    resetGlobalOffsets();
    notifyChange();
}

void NegativeLevels::prepareFrontierForConversion(ProcParams& converted, const ProcParams& current) const
{
    const auto& p = current.negativeLevels;
    const bool fresh = !p.enabled && !p.hasAuto && !p.hasRawWBReference && !current.filmNegative.enabled;
    converted.negativeLevels.frontierAutoPending = !batchMode && (fresh || p.frontierAutoPending);
}

void NegativeLevels::prepareDetailToolsForConversion(ProcParams& converted, const ProcParams& current) const
{
    if (!batchMode) prepareNegativeDetailTools(converted, current);
}

/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <array>
#include <atomic>
#include <functional>
#include <vector>
#include "editcallbacks.h"
#include "editwidgets.h"
#include "negativeareaoverlay.h"
#include "negativecolorbalance.h"
#include "rtengine/procparams.h"
#include "guiutils.h"
#include "toolpanel.h"
#include "widgets/basic/adjuster.h"
#include "widgets/basic/negativelevelseditor.h"

class NegativeLevels final : public ToolParamBlock, public FoldableToolPanel, public AdjusterListener, public EditSubscriber
{
    rtengine::procparams::NegativeLevelsParams state;
    bool pendingAuto = false;
    std::atomic<unsigned> readGeneration{0};
    Gtk::ToggleButton* areaButton;
    Gtk::ToggleButton* previewArea;
    std::array<Circle, 8> areaHandles;
    int resizeHandle = -1;
    bool movingArea = false;
    std::array<double, 4> dragArea;
    std::array<double, 4> borderScaleArea;
    double borderScalePercent = 0.;
    void resetBorderScale();
    void updateAreaGeometry(bool fromState = true);
    void previewAreaToggled();
    Gtk::ToggleButton* pipetteButtons[3];
    Gtk::Label* pipetteStatus;
    int activePipette = -1;
    bool changingEditMode = false;
    void pipetteToggled(int index);
    void neutralizeSpot();
    rtengine::ProcEvent pipetteEvents[3];
    NegativeAreaOverlay areaOutline;
    EditRectangle imageHitArea;
    EditRectangle areaHitArea;
    rtengine::Coord dragStart;
    void areaToggled();
    void syncChannels();
    void syncDefaults();
    Adjuster* border;
    Gtk::CheckButton* lockBorder;
    Adjuster* black[3];
    Adjuster* white[3];
    Adjuster* gamma[3];
    Adjuster* global[3];
    std::array<double, 3> globalOffset{{0., 0., 0.}};
    rtengine::ProcEvent globalEvents[3];
    void resetGlobalOffsets();
    Gtk::CheckButton* protectAutoLevels;
    Gtk::Button* autoButton;
    Gtk::Button* resetLevelsButton;
    Gtk::Button* autoWBButton;
    Gtk::CheckButton* autoSelectAll;
    Gtk::CheckButton* autoProtectHighlights;
    Gtk::CheckButton* autoProtectShadows;
    void protectionChanged(bool highlights);
    Gtk::CheckButton* autoBrightness;
    Gtk::CheckButton* autoRGBBalance;
    Gtk::CheckButton* keepAutoSettings;
    Gtk::CheckButton* autoFrontier;
    Gtk::CheckButton* autoPositiveColor;
    std::array<Gtk::CheckButton*, 4> autoDetailChecks;
    rtengine::ProcEvent autoDetailEvent;
    Gtk::CheckButton* frontierEnabled;
    MyComboBoxText* scannerLook;
    Adjuster* frontierStrength;
    rtengine::ProcEvent frontierEvent;
    void rememberAutoSettings();
    void syncAutoSelection();
    bool applyAutomaticRGBBalance();
    rtengine::ProcEvent autoWBEvent;
    rtengine::ProcEvent resetLevelsEvent;
    std::array<std::vector<unsigned>, 3> balanceHistograms;
    void autoWBPressed();
    void resetLevelsPressed();
    Gtk::Entry* rawWBOffsets[3];
    Gtk::Button* rawWBButtons[2][3];
    Gtk::Button* rawWBPairReset[3];
    Gtk::Button* rawWBReset;
    Gtk::Box* rawColorControls;
    Gtk::CheckButton* rawColorEnabled;
    Gtk::CheckButton* preserveRange;
    Adjuster* rawColorNeutral;
    Adjuster* rawColorCompression;
    Gtk::CheckButton* rawColorSkinEnabled;
    Adjuster* rawColorSkinStrength;
    rtengine::ProcEvent rawColorEvent;
    bool rawColorEdited = false;
    void rawColorChanged();
    void syncRawWB();
    void commitRawWBOffset(int axis);
    MyComboBoxText* levelSelector;
    MyComboBoxText* histogramChannel;
    NegativeLevelsEditor* levelsEditor;
    Adjuster* outputLow;
    Adjuster* outputHigh;
    void syncLevelsEditor();
    void editorChanged(int handle, double value);
    void resetEditorHandle(int handle);
    IdleRegister idle;
    rtengine::ProcEvent changedEvent;
    rtengine::ProcEvent conversionEvent;
    rtengine::ProcEvent autoEvent;
    rtengine::ProcEvent areaEvent;
    rtengine::ProcEvent borderEvent;
    rtengine::ProcEvent controlEvents[3][3];
    bool updating = false;
    std::array<double, 3> colorScales{{.025, .25, .025}};
    NegativeColorBalance::Frame colorEditFrame;
    bool colorEditing = false, colorPending = false;
    int colorEditRange = 1;
    rtengine::ProcEvent colorBalanceEvent;
    bool histogramReady = false;
    bool edited = true;
    std::array<double, 3> autoBlack{{0., 0., 0.}};
    std::array<double, 3> autoWhite{{1., 1., 1.}};
    void notifyChange(const rtengine::ProcEvent* event = nullptr);
    void autoPressed();
    void invertPressed();
    void syncAuto();

public:
    sigc::signal<void> colorControlsChanged;
    int getColorRange() const;
    void setColorRange(int range);
    std::array<int, 2> getColorPosition();
    void setColorPosition(int vertical, int horizontal, bool commit);
    void resetColorRange();
    bool canAutoBrightness() { return getEnabled() && histogramReady && !batchMode && bool(brightnessRequested); }
    bool canAutoRGBBalance() { return canEditColor() && histogramReady; }
    void applyAutoBrightness();
    void applyAutoRGBBalance();
    bool canEditColor() { return getEnabled() && !state.monochrome && !batchMode; }
    unsigned getColorGeneration() const { return readGeneration.load(); }
    static const Glib::ustring TOOL_NAME;
    NegativeLevels();
    ~NegativeLevels() override;
    void read(const rtengine::procparams::ProcParams* pp, const ParamsEdited* pedited = nullptr) override;
    void write(rtengine::procparams::ProcParams* pp, ParamsEdited* pedited = nullptr) override;
    void setBatchMode(bool batch) override;
    void enabledChanged() override;
    void adjusterChanged(Adjuster* adjuster, double value) override;
    std::function<void(bool, bool)> conversionRequested;
    std::function<void(std::array<int, 3>, bool)> rawWBOffsetsRequested;
    std::function<void()> resetPhotoRequested;
    std::function<bool(rtengine::Coord, std::array<double, 3>&)> sampleRequested;
    std::function<void()> overlayRedraw;
    std::function<void(int)> brightnessRequested;
    std::function<void(std::array<bool, 4>)> detailToolsRequested;
    void applyLockedBorder(rtengine::procparams::ProcParams& params) const;
    void applyRememberedAutoSettings(rtengine::procparams::ProcParams& params) const;
    void prepareFrontierForConversion(rtengine::procparams::ProcParams& converted,
                                     const rtengine::procparams::ProcParams& current) const;
    void prepareDetailToolsForConversion(rtengine::procparams::ProcParams& converted,
                                        const rtengine::procparams::ProcParams& current) const;
    void requestAuto() { pendingAuto = true; }
    void cancelAuto() { pendingAuto = false; }
    rtengine::ProcEvent getConversionEvent() const { return conversionEvent; }
    void setEditProvider(EditDataProvider* provider) override { EditSubscriber::setEditProvider(provider); }
    CursorShape getCursor(int object, int, int) const override;
    bool mouseOver(int) override;
    bool button3Pressed(int) override { switchOffEditMode(); return true; }
    bool button1Pressed(int) override;
    bool drag1(int) override;
    bool button1Released() override;
    void switchOffEditMode() override;
    void updateLevelsHistogram(const LUTu* histogram, const rtengine::procparams::NegativeLevelsParams& sampling);
};

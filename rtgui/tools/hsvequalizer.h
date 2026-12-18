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
#pragma once

#include <gtkmm.h>
#include <array>
#include <memory>

#include "editcallbacks.h"
#include "colorprovider.h"
#include "curvelistener.h"
#include "guiutils.h"
#include "toolpanel.h"
#include "widgets/basic/adjuster.h"

class CurveEditor;
class CurveEditorGroup;
class FlatCurveEditor;
namespace rtengine { class FlatCurve; }
namespace rtengine { class ColorMixerSpace; }

class HSVEqualizer final :
    public ToolParamBlock,
    public FoldableToolPanel,
    public CurveListener,
    public ColorProvider,
    public AdjusterListener,
    public EditSubscriber
{

protected:

    CurveEditorGroup*  curveEditorG;
    FlatCurveEditor*   hshape;
    FlatCurveEditor*   sshape;
    FlatCurveEditor*   vshape;

public:
    static const Glib::ustring TOOL_NAME;

    HSVEqualizer ();
    ~HSVEqualizer () override;

    void read            (const rtengine::procparams::ProcParams* pp, const ParamsEdited* pedited = nullptr) override;
    void write           (rtengine::procparams::ProcParams* pp, ParamsEdited* pedited = nullptr) override;
    void curveChanged    (CurveEditor* ce) override;
    //void setDefaults     (const rtengine::procparams::ProcParams* defParams, const ParamsEdited* pedited=NULL);
    void setBatchMode    (bool batchMode) override;
    void setEditProvider (EditDataProvider *provider) override;
    void autoOpenCurve   () override;
    void colorForValue (double valX, double valY, enum ColorCaller::ElemType elemType, int callerId, ColorCaller* caller) override;

    void enabledChanged() override;
    void adjusterChanged(Adjuster* adjuster, double value) override;
    void switchOffEditMode() override;
    bool wantsPlainPipetteDrag() const override { return true; }
    CursorShape getCursor(int, int, int) const override;
    bool mouseOver(int) override;
    bool button1Pressed(int) override;
    bool drag1(int) override;
    bool button1Released() override;

private:
    void pipetteToggled(int channel);
    bool sampleMixerHue(double& hue) const;
    void notifyPipetteChange();
    Gtk::ToggleButton* mixerPipettes[3];
    Gtk::Label* pipetteStatus;
    int activePipette = -1;
    bool changingPipette = false;
    bool dragValid = false;
    bool pendingPipetteChange = false;
    int previousDragY = 0;
    double dragAmount = 0.;
    std::array<double, 8> dragValues{};
    std::array<double, 8> dragWeights{};
    std::unique_ptr<rtengine::FlatCurve> sampledHueCurve;
    std::unique_ptr<rtengine::ColorMixerSpace> mixerSpace;
    bool colorManaged = true;
    bool sampledColorManaged = true;
    DelayedCall<> pipetteNotify;
    void syncMixer();
    void showMixerColor();
    void resetMixer();
    MyComboBoxText* mixerColor;
    Adjuster* mixerAdjusters[3];
    Gtk::Label* mixerStatus;
    Gtk::Button* mixerReset;
    Gtk::Expander* advancedCurves;
    double mixerValues[3][8] = {};
    bool mixerCompatible[3] = {true, true, true};
    rtengine::ProcEvent mixerEvent;
};

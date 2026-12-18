/*
 *  This file is part of RawTherapee.
 *
 *  Copyright (c) 2019 Jean-Christophe FRISCH <natureh.510@gmail.com>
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
 *  along with RawTherapee.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "editcallbacks.h"
#include "editcoordsys.h"
#include "spot.h"
#include "rtimage.h"
#include <iomanip>
#include "rtengine/rt_math.h"
#include "guiutils.h"
#include "eventmapper.h"
#include "rtengine/refreshmap.h"

using namespace rtengine;
using namespace rtengine::procparams;

namespace
{

bool brushScrollModifier(int modifiers)
{
#ifdef __APPLE__
    return modifiers & (GDK_META_MASK | GDK_MOD2_MASK);
#else
    return modifiers & GDK_CONTROL_MASK;
#endif
}

bool showBrushWithModifiers(int modifiers)
{
    return !(modifiers & GDK_MOD1_MASK)
        && (!(modifiers & (GDK_SHIFT_MASK | GDK_CONTROL_MASK)) || brushScrollModifier(modifiers));
}

enum GeometryIndex {
    MO_TARGET_DISK,
    MO_STROKE_LINE,
    MO_SOURCE_DISC,
    MO_TARGET_CIRCLE,
    MO_SOURCE_CIRCLE,
    MO_TARGET_FEATHER_CIRCLE,
    MO_SOURCE_FEATHER_CIRCLE,
    MO_OBJECT_COUNT,

    VISIBLE_SOURCE_ICON = 0,
    VISIBLE_SOURCE_FEATHER_CIRCLE,
    VISIBLE_LINK,
    VISIBLE_SOURCE_CIRCLE,
    VISIBLE_TARGET_FEATHER_CIRCLE,
    VISIBLE_TARGET_CIRCLE,
    VISIBLE_STROKE_LINE,
    VISIBLE_STROKE_MASK,
    VISIBLE_SOURCE_STROKE_LINE,
    VISIBLE_BRUSH_PREVIEW,
    VISIBLE_FEATHER_PREVIEW,
    VISIBLE_OBJECT_COUNT
};

}

const Glib::ustring Spot::TOOL_NAME = "spot";

void Spot::StrokeMask::drawInnerGeometry(Cairo::RefPtr<Cairo::Context>& cr,
                                         ObjectMOBuffer*, EditCoordSystem& coords)
{
    if (!(flags & F_VISIBLE) || points.empty()) {
        return;
    }
    const double screenRadius = coords.scaleValueToCanvas(radius);
    cr->save();
    cr->set_source_rgba(1., 0., 0., .4);
    cr->set_line_width(2. * screenRadius);
    cr->set_line_cap(Cairo::LINE_CAP_ROUND);
    cr->set_line_join(Cairo::LINE_JOIN_ROUND);
    cr->set_dash(std::vector<double>(), 0.);
    cr->begin_new_path();
    int x, y;
    coords.imageCoordToScreen(points.front().x, points.front().y, x, y);
    if (points.size() == 1) {
        cr->arc(x + .5, y + .5, screenRadius, 0., 2. * M_PI);
        cr->fill();
    } else {
        cr->move_to(x + .5, y + .5);
        for (size_t i = 1; i < points.size(); ++i) {
            coords.imageCoordToScreen(points[i].x, points[i].y, x, y);
            cr->line_to(x + .5, y + .5);
        }
        // A single stroke keeps overlapping sections uniformly translucent.
        cr->stroke();
    }
    cr->restore();
}

Spot::Spot() :
    FoldableToolPanel(this, TOOL_NAME, M("TP_SPOT_LABEL"), true, true),
    EditSubscriber(ET_OBJECTS),
    draggedSide(DraggedSide::NONE),
    lastObject(-1),
    activeSpot(-1),
    sourceIcon("spot-normal", "spot-active", "spot-prelight", "", "", Geometry::DP_CENTERCENTER),
    editedCheckBox(nullptr)
{
    countLabel = Gtk::manage (new Gtk::Label (Glib::ustring::compose (M("TP_SPOT_COUNTLABEL"), 0)));

    edit = Gtk::manage (new Gtk::ToggleButton());
    edit->set_label(M("TP_SPOT_HEAL"));
    edit->set_image(*Gtk::manage(new RTImage("edit-point", Gtk::ICON_SIZE_BUTTON)));
    edit->set_always_show_image(true);
    editConn = edit->signal_toggled().connect ( sigc::mem_fun (*this, &Spot::editToggled) );
    edit->set_tooltip_text(M("TP_SPOT_HEAL_HINT"));

    reset = Gtk::manage (new Gtk::Button ());
    reset->add (*Gtk::manage (new RTImage ("trash-small")));
    reset->set_tooltip_text(M("TP_SPOT_CLEAR_ALL"));
    reset->set_relief (Gtk::RELIEF_NONE);
    reset->set_border_width (0);
    reset->signal_clicked().connect ( sigc::mem_fun (*this, &Spot::resetPressed) );

    spotSize = Gtk::manage(new Adjuster(M("TP_SPOT_BRUSH_SIZE"), SpotParams::minRadius, SpotParams::maxRadius, 1, 25));

    spotSize->setAdjusterListener(this);
    brushFeather = Gtk::manage(new Adjuster(M("TP_SPOT_HEAL_FEATHER"), 0, 1, .01, 1));
    brushFeather->setAdjusterListener(this);
    spotSize->set_tooltip_text(M("TP_SPOT_SIZE_HINT"));
    brushFeather->set_tooltip_text(M("TP_SPOT_FEATHER_HINT"));
    automaticSource = Gtk::manage(new Gtk::CheckButton(M("TP_SPOT_HEAL_AUTO_SOURCE")));
    automaticSource->set_active(true);
    automaticSource->set_tooltip_text(M("TP_SPOT_HEAL_AUTO_HINT"));
    automaticSource->signal_toggled().connect([this]() { finishStroke(); });
    brushControls = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_VERTICAL, RTScalable::scalePixelSize(8)));
    brushControls->pack_start(*edit, Gtk::PACK_SHRINK);
    brushControls->pack_start(*spotSize, Gtk::PACK_SHRINK);
    brushControls->pack_start(*brushFeather, Gtk::PACK_SHRINK);
    brushControls->pack_start(*automaticSource, Gtk::PACK_SHRINK);
    brushControls->pack_start(*Gtk::manage(new Gtk::Separator(Gtk::ORIENTATION_HORIZONTAL)), Gtk::PACK_SHRINK);
    pack_start(*brushControls, Gtk::PACK_SHRINK);

    labelBox = Gtk::manage (new Gtk::Box());
    labelBox->set_spacing (RTScalable::scalePixelSize(6));
    countLabel->set_xalign(0.);
    labelBox->pack_start (*countLabel, false, false, 0);
    labelBox->pack_end (*reset, false, false, 0);
    pack_start (*labelBox, Gtk::PACK_SHRINK);

    sourceIcon.datum = Geometry::IMAGE;
    sourceIcon.setActive (false);
    sourceIcon.state = Geometry::ACTIVE;
    sourceCircle.datum = Geometry::IMAGE;
    sourceCircle.setActive (false);
    sourceCircle.radiusInImageSpace = true;
    sourceCircle.setDashed(true);
    sourceMODisc.datum = Geometry::IMAGE;
    sourceMODisc.setActive (false);
    sourceMODisc.radiusInImageSpace = true;
    sourceMODisc.filled = true;
    sourceMODisc.innerLineWidth = 0.;
    targetCircle.datum = Geometry::IMAGE;
    targetCircle.setActive (false);
    targetCircle.radiusInImageSpace = true;
    targetMODisc.datum = Geometry::IMAGE;
    targetMODisc.setActive (false);
    targetMODisc.radiusInImageSpace = true;
    targetMODisc.filled = true;
    targetMODisc.innerLineWidth = 0.;
    sourceFeatherCircle.datum = Geometry::IMAGE;
    sourceFeatherCircle.setActive (false);
    sourceFeatherCircle.radiusInImageSpace = true;
    sourceFeatherCircle.setDashed(true);
    sourceFeatherCircle.innerLineWidth = 0.7;
    targetFeatherCircle.datum = Geometry::IMAGE;
    targetFeatherCircle.setActive (false);
    targetFeatherCircle.radiusInImageSpace = true;
    targetFeatherCircle.innerLineWidth = 0.7;
    for (auto circle : {&brushPreview,&featherPreview}) {
        circle->datum = Geometry::IMAGE;
        circle->radiusInImageSpace = true;
        circle->setActive(false);
        circle->setHoverable(false);
    }
    featherPreview.setDashed(true);
    featherPreview.innerLineWidth = .7f;
    sourceStrokeLine.datum = Geometry::IMAGE;
    sourceStrokeLine.setActive(false);
    sourceStrokeLine.setHoverable(false);
    sourceStrokeLine.setDashed(true);
    strokeMask.datum = Geometry::IMAGE;
    strokeMask.setActive(false);
    strokeMask.setHoverable(false);
    strokeLine.datum = Geometry::IMAGE;
    strokeLine.setActive(false);
    strokeLine.setHoverable(false);
    strokeHitLine.datum = Geometry::IMAGE;
    strokeHitLine.innerLineWidth = 8.f;
    strokeHitLine.setActive(false);
    link.datum = Geometry::IMAGE;
    link.setActive (false);

    auto m = ProcEventMapper::getInstance();
    EvSpotEnabled = m->newEvent(ALLNORAW, "HISTORY_MSG_SPOT");
    EvSpotEnabledOPA = m->newEvent(SPOTADJUST, "HISTORY_MSG_SPOT");
    EvSpotEntry = m->newEvent(SPOTADJUST, "HISTORY_MSG_SPOT_ENTRY");
    EvSpotEntryOPA = m->newEvent(SPOTADJUST, "HISTORY_MSG_SPOT_ENTRY");
    EvHealStroke = m->newEvent(SPOTADJUST, "HISTORY_MSG_HEAL_STROKE");
    EvHealSourceMove = m->newEvent(SPOTADJUST, "HISTORY_MSG_HEAL_SOURCE_MOVE");
    EvHealDelete = m->newEvent(SPOTADJUST, "HISTORY_MSG_HEAL_DELETE");

    show_all();
}

Spot::~Spot()
{
    // delete all dynamically allocated geometry
    if (EditSubscriber::visibleGeometry.size()) {
        for (size_t i = 0; i < EditSubscriber::visibleGeometry.size() - VISIBLE_OBJECT_COUNT; ++i) { // static visible geometry at the end of the list
            delete EditSubscriber::visibleGeometry.at (i);
        }
    }

    // We do not delete the mouseOverGeometry, because the referenced objects are either
    // shared with visibleGeometry or instantiated by the class's ctor
}

void Spot::read (const ProcParams* pp, const ParamsEdited* pedited)
{
    disableListener ();

    painting = false;
    brushScrollAccum = 0.;
    movingSource = false;
    sourceMoveChanged = false;
    resolvedSourceValid = false;
    pickingSource = false;
    sourceSelected = false;
    cursorInImage = false;
    EditSubscriber::action = EditSubscriber::Action::NONE;
    size_t oldSize = spots.size();
    spots = pp->spot.entries;
    selectedSpot = -1;

    if (pedited) {
        set_inconsistent (multiImage && !pedited->spot.enabled);
    }

    setEnabled (pp->spot.enabled);
    lastEnabled = pp->spot.enabled;
    activeSpot = -1;
    lastObject = -1;

    if (batchMode) {
        editedCheckBox->set_label(Glib::ustring::compose (M("TP_SPOT_COUNTLABEL"), spots.size()));
    }
    else {
        if (spots.size() != oldSize || EditSubscriber::visibleGeometry.empty()) {
            createGeometry();
        }

        updateGeometry();
    }

    enableListener ();
}

void Spot::write (ProcParams* pp, ParamsEdited* pedited)
{
    pp->spot.enabled = painting ? enabledBeforeStroke : getEnabled();
    pp->spot.entries = spots;
    if (painting) {
        // Saving or another panel refresh must not process an unfinished stroke.
        pp->spot.entries.pop_back();
    }

    if (pedited) {
        pedited->spot.enabled = !get_inconsistent();
        pedited->spot.entries = editedCheckBox->get_active();
    }
}

void Spot::resetPressed()
{
    finishStroke();
    finishSourceMove();
    pickingSource = false;
    sourceSelected = false;
    movingSource = false;
    sourceMoveChanged = false;
    draggedSide = DraggedSide::NONE;
    EditSubscriber::action = EditSubscriber::Action::NONE;
    activeSpot = -1;
    selectedSpot = -1;
    lastObject = -1;
    if (batchMode) {
        // no need to handle the Geometry in batch mode, since point editing is disabled
        spots.clear();
        editedConn.block (true);
        editedCheckBox->set_active (true);
        editedConn.block (false);

        editedCheckBox->set_label(Glib::ustring::compose (M("TP_SPOT_COUNTLABEL"), spots.size()));

        if (listener) {
            listener->panelChanged (EvSpotEntry, Glib::ustring::compose (M("TP_SPOT_COUNTLABEL"), 0));
        }
    } else {
        if (!spots.empty()) {
            spots.clear();
            createGeometry();

            if (listener) {
                listener->panelChanged (edit->get_active() ? EvSpotEntryOPA : EvSpotEntry, Glib::ustring::compose (M("TP_SPOT_COUNTLABEL"), 0));
            }
        }
        updateGeometry();
    }
}

/**
 * Release anything that's currently being dragged.
 */
void Spot::releaseEdit()
{
    finishStroke();
    finishSourceMove();
    pickingSource = false;
    Geometry *loGeom = getVisibleGeometryFromMO (lastObject);

    EditSubscriber::action = EditSubscriber::Action::NONE;

    if (!loGeom) {
        return;
    }

    loGeom->state = Geometry::NORMAL;
    sourceIcon.state = Geometry::NORMAL;
    draggedSide = DraggedSide::NONE;
    updateGeometry();
}

void Spot::setBatchMode (bool batchMode)
{
    ToolPanel::setBatchMode (batchMode);

    if (batchMode) {
        brushControls->set_no_show_all(true);
        brushControls->hide();

        if (!editedCheckBox) {
            removeIfThere (labelBox, countLabel, false);
            countLabel = nullptr;
            editedCheckBox = Gtk::manage (new Gtk::CheckButton (Glib::ustring::compose (M("TP_SPOT_COUNTLABEL"), 0)));
            labelBox->pack_start (*editedCheckBox, Gtk::PACK_SHRINK, 2);
            labelBox->reorder_child (*editedCheckBox, 0);
            editedConn = editedCheckBox->signal_toggled().connect ( sigc::mem_fun (*this, &Spot::editedToggled) );
            editedCheckBox->show();
        }
    }
}

void Spot::editedToggled ()
{
    if (listener) {
        listener->panelChanged (EvSpotEntry, !editedCheckBox->get_active() ? M ("GENERAL_UNCHANGED") : Glib::ustring::compose (M("TP_SPOT_COUNTLABEL"), spots.size()));
    }
}

void Spot::enabledChanged ()
{
    if (listener) {
        if (get_inconsistent()) {
            listener->panelChanged (edit->get_active() ? EvSpotEnabledOPA : EvSpotEnabled, M ("GENERAL_UNCHANGED"));
        } else if (getEnabled()) {
            listener->panelChanged (edit->get_active() ? EvSpotEnabledOPA : EvSpotEnabled, M ("GENERAL_ENABLED"));
        } else {
            listener->panelChanged (edit->get_active() ? EvSpotEnabledOPA : EvSpotEnabled, M ("GENERAL_DISABLED"));
        }
    }
}

void Spot::setEditProvider (EditDataProvider* provider)
{
    EditSubscriber::setEditProvider (provider);
}

bool Spot::handleShortcutKey(GdkEventKey* event)
{
    if (batchMode || !getEditProvider()) {
        return false;
    }
    if (!(event->state & (GDK_SHIFT_MASK | GDK_MOD1_MASK | GDK_CONTROL_MASK | GDK_META_MASK | GDK_MOD5_MASK))
#ifdef __APPLE__
        && !(event->state & GDK_MOD2_MASK)
#endif
        && (event->keyval == GDK_KEY_j || event->keyval == GDK_KEY_J)) {
        edit->set_active(true);
        return true;
    }
    if (edit->get_active() && selectedSpot >= 0 && !painting && !movingSource
        && !(event->state & (GDK_SHIFT_MASK | GDK_MOD1_MASK | GDK_CONTROL_MASK | GDK_META_MASK | GDK_MOD2_MASK | GDK_MOD5_MASK))
        && (event->keyval == GDK_KEY_Delete || event->keyval == GDK_KEY_BackSpace)) {
        activeSpot = selectedSpot;
        deleteSelectedEntry();
        return true;
    }
    return false;
}

void Spot::editToggled ()
{
    updateBrushPreview();
    if (listener) {
        if (edit->get_active()) {
            listener->setTweakOperator(this);
            listener->refreshPreview(EvSpotEnabledOPA); // reprocess the preview w/o creating History entry
            subscribe();
        } else {
            releaseEdit();
            unsubscribe();
            listener->unsetTweakOperator(this);
            listener->refreshPreview(EvSpotEnabled); // reprocess the preview w/o creating History entry
        }
    }
}

Geometry* Spot::getVisibleGeometryFromMO (int MOID)
{
    if (MOID == -1) {
        return nullptr;
    }

    if (MOID == MO_TARGET_DISK) {
        return getActiveSpotIcon();
    }

    if (MOID == MO_STROKE_LINE) {
        return &strokeLine;
    }

    if (MOID == MO_SOURCE_DISC) {
        return &sourceIcon;
    }

    if (MOID > MO_OBJECT_COUNT) {
        return EditSubscriber::visibleGeometry.at(MOID - MO_OBJECT_COUNT);
    }

    return EditSubscriber::mouseOverGeometry.at (MOID);
}

void Spot::createGeometry ()
{
    int nbrEntry = spots.size();

    if (!batchMode) {
        countLabel->set_text (Glib::ustring::compose (M("TP_SPOT_COUNTLABEL"), nbrEntry));
    }

    //printf("CreateGeometry(%d)\n", nbrEntry);
    // delete all dynamically allocated geometry
    if (EditSubscriber::visibleGeometry.size() > VISIBLE_OBJECT_COUNT)
        for (size_t i = 0; i < EditSubscriber::visibleGeometry.size() - VISIBLE_OBJECT_COUNT; ++i) { // static visible geometry at the end of the list
            delete EditSubscriber::visibleGeometry.at (i);
        }

    // mouse over geometry starts with the static geometry, then the spot's icon geometry
    EditSubscriber::mouseOverGeometry.resize (MO_OBJECT_COUNT + nbrEntry);
    // visible geometry starts with the spot's icon geometry, then the static geometry
    EditSubscriber::visibleGeometry.resize (nbrEntry + VISIBLE_OBJECT_COUNT);

    size_t i = 0, j = 0;
    assert(i == MO_TARGET_DISK);
    EditSubscriber::mouseOverGeometry.at (i++) = &targetMODisc;        // MO_OBJECT_COUNT + 0
    assert(i == MO_STROKE_LINE);
    EditSubscriber::mouseOverGeometry.at (i++) = &strokeHitLine;
    assert(i == MO_SOURCE_DISC);
    EditSubscriber::mouseOverGeometry.at (i++) = &sourceMODisc;        // MO_OBJECT_COUNT + 1
    assert(i == MO_TARGET_CIRCLE);
    EditSubscriber::mouseOverGeometry.at (i++) = &targetCircle;        // MO_OBJECT_COUNT + 2
    assert(i == MO_SOURCE_CIRCLE);
    EditSubscriber::mouseOverGeometry.at (i++) = &sourceCircle;        // MO_OBJECT_COUNT + 3
    assert(i == MO_TARGET_FEATHER_CIRCLE);
    EditSubscriber::mouseOverGeometry.at (i++) = &targetFeatherCircle; // MO_OBJECT_COUNT + 4
    assert(i == MO_SOURCE_FEATHER_CIRCLE);
    EditSubscriber::mouseOverGeometry.at (i++) = &sourceFeatherCircle; // MO_OBJECT_COUNT + 5

    // recreate all spots geometry
    std::shared_ptr<RTSurface> normalImg   = sourceIcon.getNormalImg();
    std::shared_ptr<RTSurface> prelightImg = sourceIcon.getPrelightImg();
    std::shared_ptr<RTSurface> activeImg   = sourceIcon.getActiveImg();

    for (; j < EditSubscriber::visibleGeometry.size() - VISIBLE_OBJECT_COUNT; ++i, ++j) {
        EditSubscriber::mouseOverGeometry.at (i) = EditSubscriber::visibleGeometry.at (j) = new OPIcon (normalImg, activeImg, prelightImg, nullptr, nullptr, Geometry::DP_CENTERCENTER);
        EditSubscriber::visibleGeometry.at (j)->setActive (true);
        EditSubscriber::visibleGeometry.at (j)->datum = Geometry::IMAGE;
        EditSubscriber::visibleGeometry.at (j)->state = Geometry::NORMAL;
        //printf("mouseOverGeometry.at(%d) = %p\n", (unsigned int)i, (void*)EditSubscriber::mouseOverGeometry.at(i));
    }

    int visibleOffset = j;
    assert(j - visibleOffset == VISIBLE_SOURCE_ICON);
    EditSubscriber::visibleGeometry.at (j++) = &sourceIcon;          // VISIBLE_OBJECT_COUNT + 0
    assert(j - visibleOffset == VISIBLE_SOURCE_FEATHER_CIRCLE);
    EditSubscriber::visibleGeometry.at (j++) = &sourceFeatherCircle; // VISIBLE_OBJECT_COUNT + 1
    assert(j - visibleOffset == VISIBLE_LINK);
    EditSubscriber::visibleGeometry.at (j++) = &link;                // VISIBLE_OBJECT_COUNT + 2
    assert(j - visibleOffset == VISIBLE_SOURCE_CIRCLE);
    EditSubscriber::visibleGeometry.at (j++) = &sourceCircle;        // VISIBLE_OBJECT_COUNT + 3
    assert(j - visibleOffset == VISIBLE_TARGET_FEATHER_CIRCLE);
    EditSubscriber::visibleGeometry.at (j++) = &targetFeatherCircle; // VISIBLE_OBJECT_COUNT + 4
    assert(j - visibleOffset == VISIBLE_TARGET_CIRCLE);
    EditSubscriber::visibleGeometry.at (j++) = &targetCircle;        // VISIBLE_OBJECT_COUNT + 5
    assert(j - visibleOffset == VISIBLE_STROKE_LINE);
    EditSubscriber::visibleGeometry.at(j++) = &strokeLine;
    assert(j - visibleOffset == VISIBLE_STROKE_MASK);
    EditSubscriber::visibleGeometry.at(j++) = &strokeMask;
    assert(j - visibleOffset == VISIBLE_SOURCE_STROKE_LINE);
    EditSubscriber::visibleGeometry.at(j++) = &sourceStrokeLine;
    assert(j - visibleOffset == VISIBLE_BRUSH_PREVIEW);
    EditSubscriber::visibleGeometry.at(j++) = &brushPreview;
    assert(j - visibleOffset == VISIBLE_FEATHER_PREVIEW);
    EditSubscriber::visibleGeometry.at(j++) = &featherPreview;
    static_cast<void>(visibleOffset);
}

void Spot::updateGeometry()
{
    EditDataProvider* dataProvider = getEditProvider();

    if (dataProvider) {
        int imW, imH;
        dataProvider->getImageSize (imW, imH);

        sourceStrokeLine.points.clear();
        sourceStrokeLine.setActive(false);
        strokeMask.setActive(false);
        strokeMask.points.clear();
        strokeLine.points.clear();
        strokeLine.setActive(false);
        strokeHitLine.points.clear();
        strokeHitLine.setActive(false);
        if (activeSpot > -1 && spots.at(activeSpot).heal) {
            const auto& entry = spots.at(activeSpot);
            strokeLine.points.push_back(entry.targetPos);
            for (const auto& point : entry.stroke) {
                strokeLine.points.push_back(entry.targetPos + point);
            }
            strokeLine.setActive(!painting);
            strokeLine.setHoverable(false);
            strokeHitLine.points = strokeLine.points;
            strokeHitLine.setActive(!painting && strokeLine.points.size() > 1);
            if (painting) {
                strokeMask.points = strokeLine.points;
                strokeMask.radius = entry.radius;
                strokeMask.setActive(true);
                strokeMask.setHoverable(false);
            }
        }
        if (activeSpot > -1) {
            Coord sourcePosition;
            const bool showSource = getSourcePosition(sourcePosition);
            if (showSource && spots.at(activeSpot).heal) {
                sourceStrokeLine.points.push_back(sourcePosition);
                for (const auto& point : spots.at(activeSpot).stroke) {
                    sourceStrokeLine.points.push_back(sourcePosition + point);
                }
                sourceStrokeLine.setActive(true);
                sourceStrokeLine.setHoverable(false);
            }
            // Target point circle
            targetCircle.center = spots.at (activeSpot).targetPos;
            targetCircle.radius = spots.at (activeSpot).radius;
            targetCircle.setActive (true);

            // Target point Mouse Over disc
            targetMODisc.center = targetCircle.center;
            targetMODisc.radius = targetCircle.radius;
            targetMODisc.setActive (true);

            // Source point Icon
            sourceIcon.position = sourcePosition;
            sourceIcon.setActive (true);

            // Source point circle
            sourceCircle.center = sourcePosition;
            sourceCircle.radius = spots.at (activeSpot).radius;
            sourceCircle.setActive (true);

            // Source point Mouse Over disc
            sourceMODisc.center = sourceCircle.center;
            sourceMODisc.radius = sourceCircle.radius;
            sourceMODisc.setActive (true);

            // Target point feather circle
            targetFeatherCircle.center = spots.at (activeSpot).targetPos;
            targetFeatherCircle.radius = float (spots.at (activeSpot).radius) * (1.f + spots.at (activeSpot).feather);
            targetFeatherCircle.radiusInImageSpace = true;
            targetFeatherCircle.setActive (true);

            // Source point feather circle
            sourceFeatherCircle.center = sourcePosition;
            sourceFeatherCircle.radius = targetFeatherCircle.radius;
            sourceFeatherCircle.setActive (true);

            // Link line
            PolarCoord p;
            p = targetCircle.center - sourceCircle.center;

            if (p.radius > sourceCircle.radius + targetCircle.radius) {
                PolarCoord p2 (sourceCircle.radius, p.angle);
                Coord p3;
                p3 = p2;
                link.begin = sourceCircle.center + p3;
                p2.set (targetCircle.radius, p.angle + 180);
                p3 = p2;
                link.end = targetCircle.center + p3;
                link.setActive (draggedSide == DraggedSide::NONE);
            } else {
                link.setActive (false);
            }

            if (!showSource) {
                sourceIcon.setActive(false);
                sourceMODisc.setActive(false);
                sourceCircle.setActive(false);
                sourceFeatherCircle.setActive(false);
                link.setActive(false);
            }
            sourceCircle.setVisible(showSource && draggedSide != DraggedSide::SOURCE);
            targetCircle.setVisible(draggedSide != DraggedSide::TARGET);
            targetFeatherCircle.setVisible(!painting);
        } else {
            targetCircle.state = Geometry::NORMAL;
            sourceCircle.state = Geometry::NORMAL;
            targetFeatherCircle.state = Geometry::NORMAL;
            sourceFeatherCircle.state = Geometry::NORMAL;

            targetCircle.setActive (false);
            targetMODisc.setActive (false);
            sourceIcon.setActive (false);
            sourceCircle.setActive (false);
            sourceMODisc.setActive (false);
            targetFeatherCircle.setActive (false);
            sourceFeatherCircle.setActive (false);
            link.setActive (false);
        }

        updateBrushPreview();
        for (size_t i = 0; i < spots.size(); ++i) {
            // Target point icon
            OPIcon* geom = static_cast<OPIcon*> (EditSubscriber::visibleGeometry.at (i));
            geom->position = spots.at (i).targetPos;
            geom->setActive (true);

            if (int (i) == activeSpot) {
                geom->setHoverable (false);
            }
        }
    }
}

OPIcon *Spot::getActiveSpotIcon()
{
    if (activeSpot > -1) {
        return static_cast<OPIcon*> (EditSubscriber::visibleGeometry.at (activeSpot));
    }

    return nullptr;
}

void Spot::addNewEntry()
{
    EditDataProvider* editProvider = getEditProvider();
    // we create a new entry
    SpotEntry se;
    se.radius = spotSize->getIntValue();
    se.targetPos = editProvider->posImage;
    se.sourcePos = se.targetPos;
    spots.push_back (se); // this make a copy of se ...
    activeSpot = spots.size() - 1;
    lastObject = MO_SOURCE_DISC;

    //printf("ActiveSpot = %d\n", activeSpot);

    createGeometry();
    updateGeometry();
    EditSubscriber::visibleGeometry.at (activeSpot)->state = Geometry::ACTIVE;
    sourceIcon.state = Geometry::DRAGGED;
    // TODO: find a way to disable the active spot's Mouse Over geometry but still displaying its location...

    if (listener) {
        listener->panelChanged (EvSpotEntryOPA, M("TP_SPOT_ENTRYCHANGED"));
    }
}

void Spot::deleteSelectedEntry()
{
    if (activeSpot < 0) {
        return;
    }
    const bool healing = spots.at(activeSpot).heal;
    // delete the activeSpot
    if (activeSpot > -1) {
        std::vector<rtengine::procparams::SpotEntry>::iterator i = spots.begin();

        for (int j = 0; j < activeSpot; ++j) {
            ++i;
        }

        spots.erase (i);
    }

    lastObject = -1;
    activeSpot = -1;
    selectedSpot = -1;

    createGeometry();
    updateGeometry();

    if (listener) {
        listener->panelChanged (healing ? EvHealDelete : EvSpotEntry, M("TP_SPOT_ENTRYCHANGED"));
    }
}

CursorShape Spot::getCursor (int objectID, int xPos, int yPos) const
{
    const EditDataProvider* editProvider = getEditProvider();
    const bool hitHealingSpot = objectID >= MO_OBJECT_COUNT
        && objectID - MO_OBJECT_COUNT < int(spots.size())
        && spots.at(objectID - MO_OBJECT_COUNT).heal;
    if (editProvider && activeSpot >= 0
        && (objectID == MO_SOURCE_DISC || objectID == MO_TARGET_DISK
            || objectID == MO_STROKE_LINE || hitHealingSpot)) {
        return CSMove2D;
    }
    if (cursorInImage && edit->get_active() && showBrushWithModifiers(brushModifiers)) {
        return CSEmpty;
    }
    if (editProvider && activeSpot > -1) {
        if (draggedSide != DraggedSide::NONE) {
            return CSEmpty;
        }

        if (objectID == MO_TARGET_DISK || objectID == MO_SOURCE_DISC) {
            return CSMove2D;
        }
        if (objectID >= MO_TARGET_CIRCLE && objectID <= MO_SOURCE_FEATHER_CIRCLE) {
            Coord delta(Coord(xPos, yPos) - ((objectID == MO_SOURCE_CIRCLE || objectID == MO_SOURCE_FEATHER_CIRCLE) ? spots.at(activeSpot).sourcePos : spots.at(activeSpot).targetPos));
            PolarCoord polarPos(delta);
            if (polarPos.angle < 0.) {
                polarPos.angle += 180.;
            }
            if (polarPos.angle < 22.5 || polarPos.angle >= 157.5) {
                return CSMove1DH;
            }
            if (polarPos.angle < 67.5) {
                return CSResizeBottomRight;
            }
            if (polarPos.angle < 112.5) {
                return CSMove1DV;
            }
            return CSResizeBottomLeft;
        }
    }
    return CSCrosshair;
}

bool Spot::mouseOver (int modifierKey)
{
    EditDataProvider* editProvider = getEditProvider();
    brushModifiers = modifierKey;
    if (editProvider) {
        int width,height;
        editProvider->getImageSize(width,height);
        const auto position = editProvider->posImage;
        cursorInImage = position.x >= 0 && position.y >= 0 && position.x < width && position.y < height;
    }
    updateBrushPreview();

    if (editProvider && editProvider->getObject() != lastObject) {
        if (lastObject > -1) {
            if (EditSubscriber::mouseOverGeometry.at (lastObject) == &targetMODisc) {
                getVisibleGeometryFromMO (lastObject)->state = Geometry::ACTIVE;
            } else {
                getVisibleGeometryFromMO (lastObject)->state = Geometry::NORMAL;
            }

            sourceIcon.state = Geometry::ACTIVE;
        }

        if (editProvider->getObject() > -1) {
            getVisibleGeometryFromMO (editProvider->getObject())->state = Geometry::PRELIGHT;

            if (editProvider->getObject() >= MO_OBJECT_COUNT) {
                // a Spot is being edited
                int oldActiveSpot = activeSpot;
                activeSpot = editProvider->getObject() - MO_OBJECT_COUNT;

                if (activeSpot != oldActiveSpot) {
                    if (oldActiveSpot > -1) {
                        EditSubscriber::visibleGeometry.at (oldActiveSpot)->state = Geometry::NORMAL;
                        EditSubscriber::mouseOverGeometry.at (oldActiveSpot + MO_OBJECT_COUNT)->state = Geometry::NORMAL;
                    }

                    EditSubscriber::visibleGeometry.at (activeSpot)->state = Geometry::PRELIGHT;
                    EditSubscriber::mouseOverGeometry.at (activeSpot + MO_OBJECT_COUNT)->state = Geometry::PRELIGHT;
                    spotSize->setAdjusterListener(nullptr);
                    brushFeather->setAdjusterListener(nullptr);
                    spotSize->setValue(spots.at(activeSpot).radius);
                    brushFeather->setValue(spots.at(activeSpot).feather);
                    spotSize->setAdjusterListener(this);
                    brushFeather->setAdjusterListener(this);
                }
            }
        }

        lastObject = editProvider->getObject();
        if (lastObject == -1 && selectedSpot >= 0) {
            activeSpot = selectedSpot;
        }

        if (lastObject > -1 && EditSubscriber::mouseOverGeometry.at (lastObject) == getActiveSpotIcon()) {
            lastObject = MO_TARGET_DISK;
        }

        updateGeometry();
        return true;
    }

    return edit->get_active();
}

// Create a new Target and Source point or start the drag of a Target point under the cursor
bool Spot::button1Pressed (int modifierKey)
{
    EditDataProvider* editProvider = getEditProvider();

    if (editProvider && !batchMode) {
        const Coord position = editProvider->posImage;
        int width, height;
        editProvider->getImageSize(width, height);
        if (position.x < 0 || position.y < 0 || position.x >= width || position.y >= height) {
            return false;
        }
        if ((modifierKey & GDK_MOD1_MASK)) {
            automaticSource->set_active(false);
            brushSource = position;
            sourceSelected = true;
            activeSpot = -1;
            lastObject = -1;
            updateGeometry();
            sourceIcon.position = brushSource;
            sourceIcon.setActive(true);
            pickingSource = true;
            EditSubscriber::action = EditSubscriber::Action::DRAGGING;
            return true;
        }
        // The sampled-area handle is draggable directly, including automatic
        // repairs. Keep ordinary background clicks available for painting.
        const int hitObject = editProvider->getObject();
        if (!(modifierKey & (GDK_CONTROL_MASK | GDK_MOD1_MASK))
            && activeSpot >= 0 && activeSpot < int(spots.size())
            && spots.at(activeSpot).heal
            && (hitObject == MO_SOURCE_DISC || lastObject == MO_SOURCE_DISC)) {
            if (spots.at(activeSpot).autoSource) {
                // Other processing controls may have changed the context since
                // this overlay was cached. Start the drag at the current source.
                resolvedSourceValid = false;
                Coord position;
                if (!getSourcePosition(position)) {
                    return false;
                }
                updateGeometry();
            }
            movingSource = spots.at(activeSpot).heal;
            sourceMoveChanged = false;
            draggedSide = DraggedSide::SOURCE;
            sourceIcon.state = Geometry::DRAGGED;
            lastObject = MO_SOURCE_DISC;
            EditSubscriber::action = EditSubscriber::Action::DRAGGING;
            return true;
        }
        // Resolve the hit object directly at press time. lastObject can lag one
        // mouse-over event behind, which otherwise turns a click on an existing
        // healing marker into a new brush stroke.
        const int hitSpot = hitObject >= MO_OBJECT_COUNT ? hitObject - MO_OBJECT_COUNT : activeSpot;
        if (!(modifierKey & (GDK_SHIFT_MASK | GDK_CONTROL_MASK | GDK_MOD1_MASK))
            && (hitObject == MO_TARGET_DISK || hitObject == MO_STROKE_LINE
                || (hitObject >= MO_OBJECT_COUNT && hitSpot >= 0))
            && hitSpot >= 0 && hitSpot < int(spots.size()) && spots.at(hitSpot).heal) {
            activeSpot = hitSpot;
            selectedSpot = hitSpot;
            lastObject = MO_TARGET_DISK;
            draggedSide = DraggedSide::TARGET;
            movingSource = false;
            EditSubscriber::visibleGeometry.at(hitSpot)->state = Geometry::DRAGGED;
            EditSubscriber::action = EditSubscriber::Action::DRAGGING;
            return true;
        }
        // Shift temporarily exposes the existing move/resize editing gestures.
        if (!(modifierKey & (GDK_SHIFT_MASK | GDK_CONTROL_MASK | GDK_MOD1_MASK))) {
            if (!automaticSource->get_active() && !sourceSelected) {
                // Keep the click inside this tool. Returning false lets the
                // editor's hand tool pan the image when manual source is unset.
                return true;
            }
            // Editing overlays can be active while the processing panel is
            // disabled. Enable processing as part of the stroke so its preview
            // and history entry contain the same, visible repair.
            enabledBeforeStroke = getEnabled();
            setEnabled(true);
            SpotEntry entry;
            entry.heal = true;
            entry.autoSource = automaticSource->get_active();
            entry.sourcePos = entry.autoSource ? position : brushSource;
            entry.targetPos = position;
            entry.radius = spotSize->getIntValue();
            entry.feather = brushFeather->getValue();
            spots.push_back(entry);
            activeSpot = spots.size()-1;
            selectedSpot = activeSpot;
            painting = true;
            lastBrushPoint = position;
            lastObject = MO_TARGET_DISK;
            draggedSide = DraggedSide::TARGET;
            EditSubscriber::action = EditSubscriber::Action::DRAGGING;
            createGeometry();
            updateGeometry();
            return true;
        }
    }

    if (editProvider) {
        if (lastObject == -1 && (modifierKey & GDK_CONTROL_MASK)) {
            int imW, imH;
            const auto startPos = editProvider->posImage;
            editProvider->getImageSize(imW, imH);
            if (startPos.x < 0 || startPos.y < 0 || startPos.x > imW || startPos.y > imH) {
                return false; // Outside of image area.
            }
            draggedSide = DraggedSide::SOURCE;
            addNewEntry();
            EditSubscriber::action = EditSubscriber::Action::DRAGGING;
            return true;
        } else if (lastObject > -1) {
            selectedSpot = activeSpot;
            draggedSide = lastObject == MO_TARGET_DISK ? DraggedSide::TARGET : lastObject == MO_SOURCE_DISC ? DraggedSide::SOURCE : DraggedSide::NONE;
            getVisibleGeometryFromMO (lastObject)->state = Geometry::DRAGGED;
            EditSubscriber::action = EditSubscriber::Action::DRAGGING;
            return true;
        }
    }

    return false;
}

// End the drag of a Target point
bool Spot::button1Released()
{
    finishSourceMove();
    if (pickingSource) {
        pickingSource = false;
        EditSubscriber::action = EditSubscriber::Action::NONE;
        return true;
    }
    if (painting) {
        const auto provider = getEditProvider();
        if (provider) {
            appendBrushPoint(provider->posImage + provider->deltaImage);
        }
        finishStroke();
        return true;
    }
    Geometry *loGeom = getVisibleGeometryFromMO (lastObject);

    if (!loGeom) {
        EditSubscriber::action = EditSubscriber::Action::NONE;
        return false;
    }

    loGeom->state = Geometry::PRELIGHT;
    EditSubscriber::action = EditSubscriber::Action::NONE;
    draggedSide = DraggedSide::NONE;
    updateGeometry();
    return true;
}

// Delete a point
bool Spot::button2Pressed (int modifierKey)
{
    EditDataProvider* editProvider = getEditProvider();

    if (!editProvider || lastObject == -1 || activeSpot == -1) {
        return false;
    }

    if (! (modifierKey & (GDK_SHIFT_MASK | GDK_SHIFT_MASK))) {
        EditSubscriber::action = EditSubscriber::Action::PICKING;
    }

    return false;
}

// Create a new Target and Source point or start the drag of a Target point under the cursor
bool Spot::button3Pressed (int modifierKey)
{
    EditDataProvider* editProvider = getEditProvider();

    if (!editProvider || lastObject == -1 || activeSpot == -1) {
        return false;
    }

    if ((modifierKey & GDK_CONTROL_MASK) && (EditSubscriber::mouseOverGeometry.at (lastObject) == &targetMODisc || lastObject >= MO_OBJECT_COUNT)) {
        movingSource = spots.at(activeSpot).heal;
        sourceMoveChanged = false;
        lastObject = MO_SOURCE_DISC;
        sourceIcon.state = Geometry::DRAGGED;
        EditSubscriber::action = EditSubscriber::Action::DRAGGING;
        draggedSide = DraggedSide::SOURCE;
        return true;
    } else if (! (modifierKey & (GDK_SHIFT_MASK | GDK_SHIFT_MASK))) {
        EditSubscriber::action = EditSubscriber::Action::PICKING;
        return true;
    }

    return false;
}

bool Spot::button3Released()
{
    finishSourceMove();
    Geometry *loGeom = getVisibleGeometryFromMO (lastObject);

    if (!loGeom) {
        EditSubscriber::action = EditSubscriber::Action::NONE;
        return false;
    }

    lastObject = -1;
    sourceIcon.state = Geometry::ACTIVE;
    draggedSide = DraggedSide::NONE;
    updateGeometry();
    EditSubscriber::action = EditSubscriber::Action::NONE;
    return true;
}

bool Spot::drag1 (int modifierKey)
{
    if (pickingSource) {
        return true;
    }
    if (painting) {
        brushModifiers = modifierKey;
        auto provider = getEditProvider();
        if (!provider) {
            return false;
        }
        const Coord position = provider->posImage + provider->deltaImage;
        updateBrushPreview();
        const PolarCoord distance(position - lastBrushPoint);
        if (distance.radius >= std::max(1., spots.at(activeSpot).radius * .15)) {
            appendBrushPoint(position);
        }
        return true;
    }
    if (EditSubscriber::action != EditSubscriber::Action::DRAGGING) {
        return false;
    }

    EditDataProvider *editProvider = getEditProvider();
    int imW, imH;
    editProvider->getImageSize (imW, imH);
    bool modified = false;

    //printf("Drag1 / LastObject=%d\n", lastObject);

    Geometry *loGeom = EditSubscriber::mouseOverGeometry.at (lastObject);

    if (loGeom == &sourceMODisc) {
        //printf("sourceMODisc / deltaPrevImage = %d / %d\n", editProvider->deltaPrevImage.x, editProvider->deltaPrevImage.y);
        if (editProvider->deltaPrevImage == Coord(0,0)) {
            return false;
        }
        auto& entry = spots.at(activeSpot);
        if (entry.autoSource) {
            Coord position;
            if (!getSourcePosition(position)) {
                return false;
            }
            entry.sourcePos = position;
        }
        rtengine::Coord currPos = entry.sourcePos;
        spots.at(activeSpot).autoSource = false;
        spots.at (activeSpot).sourcePos += editProvider->deltaPrevImage;
        spots.at (activeSpot).sourcePos.clip (imW, imH);

        if (spots.at (activeSpot).sourcePos != currPos) {
            modified = true;
        }

        EditSubscriber::mouseOverGeometry.at (activeSpot + MO_OBJECT_COUNT)->state = Geometry::DRAGGED;
    } else if (loGeom == &targetMODisc || lastObject >= MO_OBJECT_COUNT) {
        //printf("targetMODisc / deltaPrevImage = %d / %d\n", editProvider->deltaPrevImage.x, editProvider->deltaPrevImage.y);
        rtengine::Coord currPos = spots.at (activeSpot).targetPos;
        spots.at (activeSpot).targetPos += editProvider->deltaPrevImage;
        spots.at (activeSpot).targetPos.clip (imW, imH);

        if (spots.at (activeSpot).targetPos != currPos) {
            modified = true;
        }
    } else if (loGeom == &sourceCircle) {
        //printf("sourceCircle / deltaPrevImage = %d / %d\n", editProvider->deltaImage.x, editProvider->deltaImage.y);
        int lastRadius = spots.at (activeSpot).radius;
        rtengine::Coord currPos = editProvider->posImage + editProvider->deltaImage;
        rtengine::PolarCoord currPolar (currPos - spots.at (activeSpot).sourcePos);
        spots.at (activeSpot).radius = LIM<int> (int (currPolar.radius), SpotParams::minRadius, SpotParams::maxRadius);

        if (spots.at (activeSpot).radius != lastRadius) {
            modified = true;
        }
    } else if (loGeom == &targetCircle) {
        //printf("targetCircle / deltaPrevImage = %d / %d\n", editProvider->deltaImage.x, editProvider->deltaImage.y);
        int lastRadius = spots.at (activeSpot).radius;
        rtengine::Coord currPos = editProvider->posImage + editProvider->deltaImage;
        rtengine::PolarCoord currPolar (currPos - spots.at (activeSpot).targetPos);
        spots.at (activeSpot).radius = LIM<int> (int (currPolar.radius), SpotParams::minRadius, SpotParams::maxRadius);

        if (spots.at (activeSpot).radius != lastRadius) {
            modified = true;
        }
    } else if (loGeom == &sourceFeatherCircle) {
        //printf("sourceFeatherCircle / deltaPrevImage = %d / %d\n", editProvider->deltaImage.x, editProvider->deltaImage.y);
        float currFeather = spots.at (activeSpot).feather;
        rtengine::Coord currPos = editProvider->posImage + editProvider->deltaImage;
        rtengine::PolarCoord currPolar (currPos - spots.at (activeSpot).sourcePos);
        spots.at (activeSpot).feather = LIM01<float> ((currPolar.radius - double (spots.at (activeSpot).radius)) / double (spots.at (activeSpot).radius));

        if (spots.at (activeSpot).feather != currFeather) {
            modified = true;
        }
    } else if (loGeom == &targetFeatherCircle) {
        //printf("targetFeatherCircle / deltaPrevImage = %d / %d\n", editProvider->deltaImage.x, editProvider->deltaImage.y);
        float currFeather = spots.at (activeSpot).feather;
        rtengine::Coord currPos = editProvider->posImage + editProvider->deltaImage;
        rtengine::PolarCoord currPolar (currPos - spots.at (activeSpot).targetPos);
        spots.at (activeSpot).feather = LIM01<float> ((currPolar.radius - double (spots.at (activeSpot).radius)) / double (spots.at (activeSpot).radius));

        if (spots.at (activeSpot).feather != currFeather) {
            modified = true;
        }
    }

    if (listener && modified) {
        updateGeometry();
        if (movingSource) {
            sourceMoveChanged = true;
            listener->refreshPreview(EvSpotEntryOPA);
        } else {
            listener->panelChanged (EvSpotEntry, M("TP_SPOT_ENTRYCHANGED"));
        }
    }

    return modified;
}

bool Spot::drag3 (int modifierKey)
{
    if (EditSubscriber::action != EditSubscriber::Action::DRAGGING) {
        return false;
    }

    EditDataProvider *editProvider = getEditProvider();
    int imW, imH;
    editProvider->getImageSize (imW, imH);
    bool modified = false;

    Geometry *loGeom = EditSubscriber::mouseOverGeometry.at (lastObject);

    if (loGeom == &sourceMODisc) {
        if (editProvider->deltaPrevImage == Coord(0,0)) {
            return false;
        }
        auto& entry = spots.at(activeSpot);
        if (entry.autoSource) {
            Coord position;
            if (!getSourcePosition(position)) {
                return false;
            }
            entry.sourcePos = position;
        }
        rtengine::Coord currPos = entry.sourcePos;
        spots.at(activeSpot).autoSource = false;
        spots.at (activeSpot).sourcePos += editProvider->deltaPrevImage;
        spots.at (activeSpot).sourcePos.clip (imW, imH);

        if (spots.at (activeSpot).sourcePos != currPos) {
            modified = true;
        }
    }

    if (listener && modified) {
        updateGeometry();
        if (movingSource) {
            sourceMoveChanged = true;
            listener->refreshPreview(EvSpotEntryOPA);
        } else {
            listener->panelChanged (EvSpotEntry, M("TP_SPOT_ENTRYCHANGED"));
        }
    }

    return modified;
}

bool Spot::pick2 (bool picked)
{
    return pick3 (picked);
}

bool Spot::pick3 (bool picked)
{
    EditDataProvider* editProvider = getEditProvider();

    if (!picked) {
        if (editProvider->getObject() != lastObject) {
            return false;
        }
    }

    // Object is picked, we delete it
    deleteSelectedEntry();
    EditSubscriber::action = EditSubscriber::Action::NONE;
    updateGeometry();
    return true;
}


void Spot::switchOffEditMode ()
{
    finishStroke();
    finishSourceMove();
    if (edit->get_active()) {
        // switching off the toggle button
        bool wasBlocked = editConn.block (true);
        edit->set_active (false);

        if (!wasBlocked) {
            editConn.block (false);
        }
    }

    EditSubscriber::switchOffEditMode();  // disconnect
    listener->unsetTweakOperator(this);
    listener->refreshPreview(EvSpotEnabled); // reprocess the preview w/o creating History entry
}


void Spot::tweakParams(procparams::ProcParams& pparams)
{
    //params->raw.bayersensor.method = RAWParams::BayerSensor::getMethodString(RAWParams::BayerSensor::Method::FAST);
    //params->raw.xtranssensor.method = RAWParams::XTransSensor::getMethodString(RAWParams::XTransSensor::Method::FAST);

    // -> disabling all transform
    //pparams.coarse = CoarseTransformParams();
    pparams.lensProf = LensProfParams();
    pparams.cacorrection = CACorrParams();
    pparams.distortion = DistortionParams();
    pparams.rotate = RotateParams();
    pparams.perspective = PerspectiveParams();
    pparams.vignetting = VignettingParams();

    // -> disabling standard crop
    pparams.crop.enabled = false;

    // -> disabling time consuming and unnecessary tool
    pparams.sh.enabled = false;
    pparams.blackwhite.enabled = false;
    pparams.dehaze.enabled = false;
    pparams.wavelet.enabled = false;
    pparams.filmSimulation.enabled = false;
    pparams.sharpenEdge.enabled = false;
    pparams.sharpenMicro.enabled = false;
    pparams.sharpening.enabled = false;
    pparams.softlight.enabled = false;
    pparams.gradient.enabled = false;
    pparams.pcvignette.enabled = false;
    pparams.colorappearance.enabled = false;
    pparams.locallab.enabled = false;
   // pparams.toneCurve.hrenabled = false;  // not sure for this one, it could be useful for ExpComp w/o performance penalty
    pparams.toneCurve.histmatching = false;
}

void Spot::appendBrushPoint(const Coord& position)
{
    if (!painting || activeSpot < 0) {
        return;
    }
    int width, height;
    getEditProvider()->getImageSize(width, height);
    auto& entry = spots.at(activeSpot);
    const Coord source = entry.sourcePos + (position - entry.targetPos);
    if (position.x < 0 || position.y < 0 || position.x >= width || position.y >= height
        || source.x < 0 || source.y < 0 || source.x >= width || source.y >= height || position == lastBrushPoint) {
        return;
    }
    entry.stroke.push_back(position - entry.targetPos);
    strokeLine.points.push_back(position);
    strokeMask.points.push_back(position);
    lastBrushPoint = position;
    // Move the visible brush circles to the tip without changing the stored anchor.
    targetCircle.center = position;
    targetFeatherCircle.center = position;
    sourceCircle.center = source;
    sourceFeatherCircle.center = source;
    sourceIcon.position = source;
    updateBrushPreview();
}

void Spot::finishStroke()
{
    if (!painting) {
        return;
    }
    painting = false;
    draggedSide = DraggedSide::NONE;
    EditSubscriber::action = EditSubscriber::Action::NONE;
    updateGeometry();
    if (listener) {
        listener->panelChanged(EvHealStroke, M("TP_SPOT_ENTRYCHANGED"));
    }
}

bool Spot::scroll(int modifierKey, double delta)
{
    if (!brushScrollModifier(modifierKey) || (modifierKey & GDK_MOD1_MASK)
        || batchMode || !edit->get_active()) {
        brushScrollAccum = 0.;
        return false;
    }
    // Keep the footprint of an unfinished stroke constant. Consume the wheel
    // here as well so it cannot zoom the image in the middle of painting.
    if (painting || movingSource || isDragging()) {
        brushScrollAccum = 0.;
        return true;
    }
    const bool feather = modifierKey & GDK_SHIFT_MASK;
    if (feather != featherScroll) {
        brushScrollAccum = 0.;
        featherScroll = feather;
    }
    if (!std::isfinite(delta)) {
        brushScrollAccum = 0.;
        return true;
    }
    brushModifiers = modifierKey;
    brushScrollAccum = LIM<double>(brushScrollAccum + delta, -100., 100.);
    const int steps = int(brushScrollAccum);
    brushScrollAccum -= steps;
    if (steps && feather) {
        brushFeather->setValue(LIM01<double>(brushFeather->getValue() - steps * .05));
    } else if (steps) {
        const int radius = spotSize->getIntValue();
        const double factor = std::pow(1.1, -steps);
        int next = int(std::round(radius * factor));
        if (next == radius) {
            next += steps < 0 ? 1 : -1;
        }
        spotSize->setValue(LIM<int>(next, SpotParams::minRadius, SpotParams::maxRadius));
    }
    // Wheel changes the next brush, even when hovering an existing repair.
    // Do not notify adjusterChanged, which would edit that repair in history.
    updateBrushPreview();
    return true;
}

void Spot::adjusterChanged(Adjuster* adjuster, double value)
{
    updateBrushPreview();
    if (activeSpot < 0 || lastObject < 0 || painting || batchMode || !edit->get_active()) {
        return;
    }
    auto& entry = spots.at(activeSpot);
    if (adjuster == spotSize) {
        entry.radius = int(value);
    } else if (adjuster == brushFeather) {
        entry.feather = value;
    }
    updateGeometry();
    if (listener) {
        listener->panelChanged(EvSpotEntry, M("TP_SPOT_ENTRYCHANGED"));
    }
}

void Spot::updateBrushPreview()
{
    const auto provider = getEditProvider();
    const bool show = !movingSource && !(activeSpot >= 0 && lastObject == MO_SOURCE_DISC && !painting)
        && provider && cursorInImage && !batchMode && edit->get_active()
        && showBrushWithModifiers(brushModifiers);
    brushPreview.setActive(show);
    featherPreview.setActive(show);
    // These overlays never participate in hit testing or intercept repair handles.
    brushPreview.setHoverable(false);
    featherPreview.setHoverable(false);
    if (!show) {
        return;
    }
    brushPreview.center = painting ? provider->posImage + provider->deltaImage : provider->posImage;
    brushPreview.radius = spotSize->getIntValue();
    featherPreview.center = brushPreview.center;
    featherPreview.radius = int(std::ceil(brushPreview.radius * (1. + brushFeather->getValue())));
    featherPreview.setVisible(featherPreview.radius > brushPreview.radius);
}

bool Spot::getSourcePosition(Coord& position)
{
    if (activeSpot < 0) {
        return false;
    }
    const auto& entry = spots.at(activeSpot);
    if (!entry.autoSource) {
        position = entry.sourcePos;
        return true;
    }
    if (painting) {
        return false;
    }
    if (!resolvedSourceValid || resolvedEntry != entry) {
        resolvedSourceValid = sourceRequested && sourceRequested(entry,resolvedSource);
        if (!resolvedSourceValid) {
            return false;
        }
        resolvedEntry = entry;
    }
    position = resolvedSource;
    return true;
}

void Spot::finishSourceMove()
{
    if (!movingSource) {
        return;
    }
    movingSource = false;
    if (sourceMoveChanged && listener) {
        listener->panelChanged(EvHealSourceMove,M("TP_SPOT_ENTRYCHANGED"));
    }
    sourceMoveChanged = false;
}

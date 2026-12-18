/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "editwidgets.h"

// Preview decoration only: the rectangle retains the existing hit geometry.
class NegativeAreaOverlay final : public EditRectangle
{
public:
    rtengine::Coord imageSize;
    bool shadeOutside = false;

    void drawOuterGeometry(Cairo::RefPtr<Cairo::Context> &cr, ObjectMOBuffer *buffer, EditCoordSystem &coords) override
    {
        if (shadeOutside && isVisible() && imageSize.x > 0 && imageSize.y > 0) {
            rtengine::Coord origin, end, selectionStart, selectionEnd;
            coords.imageCoordToScreen(0, 0, origin.x, origin.y);
            coords.imageCoordToScreen(imageSize.x, imageSize.y, end.x, end.y);
            coords.imageCoordToScreen(topLeft.x, topLeft.y, selectionStart.x, selectionStart.y);
            coords.imageCoordToScreen(bottomRight.x, bottomRight.y, selectionEnd.x, selectionEnd.y);
            cr->save();
            cr->begin_new_path();
            cr->rectangle(origin.x, origin.y, end.x - origin.x, end.y - origin.y);
            cr->clip();
            cr->rectangle(origin.x, origin.y, end.x - origin.x, end.y - origin.y);
            cr->rectangle(selectionStart.x, selectionStart.y, selectionEnd.x - selectionStart.x, selectionEnd.y - selectionStart.y);
            cr->set_fill_rule(Cairo::FILL_RULE_EVEN_ODD);
            cr->set_source_rgba(0., 0., 0., .45);
            cr->fill();
            cr->restore();
        }
        // Draw the outline after the dimming; handles are drawn by the subscriber.
        EditRectangle::drawOuterGeometry(cr, buffer, coords);
    }
};

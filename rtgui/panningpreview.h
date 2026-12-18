/*
 *  This file is part of RawTherapee.
 *
 *  Copyright (c) 2004-2010 Gabor Horvath <hgabor@rawtherapee.com>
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
#pragma once

#include <algorithm>
#include <cmath>
#include <gdkmm/pixbuf.h>

// Reduce the complete settled viewport in one pass, including all processing.
// The general preview supplies only newly exposed pixels. Storage is bounded by
// the viewport size and is discarded when the gesture ends.
class PanningPreview
{
    Glib::RefPtr<Gdk::Pixbuf> pixels;
    int originX = 0, originY = 0;
    double zoom = 0.;

public:
    void clear() { pixels.reset(); }
    void capture(const Glib::RefPtr<Gdk::Pixbuf>& image, int x, int y, double scale)
    {
        pixels.reset();
        if (image) {
            // Keep the settled, fully processed crop at reader resolution. The
            // rough preview fills newly exposed areas during a pan; it must not
            // replace this image where the two overlap.
            pixels = image->copy();
        }
        originX = x; originY = y; zoom = scale;
    }
    Glib::RefPtr<Gdk::Pixbuf> compose(const Glib::RefPtr<Gdk::Pixbuf>& rough, int x, int y, double scale) const
    {
        if (!pixels || !rough || scale != zoom) {
            return rough;
        }
        auto composed = rough->copy();
        const int dx = int(std::lround((originX-x)*scale));
        const int dy = int(std::lround((originY-y)*scale));
        const int sx = std::max(0,-dx), sy = std::max(0,-dy);
        const int tx = std::max(0,dx), ty = std::max(0,dy);
        const int w = std::min(pixels->get_width()-sx,composed->get_width()-tx);
        const int h = std::min(pixels->get_height()-sy,composed->get_height()-ty);
        if (w > 0 && h > 0) {
            pixels->copy_area(sx,sy,w,h,composed,tx,ty);
        }
        return composed;
    }
};

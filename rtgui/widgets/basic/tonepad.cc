/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "tonepad.h"
#include <algorithm>
#include <cmath>
#include "rtscalable.h"

TonePad::TonePad() : pending([this]() {
    if (dragging && changed) changed(brightness, contrast, false);
}, 16, 40)
{
    set_name("print-tone-pad");
    set_can_focus(true);
    set_hexpand(true);
    set_size_request(RTScalable::scalePixelSize(180), RTScalable::scalePixelSize(164));
    add_events(Gdk::BUTTON_PRESS_MASK | Gdk::BUTTON_RELEASE_MASK | Gdk::POINTER_MOTION_MASK | Gdk::KEY_PRESS_MASK);
    signal_grab_broken_event().connect(sigc::mem_fun(*this, &TonePad::grabBroken));
}

double TonePad::margin() const { return RTScalable::scalePixelSize(10); }
double TonePad::width() const { return std::max(1., get_allocated_width() - 2. * margin()); }
double TonePad::height() const { return std::max(1., get_allocated_height() - 2. * margin()); }

void TonePad::stop()
{
    pending.cancel();
    dragging = moved = false;
    keyAccumulating = false;
}

void TonePad::setColorMode()
{
    colorMode = true;
    set_name("print-color-pad");
    queue_draw();
}

void TonePad::setValues(int bright, int contr, bool keepGesture)
{
    bright = std::max(-100, std::min(100, bright));
    contr = std::max(-100, std::min(100, contr));
    if (brightness == bright && contrast == contr) return;
    if (!keepGesture) stop();
    brightness = bright;
    contrast = contr;
    queue_draw();
}

double TonePad::pointX() const { return margin() + width() * (contrast + 100.) / 200.; }
double TonePad::pointY() const { return margin() + height() * (100. - brightness) / 200.; }

void TonePad::move(double x, double y, bool constrain)
{
    if (constrain != (dragAxis != DragAxis::Free)) {
        // Start from the current handle when Shift changes mid-drag.
        offsetX = pointerX - pointX();
        offsetY = pointerY - pointY();
        dragAxis = constrain ? DragAxis::Pending : DragAxis::Free;
    }
    if (dragAxis == DragAxis::Pending) {
        const double dx = std::abs(x - pointerX), dy = std::abs(y - pointerY);
        if (std::max(dx, dy) < RTScalable::scalePixelSize(2)) return;
        dragAxis = dx >= dy ? DragAxis::Horizontal : DragAxis::Vertical;
    }
    pointerX = x;
    pointerY = y;
    if (dragAxis == DragAxis::Horizontal) y = pointY() + offsetY;
    if (dragAxis == DragAxis::Vertical) x = pointX() + offsetX;
    const int nextContrast = std::lround(200. * std::max(0., std::min(1., (x - offsetX - margin()) / width())) - 100.);
    const int nextBrightness = std::lround(100. - 200. * std::max(0., std::min(1., (y - offsetY - margin()) / height())));
    if (brightness == nextBrightness && contrast == nextContrast) return;
    brightness = nextBrightness;
    contrast = nextContrast;
    moved = true;
    queue_draw();
    pending();
}

void TonePad::finish()
{
    pending.cancel();
    const bool notify = dragging && moved;
    dragging = moved = false;
    if (notify && changed) changed(brightness, contrast, true);
}

void TonePad::reset()
{
    stop();
    if (resetRequested) {
        resetRequested();
    } else if (brightness || contrast) {
        brightness = contrast = 0;
        queue_draw();
        if (changed) changed(0, 0, true);
    }
}

bool TonePad::on_draw(const Cairo::RefPtr<Cairo::Context>& cr)
{
    const double x = margin(), y = margin(), w = width(), h = height();
    const double radius = RTScalable::scalePixelSize(8);
    cr->save();
    cr->begin_new_sub_path();
    cr->arc(x + w - radius, y + radius, radius, -M_PI / 2., 0.);
    cr->arc(x + w - radius, y + h - radius, radius, 0., M_PI / 2.);
    cr->arc(x + radius, y + h - radius, radius, M_PI / 2., M_PI);
    cr->arc(x + radius, y + radius, radius, M_PI, 3. * M_PI / 2.);
    cr->close_path();
    cr->clip();
    // One bilinear patch gives a continuous gray ramp without strip boundaries.
    // The left side is soft; the right side has a wider tonal separation.
    auto ramp = cairo_pattern_create_mesh();
    if (colorMode) {
        // Complementary colors lie on opposite diagonals. Four patches share
        // one white center; the edge colors are their continuous mixtures.
        const double colors[3][3][3] = {
            {{1., .90, .25}, {.77, .97, .68}, {.35, .85, .45}},
            {{1., .75, .83}, {1., 1., 1.}, {.67, .85, 1.}},
            {{.94, .36, .83}, {.78, .68, 1.}, {.28, .48, 1.}}
        };
        for (int row = 0; row < 2; ++row) for (int col = 0; col < 2; ++col) {
            const double left = x + w * col / 2., top = y + h * row / 2.;
            cairo_mesh_pattern_begin_patch(ramp);
            cairo_mesh_pattern_move_to(ramp, left, top);
            cairo_mesh_pattern_line_to(ramp, left + w / 2., top);
            cairo_mesh_pattern_line_to(ramp, left + w / 2., top + h / 2.);
            cairo_mesh_pattern_line_to(ramp, left, top + h / 2.);
            const int dx[] = {0, 1, 1, 0}, dy[] = {0, 0, 1, 1};
            for (unsigned i = 0; i < 4; ++i) {
                const auto* c = colors[row + dy[i]][col + dx[i]];
                cairo_mesh_pattern_set_corner_color_rgb(ramp, i, c[0], c[1], c[2]);
            }
            cairo_mesh_pattern_end_patch(ramp);
        }
    } else {
        cairo_mesh_pattern_begin_patch(ramp);
        cairo_mesh_pattern_move_to(ramp, x, y);
        cairo_mesh_pattern_line_to(ramp, x + w, y);
        cairo_mesh_pattern_line_to(ramp, x + w, y + h);
        cairo_mesh_pattern_line_to(ramp, x, y + h);
        const double corners[] = {.63, .97, .03, .37};
        for (unsigned i = 0; i < 4; ++i) cairo_mesh_pattern_set_corner_color_rgb(ramp, i, corners[i], corners[i], corners[i]);
        cairo_mesh_pattern_end_patch(ramp);
    }
    cairo_set_source(cr->cobj(), ramp);
    cairo_pattern_destroy(ramp);
    cr->paint();
    cr->set_source_rgba(colorMode ? 0. : 1., colorMode ? 0. : 1., colorMode ? 0. : 1., colorMode ? .12 : .16);
    cr->set_line_width(1.);
    cr->set_dash(std::vector<double>{2., 5.}, 0.);
    if (colorMode) {
        cr->move_to(x, y); cr->line_to(x + w, y + h);
        cr->move_to(x + w, y); cr->line_to(x, y + h);
    } else {
        cr->move_to(x + w / 2., y); cr->line_to(x + w / 2., y + h);
        cr->move_to(x, y + h / 2.); cr->line_to(x + w, y + h / 2.);
    }
    cr->stroke(); cr->unset_dash();
    if (!colorMode) {
        // Brightness (sun) and contrast (split circle), matching the axes.
        const double sunX = x + w / 2., sunY = y + h - RTScalable::scalePixelSize(12);
        cr->set_source_rgba(1., 1., 1., .6);
        cr->arc(sunX, sunY, RTScalable::scalePixelSize(2.5), 0., 2. * M_PI); cr->stroke();
        for (int i = 0; i < 8; ++i) {
            const double a = i * M_PI / 4.;
            cr->move_to(sunX + std::cos(a) * RTScalable::scalePixelSize(5), sunY + std::sin(a) * RTScalable::scalePixelSize(5));
            cr->line_to(sunX + std::cos(a) * RTScalable::scalePixelSize(7), sunY + std::sin(a) * RTScalable::scalePixelSize(7));
        }
        cr->stroke();
        const double contrastX = x + w - RTScalable::scalePixelSize(12), contrastY = y + h / 2.;
        cr->arc(contrastX, contrastY, RTScalable::scalePixelSize(5), 0., 2. * M_PI); cr->stroke();
        cr->arc(contrastX, contrastY, RTScalable::scalePixelSize(5), -M_PI / 2., M_PI / 2.); cr->close_path(); cr->fill();
    }
    cr->restore();

    cr->arc(pointX(), pointY(), RTScalable::scalePixelSize(6), 0., 2. * M_PI);
    cr->set_source_rgba(0., 0., 0., .6); cr->set_line_width(RTScalable::scalePixelSize(4)); cr->stroke_preserve();
    cr->set_source_rgba(1., 1., 1., is_sensitive() ? .95 : .4);
    cr->set_line_width(RTScalable::scalePixelSize(2)); cr->stroke();
    if (has_focus()) get_style_context()->render_focus(cr, 0., 0., get_allocated_width(), get_allocated_height());
    return true;
}

bool TonePad::on_button_press_event(GdkEventButton* event)
{
    if (event->button != 1) return false;
    keyAccumulating = false;
    grab_focus();
    if (event->type == GDK_2BUTTON_PRESS) {
        reset();
        return true;
    }
    dragging = true; moved = false;
    dragAxis = DragAxis::Free;
    const double px = pointX(), py = pointY();
    offsetX = offsetY = 0.;
    pointerX = px;
    pointerY = py;
    if (std::hypot(event->x - px, event->y - py) <= RTScalable::scalePixelSize(10)) {
        pointerX = event->x;
        pointerY = event->y;
        offsetX = pointerX - px;
        offsetY = pointerY - py;
    } else {
        move(event->x, event->y, event->state & GDK_SHIFT_MASK);
    }
    return true;
}

bool TonePad::on_motion_notify_event(GdkEventMotion* event)
{
    if (dragging) move(event->x, event->y, event->state & GDK_SHIFT_MASK);
    if (get_window()) get_window()->set_cursor(Gdk::Cursor::create(get_display(), Gdk::FLEUR));
    return true;
}

bool TonePad::on_button_release_event(GdkEventButton* event)
{
    if (event->button != 1 || !dragging) return false;
    move(event->x, event->y, event->state & GDK_SHIFT_MASK);
    finish();
    return true;
}

bool TonePad::grabBroken(GdkEventGrabBroken*)
{
    finish();
    return false;
}

bool TonePad::on_key_press_event(GdkEventKey* event)
{
    if (event->keyval == GDK_KEY_Home) {
        reset();
        return true;
    }
    const int step = event->state & GDK_SHIFT_MASK ? 10 : 1;
    // Keep sub-step requests across key presses when the shared RGB sliders
    // quantize the result (e.g. gamma steps of .01). No hidden pixel values.
    int b = colorMode && keyAccumulating ? keyVertical : brightness;
    int c = colorMode && keyAccumulating ? keyHorizontal : contrast;
    if (event->keyval == GDK_KEY_Left) c -= step;
    else if (event->keyval == GDK_KEY_Right) c += step;
    else if (event->keyval == GDK_KEY_Up) b += step;
    else if (event->keyval == GDK_KEY_Down) b -= step;
    else return false;
    const int oldBrightness = brightness, oldContrast = contrast;
    setValues(b, c);
    if (colorMode) {
        keyVertical = brightness; keyHorizontal = contrast;
        keyAccumulating = true;
    }
    if ((oldBrightness != brightness || oldContrast != contrast) && changed) changed(brightness, contrast, true);
    return true;
}

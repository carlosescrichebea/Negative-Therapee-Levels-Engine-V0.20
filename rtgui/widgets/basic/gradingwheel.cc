/* This file is part of RawTherapee, licensed under GPLv3 or later. */
#include "gradingwheel.h"

#include <algorithm>
#include <cmath>
#include <gdk/gdkkeysyms.h>

#include "rtengine/color.h"

namespace {
constexpr double tau = 6.2831853071795864769;
}

GradingWheel::GradingWheel()
{
    set_size_request(280, 264);
    set_can_focus(true);
    set_halign(Gtk::ALIGN_CENTER);
    add_events(Gdk::BUTTON_PRESS_MASK | Gdk::BUTTON_RELEASE_MASK
               | Gdk::POINTER_MOTION_MASK | Gdk::KEY_PRESS_MASK);
}

double GradingWheel::radius() const
{
    // Leave room for two independent controls beside the larger color disc.
    return std::max(1., std::min(get_allocated_width() - 64., get_allocated_height() - 28.) / 2.);
}

void GradingWheel::setRgb(double red, double green, double blue)
{
    const double hi = std::max({red, green, blue});
    const double lo = std::min({red, green, blue});
    const double span = hi - lo;
    offset = (hi + lo) / 2.;
    amount = std::abs(offset) < 100. ? span / (2. * (100. - std::abs(offset))) : 0.;
    amount = std::max(0., std::min(1., amount));
    if (span > 0.) {
        double sector;
        if (hi == red) {
            sector = (green - blue) / span;
        } else if (hi == green) {
            sector = 2. + (blue - red) / span;
        } else {
            sector = 4. + (red - green) / span;
        }
        hue = sector / 6.;
        hue -= std::floor(hue);
    }
    queue_draw();
}

bool GradingWheel::on_draw(const Cairo::RefPtr<Cairo::Context>& cr)
{
    const double r = radius();
    const double cx = get_allocated_width() / 2.;
    const double cy = get_allocated_height() / 2.;
    const int size = int(std::ceil(2. * r));
    if (!background || size != backgroundSize) {
        backgroundSize = size;
        background = Cairo::ImageSurface::create(Cairo::FORMAT_ARGB32, size, size);
        auto pixels = background->get_data();
        const int stride = background->get_stride();
        for (int y = 0; y < size; ++y) {
            auto row = reinterpret_cast<unsigned int*>(pixels + y * stride);
            for (int x = 0; x < size; ++x) {
                const double dx = (x + 0.5 - r) / r;
                const double dy = (r - y - 0.5) / r;
                const double s = std::hypot(dx, dy);
                if (s > 1.) {
                    row[x] = 0;
                    continue;
                }
                double h = std::atan2(dy, dx) / tau;
                h -= std::floor(h);
                float red, green, blue;
                rtengine::Color::hsv2rgb01(h, s, 0.85f, red, green, blue);
                row[x] = 0xff000000u | (unsigned(red * 255) << 16)
                         | (unsigned(green * 255) << 8) | unsigned(blue * 255);
            }
        }
        background->mark_dirty();
    }
    cr->save();
    cr->arc(cx, cy, r, 0., tau);
    cr->clip();
    cr->set_source(background, cx - r, cy - r);
    cr->paint();
    cr->restore();
    cr->set_line_width(has_focus() ? 2. : 1.);
    cr->set_source_rgb(0.6, 0.6, 0.6);
    cr->arc(cx, cy, r, 0., tau);
    cr->stroke();
    cr->set_source_rgba(0., 0., 0., 0.5);
    cr->move_to(cx - 4., cy);
    cr->line_to(cx + 4., cy);
    cr->move_to(cx, cy - 4.);
    cr->line_to(cx, cy + 4.);
    cr->stroke();
    const double px = cx + r * amount * std::cos(tau * hue);
    const double py = cy - r * amount * std::sin(tau * hue);
    cr->arc(px, py, 5., 0., tau);
    cr->set_source_rgb(0., 0., 0.);
    cr->set_line_width(3.);
    cr->stroke_preserve();
    cr->set_source_rgb(1., 1., 1.);
    cr->set_line_width(1.5);
    cr->stroke();

    // Left: strength, from neutral gray to the selected hue. Right: hue only.
    // Independent side controls make fine changes without moving the disc marker
    // in two dimensions at once.
    for (int side = 0; side < 2; ++side) {
        const double x = cx + (side ? 1. : -1.) * (r + 20.);
        auto gradient = Cairo::LinearGradient::create(x, cy + r, x, cy - r);
        for (int i = 0; i <= 12; ++i) {
            const double position = i / 12.;
            float red, green, blue;
            rtengine::Color::hsv2rgb01(side ? position : hue,
                                      side ? 0.8 : position, 0.85, red, green, blue);
            gradient->add_color_stop_rgb(position, red, green, blue);
        }
        cr->set_source_rgb(0.15, 0.15, 0.15);
        cr->set_line_width(8.);
        cr->set_line_cap(Cairo::LINE_CAP_ROUND);
        cr->move_to(x, cy - r);
        cr->line_to(x, cy + r);
        cr->stroke();
        cr->set_source(gradient);
        cr->set_line_width(5.);
        cr->move_to(x, cy - r);
        cr->line_to(x, cy + r);
        cr->stroke();
        const double position = side ? hue : amount;
        const double y = cy + r - 2. * r * position;
        cr->arc(x, y, 6., 0., tau);
        cr->set_source_rgb(0.2, 0.2, 0.2);
        cr->fill_preserve();
        cr->set_source_rgb(0.95, 0.95, 0.95);
        cr->set_line_width(1.5);
        cr->stroke();
        cr->set_source_rgb(0.95, 0.95, 0.95);
        cr->move_to(x - 3., y);
        cr->line_to(x + 3., y);
        cr->stroke();
    }
    return true;
}

void GradingWheel::emitRgb()
{
    float red, green, blue;
    rtengine::Color::hsv2rgb01(hue, 1.f, 1.f, red, green, blue);
    // Preserve the common RGB component when editing an existing slider preset.
    const double scale = amount * (100. - std::abs(offset));
    changed.emit(offset + (2. * red - 1.) * scale,
                 offset + (2. * green - 1.) * scale,
                 offset + (2. * blue - 1.) * scale);
    queue_draw();
}

void GradingWheel::update(double x, double y)
{
    if (dragMode == DragMode::Strength || dragMode == DragMode::Hue) {
        const double position = std::max(0., std::min(1.,
            (get_allocated_height() / 2. + radius() - y) / (2. * radius())));
        if (dragMode == DragMode::Strength) {
            amount = position;
        } else {
            // Keep the upper red endpoint distinct from the lower one.
            hue = std::min(position, 359. / 360.);
        }
        emitRgb();
        return;
    }
    const double dx = x - get_allocated_width() / 2.;
    const double dy = get_allocated_height() / 2. - y;
    hue = std::atan2(dy, dx) / tau;
    hue -= std::floor(hue);
    amount = std::min(1., std::hypot(dx, dy) / radius());
    emitRgb();
}

bool GradingWheel::on_button_press_event(GdkEventButton* event)
{
    if (event->button != 1) {
        return false;
    }
    const double cx = get_allocated_width() / 2.;
    const double cy = get_allocated_height() / 2.;
    const double r = radius();
    const bool onTrack = std::abs(event->y - cy) <= r + 10.;
    if (onTrack && std::abs(event->x - (cx - r - 20.)) <= 10.) {
        dragMode = DragMode::Strength;
    } else if (onTrack && std::abs(event->x - (cx + r + 20.)) <= 10.) {
        dragMode = DragMode::Hue;
    } else if (std::hypot(event->x - cx, event->y - cy) <= r) {
        dragMode = DragMode::Wheel;
    } else {
        return false;
    }
    grab_focus();
    if (event->type == GDK_2BUTTON_PRESS) {
        if (dragMode == DragMode::Hue) {
            hue = 0.;
        } else if (dragMode == DragMode::Strength) {
            amount = 0.;
        } else {
            amount = offset = 0.;
        }
        dragMode = DragMode::None;
        emitRgb();
    } else {
        update(event->x, event->y);
    }
    return true;
}

bool GradingWheel::on_button_release_event(GdkEventButton* event)
{
    if (event->button != 1 || dragMode == DragMode::None) {
        return false;
    }
    update(event->x, event->y);
    dragMode = DragMode::None;
    return true;
}

bool GradingWheel::on_motion_notify_event(GdkEventMotion* event)
{
    if (dragMode == DragMode::None) {
        return false;
    }
    update(event->x, event->y);
    return true;
}

bool GradingWheel::on_key_press_event(GdkEventKey* event)
{
    const double step = event->state & GDK_SHIFT_MASK ? 0.1 : 0.01;
    switch (event->keyval) {
        case GDK_KEY_Left: hue -= step; break;
        case GDK_KEY_Right: hue += step; break;
        case GDK_KEY_Up: amount = std::min(1., amount + step); break;
        case GDK_KEY_Down: amount = std::max(0., amount - step); break;
        case GDK_KEY_Home: amount = offset = 0.; break;
        default: return Gtk::DrawingArea::on_key_press_event(event);
    }
    hue -= std::floor(hue);
    emitRgb();
    return true;
}

/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <gtkmm.h>
#include <array>
#include <vector>
#include <functional>
#include <cmath>
#include <algorithm>
#include <iomanip>
#include "delayed.h"
#include "multilangmgr.h"

// Input black / gamma / white below, output black / linked gamma / white above.
// Values and the histogram use positive, gamma-encoded coordinates.
class NegativeLevelsEditor final : public Gtk::DrawingArea
{
    std::array<double, 5> values{{0., 1., 1., 0., 1.}};
    std::array<std::vector<unsigned>, 3> histograms;
    int channel = -1, active = -1, hovered = -1;
    Glib::ustring help;
    bool monochrome = false;
    bool fixedOutputRange = false;
    DelayedCall<> changed;
    double plotWidth() const { return std::max(1, get_allocated_width() - 24); }
    int parameter(int handle) const { return handle == 5 ? 1 : handle; }
    bool fixedHandle(int handle) const { return fixedOutputRange && (handle == 3 || handle == 4); }
    int hitHandle(double x, double y) const {
        if (y > 39. && y < get_allocated_height() - 42.) return -1;
        const bool output = y < get_allocated_height() / 2.;
        double distance = 18.;
        int result = -1;
        for (int i = output ? 3 : 0; i < (output ? 6 : 3); ++i) {
            const double d = std::abs(x - 12. - plotWidth() * position(i));
            if (d < distance) { distance = d; result = i; }
        }
        return result;
    }
    Glib::ustring valueText(int handle) const {
        const int p = parameter(handle);
        return p == 1 ? M("TP_RGBLEVELS_GAMMA") + " " + Glib::ustring::format(std::fixed, std::setprecision(2), values[p])
            : Glib::ustring::format(std::fixed, std::setprecision(1), values[p] * 100.) + " %";
    }
    void hover(int handle) {
        if (handle == hovered) return;
        if (help.empty()) help = get_tooltip_text();
        hovered = handle;
        if (handle >= 0) {
            const char* names[] = {"TP_NEG_UI_INPUT_BLACK", "TP_NEG_UI_INPUT_MID", "TP_NEG_UI_INPUT_WHITE",
                                   "TP_NEG_UI_OUTPUT_BLACK", "TP_NEG_UI_OUTPUT_WHITE", "TP_NEG_UI_OUTPUT_MID"};
            set_tooltip_text(M(names[handle]) + ": " + valueText(handle) + "\n"
                + M(fixedHandle(handle) ? "TP_NEG_UI_FIXED_OUTPUT"
                    : handle == 3 || handle == 4 ? "TP_NEG_UI_OUTPUT_RESET" : "TP_NEG_UI_HANDLE_RESET"));
        } else set_tooltip_text(help);
        if (get_window()) get_window()->set_cursor(Gdk::Cursor::create(get_display(),
            handle >= 0 && !fixedHandle(handle) ? Gdk::SB_H_DOUBLE_ARROW : Gdk::ARROW));
        queue_draw();
    }
    void notifyChanged() {
        if (active >= 0 && valueChanged) valueChanged(parameter(active), values[parameter(active)]);
    }
    double position(int handle) const {
        if (handle == 5) return values[3] + (values[4] - values[3]) * std::pow(0.5, 1. / values[1]);
        return handle == 1 ? values[0] + (values[2] - values[0]) * std::pow(0.5, values[1]) : values[handle];
    }
    void move(double x) {
        const double v = std::max(0., std::min(1., (x - 12.) / plotWidth()));
        if (active == 1 || active == 5) {
            const int low = active == 5 ? 3 : 0, high = active == 5 ? 4 : 2;
            const double q = std::max(1e-12, std::min(1. - 1e-12, (v - values[low]) / (values[high] - values[low])));
            const double gamma = active == 5 ? std::log(0.5) / std::log(q) : std::log(q) / std::log(0.5);
            values[1] = std::max(0.1, std::min(10., gamma));
        } else {
            const int other = active == 0 ? 2 : active == 2 ? 0 : active == 3 ? 4 : 3;
            values[active] = active == 0 || active == 3 ? std::min(v, values[other] - 0.0001) : std::max(v, values[other] + 0.0001);
        }
        queue_draw();
        changed();
    }
protected:
    bool on_draw(const Cairo::RefPtr<Cairo::Context>& cr) override {
        const double width = get_allocated_width(), height = get_allocated_height();
        const double top = 27., bottom = height - 30.;
        cr->set_source_rgb(0.09, 0.09, 0.09); cr->paint();
        cr->set_line_width(1.);
        for (int i = 0; i <= 4; ++i) {
            cr->set_source_rgba(1., 1., 1., 0.13);
            cr->move_to(12. + plotWidth() * i / 4., top); cr->line_to(12. + plotWidth() * i / 4., bottom); cr->stroke();
        }
        const double colors[3][3] = {{1., 0.3, 0.3}, {0.3, 0.9, 0.4}, {0.3, 0.55, 1.}};
        double peak = 1.;
        for (int c = 0; c < 3; ++c) if (channel < 0 || channel == c)
            for (auto v : histograms[c]) peak = std::max(peak, std::log1p(double(v)));
        for (int c = 0; c < 3; ++c) {
            if (channel >= 0 && channel != c) continue;
            const auto& h = histograms[c];
            if (h.empty()) continue;
            cr->move_to(12., bottom);
            for (int px = 0; px <= int(plotWidth()); ++px) {
                // Max-pool bins to keep narrow histogram peaks visible.
                unsigned count = 0;
                const unsigned begin = px * h.size() / (int(plotWidth()) + 1);
                const unsigned end = std::min<unsigned>(h.size(), (px + 1) * h.size() / (int(plotWidth()) + 1) + 1);
                for (unsigned i = begin; i < end; ++i) count = std::max(count, h[i]);
                cr->line_to(12. + px, bottom - (bottom - top) * std::log1p(double(count)) / peak);
            }
            cr->line_to(width - 12., bottom); cr->close_path();
            if (monochrome) cr->set_source_rgba(0.72, 0.72, 0.72, 0.65);
            else cr->set_source_rgba(colors[c][0], colors[c][1], colors[c][2], channel < 0 ? 0.35 : 0.65);
            cr->fill();
        }
        // Connect corresponding input/output handles behind their triangles.
        cr->set_source_rgba(0.8, 0.8, 0.8, 0.55);
        const int outputs[] = {3, 5, 4};
        for (int input = 0; input < 3; ++input) {
            cr->move_to(12. + plotWidth() * position(input), bottom + 2.);
            cr->line_to(12. + plotWidth() * position(outputs[input]), top - 2.);
            cr->stroke();
        }
        for (int handle = 0; handle < 6; ++handle) {
            const double x = 12. + plotWidth() * position(handle);
            const double y = handle >= 3 ? top - 2. : bottom + 2.;
            cr->move_to(x, y);
            cr->line_to(x - 6., y + (handle >= 3 ? -12. : 12.));
            cr->line_to(x + 6., y + (handle >= 3 ? -12. : 12.)); cr->close_path();
            const double shade = handle == 0 || handle == 3 ? 0.15 : handle == 1 || handle == 5 ? 0.5 : 0.95;
            const bool fixed = fixedOutputRange && (handle == 3 || handle == 4);
            cr->set_source_rgba(shade, shade, shade, fixed ? .45 : 1.); cr->fill_preserve();
            const double border = hovered == handle && !fixed ? .98 : fixed ? .4 : .7;
            cr->set_source_rgb(active == handle ? 1. : border, border, active == handle ? .2 : border); cr->stroke();
        }
        const int inspect = active >= 0 ? active : hovered;
        if (inspect >= 0) {
            auto label = create_pango_layout(valueText(inspect));
            int labelWidth, labelHeight;
            label->get_pixel_size(labelWidth, labelHeight);
            const double x = std::max(12., std::min(width - labelWidth - 12.,
                12. + plotWidth() * position(inspect) - labelWidth / 2.));
            const double y = inspect >= 3 ? top + 5. : bottom - labelHeight - 5.;
            cr->set_source_rgba(.08, .08, .08, .94);
            cr->rectangle(x - 4., y - 2., labelWidth + 8., labelHeight + 4.); cr->fill();
            cr->set_source_rgb(.94, .94, .94); cr->move_to(x, y);
            label->show_in_cairo_context(cr);
        }
        return true;
    }
    bool on_button_press_event(GdkEventButton* event) override {
        if (event->button != 1) return false;
        const bool output = event->y < get_allocated_height() / 2.;
        double distance = 18.; active = -1;
        for (int i = output ? 3 : 0; i < (output ? 6 : 3); ++i) {
            if (fixedOutputRange && (i == 3 || i == 4)) continue;
            const double d = std::abs(event->x - 12. - plotWidth() * position(i));
            if (d < distance) { distance = d; active = i; }
        }
        if (active < 0) return false;
        if (event->type == GDK_2BUTTON_PRESS) {
            const int handle = parameter(active);
            active = -1;
            changed.cancel();
            if (resetRequested) resetRequested(handle);
            queue_draw();
            return true;
        }
        grab_focus(); return true;
    }
    bool on_motion_notify_event(GdkEventMotion* event) override {
        if (active < 0) { hover(hitHandle(event->x, event->y)); return hovered >= 0; }
        move(event->x); return true;
    }
    bool on_leave_notify_event(GdkEventCrossing* event) override {
        hover(-1);
        return Gtk::DrawingArea::on_leave_notify_event(event);
    }
    bool on_button_release_event(GdkEventButton* event) override {
        if (event->button != 1 || active < 0) return false;
        move(event->x); changed.cancel();
        notifyChanged();
        active = -1; queue_draw(); return true;
    }
public:
    std::function<void(int, double)> valueChanged;
    std::function<void(int)> resetRequested;
    NegativeLevelsEditor() : changed([this]() { notifyChanged(); }, 16, 40) {
        set_size_request(180, 165);
        set_hexpand(true); set_can_focus(true);
        add_events(Gdk::BUTTON_PRESS_MASK | Gdk::BUTTON_RELEASE_MASK | Gdk::POINTER_MOTION_MASK | Gdk::LEAVE_NOTIFY_MASK);
    }
    ~NegativeLevelsEditor() override { changed.cancel(); }
    void setValues(const std::array<double, 5>& v, int c, bool mono = false) {
        values = v; channel = c; monochrome = mono; queue_draw();
    }
    void setHistograms(const std::array<std::vector<unsigned>, 3>& h) { histograms = h; queue_draw(); }
    void setFixedOutputRange(bool fixed) { fixedOutputRange = fixed; queue_draw(); }
};

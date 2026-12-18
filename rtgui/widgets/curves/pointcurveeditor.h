/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <gtkmm.h>
#include <algorithm>
#include <functional>
#include "delayed.h"
#include "guiutils.h"
#include "rtscalable.h"
#include "rtengine/pointcurves.h"

enum class PointCurveEdit { Selection, Preview, Commit, Cancel };

class PointCurveEditor final : public Gtk::DrawingArea {
    std::vector<double> curve{DCT_Spline, 0., 0., 1., 1.};
    std::vector<double> beforeDrag;
    int channel = 0, selected = -1, hovered = -1;
    bool dragging = false, moved = false;
    DelayedCall<> pending;
    double pad() const { return RTScalable::scalePixelSize(18); }
    double width() const { return std::max(1., get_allocated_width() - 2. * pad()); }
    double height() const { return std::max(1., get_allocated_height() - 2. * pad()); }
    double px(int i) const { return pad() + curve[1 + i * 2] * width(); }
    double py(int i) const { return pad() + (1. - curve[2 + i * 2]) * height(); }
    int count() const { return (curve.size() - 1) / 2; }
    int hit(double x, double y) const {
        int result = -1;
        double distance = RTScalable::scalePixelSize(10);
        for (int i = 0; i < count(); ++i) {
            const double d = std::hypot(x - px(i), y - py(i));
            if (d < distance) { result = i; distance = d; }
        }
        return result;
    }
    void notify(PointCurveEdit phase) { if (edited) edited(phase); }
    void move(double x, double y) {
        if (selected < 0) return;
        const double low = selected > 0 ? curve[1 + 2 * (selected - 1)] + 0.0001 : 0.;
        const double high = selected + 1 < count() ? curve[1 + 2 * (selected + 1)] - 0.0001 : 1.;
        const double newX = std::max(low, std::min(high, (x - pad()) / width()));
        const double newY = std::max(0., std::min(1., 1. - (y - pad()) / height()));
        if (newX == curve[1 + 2 * selected] && newY == curve[2 + 2 * selected]) return;
        curve[1 + 2 * selected] = newX; curve[2 + 2 * selected] = newY;
        moved = true; queue_draw(); pending();
    }
    void removeSelected() {
        if (selected <= 0 || selected >= count() - 1) return;
        curve.erase(curve.begin() + 1 + selected * 2, curve.begin() + 3 + selected * 2);
        selected = hovered = -1; pending.cancel(); queue_draw(); notify(PointCurveEdit::Commit);
    }
protected:
    bool on_draw(const Cairo::RefPtr<Cairo::Context>& cr) override {
        const double left = pad(), top = pad(), w = width(), h = height();
        cr->set_source_rgb(.10, .10, .10); cr->paint();
        cr->set_line_width(1.);
        for (int i = 0; i <= 4; ++i) {
            cr->set_source_rgba(1., 1., 1., i == 0 || i == 4 ? .25 : .10);
            cr->move_to(left + w * i / 4., top); cr->line_to(left + w * i / 4., top + h);
            cr->move_to(left, top + h * i / 4.); cr->line_to(left + w, top + h * i / 4.); cr->stroke();
        }
        cr->set_source_rgba(1., 1., 1., .22); cr->set_dash(std::vector<double>{3., 4.}, 0.);
        cr->move_to(left, top + h); cr->line_to(left + w, top); cr->stroke(); cr->unset_dash();
        const double colors[4][3] = {{.92,.92,.92},{1.,.36,.34},{.36,.85,.45},{.34,.60,1.}};
        rtengine::DiagonalCurve spline(curve);
        cr->save(); cr->rectangle(left, top, w, h); cr->clip();
        cr->set_source_rgb(colors[channel][0], colors[channel][1], colors[channel][2]);
        cr->set_line_width(RTScalable::scalePixelSize(2));
        for (int i = 0; i <= int(w); ++i) {
            const double x = double(i) / std::max(1, int(w));
            const double y = top + (1. - spline.getVal(x)) * h;
            if (!i) cr->move_to(left, y); else cr->line_to(left + x * w, y);
        }
        cr->stroke(); cr->restore();
        for (int i = 0; i < count(); ++i) {
            cr->arc(px(i), py(i), RTScalable::scalePixelSize(i == selected || i == hovered ? 5 : 4), 0., 2. * M_PI);
            cr->set_source_rgb(i == selected ? .95 : .14, i == selected ? .95 : .14, i == selected ? .95 : .14);
            cr->fill_preserve(); cr->set_line_width(1.5);
            cr->set_source_rgb(colors[channel][0], colors[channel][1], colors[channel][2]); cr->stroke();
        }
        return true;
    }
    bool on_button_press_event(GdkEventButton* e) override {
        if (e->button == 3) { selected = hit(e->x, e->y); removeSelected(); return true; }
        if (e->button != 1) return false;
        grab_focus(); selected = hit(e->x, e->y);
        if (e->type == GDK_2BUTTON_PRESS) {
            dragging = false; pending.cancel();
            if (selected >= 0) {
                if (selected == 0) curve[1] = 0.;
                if (selected == count() - 1) curve[1 + 2 * selected] = 1.;
                curve[2 + 2 * selected] = curve[1 + 2 * selected];
                queue_draw(); notify(PointCurveEdit::Commit);
            }
            return true;
        }
        beforeDrag = curve; moved = false;
        if (selected < 0) {
            const double x = (e->x - pad()) / width();
            const double y = 1. - (e->y - pad()) / height();
            if (x <= curve[1] || x >= curve[curve.size() - 2] || y < 0. || y > 1. || count() >= 128) return false;
            selected = 1;
            while (selected < count() && curve[1 + 2 * selected] < x) ++selected;
            if (x - curve[1 + 2 * (selected - 1)] < .0001 || curve[1 + 2 * selected] - x < .0001) { selected = -1; return true; }
            curve.insert(curve.begin() + 1 + selected * 2, {x, y}); moved = true;
        }
        dragging = true; queue_draw(); notify(PointCurveEdit::Selection); return true;
    }
    bool on_motion_notify_event(GdkEventMotion* e) override {
        if (dragging) move(e->x, e->y);
        else {
            const int next = hit(e->x, e->y);
            if (next != hovered) { hovered = next; queue_draw(); }
            if (get_window()) get_window()->set_cursor(Gdk::Cursor::create(get_display(), next >= 0 ? Gdk::FLEUR : Gdk::CROSSHAIR));
        }
        return true;
    }
    bool on_button_release_event(GdkEventButton* e) override {
        if (e->button != 1 || !dragging) return false;
        // A click selects a point without rounding its existing coordinates.
        pending.cancel(); dragging = false;
        notify(moved && curve != beforeDrag ? PointCurveEdit::Commit : PointCurveEdit::Cancel);
        queue_draw(); return true;
    }
    bool on_leave_notify_event(GdkEventCrossing* e) override {
        hovered = -1; queue_draw(); return Gtk::DrawingArea::on_leave_notify_event(e);
    }
    bool on_key_press_event(GdkEventKey* e) override {
        if (e->keyval == GDK_KEY_Escape && dragging) {
            pending.cancel(); curve = beforeDrag; dragging = false; selected = -1; queue_draw(); notify(PointCurveEdit::Cancel); return true;
        }
        if (e->keyval == GDK_KEY_Delete || e->keyval == GDK_KEY_BackSpace) { removeSelected(); return true; }
        if (selected < 0) return false;
        const double step = (e->state & GDK_SHIFT_MASK ? 10. : 1.) / 255.;
        double x = curve[1 + 2 * selected], y = curve[2 + 2 * selected];
        if (e->keyval == GDK_KEY_Left) x -= step;
        else if (e->keyval == GDK_KEY_Right) x += step;
        else if (e->keyval == GDK_KEY_Up) y += step;
        else if (e->keyval == GDK_KEY_Down) y -= step;
        else return false;
        move(pad() + x * width(), pad() + (1. - y) * height()); pending.cancel(); notify(PointCurveEdit::Commit); return true;
    }
public:
    std::function<void(PointCurveEdit)> edited;
    PointCurveEditor() : pending([this]() { notify(PointCurveEdit::Preview); }, 16, 40) {
        set_size_request(RTScalable::scalePixelSize(180), RTScalable::scalePixelSize(230));
        set_hexpand(true); set_can_focus(true);
        add_events(Gdk::BUTTON_PRESS_MASK | Gdk::BUTTON_RELEASE_MASK | Gdk::POINTER_MOTION_MASK | Gdk::LEAVE_NOTIFY_MASK | Gdk::KEY_PRESS_MASK);
    }
    ~PointCurveEditor() override { pending.cancel(); }
    void setCurve(const std::vector<double>& value, int color) {
        pending.cancel(); curve = rtengine::safePointCurve(value); channel = color;
        selected = hovered = -1; dragging = false; queue_draw();
    }
    const std::vector<double>& getCurve() const { return curve; }
    bool getPoint(double& x, double& y) const {
        if (selected < 0) return false;
        x = curve[1 + selected * 2]; y = curve[2 + selected * 2]; return true;
    }
    void setPoint(double x, double y) {
        if (selected < 0) return;
        move(pad() + x * width(), pad() + (1. - y) * height()); pending.cancel(); notify(PointCurveEdit::Commit);
    }
};

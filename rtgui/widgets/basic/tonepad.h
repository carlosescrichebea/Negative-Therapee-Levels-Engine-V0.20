/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <gtkmm.h>
#include <functional>
#include "delayed.h"

// A view of the existing exposure controls, with no image-processing state.
class TonePad final : public Gtk::DrawingArea
{
    int brightness = 0, contrast = 0;
    bool dragging = false, moved = false;
    bool colorMode = false;
    bool keyAccumulating = false;
    int keyVertical = 0, keyHorizontal = 0;
    enum class DragAxis { Free, Pending, Horizontal, Vertical };
    DragAxis dragAxis = DragAxis::Free;
    double offsetX = 0., offsetY = 0.;
    double pointerX = 0., pointerY = 0.;
    DelayedCall<> pending;
    double margin() const;
    double width() const;
    double height() const;
    double pointX() const;
    double pointY() const;
    void move(double x, double y, bool constrain);
    void finish();
    void reset();
protected:
    bool on_draw(const Cairo::RefPtr<Cairo::Context>& cr) override;
    bool on_button_press_event(GdkEventButton* event) override;
    bool on_button_release_event(GdkEventButton* event) override;
    bool on_motion_notify_event(GdkEventMotion* event) override;
    bool on_key_press_event(GdkEventKey* event) override;
    bool grabBroken(GdkEventGrabBroken* event);
public:
    TonePad();
    std::function<void(int, int, bool)> changed;
    std::function<void()> resetRequested;
    void setValues(int bright, int contr, bool keepGesture = false);
    void setColorMode();
    bool isDragging() const { return dragging; }
    void stop();
};

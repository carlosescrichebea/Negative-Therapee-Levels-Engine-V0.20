/* This file is part of RawTherapee, licensed under GPLv3 or later. */
#pragma once

#include <gtkmm.h>

// A hue/strength control for the existing signed RGB color balance channels.
class GradingWheel final : public Gtk::DrawingArea
{
public:
    GradingWheel();
    void setRgb(double red, double green, double blue);
    sigc::signal<void, double, double, double> changed;

protected:
    bool on_draw(const Cairo::RefPtr<Cairo::Context>& cr) override;
    bool on_button_press_event(GdkEventButton* event) override;
    bool on_button_release_event(GdkEventButton* event) override;
    bool on_motion_notify_event(GdkEventMotion* event) override;
    bool on_key_press_event(GdkEventKey* event) override;

private:
    void update(double x, double y);
    void emitRgb();
    double radius() const;
    double hue = 0.;
    double amount = 0.;
    double offset = 0.;
    enum class DragMode { None, Wheel, Strength, Hue };
    DragMode dragMode = DragMode::None;
    Cairo::RefPtr<Cairo::ImageSurface> background;
    int backgroundSize = 0;
};

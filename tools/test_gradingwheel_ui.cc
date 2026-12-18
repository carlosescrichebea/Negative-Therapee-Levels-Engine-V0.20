// Link with the GUI target objects except main.cc.o. Optional argument: preview PNG.
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <gtkmm.h>
#include "rtgui/widgets/basic/gradingwheel.h"

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

int main(int argc, char** argv)
{
    Gtk::Main gtk(argc, argv);
    auto css = Gtk::CssProvider::create();
    css->load_from_path("rtdata/themes/TooWaGrey - Dark.css");
    Gtk::StyleContext::add_provider_for_screen(Gdk::Screen::get_default(), css,
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    Gtk::OffscreenWindow window;
    GradingWheel wheel;
    window.add(wheel);
    window.show_all();
    while (Gtk::Main::events_pending()) Gtk::Main::iteration();
    CHECK(wheel.get_allocated_width() >= 280);
    CHECK(wheel.get_allocated_height() >= 264);
    std::array<double, 3> rgb{};
    int changes = 0;
    wheel.changed.connect([&](double r, double g, double b) {
        rgb = {{std::round(r), std::round(g), std::round(b)}};
        wheel.setRgb(rgb[0], rgb[1], rgb[2]); // Match the panel's integer RGB sliders.
        ++changes;
    });
    const auto event = [&](GdkEventType type, double x, double y) {
        GdkEvent* e = gdk_event_new(type);
        e->any.window = GDK_WINDOW(g_object_ref(wheel.get_window()->gobj()));
        e->any.send_event = true;
        gdk_event_set_device(e, gdk_display_get_default_seat(gdk_display_get_default())
                                   ? gdk_seat_get_pointer(gdk_display_get_default_seat(gdk_display_get_default())) : nullptr);
        if (type == GDK_MOTION_NOTIFY) {
            e->motion.x = x; e->motion.y = y; e->motion.state = GDK_BUTTON1_MASK;
        } else {
            e->button.button = 1; e->button.x = x; e->button.y = y;
        }
        gtk_widget_event(GTK_WIDGET(wheel.gobj()), e);
        gdk_event_free(e);
    };
    // For the requested 280x264 control: disc centered at (140,132), radius 108.
    event(GDK_BUTTON_PRESS, 194., 132.);
    event(GDK_BUTTON_RELEASE, 194., 132.);
    CHECK(rgb[0] == 50. && rgb[1] == -50. && rgb[2] == -50.);
    // Left rail changes strength while keeping red selected.
    event(GDK_BUTTON_PRESS, 12., 78.);
    event(GDK_BUTTON_RELEASE, 12., 78.);
    CHECK(rgb[0] == 75. && rgb[1] == -75. && rgb[2] == -75.);
    // Right rail changes hue while keeping the same strength (cyan at midpoint).
    event(GDK_BUTTON_PRESS, 268., 132.);
    event(GDK_BUTTON_RELEASE, 268., 132.);
    CHECK(rgb[0] == -75. && rgb[1] == 75. && rgb[2] == 75.);
    // Drag beyond either rail clamps the value and stops when the button is released.
    event(GDK_BUTTON_PRESS, 12., 132.);
    event(GDK_MOTION_NOTIFY, 12., -50.);
    event(GDK_BUTTON_RELEASE, 12., -50.);
    CHECK(rgb[0] == -100. && rgb[1] == 100. && rgb[2] == 100.);
    const int afterRelease = changes;
    event(GDK_MOTION_NOTIFY, 12., 200.);
    CHECK(changes == afterRelease);
    // Upper hue endpoint must remain near red despite integer RGB round-tripping.
    event(GDK_BUTTON_PRESS, 268., 24.);
    event(GDK_BUTTON_RELEASE, 268., 24.);
    CHECK(rgb[0] == 100. && rgb[1] == -100. && rgb[2] > -100.);
    // Double-clicking hue resets only hue, preserving strength.
    event(GDK_2BUTTON_PRESS, 268., 132.);
    CHECK(rgb[0] == 100. && rgb[1] == -100. && rgb[2] == -100.);
    // Common RGB offset loaded from an old profile survives strength changes.
    wheel.setRgb(80., -20., -20.);
    event(GDK_BUTTON_PRESS, 12., 240.);
    event(GDK_BUTTON_RELEASE, 12., 240.);
    CHECK(rgb[0] == 30. && rgb[1] == 30. && rgb[2] == 30.);
    // Full wheel reset also clears that offset.
    event(GDK_2BUTTON_PRESS, 140., 132.);
    CHECK(rgb[0] == 0. && rgb[1] == 0. && rgb[2] == 0.);
    const int beforeCorner = changes;
    event(GDK_BUTTON_PRESS, 50., 35.);
    CHECK(changes == beforeCorner);
    if (argc == 2) {
        wheel.setRgb(-45., 45., 45.);
        for (int i = 0; i < 10; ++i) {
            while (Gtk::Main::events_pending()) Gtk::Main::iteration();
            g_usleep(10000);
        }
        CHECK(window.get_pixbuf());
        window.get_pixbuf()->save(argv[1], "png");
    }
    window.remove();
    std::cout << "Larger wheel: independent side handles, clamping, release, reset and RGB offset checks passed\n";
}

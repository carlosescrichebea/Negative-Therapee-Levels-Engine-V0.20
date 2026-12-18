// Link with GUI objects except main.cc.o. Arguments: resources, preview directory.
#include <iostream>
#include <stdexcept>
#include <gtkmm.h>
#include "rtgui/options.h"
#include "rtgui/rtimage.h"
#include "rtgui/widgets/basic/adjuster.h"
#include "rtgui/widgets/basic/slidercolors.h"

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

MyHScale* scaleIn(Gtk::Container& parent)
{
    for (auto child : parent.get_children()) {
        if (auto scale = dynamic_cast<MyHScale*>(child)) return scale;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto scale = scaleIn(*group)) return scale;
    }
    return nullptr;
}

void renderFrame()
{
    for (int i = 0; i < 10; ++i) {
        while (Gtk::Main::events_pending()) Gtk::Main::iteration();
        g_usleep(10000);
    }
}

int main(int argc, char** argv)
{
    CHECK(argc == 3);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]);
    Options::load();
    Gtk::OffscreenWindow window;
    Gtk::Box box(Gtk::ORIENTATION_VERTICAL, 6);
    window.set_default_size(380, -1);
    window.add(box);
    Adjuster temperature("Azul — Amarillo", -100., 100., 1., 0.,
        Gtk::manage(new RTImage("circle-blue-small")), Gtk::manage(new RTImage("circle-yellow-small")));
    Adjuster correction("Cian — Rojo", -100., 100., 1., 0.,
        Gtk::manage(new RTImage("circle-red-cyan-small")), Gtk::manage(new RTImage("circle-cyan-red-small")));
    Adjuster levels("Luminosidad", -100., 100., 1., 0.);
    levels.setSliderGradient(slidercolors::luminance());
    Adjuster disabled("Control desactivado", -100., 100., 1., 0.,
        Gtk::manage(new RTImage("circle-blue-small")), Gtk::manage(new RTImage("circle-yellow-small")));
    disabled.set_sensitive(false);
    Adjuster saturation("Saturación / intensidad", -100., 100., 1., 0.);
    saturation.setSaturationGradient();
    for (auto control : {&temperature, &correction, &levels, &disabled, &saturation}) box.pack_start(*control, Gtk::PACK_SHRINK);
    window.show_all();
    auto scale = scaleIn(temperature);
    CHECK(scale && scale->get_style_context()->has_class("gradient-track"));
    CHECK(slidercolors::forEndpoints("circle-multicolor-small", "circle-red-green-small").empty());
    auto cyan = slidercolors::forEndpoints("circle-red-cyan-small", "circle-cyan-red-small");
    CHECK(cyan.front().g > cyan.front().r && cyan.front().b > cyan.front().r);
    CHECK(cyan.back().r > cyan.back().g && cyan.back().r > cyan.back().b);
    const char* themes[] = {"RawTherapee", "RawTherapee - Legacy", "TooWaBlue", "TooWaBlue - Bright", "TooWaBlue - Dark",
                           "TooWaGrey", "TooWaGrey - Average Surround", "TooWaGrey - Bright", "TooWaGrey - Dark"};
    Glib::RefPtr<Gtk::CssProvider> previous;
    for (auto theme : themes) {
        if (previous) Gtk::StyleContext::remove_provider_for_screen(Gdk::Screen::get_default(), previous);
        auto provider = Gtk::CssProvider::create();
        provider->load_from_path(Glib::build_filename(argv[1], "themes", std::string(theme) + ".css"));
        // Preferences use USER priority: test the same live-theme replacement.
        Gtk::StyleContext::add_provider_for_screen(Gdk::Screen::get_default(), provider, GTK_STYLE_PROVIDER_PRIORITY_USER);
        previous = provider;
        renderFrame();
        const auto image = window.get_pixbuf();
        CHECK(image);
        int sx, sy;
        CHECK(scale->translate_coordinates(window, 0, 0, sx, sy));
        const auto coloredAt = [&](double position, bool blue) {
            const int x = sx + int(scale->get_allocated_width() * position);
            const int centerY = sy + scale->get_allocated_height() / 2;
            for (int y = std::max(0, centerY - 5); y <= std::min(image->get_height() - 1, centerY + 5); ++y) {
                const auto p = image->get_pixels() + image->get_rowstride() * y + image->get_n_channels() * x;
                if (blue ? (p[2] > p[0] + 35) : (p[0] > p[2] + 35 && p[1] > p[2] + 35)) return true;
            }
            return false;
        };
        CHECK(coloredAt(0.2, true) && coloredAt(0.8, false));
        auto saturationScale = scaleIn(saturation);
        CHECK(saturationScale && saturationScale->translate_coordinates(window, 0, 0, sx, sy));
        const int colorX = sx + int(saturationScale->get_allocated_width() * 0.8);
        const int colorY = sy + saturationScale->get_allocated_height() / 2;
        bool hasColor = false;
        for (int y = colorY - 3; y <= colorY + 3; ++y) {
            const auto p = image->get_pixels() + image->get_rowstride() * y + image->get_n_channels() * colorX;
            hasColor = hasColor || std::max({p[0], p[1], p[2]}) - std::min({p[0], p[1], p[2]}) > 45;
        }
        CHECK(hasColor);
        CHECK(temperature.getValue() == 0.);
        image->save(Glib::build_filename(argv[2], std::string(theme) + ".png"), "png");
        std::cout << "PASS: " << theme << '\n';
    }
    // Drawing guides must not change limits, slider mapping or numeric values.
    temperature.setDelay(0);
    scale->set_value(25.);
    CHECK(temperature.getValue() == 25.);
    temperature.setValue(-45.);
    CHECK(temperature.getValue() == -45.);
    window.remove();
    std::cout << "Color sliders: all shipped themes, theme switching, cyan correction and numeric behavior passed\n";
}

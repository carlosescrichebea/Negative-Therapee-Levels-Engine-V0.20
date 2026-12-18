// Link with the GUI target objects except main.cc.o. Place inside Contents/MacOS
// (or build/Release/MacOS), then run from another working directory or via a symlink.
#include <iostream>
#include <stdexcept>
#include <giomm.h>
#include <glibmm/miscutils.h>
#include "rtgui/config.h"
#include "rtgui/pathutils.h"
#include "rtgui/options.h"
#include "rtgui/multilangmgr.h"

int main()
{
#if defined(__APPLE__) && defined(BUILD_BUNDLE) && !defined(OSX_DEV_BUILD)
    Gio::init();
    App::get().setArgv0(Glib::build_filename(macOSExecutableDirectory(), DATA_SEARCH_PATH));
    App::get().setCreditsPath(Glib::build_filename(macOSExecutableDirectory(), CREDITS_SEARCH_PATH));
    App::get().setLicensePath(Glib::build_filename(macOSExecutableDirectory(), LICENCE_SEARCH_PATH));
    Options::load(true);
    const char* keys[] = {"TP_COLORMIXER_RED", "TP_COLORMIXER_ORANGE", "TP_COLORMIXER_YELLOW",
                         "TP_COLORMIXER_GREEN", "TP_COLORMIXER_AQUA", "TP_COLORMIXER_BLUE",
                         "TP_COLORMIXER_PURPLE", "TP_COLORMIXER_MAGENTA"};
    const char* expected[] = {"Rojo", "Naranja", "Amarillo", "Verde", "Cian", "Azul", "Púrpura", "Magenta"};
    for (int i = 0; i < 8; ++i) {
        if (M(keys[i]) != expected[i]) {
            throw std::runtime_error(std::string("Translation failed: ") + keys[i] + " = " + M(keys[i]));
        }
    }
    if (M("TP_COLORMIXER_VALUE") != "Luminosidad" || M("GENERAL_RESET") == "GENERAL_RESET") {
        throw std::runtime_error("Bundled translation resources were not loaded");
    }
    std::cout << "Bundled translations loaded from " << App::get().argv0() << '\n';
#endif
}

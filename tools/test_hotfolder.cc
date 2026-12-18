/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <giomm.h>
#include <glibmm/keyfile.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>
#include <glibmm/fileutils.h>
#include "rtgui/options.h"
#include "rtgui/cachemanager.h"
#include "rtgui/hotfolder.h"
#include "rtgui/thumbnail.h"
#include "rtengine/negativeconversion.h"
#define CHECK(x)                                             \
    do {                                                     \
        if (!(x)) {                                          \
            std::cerr << #x << " line " << __LINE__ << '\n'; \
            std::abort();                                    \
        }                                                    \
    } while (false)
void drain()
{
    while (Gtk::Main::events_pending())
        Gtk::Main::iteration(false);
}
template <class F>
void waitFor(F ready, int seconds = 45)
{
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (!ready() && std::chrono::steady_clock::now() < end) {
        drain();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    drain();
    CHECK(ready());
}
int main(int argc, char **argv)
{
    CHECK(argc == 4);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]);
    Options::load();
    cacheMgr->init();
    const std::string root = argv[3], state = Glib::build_filename(root, "state"), captures = Glib::build_filename(root, "captures");
    g_mkdir_with_parents(captures.c_str(), 0700);
    std::string raw = Glib::file_get_contents(argv[2]);
    auto write = [&](const std::string &name) {auto path=Glib::build_filename(captures,name);Glib::file_set_contents(path,raw);return path; };
    const auto old = write("existing.dng");
    HotfolderSettings settings;
    settings.settleSeconds = .3;
    auto &n = settings.params.negativeLevels;
    n.autoBrightness = true;
    n.autoRGBBalance = true;
    n.autoPositiveColor = true;
    n.preserveRange = true;
    n.autoFrontier = true;
    n.autoMicrocontrast = true;
    n.autoImpulseDenoise = true;
    n.autoDenoise = true;
    n.autoSharpening = true;
    settings.params.sharpening.enabled = false;
    settings.params.sharpening.amount = 147;
    settings.params.sharpening.radius = .81;
    settings.params.raw.colorNeutralization.enabled = true;
    settings.params.raw.colorNeutralization.neutralization = 55.;
    settings.params.raw.colorNeutralization.compression = 65.;
    settings.params.raw.colorNeutralization.skinEnabled = true;
    n.border = 5.;
    std::vector<HotfolderResult> completed;
    {
        HotfolderController controller(state);
        auto connection = controller.updated.connect([&] {for(auto r:controller.takeResults()){
  if(!controller.current(r))continue;
  std::string error;bool ok=HotfolderController::publish(r,error);
  if(!ok)std::cerr<<r.path<<": "<<error<<'\n';CHECK(ok);
  controller.complete(r,true);completed.push_back(std::move(r));
 } });
        CHECK(controller.start(captures, settings));
        CHECK(!controller.holds(old));
        const auto first = write("capture-01.dng");
        CHECK(controller.holds(first));
        waitFor([&] { return !completed.empty() || controller.status().errors > 0; });
        if (completed.empty()) std::cerr << controller.status().message << '\n';
        CHECK(completed.size() == 1);
        auto p = completed.front().params;
        CHECK(p.negativeLevels.enabled && p.negativeLevels.hasAuto && p.negativeLevels.hasRawWBReference && !p.negativeLevels.rawWBReferencePending);
        CHECK(p.negativeLevels.preserveRange);
        CHECK(p.negativeLevels.frontierEnabled && p.negativeLevels.frontierStrength == 25.);
        CHECK(p.sharpenMicro.enabled && p.impulseDenoise.enabled && p.dirpyrDenoise.enabled);
        CHECK(p.negativeLevels.autoSharpening && p.sharpening.enabled && p.sharpening.amount == 147 && p.sharpening.radius == .81);
        CHECK(p.raw.colorNeutralization.enabled && !p.raw.colorNeutralization.skinEnabled);
        CHECK(p.raw.colorNeutralization.neutralization == 50. && p.raw.colorNeutralization.compression == 15.);
        CHECK(p.negativeLevels.lastAutoGamma == p.negativeLevels.gamma);
        rtengine::procparams::ProcParams saved;
        CHECK(saved.load(first + ".pp3") == 0);
        CHECK(saved == p);
        CHECK(Glib::file_get_contents(first) == raw && !Glib::file_test(old + ".pp3", Glib::FILE_TEST_EXISTS));
        CHECK(!controller.holds(first));
        // Pausing preserves discovery and each capture's original mode.
        controller.pause(true);
        const auto color = write("capture-02.dng");
        waitFor([&] { return controller.status().pending == 1; });
        settings.monochrome = true;
        settings.params.negativeLevels.autoPositiveColor = false;
        controller.configure(settings);
        const auto mono = write("capture-03.dng");
        waitFor([&] { return controller.status().pending == 2; });
        CHECK(completed.size() == 1);
        controller.pause(false);
        waitFor([&] { return completed.size() == 3 || controller.status().errors > 0; });
        CHECK(completed.size() == 3 && completed[1].path == color && completed[2].path == mono);
        CHECK(!completed[1].params.negativeLevels.monochrome && completed[2].params.negativeLevels.monochrome);
        CHECK(completed[1].params.raw.colorNeutralization.enabled&&!completed[2].params.raw.colorNeutralization.enabled);
        CHECK(completed[2].params.blackwhite.enabled && !completed[2].params.negativeLevels.frontierEnabled);
        // Own sidecars and accompanying JPEG/XMP files never trigger conversions.
        Glib::file_set_contents(Glib::build_filename(captures, "capture-04.jpg"), "not a raw");
        Glib::file_set_contents(Glib::build_filename(captures, "capture-04.xmp"), "metadata");
        const auto edited = write("edited.dng");
        Glib::file_set_contents(edited + ".pp3", "user profile");
        waitFor([&] { return controller.status().skipped == 1; });
        CHECK(Glib::file_get_contents(edited + ".pp3") == "user profile");
        // Persist an unprocessed capture, then resume it after a clean shutdown.
        controller.pause(true);
        const auto empty = Glib::build_filename(captures, "empty.dng");
        Glib::file_set_contents(empty, "");
        waitFor([&] { return controller.status().waiting == 1; });
        CHECK(Gio::File::create_for_path(empty)->remove());
        waitFor([&] { return controller.status().skipped == 2; });
        write("pending.dng");
        waitFor([&] { return controller.status().pending == 1; });
        write("aaa-pending.dng");
        waitFor([&] { return controller.status().pending == 2; });
        controller.shutdown();
        connection.disconnect();
    }
    completed.clear();
    {
        const auto other = Glib::build_filename(root, "other");
        g_mkdir_with_parents(other.c_str(), 0700);
        HotfolderController incorrect(state);
        CHECK(!incorrect.start(other, settings, true));
        incorrect.shutdown();
        Glib::KeyFile journal;
        journal.load_from_file(Glib::build_filename(state, "pending.ini"));
        CHECK(journal.get_string("Session", "Folder") == captures && journal.get_string_list("Session", "Pending").size() == 2);
    }
    {
        HotfolderController resumed(state);
        auto connection = resumed.updated.connect([&] {for(auto r:resumed.takeResults()){
  std::string error;CHECK(HotfolderController::publish(r,error));resumed.complete(r,true);completed.push_back(std::move(r));
 } });
        CHECK(resumed.start(captures, settings, true));
        waitFor([&] { return completed.size() == 2 || resumed.status().errors > 0; });
        CHECK(completed.size() == 2 && Glib::path_get_basename(completed[0].path) == "pending.dng");
        CHECK(Glib::path_get_basename(completed[1].path) == "aaa-pending.dng");
        CHECK(completed[0].params.negativeLevels.monochrome);
        resumed.shutdown();
        connection.disconnect();
    }
    completed.clear();
    const auto importState = Glib::build_filename(root, "import-state");
    auto importSettings = settings;
    importSettings.autoConvert = false;
    importSettings.params.negativeLevels.enabled = true;
    importSettings.params.toneCurve.expcomp = 3.;
    auto collect = [&](HotfolderController &controller) {
        return controller.updated.connect([&controller, &completed] {
            for (auto &r : controller.takeResults()) {
                std::string error;
                CHECK(HotfolderController::publish(r, error));
                controller.complete(r, true);
                completed.push_back(std::move(r));
            }
        });
    };
    {
        HotfolderController importer(importState);
        auto connection = collect(importer);
        CHECK(importer.start(captures, importSettings));
        const auto plain = write("import.dng");
        waitFor([&] { return completed.size() == 1; });
        CHECK(!completed[0].converted && completed[0].source && !completed[0].pixels);
        CHECK(completed[0].params == completed[0].original && !completed[0].params.negativeLevels.enabled);
        CHECK(completed[0].params.toneCurve.expcomp != 3.);
        CHECK(Glib::file_get_contents(plain) == raw && !Glib::file_test(plain + ".pp3", Glib::FILE_TEST_EXISTS));
        // Existing adjustments are permitted and never overwritten in import mode.
        const auto suppliedPath = Glib::build_filename(captures, "import-profile.dng");
        rtengine::procparams::ProcParams supplied;
        supplied.toneCurve.expcomp = .75;
        CHECK(supplied.save(suppliedPath + ".pp3") == 0);
        const auto sidecar = Glib::file_get_contents(suppliedPath + ".pp3");
        write("import-profile.dng");
        waitFor([&] { return completed.size() == 2; });
        CHECK(!completed[1].converted && completed[1].params.toneCurve.expcomp == .75);
        CHECK(Glib::file_get_contents(suppliedPath + ".pp3") == sidecar);
        importer.pause(true);
        write("pending-import.dng");
        waitFor([&] { return importer.status().pending == 1; });
        importSettings.autoConvert = true;
        importer.configure(importSettings);
        write("pending-convert.dng");
        waitFor([&] { return importer.status().pending == 2; });
        importer.shutdown();
        connection.disconnect();
    }
    completed.clear();
    {
        HotfolderController resumed(importState);
        auto connection = collect(resumed);
        CHECK(resumed.start(captures, settings, true));
        waitFor([&] { return completed.size() == 2; });
        CHECK(!completed[0].converted && completed[1].converted);
        CHECK(!Glib::file_test(completed[0].path + ".pp3", Glib::FILE_TEST_EXISTS));
        CHECK(completed[1].params.negativeLevels.enabled && Glib::file_test(completed[1].path + ".pp3", Glib::FILE_TEST_EXISTS));
        resumed.shutdown();
        connection.disconnect();
    }
    std::cout << "PASS: RAW decoding/conversion/import, native Auto tools, atomic PP3, FIFO, unchanged import profiles, per-capture mode and persisted mixed-mode resume\n";
}

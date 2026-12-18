/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>
#include <glibmm/fileutils.h>
#include <glib/gstdio.h>
#include "rtgui/options.h"
#include "rtgui/cachemanager.h"
#include "rtgui/hotfolder.h"
#include "rtgui/thumbnail.h"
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
void waitFor(F ready)
{
    auto until = std::chrono::steady_clock::now() + std::chrono::seconds(45);
    while (!ready() && std::chrono::steady_clock::now() < until) {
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
    const std::string root = argv[3], captures = Glib::build_filename(root, "capturas"), state = Glib::build_filename(root, "state");
    g_mkdir_with_parents(captures.c_str(), 0700);
    const auto raw = Glib::file_get_contents(argv[2]);
    HotfolderController controller(state);
    HotfolderSettings config;
    config.settleSeconds = .3;
    unsigned converted = 0;
    std::string lastError;
    auto connection = controller.updated.connect([&] {for(auto r:controller.takeResults()){
  if(!controller.current(r))continue;std::string error;bool ok=HotfolderController::publish(r,error);
  controller.complete(r,ok,error);if(ok)++converted;else lastError=error;
 } });
    CHECK(controller.start(captures, config));
    // A final RAW name can grow slowly without being decoded or published early.
    const auto slow = Glib::build_filename(captures, "captura [año] 01.DNG");
    {
        std::ofstream out(slow, std::ios::binary);
        for (size_t i = 0; i < raw.size(); i += 65536) {
            out.write(raw.data() + i, std::min(size_t(65536), raw.size() - i));
            out.flush();
            std::this_thread::sleep_for(std::chrono::milliseconds(70));
            drain();
            CHECK(converted == 0);
        }
    }
    waitFor([&] { return converted == 1; });
    CHECK(Glib::file_get_contents(slow) == raw);
    // A temporary name is ignored, and its final rename is discovered once.
    const auto temp = Glib::build_filename(captures, "capture.part"), final = Glib::build_filename(captures, "capture.dng");
    Glib::file_set_contents(temp, raw);
    CHECK(!HotfolderController::candidate(temp));
    CHECK(g_rename(temp.c_str(), final.c_str()) == 0);
    waitFor([&] { return converted == 2; });
    // Invalid RAW files exhaust bounded retries, and can be repaired/retried.
    const auto bad = Glib::build_filename(captures, "invalid.dng");
    Glib::file_set_contents(bad, "partial raw");
    waitFor([&] { return controller.status().errors == 1; });
    CHECK(!Glib::file_test(bad + ".pp3", Glib::FILE_TEST_EXISTS));
    Glib::file_set_contents(bad, raw);
    controller.retryErrors();
    waitFor([&] { return converted == 3; });
    // Publication failure must not count as a successful conversion.
    controller.pause(true);
    const auto blocked = Glib::build_filename(captures, "readonly.dng");
    Glib::file_set_contents(blocked, raw);
    waitFor([&] { return controller.status().pending == 1; });
    CHECK(g_chmod(captures.c_str(), 0555) == 0);
    controller.pause(false);
    waitFor([&] { return controller.status().errors == 1; });
    CHECK(converted == 3 && !lastError.empty());
    CHECK(!Glib::file_test(blocked + ".pp3", Glib::FILE_TEST_EXISTS));
    CHECK(g_chmod(captures.c_str(), 0755) == 0);
    controller.retryErrors();
    waitFor([&] { return converted == 4; });
    // Stopping an active conversion discards its unpublished result.
    const auto stopped = Glib::build_filename(captures, "stopped.dng");
    Glib::file_set_contents(stopped, raw);
    waitFor([&] { return controller.status().busy; });
    controller.stop();
    controller.shutdown();
    connection.disconnect();
    drain();
    CHECK(!Glib::file_test(stopped + ".pp3", Glib::FILE_TEST_EXISTS));
    // Concurrent cache edits, sidecars and source changes cannot be overwritten.
    auto token = std::make_shared<std::atomic<bool>>(false);
    auto prepare = [&](const char *name) {auto path=Glib::build_filename(captures,name);Glib::file_set_contents(path,raw);HotfolderResult r;r.path=path;CHECK(HotfolderStamp::read(path,r.stamp));std::string error;CHECK(HotfolderController::convert(path,config,token,r,error));return r; };
    auto r = prepare("cache-conflict.dng");
    auto user = r.original;
    user.toneCurve.expcomp = 1.;
    r.thumbnail->setProcParams(user, nullptr, -1, false);
    CHECK(!HotfolderController::publish(r, lastError));
    CHECK(r.thumbnail->snapshotProcParams() == user);
    CHECK(!Glib::file_test(r.path + ".pp3", Glib::FILE_TEST_EXISTS));
    HotfolderResult refused;
    CHECK(!HotfolderController::convert(r.path, config, token, refused, lastError));
    r = prepare("sidecar-conflict.dng");
    Glib::file_set_contents(r.path + ".pp3", "user profile");
    CHECK(!HotfolderController::publish(r, lastError));
    CHECK(Glib::file_get_contents(r.path + ".pp3") == "user profile");
    r = prepare("source-conflict.dng");
    {
        std::ofstream out(r.path, std::ios::app | std::ios::binary);
        out.put('x');
    }
    CHECK(!HotfolderController::publish(r, lastError));
    CHECK(!Glib::file_test(r.path + ".pp3", Glib::FILE_TEST_EXISTS));
    // Import-only publication must not require writing beside the RAW.
    config.autoConvert = false;
    r = prepare("import-readonly.dng");
    CHECK(!r.converted && r.source);
    CHECK(g_chmod(captures.c_str(), 0555) == 0);
    CHECK(HotfolderController::publish(r, lastError));
    CHECK(g_chmod(captures.c_str(), 0755) == 0);
    CHECK(!Glib::file_test(r.path + ".pp3", Glib::FILE_TEST_EXISTS));
    std::cout << "PASS: slow copies, Unicode, final rename, corrupt RAW/retries, permission failure, cancellation and concurrent cache/sidecar/source protection\n";
}

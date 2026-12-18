/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <giomm.h>
#include <glibmm/fileutils.h>
#include <glib/gstdio.h>
#include <chrono>
#include <iostream>
#include <thread>
#include "rtgui/options.h"
#include "rtgui/cachemanager.h"
#include "rtgui/hotfolder.h"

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
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(45);
    while (!ready() && std::chrono::steady_clock::now() < end) {
        drain();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    drain();
    CHECK(ready());
}
void observe(int milliseconds)
{
    auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
    while (std::chrono::steady_clock::now() < end) {
        drain();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}
int main(int argc, char **argv)
{
    CHECK(argc == 4);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]);
    Options::load();
    cacheMgr->init();
    const std::string root = argv[3], captures = Glib::build_filename(root, "captures"), state = Glib::build_filename(root, "state");
    CHECK(!Glib::file_test(root, Glib::FILE_TEST_EXISTS));
    CHECK(g_mkdir_with_parents(captures.c_str(), 0700) == 0);
    const auto raw = Glib::file_get_contents(argv[2]);
    HotfolderSettings config;
    config.settleSeconds = .2;
    {
        HotfolderController controller(state);
        unsigned notifications = 0;
        std::vector<HotfolderResult> results;
        auto connection = controller.updated.connect([&] {
            ++notifications;
            for (auto &r : controller.takeResults())
                results.push_back(std::move(r));
        });
        CHECK(controller.start(captures, config));
        controller.pause(true);
        observe(600);
        notifications = 0;
        observe(2200);
        CHECK(notifications == 0);
        std::cout << "idle_gui_notifications_in_2.2s=" << notifications << '\n';
        const auto first = Glib::build_filename(captures, "first.dng");
        Glib::file_set_contents(first, raw);
        waitFor([&] { return controller.status().pending == 1; });
        const auto profile = Glib::build_filename(state, "job-1.pp3");
        HotfolderStamp before, after;
        waitFor([&] { return HotfolderStamp::read(profile, before); });
        // Later journal updates must not rewrite immutable per-capture settings.
        Glib::file_set_contents(Glib::build_filename(captures, "second.dng"), raw);
        waitFor([&] { return controller.status().pending == 2; });
        Glib::file_set_contents(Glib::build_filename(captures, "third.dng"), raw);
        waitFor([&] { return controller.status().pending == 3; });
        observe(1100);
        CHECK(HotfolderStamp::read(profile, after) && before == after);
        controller.pause(false);
        waitFor([&] { return results.size() == 1; });
        // Even taking a result must not permit more decoding before complete().
        observe(2000);
        CHECK(results.size() == 1 && !controller.status().busy);
        CHECK(controller.status().pending == 3);
        std::cout << "unacknowledged_decoded_results=" << results.size() << '\n';
        std::string error;
        CHECK(HotfolderController::publish(results.front(), error));
        controller.complete(results.front(), true);
        waitFor([&] { return results.size() == 2; });
        CHECK(controller.status().completed == 1);
        controller.shutdown();
        connection.disconnect();
        drain();
    }
    const auto watched = Glib::build_filename(root, "watched"), moved = Glib::build_filename(root, "moved");
    const auto directoryState = Glib::build_filename(root, "directory-state");
    CHECK(g_mkdir(watched.c_str(), 0700) == 0);
    {
        HotfolderController controller(directoryState);
        std::vector<HotfolderResult> results;
        auto connection = controller.updated.connect([&] {
            for (auto &r : controller.takeResults())
                results.push_back(std::move(r));
        });
        CHECK(controller.start(watched, config));
        controller.pause(true);
        const auto path = Glib::build_filename(watched, "pending.dng");
        Glib::file_set_contents(path, raw);
        waitFor([&] { return controller.status().pending == 1; });
        CHECK(g_rename(watched.c_str(), moved.c_str()) == 0);
        waitFor([&] { return controller.status().folderState == HotfolderStatus::FolderState::Unavailable; });
        CHECK(controller.status().active && controller.status().paused && controller.status().pending == 1);
        CHECK(g_mkdir(watched.c_str(), 0700) == 0);
        Glib::file_set_contents(Glib::build_filename(watched, "alien.dng"), raw);
        controller.pause(false);
        waitFor([&] { return controller.status().folderState == HotfolderStatus::FolderState::Replaced; });
        CHECK(controller.status().paused && results.empty() && controller.status().pending == 1);
        CHECK(!Glib::file_test(Glib::build_filename(watched, "alien.dng.pp3"), Glib::FILE_TEST_EXISTS));
        CHECK(Gio::File::create_for_path(Glib::build_filename(watched, "alien.dng"))->remove());
        CHECK(g_rmdir(watched.c_str()) == 0);
        CHECK(g_rename(moved.c_str(), watched.c_str()) == 0);
        controller.pause(false);
        waitFor([&] { return results.size() == 1; });
        // Move the exact same RAW inode into a replacement directory. The RAW
        // stamp still matches, so only the new directory guard prevents saving.
        CHECK(g_rename(watched.c_str(), moved.c_str()) == 0);
        CHECK(g_mkdir(watched.c_str(), 0700) == 0);
        const auto movedRaw = Glib::build_filename(moved, "pending.dng");
        CHECK(g_rename(movedRaw.c_str(), path.c_str()) == 0);
        HotfolderStamp unchanged;
        CHECK(HotfolderStamp::read(path, unchanged) && unchanged == results.front().stamp);
        std::string error;
        CHECK(!HotfolderController::publish(results.front(), error));
        CHECK(!Glib::file_test(path + ".pp3", Glib::FILE_TEST_EXISTS));
        CHECK(g_rename(path.c_str(), movedRaw.c_str()) == 0);
        CHECK(g_rmdir(watched.c_str()) == 0);
        CHECK(g_rename(moved.c_str(), watched.c_str()) == 0);
        CHECK(HotfolderController::publish(results.front(), error));
        controller.complete(results.front(), true);
        controller.pause(true);
        Glib::file_set_contents(Glib::build_filename(watched, "resume.dng"), raw);
        waitFor([&] { return controller.status().pending == 1; });
        controller.shutdown();
        connection.disconnect();
        drain();
    }
    CHECK(g_rename(watched.c_str(), moved.c_str()) == 0);
    CHECK(g_mkdir(watched.c_str(), 0700) == 0);
    {
        HotfolderController replacement(directoryState);
        CHECK(!replacement.start(watched, config, true));
        replacement.shutdown();
    }
    CHECK(g_rmdir(watched.c_str()) == 0);
    CHECK(g_rename(moved.c_str(), watched.c_str()) == 0);
    {
        HotfolderController restored(directoryState);
        CHECK(restored.start(watched, config, true));
        restored.shutdown();
    }
    const auto empty = Glib::build_filename(root, "deleted");
    CHECK(g_mkdir(empty.c_str(), 0700) == 0);
    {
        HotfolderController deleted(Glib::build_filename(root, "deleted-state"));
        CHECK(deleted.start(empty, config));
        CHECK(g_rmdir(empty.c_str()) == 0);
        waitFor([&] { return deleted.status().folderState == HotfolderStatus::FolderState::Unavailable; });
        CHECK(deleted.status().active && deleted.status().paused);
        deleted.shutdown();
        drain();
    }
    {
        HotfolderController missing(Glib::build_filename(root, "missing-state"));
        CHECK(!missing.start(empty, config));
        CHECK(!missing.status().active && !missing.status().message.empty());
        missing.shutdown();
        drain();
    }
    const auto busyFolder = Glib::build_filename(root, "deleted-while-processing");
    CHECK(g_mkdir(busyFolder.c_str(), 0700) == 0);
    {
        HotfolderController busy(Glib::build_filename(root, "busy-state"));
        CHECK(busy.start(busyFolder, config));
        const auto path = Glib::build_filename(busyFolder, "capture.dng");
        Glib::file_set_contents(path, raw);
        waitFor([&] { return busy.status().busy; });
        CHECK(g_remove(path.c_str()) == 0);
        CHECK(g_rmdir(busyFolder.c_str()) == 0);
        waitFor([&] { return busy.status().folderState == HotfolderStatus::FolderState::Unavailable; });
        CHECK(busy.status().paused && !busy.status().busy && busy.takeResults().empty());
        CHECK(!Glib::file_test(path + ".pp3", Glib::FILE_TEST_EXISTS));
        busy.shutdown();
        drain();
    }
    const auto blockedState = Glib::build_filename(root, "blocked-state");
    CHECK(g_mkdir(blockedState.c_str(), 0555) == 0);
    {
        HotfolderController blocked(blockedState);
        CHECK(blocked.start(watched, config));
        waitFor([&] { return !blocked.status().message.empty(); });
        CHECK(blocked.status().active);
        CHECK(g_chmod(blockedState.c_str(), 0755) == 0);
        waitFor([&] { return Glib::file_test(Glib::build_filename(blockedState, "pending.ini"), Glib::FILE_TEST_EXISTS); });
        blocked.shutdown();
        drain();
    }
    std::cout << "PASS: idle notifications, immutable profiles, bounded decoded results, missing/deleted/replaced folders, preserved queue, restored folder and persisted identity\n";
}

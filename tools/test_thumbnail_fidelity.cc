/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <glibmm/fileutils.h>
#include <glib/gstdio.h>
#include <chrono>
#include <iostream>
#include <fstream>
#include "rtgui/options.h"
#include "rtgui/cachemanager.h"
#include "rtgui/thumbnail.h"
#include "rtgui/thumbnailpreview.h"
#include "rtgui/thumbimageupdater.h"
#include "rtgui/hotfolder.h"
#include "rtgui/previewhandler.h"
#include "rtgui/windows/rtwindow.h"
#include "rtgui/filepanel.h"
#include "rtgui/filebrowserentry.h"
#include <thread>
#include "rtengine/image8.h"
#include "rtengine/settings.h"
#if defined(__APPLE__) || defined(__linux__)
#include <sys/resource.h>
#endif
#ifdef _OPENMP
#include <omp.h>
#endif
#define CHECK(x)                                             \
    do {                                                     \
        if (!(x)) {                                          \
            std::cerr << #x << " line " << __LINE__ << '\n'; \
            std::abort();                                    \
        }                                                    \
    } while (false)

int difference(rtengine::IImage8 &image, const Glib::RefPtr<Gdk::Pixbuf> &reference)
{
    // The editor handoff floors both dimensions; thumbnail sizing rounds width
    // from the requested height. Allow that one-pixel aspect rounding.
    CHECK(std::abs(image.getWidth() - reference->get_width()) <= 1 && std::abs(image.getHeight() - reference->get_height()) <= 1);
    auto pixels = reference;
    if (image.getWidth() != reference->get_width() || image.getHeight() != reference->get_height())
        pixels = reference->scale_simple(image.getWidth(), image.getHeight(), Gdk::INTERP_BILINEAR);
    int maximum = 0;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth() * 3; ++x)
            maximum = std::max(maximum, std::abs(int(image.getData()[y * image.getWidth() * 3 + x]) - int(pixels->get_pixels()[y * pixels->get_rowstride() + x])));
    return maximum;
}
int main(int argc, char **argv)
{
    CHECK(argc == 4 || argc == 5);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]);
    Options::load();
    cacheMgr->init();
    const std::string root = argv[3];
    if (argc == 5) {
        const std::string mode = argv[4];
        if (mode == "make_preview") {
            auto pixels = Gdk::Pixbuf::create(Gdk::COLORSPACE_RGB, false, 8, 192, 128);
            pixels->fill(0xd09464ff);
            pixels->save(root, "jpeg", {"quality"}, {"90"});
            return 0;
        }
        if (mode == "camera_conversion") {
            const auto path = Glib::build_filename(root, "capture-100.dng");
            std::shared_ptr<Thumbnail> item(cacheMgr->getEntry(path), [](Thumbnail *image) { image->decreaseRef(); });
            CHECK(item && item->isQuick() && !item->hasProcParams());
            item->getProcParams();
            const auto initial = item->snapshotProcParams();
            double scale = 1.;
            bool accurate = false;
            std::unique_ptr<rtengine::IImage8> image(item->processThumbImage(initial, 157, scale, &accurate));
            CHECK(image && !accurate && item->matchesProcParams(initial));
            HotfolderResult converted;
            std::string error;
            CHECK(HotfolderController::convert(path, HotfolderSettings(), std::make_shared<std::atomic<bool>>(false), converted, error));
            item->setProcParams(converted.params, nullptr, -1, true);
            item->setEditorPreview(converted.pixels, converted.params, converted.scale);
            item->saveEditorPreview();
            const auto file = cacheMgr->getCacheFileName("images", path, ".preview.view.png", item->getMD5());
            CHECK(Gdk::Pixbuf::create_from_file(file)->get_height() == 157);
            image.reset(item->processThumbImage(converted.params, 157, scale, &accurate));
            CHECK(image && accurate);
            std::cout << "PASS: camera JPEG loads without development; conversion preserves its actual requested display size\n";
            return 0;
        }
        if (mode == "gallery_prepare_untouched") {
            for (int i = 0; i < 24; ++i) {
                const auto path = Glib::build_filename(root, "capture-" + std::to_string(100 + i) + ".dng");
                std::shared_ptr<Thumbnail> item(cacheMgr->getEntry(path), [](Thumbnail *image) { image->decreaseRef(); });
                CHECK(item && item->isQuick() && !item->hasProcParams());
            }
            return 0;
        }
        if (mode == "gallery_prepare") {
            HotfolderSettings config;
            config.params.negativeLevels.autoBrightness = true;
            config.params.negativeLevels.autoRGBBalance = true;
            HotfolderResult reference;
            std::string error;
            CHECK(HotfolderController::convert(Glib::build_filename(root, "capture-100.dng"), config,
                std::make_shared<std::atomic<bool>>(false), reference, error));
            for (int i = 0; i < 24; ++i) {
                const auto path = Glib::build_filename(root, "capture-" + std::to_string(100 + i) + ".dng");
                std::shared_ptr<Thumbnail> item(cacheMgr->getEntry(path), [](Thumbnail *image) { image->decreaseRef(); });
                CHECK(item);
                item->setProcParams(reference.params, nullptr, -1, true);
                item->setEditorPreview(reference.pixels, reference.params, reference.scale);
                item->saveEditorPreview();
            }
            return 0;
        }
        if (mode == "gallery" || mode == "gallery_navigation" || mode == "gallery_untouched") {
            Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
            auto &options = App::get().mut_options();
            options.startupDir = STARTUPDIR_CUSTOM;
            const auto empty = Glib::build_filename(Glib::path_get_dirname(root), "empty");
            CHECK(g_mkdir_with_parents(empty.c_str(), 0700) == 0);
            options.startupPath = mode == "gallery" ? root : empty;
            options.tabbedUI = false;
            options.multiDisplayMode = 0;
            options.mainNBVertical = false;
            auto begin = std::chrono::steady_clock::now();
            RTWindow window;
            window.resize(1280, 850);
            window.show();
            window.SetMainCurrent();
            if (mode != "gallery") {
                const auto settle = std::chrono::steady_clock::now() + std::chrono::seconds(2);
                while (std::chrono::steady_clock::now() < settle) {
                    while (Gtk::Main::events_pending()) Gtk::Main::iteration(false);
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                }
                begin = std::chrono::steady_clock::now();
                window.fpanel->open(root);
                window.SetMainCurrent();
            }
            unsigned visible = 0;
            bool ready = false;
            double firstVisible = -1.;
            while (!ready && std::chrono::steady_clock::now() - begin < std::chrono::seconds(30)) {
                if (Gtk::Main::events_pending()) Gtk::Main::iteration(false);
                const auto &entries = window.fpanel->fileCatalog->fileBrowser->getEntries();
                ready = entries.size() == 24;
                visible = 0;
                for (auto tile : entries) {
                    if (!tile->updatepriority.load()) continue;
                    ++visible;
                    auto item = dynamic_cast<FileBrowserEntry *>(tile);
                    if (item && item->hasCurrentPreview() && firstVisible < 0.)
                        firstVisible = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
                    ready = ready && item && item->hasCurrentPreview()
                        && (mode == "gallery_untouched" || !item->needsAccuratePreview(item->updateSerial.load()));
                }
                ready = ready && visible > 0;
                if (!ready && !Gtk::Main::events_pending()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK(ready);
            for (auto tile : window.fpanel->fileCatalog->fileBrowser->getEntries()) {
                if (mode == "gallery_untouched") {
                    CHECK(tile->thumbnail->isQuick() && !tile->thumbnail->hasProcParams());
                } else if (tile->updatepriority.load()) {
                    const auto desired = tile->getDesiredPreviewSize();
                    const auto cache = cacheMgr->getCacheFileName("images", tile->filename, ".preview.view.png", tile->thumbnail->getMD5());
                    auto pixels = Gdk::Pixbuf::create_from_file(cache);
                    CHECK(pixels->get_height() == desired.first.height * desired.second);
                }
            }
            std::cout << mode << "_24_cached_ms=" << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count()
                      << " first_visible_ms=" << firstVisible << " visible=" << visible << std::endl;
            // macOS can still have a startup file-open request in flight. This
            // isolated process measures startup, not window teardown.
            std::_Exit(0);
        }
        CHECK(std::string(argv[4]) == "restore");
        const auto path = Glib::build_filename(root, "persistent.dng");
        std::shared_ptr<Thumbnail> reopened(cacheMgr->getEntry(path), [](Thumbnail *image) { image->decreaseRef(); });
        CHECK(reopened);
        reopened->getProcParams();
        const auto params = reopened->snapshotProcParams();
        bool accurate = false;
        double scale = 1.;
        std::unique_ptr<rtengine::IImage8> image(reopened->processThumbImage(params, 160, scale, &accurate));
        CHECK(image && accurate);
        std::cout << "PASS: a fresh process reuses the faithful preview without developing the RAW\n";
        return 0;
    }
    CHECK(!Glib::file_test(root, Glib::FILE_TEST_EXISTS));
    CHECK(g_mkdir_with_parents(root.c_str(), 0700) == 0);
    const auto path = Glib::build_filename(root, "negative.dng");
    const auto bytes = Glib::file_get_contents(argv[2]);
    Glib::file_set_contents(path, bytes);
    if (g_getenv("RT_THUMBNAIL_BENCHMARK")) {
        const auto begin = std::chrono::steady_clock::now();
        std::shared_ptr<Thumbnail> thumbnail(cacheMgr->getEntry(path), [](Thumbnail *item) { item->decreaseRef(); });
        CHECK(thumbnail);
        thumbnail->getProcParams();
        const auto params = thumbnail->snapshotProcParams();
        std::cout << "initial_thumbnail_ms=" << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count() << '\n';
#if defined(__APPLE__) || defined(__linux__)
        struct rusage before{};
        getrusage(RUSAGE_SELF, &before);
#endif
        double scale = 1.;
        auto started = std::chrono::steady_clock::now();
        std::unique_ptr<rtengine::IImage8> image(thumbnail->processAccuratePreview(params, 160, scale, [] { return false; }));
        CHECK(image);
        std::cout << "faithful_first_ms=" << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count() << '\n';
        bool accurate = false;
        started = std::chrono::steady_clock::now();
        image.reset(thumbnail->processThumbImage(params, 160, scale, &accurate));
        CHECK(image && accurate);
        std::cout << "faithful_cached_ms=" << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count() << '\n';
        started = std::chrono::steady_clock::now();
        for (int i = 0; i < 50; ++i) {
            image.reset(thumbnail->processThumbImage(params, 160, scale, &accurate));
            CHECK(image && accurate);
        }
        std::cout << "faithful_cached_50_ms=" << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count() << '\n';
        thumbnail.reset();
        started = std::chrono::steady_clock::now();
        for (int i = 0; i < 30; ++i) {
            std::shared_ptr<Thumbnail> reopened(cacheMgr->getEntry(path), [](Thumbnail *item) { item->decreaseRef(); });
            CHECK(reopened);
            reopened->getProcParams();
            image.reset(reopened->processThumbImage(reopened->snapshotProcParams(), 160, scale, &accurate));
            CHECK(image && accurate);
        }
        std::cout << "faithful_reopen_30_ms=" << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count() << '\n';
#if defined(__APPLE__) || defined(__linux__)
        struct rusage after{};
        getrusage(RUSAGE_SELF, &after);
#if defined(__APPLE__)
        const double rssUnit = 1024. * 1024.;
#else
        const double rssUnit = 1024.;
#endif
        std::cout << "baseline_peak_mib=" << before.ru_maxrss / rssUnit << "\nfaithful_peak_mib=" << after.ru_maxrss / rssUnit << '\n';
#endif
        CHECK(!Glib::file_test(path + ".pp3", Glib::FILE_TEST_EXISTS));
        return 0;
    }
    HotfolderSettings config;
    config.params.negativeLevels.autoBrightness = true;
    config.params.negativeLevels.autoRGBBalance = true;
    config.params.negativeLevels.autoFrontier = true;
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    HotfolderResult reference;
    std::string error;
    CHECK(HotfolderController::convert(path, config, cancel, reference, error));
    auto params = reference.params;
    reference.thumbnail->setProcParams(params, nullptr, -1, true);
    const auto sidecar = Glib::file_get_contents(path + ".pp3");
    // Saving/switching photos before an idle callback must retain the latest
    // completed preview, without delivering a backlog of superseded frames.
    {
        PreviewHandler handler;
        handler.thumbnailWidth = 960;
        handler.thumbnailHeight = 960;
        unsigned deliveries = 0;
        handler.thumbnailListener = [&](const Glib::RefPtr<Gdk::Pixbuf> &pixels, const rtengine::procparams::ProcParams &rendered, double) {
            ++deliveries;
            CHECK(pixels && rendered.toneCurve.brightness == params.toneCurve.brightness + 2);
        };
        rtengine::Image8 frame(16, 16);
        std::fill(frame.data, frame.data + 16 * 16 * 3, 127);
        for (int i = 0; i < 3; ++i) {
            auto rendered = params;
            rendered.toneCurve.brightness += i;
            handler.thumbnailReady(&frame, 1., rendered);
        }
        CHECK(deliveries == 0);
        handler.flushThumbnail();
        CHECK(deliveries == 1);
        while (Gtk::Main::events_pending()) Gtk::Main::iteration(false);
        CHECK(deliveries == 1);
    }
    const int height = reference.pixels->get_height();
    double scale = 1.;
    bool accurate = true;
    std::unique_ptr<rtengine::IImage8> fast(reference.thumbnail->processThumbImage(params, height, scale, &accurate));
    CHECK(fast && !accurate);
    std::cout << "fast_max_channel_difference=" << difference(*fast, reference.pixels->scale_simple(fast->getWidth(), fast->getHeight(), Gdk::INTERP_BILINEAR)) << '\n';
#ifdef _OPENMP
    const int threads = omp_get_max_threads();
#endif
    auto start = std::chrono::steady_clock::now();
    std::unique_ptr<rtengine::IImage8> faithful(reference.thumbnail->processAccuratePreview(params, height, scale, [] { return false; }));
    CHECK(faithful && difference(*faithful, reference.pixels) <= 2);
    std::cout << "first_render_ms=" << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << '\n';
#ifdef _OPENMP
    CHECK(omp_get_max_threads() == threads);
#endif
    CHECK(Glib::file_get_contents(path) == bytes && Glib::file_get_contents(path + ".pp3") == sidecar);
    const auto cacheBase = cacheMgr->getCacheFileName("images", path, ".preview", reference.thumbnail->getMD5());
    ThumbnailPreview::Image restored;
    CHECK(ThumbnailPreview::load(cacheBase, ThumbnailPreview::sourceKey(path), params, restored));
    CHECK(difference(*faithful, restored.pixels->scale_simple(faithful->getWidth(), faithful->getHeight(), Gdk::INTERP_BILINEAR)) == 0);
    for (int height : {132, 264, 157, 314, 160, 320}) {
        ThumbnailPreview::Image tile;
        CHECK(ThumbnailPreview::load(cacheBase, ThumbnailPreview::sourceKey(path), params, tile, height));
        CHECK(tile.pixels->get_height() == height);
        const auto expected = restored.pixels->scale_simple(tile.pixels->get_width(), height, Gdk::INTERP_BILINEAR);
        for (int y = 0; y < height; ++y)
            CHECK(std::equal(expected->get_pixels() + y * expected->get_rowstride(),
                expected->get_pixels() + y * expected->get_rowstride() + expected->get_width() * 3,
                tile.pixels->get_pixels() + y * tile.pixels->get_rowstride()));
        CHECK(std::abs(tile.scale - restored.scale * restored.pixels->get_height() / height) < 1e-8);
    }
    // A corrupt small preview falls back to the full one, without a RAW render.
    Glib::file_set_contents(cacheBase + ".view.png", "broken tile");
    ThumbnailPreview::Image fallback;
    CHECK(ThumbnailPreview::load(cacheBase, ThumbnailPreview::sourceKey(path), params, fallback, 160));
    std::cout << "cache_bytes=" << Glib::file_get_contents(cacheBase + ".png").size() + Glib::file_get_contents(cacheBase + ".pp3").size() << '\n';
    reference.thumbnail.reset();
    reference.source.reset();
    std::shared_ptr<Thumbnail> reopened(cacheMgr->getEntry(path), [](Thumbnail *image) { image->decreaseRef(); });
    CHECK(reopened);
    start = std::chrono::steady_clock::now();
    std::unique_ptr<rtengine::IImage8> cached(reopened->processThumbImage(params, height, scale, &accurate));
    CHECK(cached && accurate && difference(*cached, reference.pixels) <= 2);
    std::cout << "cache_read_ms=" << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << '\n';
    // Ratings and labels must not force another development of the RAW.
    auto ranked = params;
    ranked.rank = 4;
    ranked.colorlabel = 2;
    reopened->setProcParams(ranked, nullptr, -1, false);
    cached.reset(reopened->processThumbImage(ranked, height, scale, &accurate));
    CHECK(cached && accurate && difference(*cached, reference.pixels) <= 2);
    // A visual edit invalidates the old preview, and renders without saving edits.
    auto changed = ranked;
    changed.toneCurve.brightness += 15;
    reopened->setProcParams(changed, nullptr, -1, false);
    cached.reset(reopened->processThumbImage(changed, height, scale, &accurate));
    CHECK(cached && !accurate);
    cached.reset(reopened->processAccuratePreview(changed, height, scale, [] { return false; }));
    CHECK(cached && difference(*cached, reference.pixels) > 5);
    CHECK(Glib::file_get_contents(path + ".pp3") == sidecar);
    CHECK(!reopened->processAccuratePreview(changed, height, scale, [] { return true; }));
    auto waiting = changed;
    ++waiting.toneCurve.brightness;
    reopened->setProcParams(waiting, nullptr, -1, false);
    reopened->editorOpened();
    CHECK(!reopened->processAccuratePreview(waiting, height, scale, [] { return false; }));
    reopened->editorClosed();
    // Corrupt or mismatched cache pairs must never be reused.
    Glib::file_set_contents(cacheBase + ".png", "broken cache");
    CHECK(!ThumbnailPreview::load(cacheBase, ThumbnailPreview::sourceKey(path), changed, restored));
    auto original = params;
    CHECK(original.save(cacheBase + ".pp3") == 0);
    CHECK(!ThumbnailPreview::load(cacheBase, ThumbnailPreview::sourceKey(path), changed, restored));
    // Crop data is owned by the delivered result, not a reference into live params.
    rtengine::procparams::CropParams crop;
    crop.x = 17;
    rtengine::procparams::CropGuideParams guides;
    ThumbImageUpdateListener::ImageUpdate update(nullptr, hidpi::LogicalSize(), 1, 1., crop, guides);
    crop.x = 99;
    CHECK(update.crop.x == 17);
    // Untouched images can get faithful previews without creating sidecars.
    const auto untouched = Glib::build_filename(root, "untouched.dng");
    Glib::file_set_contents(untouched, bytes);
    std::shared_ptr<Thumbnail> fresh(cacheMgr->getEntry(untouched), [](Thumbnail *image) { image->decreaseRef(); });
    CHECK(fresh);
    fresh->getProcParams();
    const auto defaults = fresh->snapshotProcParams();
    // Loading the conventional thumbnail must not mutate the profile snapshot
    // used by an async delivery. Otherwise the browser rejects its own result.
    cached.reset(fresh->processThumbImage(defaults, 132, scale, &accurate));
    CHECK(cached);
    std::cout << "untouched_wb_before=" << defaults.wb.temperature
              << " after=" << fresh->snapshotProcParams().wb.temperature << std::endl;
    CHECK(fresh->matchesProcParams(defaults));
    cached.reset(fresh->processAccuratePreview(defaults, 160, scale, [] { return false; }));
    CHECK(cached && !fresh->hasProcParams());
    CHECK(!Glib::file_test(untouched + ".pp3", Glib::FILE_TEST_EXISTS));
    const auto freshBase = cacheMgr->getCacheFileName("images", untouched, ".preview", fresh->getMD5());
    const auto originalSource = ThumbnailPreview::sourceKey(untouched);
    CHECK(ThumbnailPreview::load(freshBase, originalSource, defaults, restored));
    const int intent = rtengine::settings->monitorIntent;
    App::get().mut_options().rtSettings.monitorIntent = intent == 0 ? 1 : 0;
    CHECK(!ThumbnailPreview::load(freshBase, originalSource, defaults, restored));
    App::get().mut_options().rtSettings.monitorIntent = intent;
    {
        std::ofstream out(untouched, std::ios::binary | std::ios::app);
        out.put('x');
    }
    CHECK(originalSource != ThumbnailPreview::sourceKey(untouched));
    CHECK(!ThumbnailPreview::load(freshBase, ThumbnailPreview::sourceKey(untouched), defaults, restored));
    const auto persistentPath = Glib::build_filename(root, "persistent.dng");
    Glib::file_set_contents(persistentPath, bytes);
    std::shared_ptr<Thumbnail> persistent(cacheMgr->getEntry(persistentPath), [](Thumbnail *image) { image->decreaseRef(); });
    CHECK(persistent);
    persistent->setProcParams(params, nullptr, -1, true);
    cached.reset(persistent->processAccuratePreview(params, 160, scale, [] { return false; }));
    CHECK(cached);
    std::cout << "PASS: shared-engine color/levels/brightness/scanner fidelity, persistent cache/reopening, visual invalidation, labels, cancellation, corrupt cache, crop ownership and untouched RAW\n";
}

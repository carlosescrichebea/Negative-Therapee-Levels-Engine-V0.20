/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "thumbnailpreview.h"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <cmath>
#include <list>
#include <giomm.h>
#include <glibmm/fileutils.h>
#include <glib/gstdio.h>
#include "rtengine/iccstore.h"
#include "rtengine/imagesource.h"
#include "rtengine/imageio.h"
#include "rtengine/settings.h"
#include "rtengine/rtapp.h"
#ifdef _OPENMP
#include <omp.h>
#endif

namespace ThumbnailPreview
{
namespace
{
std::string digest(const std::string &data)
{
    auto text = g_compute_checksum_for_data(G_CHECKSUM_SHA256,
        reinterpret_cast<const guchar *>(data.data()), data.size());
    std::string result(text);
    g_free(text);
    return result;
}
std::string profileContentKey(const Glib::ustring &name)
{
    if (name.empty()) return {};
    auto store = rtengine::ICCStore::getInstance();
    store->getProfile(name); // Load named profiles before hashing their file contents.
    return digest(store->getContent(name).getData());
}
std::string context(const rtengine::procparams::ProcParams &params)
{
    std::string result = colorKey() + ":" + profileContentKey(params.icm.outputProfile);
    // Refresh positive-color previews after removing the adaptive limits,
    // including profiles saved with the now-ignored Adaptive key.
    if (params.raw.colorNeutralization.enabled) result += ":negative-color-positive-v4";
    if (params.raw.colorNeutralization.enabled && params.raw.colorNeutralization.skinEnabled
        && params.raw.colorNeutralization.skinStrength > 100.) result += ":skin-expanded-v1";
    for (auto file : {params.icm.inputProfile, params.icm.outputProfile, params.filmSimulation.clutFilename, params.lensProf.lcpFile}) {
        if (file.compare(0, 5, "file:") == 0) file = file.substr(5);
        result += "\n" + file.raw() + ":" + sourceKey(file.raw());
    }
    return digest(result);
}

// Reuse decoded previews when resizing, revisiting a folder or handing a
// thumbnail between workers. Bound both pixels and parameter copies globally,
// rather than retaining a full preview for every photo in a large directory.
class MemoryCache
{
    struct Entry {
        std::string base, source, colorContext, files;
        rtengine::procparams::ProcParams params;
        Image image;
        std::size_t bytes;
    };
    std::mutex mutex;
    std::list<Entry> entries;
    std::size_t bytes = 0;
    static constexpr std::size_t limit = 24 * 1024 * 1024;

public:
    bool get(const std::string &base, const std::string &source, const std::string &colorContext,
        const std::string &files, const rtengine::procparams::ProcParams &params, Image &image)
    {
        std::lock_guard<std::mutex> lock(mutex);
        for (auto entry = entries.begin(); entry != entries.end(); ++entry) {
            if (entry->base != base) continue;
            if (entry->source == source && entry->colorContext == colorContext && entry->files == files && sameRenderingParams(entry->params, params)) {
                image = entry->image;
                entries.splice(entries.begin(), entries, entry);
                return true;
            }
            bytes -= entry->bytes;
            entries.erase(entry);
            break;
        }
        return false;
    }
    void put(const std::string &base, const std::string &source, const std::string &colorContext,
        const std::string &files, const rtengine::procparams::ProcParams &params, const Image &image)
    {
        // Reserve extra space for the variable-size curves and strings too.
        const std::size_t cost = image.pixels->get_rowstride() * image.pixels->get_height() + sizeof(rtengine::procparams::ProcParams) + 64 * 1024;
        if (cost > limit) return;
        std::lock_guard<std::mutex> lock(mutex);
        for (auto entry = entries.begin(); entry != entries.end(); ++entry)
            if (entry->base == base) {
                bytes -= entry->bytes;
                entries.erase(entry);
                break;
            }
        while (!entries.empty() && (bytes + cost > limit || entries.size() >= 64)) {
            bytes -= entries.back().bytes;
            entries.pop_back();
        }
        entries.push_front({base, source, colorContext, files, params, image, cost});
        bytes += cost;
    }
};
MemoryCache &memoryCache()
{
    static MemoryCache cache;
    return cache;
}
std::string cacheFilesKey(const std::string &base, const std::string &file)
{
    return sourceKey(file) + "/" + sourceKey(base + ".pp3");
}

Image saveTile(const std::string &base, const std::string &source, const std::string &colorContext,
    const std::string &profileDigest, const rtengine::procparams::ProcParams &params, const Image &image, int height)
{
    if (height <= 0 || height > 1600) return {};
    const int width = std::max(1, int(double(image.pixels->get_width()) * height / image.pixels->get_height() + .5));
    if (width > 1600) return {};
    Image tile;
    tile.pixels = image.pixels->scale_simple(width, height, Gdk::INTERP_BILINEAR);
    tile.scale = image.scale * image.pixels->get_height() / height;
    // One display bitmap per photo, using its actual requested pixel height.
    // Toolbar size, theme, zoom and HiDPI all affect this value.
    const auto file = base + ".view.png";
    const auto temporary = file + ".tmp-" + std::to_string(g_get_monotonic_time());
    try {
        char scale[G_ASCII_DTOSTR_BUF_SIZE];
        g_ascii_dtostr(scale, sizeof(scale), tile.scale);
        tile.pixels->save(temporary, "png",
            {"compression", "tEXt::RT-Source", "tEXt::RT-Context", "tEXt::RT-Profile", "tEXt::RT-Scale"},
            {"1", source, colorContext, profileDigest, scale});
        if (g_rename(temporary.c_str(), file.c_str()) == 0)
            memoryCache().put(file, source, colorContext, cacheFilesKey(base, file), params, tile);
    } catch (const Glib::Error &) {
    } catch (const std::exception &) {
    }
    g_remove(temporary.c_str());
    return tile;
}
struct Probe final : rtengine::PreviewImageListener, rtengine::ProgressListener {
    std::mutex mutex;
    std::condition_variable changed;
    bool done = false, failed = false;
    Image image;
    void setProgress(double) override {}
    void setProgressStr(const Glib::ustring &) override {}
    void setProgressState(bool running) override
    {
        if (!running) {
            std::lock_guard<std::mutex> lock(mutex);
            done = true;
            changed.notify_all();
        }
    }
    void error(const Glib::ustring &) override
    {
        std::lock_guard<std::mutex> lock(mutex);
        failed = done = true;
        changed.notify_all();
    }
    void setImage(rtengine::IImage8 *, double, const rtengine::procparams::CropParams &, const rtengine::procparams::CropGuideParams &) override {}
    void delImage(rtengine::IImage8 *image) override { delete image; }
    void imageReady(const rtengine::procparams::CropParams &, const rtengine::procparams::CropGuideParams &) override {}
    void thumbnailReady(rtengine::IImage8 *source, double scale, const rtengine::procparams::ProcParams &) override
    {
        if (!source || !source->getData()) return;
        const int w = source->getWidth(), h = source->getHeight();
        const double ratio = std::min(1., 960. / std::max(w, h));
        auto pixels = Gdk::Pixbuf::create_from_data(source->getData(), Gdk::COLORSPACE_RGB, false, 8, w, h, w * 3);
        auto copy = pixels->scale_simple(std::max(1, int(w * ratio)), std::max(1, int(h * ratio)), Gdk::INTERP_BILINEAR);
        std::lock_guard<std::mutex> lock(mutex);
        image.pixels = copy;
        image.scale = scale / ratio;
    }
};
#ifdef _OPENMP
struct ThreadBudget {
    int previous = omp_get_max_threads();
    ThreadBudget() { omp_set_num_threads(std::min(2, omp_get_num_procs())); }
    ~ThreadBudget() { omp_set_num_threads(previous); }
};
#endif
} // namespace

std::string sourceKey(const std::string &path)
{
    if (path.empty()) return {};
    try {
        auto info = Gio::File::create_for_path(path)->query_info("standard::size,standard::type,time::modified,time::modified-usec,id::file");
        if (info->get_file_type() != Gio::FILE_TYPE_REGULAR) return {};
        return info->get_attribute_string("id::file") + ":" + std::to_string(info->get_size()) + ":" + std::to_string(info->get_attribute_uint64("time::modified")) + ":" + std::to_string(info->get_attribute_uint32("time::modified-usec"));
    } catch (const Glib::Error &) {
        return {};
    }
}

std::string colorKey()
{
    auto profile = rtengine::ICCStore::getInstance()->getDefaultMonitorProfileName();
    auto file = profile.compare(0, 5, "file:") == 0 ? profile.substr(5) : profile;
    return "preview-1:" + App::VERSION.raw() + ":" + displaySettingsKey() + ":" + sourceKey(file.raw()) + ":" + profileContentKey(profile);
}

std::string displaySettingsKey()
{
    return rtengine::ICCStore::getInstance()->getDefaultMonitorProfileName().raw() + ":" + std::to_string(rtengine::settings->monitorIntent) + ":" + std::to_string(rtengine::settings->monitorBPC);
}

bool sameRenderingParams(const rtengine::procparams::ProcParams &a, const rtengine::procparams::ProcParams &b)
{
    if (a == b) return true;
    auto visual = a;
    visual.rank = b.rank;
    visual.colorlabel = b.colorlabel;
    visual.inTrash = b.inTrash;
    visual.metadata = b.metadata;
    return visual == b;
}

bool load(const std::string &base, const std::string &source, const rtengine::procparams::ProcParams &params, Image &image, int height)
{
    if (source.empty()) return false;
    try {
        const auto colorContext = context(params);
        std::vector<std::string> candidates;
        const bool tileSize = height > 0 && height <= 1600;
        if (tileSize) candidates.push_back(base + ".view.png");
        if (height == 160 || height == 320) candidates.push_back(base + "." + std::to_string(height) + ".png");
        candidates.push_back(base + ".png");
        for (const auto &file : candidates) {
            if (!memoryCache().get(file, source, colorContext, cacheFilesKey(base, file), params, image)) continue;
            if (file != base + ".png" && image.pixels->get_height() != height) continue;
            if (tileSize && file == base + ".png") {
                auto tile = saveTile(base, source, colorContext, digest(Glib::file_get_contents(base + ".pp3")), params, image, height);
                if (tile.pixels) image = tile;
            }
            return true;
        }
        const auto profile = Glib::file_get_contents(base + ".pp3");
        rtengine::procparams::ProcParams stored;
        if (stored.load(base + ".pp3") != 0 || !sameRenderingParams(stored, params)) return false;
        const auto profileDigest = digest(profile);
        for (const auto &file : candidates) {
            try {
                const auto files = cacheFilesKey(base, file);
                int width = 0, storedHeight = 0;
                gdk_pixbuf_get_file_info(file.c_str(), &width, &storedHeight);
                if (width <= 0 || storedHeight <= 0 || width > 1600 || storedHeight > 1600) continue;
                if (file != base + ".png" && storedHeight != height) continue;
                auto pixels = Gdk::Pixbuf::create_from_file(file);
                if (pixels->get_width() > 1600 || pixels->get_height() > 1600 || pixels->get_option("tEXt::RT-Source") != source || pixels->get_option("tEXt::RT-Context") != colorContext || pixels->get_option("tEXt::RT-Profile") != profileDigest) continue;
                const double scale = g_ascii_strtod(pixels->get_option("tEXt::RT-Scale").c_str(), nullptr);
                if (!std::isfinite(scale) || scale <= 0.) continue;
                image.pixels = pixels;
                image.scale = scale;
                if (files == cacheFilesKey(base, file)) memoryCache().put(file, source, colorContext, files, params, image);
                // Upgrade an existing full-size cache without developing the RAW.
                if (tileSize && file == base + ".png") {
                    auto tile = saveTile(base, source, colorContext, profileDigest, params, image, height);
                    if (tile.pixels) image = tile;
                }
                return true;
            } catch (const Glib::Error &) {
            }
        }
        return false;
    } catch (const Glib::Error &) {
        return false;
    } catch (const std::exception &) {
        return false;
    }
}

bool save(const std::string &base, const std::string &source, const rtengine::procparams::ProcParams &params, const Image &image, int height)
{
    if (source.empty() || !image.pixels || !std::isfinite(image.scale) || image.scale <= 0.) return false;
    const auto temporary = base + ".tmp-" + std::to_string(g_get_monotonic_time());
    bool ok = false;
    try {
        auto persisted = params;
        const auto colorContext = context(params);
        if (persisted.save(temporary + ".pp3") == 0) {
            char scale[G_ASCII_DTOSTR_BUF_SIZE];
            g_ascii_dtostr(scale, sizeof(scale), image.scale);
            image.pixels->save(temporary + ".png", "png",
                {"compression", "tEXt::RT-Source", "tEXt::RT-Context", "tEXt::RT-Profile", "tEXt::RT-Scale"},
                {"3", source, colorContext, digest(Glib::file_get_contents(temporary + ".pp3")), scale});
            ok = g_rename((temporary + ".pp3").c_str(), (base + ".pp3").c_str()) == 0 && g_rename((temporary + ".png").c_str(), (base + ".png").c_str()) == 0;
            if (ok) {
                const auto profileDigest = digest(Glib::file_get_contents(base + ".pp3"));
                saveTile(base, source, colorContext, profileDigest, params, image, height);
            }
        }
    } catch (const Glib::Error &) {
    } catch (const std::exception &) {
    }
    g_remove((temporary + ".pp3").c_str());
    g_remove((temporary + ".png").c_str());
    return ok;
}

bool render(const std::string &filename, bool raw, const rtengine::procparams::ProcParams &params,
    const std::function<bool()> &cancelled, Image &image)
{
    if (cancelled()) return false;
#ifdef _OPENMP
    ThreadBudget budget;
#endif
    int error = 0;
    auto source = rtengine::InitialImage::load(filename, raw, &error);
    if (!source || error || cancelled()) {
        if (source) source->decreaseRef();
        return false;
    }
    const auto release = [](rtengine::InitialImage *image) { image->decreaseRef(); };
    std::unique_ptr<rtengine::InitialImage, decltype(release)> owned(source, release);
    Probe probe;
    auto processor = std::unique_ptr<rtengine::StagedImageProcessor, void (*)(rtengine::StagedImageProcessor *)>(
        rtengine::StagedImageProcessor::create(source), rtengine::StagedImageProcessor::destroy);
    owned.release(); // The processor now owns the source reference.
    processor->setProgressListener(&probe);
    processor->setPreviewThreadCount(2);
    processor->setPreviewImageListener(&probe);
    processor->setMonitorProfile(rtengine::ICCStore::getInstance()->getDefaultMonitorProfileName(),
        rtengine::RenderingIntent(rtengine::settings->monitorIntent));
    int width, height;
    source->getImageSource()->getFullSize(width, height, TR_NONE);
    processor->setPreviewScale(std::max(1, (std::max(width, height) + 1199) / 1200));
    *processor->beginUpdateParams() = params;
    processor->endUpdateParams(rtengine::EvPhotoLoaded);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(90);
    std::unique_lock<std::mutex> lock(probe.mutex);
    while (!probe.done && !cancelled() && std::chrono::steady_clock::now() < until)
        probe.changed.wait_for(lock, std::chrono::milliseconds(100));
    const bool ok = probe.done && !probe.failed && !cancelled();
    lock.unlock();
    processor->stopProcessing();
    if (ok) image = probe.image;
    return ok && bool(image.pixels);
}
} // namespace ThumbnailPreview

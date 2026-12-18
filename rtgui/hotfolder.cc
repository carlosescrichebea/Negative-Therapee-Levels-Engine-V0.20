/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "hotfolder.h"
#include <chrono>
#include <condition_variable>
#include <map>
#include <set>
#include <thread>
#include <mutex>
#include <giomm.h>
#include <glibmm/fileutils.h>
#include <glibmm/keyfile.h>
#include <glib/gstdio.h>
#include "cachemanager.h"
#include "thumbnail.h"
#include "rtengine/imagesource.h"
#include "rtengine/imageio.h"
#include "rtengine/negativeconversion.h"
#include "rtengine/iccstore.h"
#include "rtengine/settings.h"

using namespace rtengine;
using namespace rtengine::procparams;
namespace
{
std::string canonical(const std::string &path)
{
    char *name = g_canonicalize_filename(path.c_str(), nullptr);
    std::string out(name);
    g_free(name);
    return out;
}
bool exists(const std::string &path) { return Glib::file_test(path, Glib::FILE_TEST_EXISTS); }
std::string directoryIdentity(const std::string &path)
{
    auto info = Gio::File::create_for_path(path)->query_info("standard::type,id::file,id::filesystem");
    if (info->get_file_type() != Gio::FILE_TYPE_DIRECTORY) throw std::runtime_error("capture path is not a directory");
    const auto id = info->get_attribute_string("id::file");
    return id.empty() ? std::string() : info->get_attribute_string("id::filesystem") + ":" + id;
}
bool hasSidecar(const std::string &path)
{
    auto dot = path.find_last_of('.');
    return exists(path + ".pp3") || (dot != std::string::npos && exists(path.substr(0, dot) + ".pp3"));
}
struct RenderProbe final : HistogramListener, ProgressListener, PreviewImageListener {
    std::mutex mutex;
    std::condition_variable changed;
    bool done = false, haveHistogram = false;
    std::string failure;
    std::array<std::vector<unsigned>, 3> hist;
    Glib::RefPtr<Gdk::Pixbuf> pixels;
    bool capturePixels = false;
    double scale = 1.;
    void setProgress(double) override {}
    void setProgressStr(const Glib::ustring &) override {}
    void setProgressState(bool running) override
    {
        if (!running) {
            std::lock_guard<std::mutex> l(mutex);
            done = true;
            changed.notify_all();
        }
    }
    void error(const Glib::ustring &text) override
    {
        std::lock_guard<std::mutex> l(mutex);
        failure = text.raw();
        done = true;
        changed.notify_all();
    }
    void negativeLevelsHistogramChanged(const LUTu *h, const NegativeLevelsParams &) override
    {
        std::lock_guard<std::mutex> l(mutex);
        for (int c = 0; c < 3; ++c) {
            hist[c].resize(h[c].getSize());
            for (unsigned i = 0; i < h[c].getSize(); ++i)
                hist[c][i] = h[c][i];
        }
        haveHistogram = true;
    }
    void histogramChanged(const LUTu &, const LUTu &, const LUTu &, const LUTu &, const LUTu &, const LUTu &,
        const LUTu &, const LUTu &, const LUTu &, const LUTu &, const LUTu &, const LUTu &, const LUTu &, const LUTu &,
        int, const array2D<int> &, const array2D<int> &, int, const array2D<int> &, const array2D<int> &,
        const array2D<int> &, const array2D<int> &) override {}
    void setObservable(HistogramObservable *) override {}
    bool updateHistogram() const override { return false; }
    bool updateHistogramRaw() const override { return false; }
    bool updateVectorscopeHC() const override { return false; }
    bool updateVectorscopeHS() const override { return false; }
    bool updateWaveform() const override { return false; }
    void setImage(IImage8 *, double, const CropParams &, const CropGuideParams &) override {}
    void delImage(IImage8 *image) override { delete image; }
    void imageReady(const CropParams &, const CropGuideParams &) override {}
    void thumbnailReady(IImage8 *image, double s, const ProcParams &) override
    {
        if (!capturePixels || !image || !image->getData()) return;
        const int w = image->getWidth(), h = image->getHeight();
        const double ratio = std::min(1., 480. / std::max(w, h));
        auto source = Gdk::Pixbuf::create_from_data(image->getData(), Gdk::COLORSPACE_RGB, false, 8, w, h, w * 3);
        auto copy = source->scale_simple(std::max(1, int(w * ratio)), std::max(1, int(h * ratio)), Gdk::INTERP_BILINEAR);
        std::lock_guard<std::mutex> l(mutex);
        pixels = copy;
        scale = s / ratio;
    }
    bool render(StagedImageProcessor *processor, const ProcParams &p, const std::shared_ptr<std::atomic<bool>> &cancel)
    {
        {
            std::lock_guard<std::mutex> l(mutex);
            done = false;
            failure.clear();
            haveHistogram = false;
            pixels.reset();
        }
        *processor->beginUpdateParams() = p;
        processor->endUpdateParams(EvPhotoLoaded);
        const auto until = std::chrono::steady_clock::now() + std::chrono::minutes(3);
        std::unique_lock<std::mutex> l(mutex);
        while (!done && !cancel->load() && std::chrono::steady_clock::now() < until)
            changed.wait_for(l, std::chrono::milliseconds(100));
        bool ok = done && failure.empty() && !cancel->load();
        if (!ok && failure.empty()) failure = cancel->load() ? "cancelled" : "processing timeout";
        l.unlock();
        processor->stopProcessing();
        return ok;
    }
};
} // namespace

bool HotfolderStamp::read(const std::string &path, HotfolderStamp &stamp)
{
    try {
        auto info = Gio::File::create_for_path(path)->query_info("standard::type,standard::size,time::modified,time::modified-usec,id::file", Gio::FILE_QUERY_INFO_NOFOLLOW_SYMLINKS);
        if (info->get_file_type() != Gio::FILE_TYPE_REGULAR) return false;
        stamp.size = info->get_size();
        stamp.modified = info->get_attribute_uint64("time::modified") * 1000000 + info->get_attribute_uint32("time::modified-usec");
        stamp.identity = info->get_attribute_string("id::file");
        return true;
    } catch (const Glib::Error &) {
        return false;
    }
}
bool HotfolderController::candidate(const std::string &path)
{
    const auto name = Glib::path_get_basename(path);
    if (name.empty() || name[0] == '.') return false;
    auto dot = name.find_last_of('.');
    if (dot == std::string::npos) return false;
    const std::string extension = Glib::ustring(name.substr(dot + 1)).lowercase().raw();
    static const std::set<std::string> extensions = {"3fr", "ari", "arw", "bay", "cap", "cr2", "cr3", "crw", "dcr", "dcs", "dng", "drf", "eip", "erf", "fff", "gpr", "iiq", "k25", "kdc", "mdc", "mef", "mos", "mrw", "nef", "nrw", "obm", "orf", "pef", "ptx", "pxn", "r3d", "raf", "raw", "rdc", "rw2", "rwl", "rwz", "sr2", "srf", "srw", "sti", "x3f"};
    return extensions.count(extension);
}

bool HotfolderController::convert(const std::string &path, const HotfolderSettings &config,
    const std::shared_ptr<std::atomic<bool>> &cancelled, HotfolderResult &result, std::string &error)
{
    if (cancelled->load()) return false;
    result.converted = config.autoConvert;
    if (config.autoConvert && hasSidecar(path)) {
        error = "profile already exists";
        return false;
    }
    ::Thumbnail *thumb = cacheMgr->getEntry(path);
    if (!thumb) {
        error = "RAW thumbnail could not be loaded";
        return false;
    }
    result.thumbnail = std::shared_ptr<::Thumbnail>(thumb, [](::Thumbnail *t) { t->decreaseRef(); });
    if (thumb->getType() != FT_Raw) {
        error = "not a supported RAW";
        return false;
    }
    bool saved = false;
    result.original = thumb->snapshotProcParams(&saved);
    if (config.autoConvert && saved) {
        error = "image already has saved adjustments";
        return false;
    }
    if (config.autoConvert && negativeAlreadyConverted(result.original)) {
        error = "image already converted";
        return false;
    }
    int code = 0;
    InitialImage *image = InitialImage::load(path, true, &code);
    if (!image || code) {
        if (image) image->decreaseRef();
        error = "RAW could not be decoded";
        return false;
    }
    if (cancelled->load()) {
        image->decreaseRef();
        error = "cancelled";
        return false;
    }
    if (!config.autoConvert) {
        // Tethering without conversion only validates/loads the RAW for handoff.
        // Existing profiles and normal editor defaults remain authoritative.
        result.source = std::shared_ptr<InitialImage>(image, [](InitialImage *source) { source->decreaseRef(); });
        result.params = result.original;
        return !cancelled->load();
    }
    image->increaseRef();
    result.source = std::shared_ptr<InitialImage>(image, [](InitialImage *source) { source->decreaseRef(); });
    RenderProbe probe;
    auto processor = std::unique_ptr<StagedImageProcessor, void (*)(StagedImageProcessor *)>(StagedImageProcessor::create(image), StagedImageProcessor::destroy);
    processor->setProgressListener(&probe);
    processor->setMonitorProfile(rtengine::ICCStore::getInstance()->getDefaultMonitorProfileName(),
        rtengine::RenderingIntent(rtengine::settings->monitorIntent));
    processor->setHistogramListener(&probe);
    processor->setPreviewImageListener(&probe);
    int width, height;
    image->getImageSource()->getFullSize(width, height, TR_NONE);
    processor->setPreviewScale(std::max(1, (std::max(width, height) + 1599) / 1600));
    auto source = config.params;
    source.coarse = result.original.coarse;
    source.rotate = result.original.rotate;
    source.negativeLevels.area = {{0., 0., 1., 1.}};
    source.negativeLevels.areaFollowsBorder = false;
    source.negativeLevels.enabled = false;
    source.negativeLevels.hasAuto = false;
    source.negativeLevels.hasRawWBReference = false;
    source.filmNegative.enabled = false;
    auto prepared = prepareNegativeConversion(source, config.monochrome);
    if (!probe.render(processor.get(), prepared, cancelled)) {
        error = probe.failure;
        return false;
    }
    processor->getParams(&prepared);
    if (!probe.haveHistogram || prepared.negativeLevels.rawWBReferencePending) {
        error = "analysis is not ready";
        return false;
    }
    const auto automatic = resolveNegativeAuto(prepared, probe.hist);
    if (!automatic.valid) {
        error = "no valid histogram";
        return false;
    }
    probe.capturePixels = true;
    if (!probe.render(processor.get(), prepared, cancelled)) {
        error = probe.failure;
        return false;
    }
    processor->getParams(&result.params);
    result.pixels = probe.pixels;
    result.scale = probe.scale;
    if (!result.pixels) {
        error = "positive preview is not ready";
        return false;
    }
    return !cancelled->load();
}

bool HotfolderController::publish(const HotfolderResult &r, std::string &error)
{
    if (!r.folderIdentity.empty()) {
        try {
            if (directoryIdentity(Glib::path_get_dirname(r.path)) != r.folderIdentity) {
                error = "capture folder was replaced";
                return false;
            }
        } catch (const Glib::Error &) {
            error = "capture folder is unavailable";
            return false;
        } catch (const std::exception &) {
            error = "capture folder is unavailable";
            return false;
        }
    }
    HotfolderStamp now;
    if (!HotfolderStamp::read(r.path, now) || now != r.stamp) {
        error = "RAW changed during conversion";
        return false;
    }
    if (!r.converted) {
        if (!r.thumbnail || !r.source) {
            error = "RAW is not ready";
            return false;
        }
        return true;
    }
    if (hasSidecar(r.path) || !r.thumbnail || r.thumbnail->snapshotProcParams() != r.original) {
        error = "profile changed during conversion";
        return false;
    }
    const std::string destination = r.path + ".pp3";
    const std::string temporary = destination + ".hotfolder-" + std::to_string(g_get_monotonic_time()) + ".tmp";
    auto persisted = r.params;
    if (persisted.save(temporary) != 0) {
        g_remove(temporary.c_str());
        error = "could not save profile";
        return false;
    }
    try {
        Gio::File::create_for_path(temporary)->move(Gio::File::create_for_path(destination), Gio::FILE_COPY_NONE);
    } catch (const Glib::Error &e) {
        g_remove(temporary.c_str());
        error = e.what();
        return false;
    }
    r.thumbnail->setProcParams(r.params, nullptr, -1, false);
    // Keep cache-first profile loading consistent with the new sidecar too.
    const auto cacheProfile = cacheMgr->getCacheFileName("profiles", r.path, ".pp3", r.thumbnail->getMD5());
    const auto cacheTemporary = cacheProfile + ".hotfolder.tmp";
    if (persisted.save(cacheTemporary) == 0) {
        if (g_rename(cacheTemporary.c_str(), cacheProfile.c_str()) != 0) g_remove(cacheTemporary.c_str());
    }
    r.thumbnail->setEditorPreview(r.pixels, r.params, r.scale);
    r.thumbnail->saveEditorPreview();
    return true;
}

struct HotfolderController::Impl {
    enum Phase { Waiting,
        Processing,
        Publishing,
        Done,
        Skipped,
        Error };
    struct Job {
        std::string path, reason;
        HotfolderStamp stamp;
        std::shared_ptr<const HotfolderSettings> config;
        gint64 stable = 0, retryAt = 0;
        unsigned attempts = 0;
        unsigned long long sequence = 0;
        Phase phase = Waiting;
    };
    HotfolderController &owner;
    std::string stateDir, folder, folderIdentity, message, currentPath;
    std::mutex mutex, journalMutex;
    std::condition_variable wake;
    std::thread worker;
    bool active = false, paused = false, closing = false, dirty = false, scanRequested = false;
    HotfolderStatus::FolderState folderState = HotfolderStatus::FolderState::Available;
    gint64 lastScan = 0, journalRetryAt = 0;
    unsigned long long session = 0, sequence = 0;
    std::shared_ptr<const HotfolderSettings> config;
    // Protected by journalMutex. Capture settings never change after discovery.
    std::set<std::string> savedProfiles;
    std::set<std::string> baseline;
    std::map<std::string, Job> jobs;
    std::vector<HotfolderResult> ready;
    std::vector<std::string> released;
    std::shared_ptr<std::atomic<bool>> cancel{new std::atomic<bool>(false)};
    Glib::RefPtr<Gio::FileMonitor> monitor;
    sigc::connection monitorConnection;
    explicit Impl(HotfolderController &o, const std::string &state) :
        owner(o), stateDir(state) {}
    void notify() { owner.updated.emit(); }
    void unavailable(unsigned long long epoch, const std::string &reason)
    {
        std::lock_guard<std::mutex> l(mutex);
        if (session != epoch || !active) return;
        const bool changed = folderState != HotfolderStatus::FolderState::Unavailable;
        folderState = HotfolderStatus::FolderState::Unavailable;
        paused = true;
        message = reason;
        if (changed) notify();
    }
    bool startFailed(const std::string &reason)
    {
        std::lock_guard<std::mutex> l(mutex);
        message = reason;
        active = false;
        notify();
        return false;
    }
    void journalFailed(const std::string &reason)
    {
        std::lock_guard<std::mutex> l(mutex);
        message = reason;
        dirty = true;
        journalRetryAt = g_get_monotonic_time() + 5000000;
        notify();
    }
    std::vector<std::string> files(const std::string &root)
    {
        std::vector<std::string> out;
        Glib::Dir dir(root);
        for (const auto &name : dir) {
            auto path = Glib::build_filename(root, name);
            if (HotfolderController::candidate(path)) out.push_back(path);
        }
        std::sort(out.begin(), out.end());
        return out;
    }
    void journal()
    {
        std::lock_guard<std::mutex> disk(journalMutex);
        Glib::KeyFile data;
        std::vector<Job> copy;
        {
            std::lock_guard<std::mutex> l(mutex);
            if (!dirty || folder.empty() || (!closing && g_get_monotonic_time() < journalRetryAt)) return;
            dirty = false;
            data.set_string("Session", "Folder", folder);
            data.set_string("Session", "FolderIdentity", folderIdentity);
            for (const auto &j : jobs)
                if (j.second.phase != Done && j.second.phase != Skipped) copy.push_back(j.second);
        }
        try {
            g_mkdir_with_parents(stateDir.c_str(), 0700);
            std::vector<Glib::ustring> paths;
            std::set<std::string> profiles;
            for (auto &job : copy) {
                const auto id = std::to_string(job.sequence);
                const auto profile = Glib::build_filename(stateDir, "job-" + id + ".pp3");
                profiles.insert(Glib::path_get_basename(profile));
                if (!savedProfiles.count(profile)) {
                    auto persisted = job.config->params;
                    if (persisted.save(profile) != 0) throw std::runtime_error("could not save pending settings");
                    savedProfiles.insert(profile);
                }
                const auto group = "Job-" + id;
                paths.push_back(group);
                data.set_string(group, "Path", job.path);
                data.set_string(group, "Profile", profile);
                data.set_boolean(group, "Monochrome", job.config->monochrome);
                data.set_boolean(group, "AutoConvert", job.config->autoConvert);
                data.set_double(group, "Settle", job.config->settleSeconds);
            }
            data.set_string_list("Session", "Pending", paths);
            const auto temporary = Glib::build_filename(stateDir, "pending.tmp");
            Glib::file_set_contents(temporary, data.to_data());
            if (g_rename(temporary.c_str(), Glib::build_filename(stateDir, "pending.ini").c_str()) != 0) throw std::runtime_error("could not save session");
            Glib::Dir entries(stateDir);
            for (const auto &name : entries) {
                if (name.compare(0, 4, "job-") == 0 && name.size() > 8 && name.compare(name.size() - 4, 4, ".pp3") == 0 && !profiles.count(name)) {
                    const auto path = Glib::build_filename(stateDir, name);
                    if (g_remove(path.c_str()) == 0) savedProfiles.erase(path);
                }
            }
        } catch (const Glib::Error &e) {
            journalFailed(e.what());
        } catch (const std::exception &e) {
            journalFailed(e.what());
        }
    }
    void run()
    {
        while (true) {
            {
                std::unique_lock<std::mutex> l(mutex);
                const bool waiting = std::any_of(jobs.begin(), jobs.end(), [](const std::pair<const std::string, Job> &j) { return j.second.phase == Waiting; });
                const bool saveDue = dirty && !folder.empty() && g_get_monotonic_time() >= journalRetryAt;
                if (!saveDue && !scanRequested && !closing)
                    wake.wait_for(l, std::chrono::milliseconds(active && waiting && folderState == HotfolderStatus::FolderState::Available ? 500 : 5000));
            }
            journal();
            {
                std::lock_guard<std::mutex> l(mutex);
                if (closing) return;
            }
            std::string root, expectedIdentity;
            unsigned long long epoch;
            std::set<std::string> ignored;
            {
                std::lock_guard<std::mutex> l(mutex);
                if (!active) continue;
                const bool waiting = std::any_of(jobs.begin(), jobs.end(), [](const std::pair<const std::string, Job> &j) { return j.second.phase == Waiting; });
                if (!scanRequested && !waiting && g_get_monotonic_time() - lastScan < 5000000) continue;
                scanRequested = false;
                lastScan = g_get_monotonic_time();
                root = folder;
                expectedIdentity = folderIdentity;
                epoch = session;
                ignored = baseline;
                for (const auto &item : jobs)
                    if (item.second.phase == Done || item.second.phase == Skipped || item.second.phase == Error || item.second.phase == Publishing) ignored.insert(item.first);
            }
            std::vector<std::string> names;
            try {
                if (!expectedIdentity.empty() && directoryIdentity(root) != expectedIdentity) {
                    std::lock_guard<std::mutex> l(mutex);
                    if (session != epoch || !active) continue;
                    const bool changed = folderState != HotfolderStatus::FolderState::Replaced;
                    folderState = HotfolderStatus::FolderState::Replaced;
                    paused = true;
                    if (changed) notify();
                    continue;
                }
                names = files(root);
            } catch (const Glib::Error &e) {
                unavailable(epoch, e.what());
                continue;
            } catch (const std::exception &e) {
                unavailable(epoch, e.what());
                continue;
            }
            std::vector<std::pair<std::string, HotfolderStamp>> observations;
            for (const auto &path : names) {
                if (ignored.count(path)) continue;
                HotfolderStamp stamp;
                if (HotfolderStamp::read(path, stamp)) observations.emplace_back(path, stamp);
            }
            bool changed = false;
            Job selected;
            bool found = false;
            std::shared_ptr<std::atomic<bool>> token;
            {
                std::lock_guard<std::mutex> l(mutex);
                if (!active || session != epoch) continue;
                if (folderState != HotfolderStatus::FolderState::Available) {
                    folderState = HotfolderStatus::FolderState::Available;
                    message.clear();
                    changed = true;
                }
                const auto now = g_get_monotonic_time();
                for (const auto &observation : observations) {
                    const auto &path = observation.first;
                    const auto &stamp = observation.second;
                    auto existing = jobs.find(path);
                    const bool inserted = existing == jobs.end();
                    if (inserted) existing = jobs.emplace(path, Job()).first;
                    auto &job = existing->second;
                    if (inserted) {
                        job.path = path;
                        job.stamp = stamp;
                        job.config = config;
                        job.stable = now;
                        job.sequence = ++sequence;
                        dirty = changed = true;
                    }
                    if (job.phase == Waiting && job.stamp != stamp) {
                        job.stamp = stamp;
                        job.stable = now;
                        job.attempts = 0;
                        changed = true;
                    }
                }
                const std::set<std::string> seen(names.begin(), names.end());
                const bool publishing = std::any_of(jobs.begin(), jobs.end(), [](const std::pair<const std::string, Job> &j) { return j.second.phase == Publishing; });
                for (auto &pair : jobs) {
                    auto &job = pair.second;
                    if (job.phase == Waiting && !seen.count(job.path)) {
                        job.phase = Skipped;
                        job.reason = "capture was removed";
                        job.config.reset();
                        dirty = changed = true;
                    }
                    // Keep at most one decoded result awaiting GUI publication,
                    // including results already taken by the GUI but not acknowledged.
                    if (job.phase != Waiting || !job.stamp.size || paused || publishing || job.retryAt > now || now - job.stable < job.config->settleSeconds * 1000000) continue;
                    if (!found || job.sequence < selected.sequence) {
                        selected = job;
                        found = true;
                    }
                }
                if (found) {
                    jobs[selected.path].phase = Processing;
                    currentPath = selected.path;
                    token = cancel;
                    dirty = changed = true;
                }
            }
            if (changed) notify();
            journal();
            if (!found) {
                // A waiting file can become stable without changing its stamp.
                if (!changed && !observations.empty()) notify();
                continue;
            }
            HotfolderResult result;
            result.path = selected.path;
            result.folderIdentity = expectedIdentity;
            result.sequence = selected.sequence;
            result.session = epoch;
            result.stamp = selected.stamp;
            std::string failure;
            bool ok = false;
            try {
                ok = HotfolderController::convert(selected.path, *selected.config, token, result, failure);
            } catch (const Glib::Error &e) {
                failure = e.what();
            } catch (const std::exception &e) {
                failure = e.what();
            }
            HotfolderStamp after;
            if (ok && (!HotfolderStamp::read(selected.path, after) || after != selected.stamp)) {
                ok = false;
                failure = "RAW changed during conversion";
            }
            {
                std::lock_guard<std::mutex> l(mutex);
                if (session != epoch || !active || token->load()) continue;
                auto &job = jobs[selected.path];
                currentPath.clear();
                dirty = true;
                if (ok) {
                    job.phase = Publishing;
                    ready.push_back(std::move(result));
                } else if ((selected.config->autoConvert && hasSidecar(job.path)) || failure == "image already converted" || failure == "image already has saved adjustments" || failure == "not a supported RAW") {
                    job.phase = Skipped;
                    job.reason = failure;
                    job.config.reset();
                    released.push_back(job.path);
                } else if (++job.attempts >= 5) {
                    job.phase = Error;
                    job.reason = failure;
                    message = Glib::path_get_basename(job.path) + ": " + failure;
                } else {
                    job.phase = Waiting;
                    job.retryAt = g_get_monotonic_time() + job.attempts * 2000000;
                    job.reason = failure;
                }
            }
            notify();
        }
    }
};
HotfolderController::HotfolderController(const std::string &state) :
    impl(new Impl(*this, state))
{
    impl->worker = std::thread([this] { impl->run(); });
}
HotfolderController::~HotfolderController() { shutdown(); }
bool HotfolderController::start(const std::string &path, const HotfolderSettings &settings, bool resume)
{
    stop();
    std::lock_guard<std::mutex> disk(impl->journalMutex);
    try {
        const auto folder = canonical(path);
        const auto identity = directoryIdentity(folder);
        const auto existing = impl->files(folder);
        std::map<std::string, Impl::Job> restored;
        std::set<std::string> baseline(existing.begin(), existing.end());
        unsigned long long sequence = 0;
        if (resume) {
            Glib::KeyFile data;
            data.load_from_file(Glib::build_filename(impl->stateDir, "pending.ini"));
            if (data.get_string("Session", "Folder") != folder) throw std::runtime_error("saved session belongs to another folder");
            if (data.has_key("Session", "FolderIdentity") && !data.get_string("Session", "FolderIdentity").empty() && data.get_string("Session", "FolderIdentity") != identity)
                throw std::runtime_error("saved capture folder was replaced");
            for (const auto &group : data.get_string_list("Session", "Pending")) {
                const auto file = data.get_string(group, "Path");
                Impl::Job job;
                job.path = file;
                if (group.compare(0, 4, "Job-") != 0) throw std::runtime_error("invalid pending capture record");
                job.sequence = std::stoull(group.raw().substr(4));
                sequence = std::max(sequence, job.sequence);
                job.stable = g_get_monotonic_time();
                if (Glib::path_get_dirname(file) != folder || !candidate(file) || !HotfolderStamp::read(file, job.stamp)) continue;
                auto config = std::make_shared<HotfolderSettings>();
                if (config->params.load(data.get_string(group, "Profile")) != 0) throw std::runtime_error("pending settings could not be loaded");
                config->monochrome = data.get_boolean(group, "Monochrome");
                config->autoConvert = !data.has_key(group, "AutoConvert") || data.get_boolean(group, "AutoConvert");
                const double seconds = data.get_double(group, "Settle");
                config->settleSeconds = std::isfinite(seconds) ? std::max(.1, std::min(60., seconds)) : 2.;
                job.config = std::move(config);
                baseline.erase(job.path);
                restored.emplace(job.path, std::move(job));
            }
        }
        // Commit only after the entire saved session has been validated. A wrong
        // folder or unreadable profile must leave the previous journal intact.
        std::lock_guard<std::mutex> l(impl->mutex);
        impl->folder = folder;
        impl->folderIdentity = identity;
        impl->folderState = HotfolderStatus::FolderState::Available;
        impl->config = std::make_shared<HotfolderSettings>(settings);
        impl->savedProfiles.clear();
        impl->baseline = std::move(baseline);
        impl->jobs = std::move(restored);
        impl->ready.clear();
        impl->released.clear();
        impl->sequence = sequence;
        impl->cancel.reset(new std::atomic<bool>(false));
        impl->active = true;
        impl->paused = false;
        impl->message.clear();
        impl->dirty = true;
        impl->journalRetryAt = 0;
        impl->scanRequested = true;
        try {
            impl->monitor = Gio::File::create_for_path(folder)->monitor_directory(Gio::FILE_MONITOR_WATCH_MOVES);
            impl->monitorConnection = impl->monitor->signal_changed().connect([this](const Glib::RefPtr<Gio::File> &, const Glib::RefPtr<Gio::File> &, Gio::FileMonitorEvent) {
                std::lock_guard<std::mutex> l(impl->mutex);
                impl->scanRequested = true;
                impl->wake.notify_all();
            });
        } catch (const Glib::Error &) {
        } // Periodic reconciliation also works without native notifications.
        impl->wake.notify_all();
        impl->notify();
        return true;
    } catch (const Glib::Error &e) {
        return impl->startFailed(e.what());
    } catch (const std::exception &e) {
        return impl->startFailed(e.what());
    }
}
void HotfolderController::configure(const HotfolderSettings &c)
{
    std::lock_guard<std::mutex> l(impl->mutex);
    impl->config = std::make_shared<HotfolderSettings>(c);
}
void HotfolderController::pause(bool value)
{
    std::lock_guard<std::mutex> l(impl->mutex);
    impl->paused = value;
    impl->scanRequested = true;
    impl->wake.notify_all();
    impl->notify();
}
void HotfolderController::stop()
{
    impl->monitorConnection.disconnect();
    if (impl->monitor) {
        impl->monitor->cancel();
        impl->monitor.reset();
    }
    std::lock_guard<std::mutex> l(impl->mutex);
    impl->cancel->store(true);
    impl->active = false;
    impl->scanRequested = false;
    impl->paused = false;
    impl->currentPath.clear();
    ++impl->session;
    impl->ready.clear();
    impl->dirty = true;
    impl->wake.notify_all();
}
void HotfolderController::shutdown()
{
    if (!impl) return;
    stop();
    {
        std::lock_guard<std::mutex> l(impl->mutex);
        impl->closing = true;
    }
    impl->wake.notify_all();
    if (impl->worker.joinable()) impl->worker.join();
}
void HotfolderController::retryErrors()
{
    std::lock_guard<std::mutex> l(impl->mutex);
    for (auto &p : impl->jobs)
        if (p.second.phase == Impl::Error) {
            p.second.phase = Impl::Waiting;
            p.second.attempts = 0;
            p.second.retryAt = 0;
        }
    impl->message.clear();
    impl->dirty = true;
    impl->wake.notify_all();
}
bool HotfolderController::holds(const std::string &path) const
{
    std::lock_guard<std::mutex> l(impl->mutex);
    const auto name = canonical(path);
    if (!impl->active || Glib::path_get_dirname(name) != impl->folder || !candidate(name) || impl->baseline.count(name)) return false;
    auto i = impl->jobs.find(name);
    return i == impl->jobs.end() || (i->second.phase != Impl::Done && i->second.phase != Impl::Skipped);
}
HotfolderStatus HotfolderController::status() const
{
    std::lock_guard<std::mutex> l(impl->mutex);
    HotfolderStatus s;
    s.active = impl->active;
    s.paused = impl->paused;
    s.folderState = impl->folderState;
    s.folder = impl->folder;
    s.current = impl->currentPath;
    s.message = impl->message;
    for (const auto &pair : impl->jobs) {
        switch (pair.second.phase) {
            case Impl::Waiting:
                if (!pair.second.stamp.size || g_get_monotonic_time() - pair.second.stable < pair.second.config->settleSeconds * 1000000) ++s.waiting;
                else
                    ++s.pending;
                break;
            case Impl::Processing:
                s.busy = true;
                break;
            case Impl::Publishing:
                ++s.pending;
                break;
            case Impl::Done:
                ++s.completed;
                break;
            case Impl::Skipped:
                ++s.skipped;
                break;
            case Impl::Error:
                ++s.errors;
                break;
        }
    }
    return s;
}
std::vector<HotfolderResult> HotfolderController::takeResults()
{
    std::lock_guard<std::mutex> l(impl->mutex);
    std::vector<HotfolderResult> out;
    out.swap(impl->ready);
    return out;
}
std::vector<std::string> HotfolderController::takeReleased()
{
    std::lock_guard<std::mutex> l(impl->mutex);
    std::vector<std::string> out;
    out.swap(impl->released);
    return out;
}
bool HotfolderController::current(const HotfolderResult &r) const
{
    std::lock_guard<std::mutex> l(impl->mutex);
    return impl->active && impl->session == r.session;
}
void HotfolderController::complete(const HotfolderResult &r, bool saved, const std::string &reason, bool skip)
{
    std::lock_guard<std::mutex> l(impl->mutex);
    if (!impl->active || impl->session != r.session) return;
    auto &j = impl->jobs[r.path];
    j.phase = saved ? Impl::Done : skip ? Impl::Skipped
                                        : Impl::Error;
    j.reason = reason;
    if (saved || skip) j.config.reset();
    if (!saved) impl->message = Glib::path_get_basename(r.path) + ": " + reason;
    impl->dirty = true;
    impl->wake.notify_all();
}

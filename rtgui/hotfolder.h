/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <glibmm/dispatcher.h>
#include <gdkmm/pixbuf.h>
#include "rtengine/procparams.h"
class Thumbnail;
namespace rtengine
{
class InitialImage;
}

struct HotfolderStamp {
    std::string identity;
    guint64 size = 0, modified = 0;
    bool operator==(const HotfolderStamp &o) const { return identity == o.identity && size == o.size && modified == o.modified; }
    bool operator!=(const HotfolderStamp &o) const { return !(*this == o); }
    static bool read(const std::string &path, HotfolderStamp &stamp);
};
struct HotfolderSettings {
    rtengine::procparams::ProcParams params;
    bool monochrome = false;
    bool autoConvert = true;
    double settleSeconds = 2.;
};
struct HotfolderStatus {
    enum class FolderState { Available,
        Unavailable,
        Replaced };
    bool active = false, paused = false, busy = false;
    FolderState folderState = FolderState::Available;
    unsigned waiting = 0, pending = 0, completed = 0, skipped = 0, errors = 0;
    std::string folder, current, message;
};
struct HotfolderResult {
    std::string path, folderIdentity;
    unsigned long long sequence = 0, session = 0;
    HotfolderStamp stamp;
    rtengine::procparams::ProcParams params, original;
    std::shared_ptr<Thumbnail> thumbnail;
    std::shared_ptr<rtengine::InitialImage> source;
    Glib::RefPtr<Gdk::Pixbuf> pixels;
    double scale = 1.;
    bool converted = true;
};

class HotfolderController
{
    struct Impl;
    std::unique_ptr<Impl> impl;

public:
    Glib::Dispatcher updated;
    explicit HotfolderController(const std::string &stateDirectory);
    ~HotfolderController();
    bool start(const std::string &folder, const HotfolderSettings &settings, bool resume = false);
    void configure(const HotfolderSettings &settings);
    void pause(bool paused);
    void stop();
    void shutdown();
    void retryErrors();
    bool holds(const std::string &path) const;
    HotfolderStatus status() const;
    std::vector<HotfolderResult> takeResults();
    std::vector<std::string> takeReleased();
    void complete(const HotfolderResult &result, bool saved, const std::string &reason = "", bool skip = false);
    bool current(const HotfolderResult &result) const;
    static bool candidate(const std::string &path);
    static bool publish(const HotfolderResult &result, std::string &error);
    // Also used by integration tests; no GTK widgets or editor are required.
    static bool convert(const std::string &path, const HotfolderSettings &settings,
        const std::shared_ptr<std::atomic<bool>> &cancelled,
        HotfolderResult &result, std::string &error);
};

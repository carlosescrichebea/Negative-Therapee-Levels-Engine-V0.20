/*
 *  This file is part of RawTherapee.
 *
 *  Copyright (c) 2004-2010 Gabor Horvath <hgabor@rawtherapee.com>
 *
 *  RawTherapee is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  RawTherapee is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with RawTherapee.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <atomic>
#include <memory>
#include <map>

#include <gtkmm.h>

#include "thumbimageupdater.h"
#include "thumbbrowserentrybase.h"

#include "guiutils.h"
#include "threadutils.h"
#include "thumbnail.h"
#include "thumbnailpreview.h"

#include "rtengine/procparams.h"

#ifdef _OPENMP
#include <omp.h>
#endif

#define DEBUG(format, args...)
// #define DEBUG(format,args...) printf("ThumbImageUpdate::%s: " format "\n", __FUNCTION__, ## args)

class ThumbImageUpdater::Impl : public rtengine::NonCopyable
{
public:
    struct Job {
        Job(ThumbBrowserEntryBase *tbe, std::atomic<bool> *priority, bool upgrade,
            bool forceUpgrade, ThumbImageUpdateListener *listener) :
            tbe_(tbe),
            priority_(priority),
            upgrade_(upgrade),
            force_upgrade_(forceUpgrade),
            listener_(listener)
        {
        }

        Job() :
            tbe_(nullptr),
            priority_(nullptr),
            upgrade_(false),
            force_upgrade_(false),
            listener_(nullptr)
        {
        }

        ThumbBrowserEntryBase *tbe_;
        std::atomic<bool> *priority_;
        bool upgrade_;
        bool force_upgrade_;
        unsigned long long serial = 0;
        std::shared_ptr<std::atomic<bool>> cancelled;
        ThumbImageUpdateListener *listener_;
    };

    typedef std::list<Job> JobList;

    Impl() :
        active_(0)
    {
        int threadCount = 1;
#ifdef _OPENMP
        threadCount = omp_get_num_procs();
#endif

        threadPool_.reset(new Glib::ThreadPool(threadCount, 0));
        accuratePool_.reset(new Glib::ThreadPool(1, false));
    }
    ~Impl()
    {
        accuratePool_->shutdown(false);
        threadPool_->shutdown(false);
    }

    std::unique_ptr<Glib::ThreadPool> threadPool_;

    // Need to be a std::mutex because used in a std::condition_variable object...
    // This is the only exception besides PreviewLoader and GThreadMutex (guiutils.cc). MyMutex is used everywhere else
    std::mutex mutex_;

    JobList jobs_, accurateJobs_;
    std::unique_ptr<Glib::ThreadPool> accuratePool_;
    std::shared_ptr<std::atomic<bool>> activeAccurateCancel_;
    ThumbImageUpdateListener *activeAccurateListener_ = nullptr;
    std::map<ThumbImageUpdateListener *, unsigned> activeListeners_;

    std::atomic<unsigned int> active_;

    std::condition_variable inactive_;

    void
    processJob(bool accurate)
    {
        Job j;

        {
            std::lock_guard<std::mutex> lock(mutex_);

            auto &queue = accurate ? accurateJobs_ : jobs_;
            // nothing to do; could be jobs have been removed
            if (queue.empty()) {
                DEBUG("processing: nothing to do (%d)", queue.empty());
                return;
            }

            JobList::iterator i;

            // see if any priority jobs exist
            for (i = queue.begin(); i != queue.end(); ++i) {
                if (*(i->priority_)) {
                    DEBUG("processing(priority) %s", i->tbe_->thumbnail->getFileName().c_str());
                    break;
                }
            }

            // see if any none upgrade jobs exist
            if (i == queue.end()) {
                for (i = queue.begin(); i != queue.end(); ++i) {
                    if (!i->upgrade_) {
                        DEBUG("processing(not-upgrade) %s", i->tbe_->thumbnail->getFileName().c_str());
                        break;
                    }
                }
            }

            // if none, then use first
            if (i == queue.end()) {
                i = queue.begin();
                DEBUG("processing(first) %s", i->tbe_->thumbnail->getFileName().c_str());
            }

            // copy found job
            j = *i;

            // remove so not run again
            queue.erase(i);
            DEBUG("%d job(s) remaining", int(queue.size()));

            ++active_;
            ++activeListeners_[j.listener_];
            if (accurate) {
                activeAccurateCancel_ = j.cancelled;
                activeAccurateListener_ = j.listener_;
            }
        }

        // unlock and do processing; will relock on block exit, then call listener
        double scale = 1.0;
        rtengine::IImage8 *img = nullptr;
        bool faithful = accurate;
        std::string colorContext;
        Thumbnail *thm = j.tbe_->thumbnail;

        auto size_and_scale = j.tbe_->getDesiredPreviewSize();
        hidpi::LogicalSize &logical = size_and_scale.first;
        int device_scale = size_and_scale.second;
        int preview_height = logical.scaleToDevice(device_scale).height;

        std::shared_ptr<rtengine::procparams::ProcParams> params;
        bool attempted = false;
        try {
            const bool needed = accurate ? j.listener_->needsAccuratePreview(j.serial) : j.listener_->needsFastPreview(j.serial);
            if (!accurate && !needed) j.listener_->fastPreviewDeferred(j.serial);
            if (needed) {
                attempted = true;
                colorContext = ThumbnailPreview::colorKey();
                thm->getProcParams(); // Initialize normal defaults before taking the snapshot.
                params = std::make_shared<rtengine::procparams::ProcParams>(thm->snapshotProcParams());
                if (accurate) {
                    if (!*j.priority_) {
                        attempted = false;
                        j.listener_->accuratePreviewDeferred();
                    } else
                        img = thm->processAccuratePreview(*params, preview_height, scale,
                            [j] { return j.cancelled->load() || !j.priority_->load() || j.tbe_->updateSerial.load() != j.serial; });
                    if (!img && (thm->isBeingEdited() || !j.priority_->load() || j.tbe_->updateSerial.load() != j.serial))
                        j.listener_->accuratePreviewDeferred();
                } else if (j.upgrade_) {
                    if (thm->isQuick() || j.force_upgrade_)
                        img = thm->upgradeThumbImage(*params, preview_height, scale, j.force_upgrade_, &faithful);
                } else
                    img = thm->processThumbImage(*params, preview_height, scale, &faithful);
            }
        } catch (const Glib::Error &) {
        } catch (const std::exception &) {
        }

        if (img) {
            DEBUG("pushing image %s", thm->getFileName().c_str());
            ThumbImageUpdateListener::ImageUpdate update(
                img, logical, device_scale, scale,
                params->crop, params->cropGuide, params, faithful, colorContext);
            update.serial = j.serial;
            j.listener_->updateImage(update);
        } else if (attempted && j.tbe_->updateSerial.load() == j.serial
            && (!accurate || (!j.cancelled->load() && j.priority_->load() && !thm->isBeingEdited()))) {
            j.listener_->previewFailed(j.serial);
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (accurate) {
                activeAccurateCancel_.reset();
                activeAccurateListener_ = nullptr;
            }
            --active_;
            if (--activeListeners_[j.listener_] == 0) activeListeners_.erase(j.listener_);
            inactive_.notify_all();
        }
    }
    void processNextJob() { processJob(false); }
    void processNextAccurateJob() { processJob(true); }
};

ThumbImageUpdater *
ThumbImageUpdater::getInstance()
{
    static ThumbImageUpdater instance_;
    return &instance_;
}

ThumbImageUpdater::ThumbImageUpdater() :
    impl_(new Impl())
{
}

ThumbImageUpdater::~ThumbImageUpdater()
{
    removeAllJobs();
    delete impl_;
}

void ThumbImageUpdater::add(ThumbBrowserEntryBase *tbe, std::atomic<bool> *priority, bool upgrade, bool forceUpgrade, ThumbImageUpdateListener *l)
{
    // nobody listening?
    if (l == nullptr) {
        return;
    }

    std::lock_guard<std::mutex> lock(impl_->mutex_);

    // look up if an older version is in the queue
    Impl::JobList::iterator i(impl_->jobs_.begin());

    for (; i != impl_->jobs_.end(); ++i) {
        if (i->tbe_ == tbe &&
            i->listener_ == l &&
            i->upgrade_ == upgrade &&
            i->force_upgrade_ == forceUpgrade) {
            DEBUG("updating job %s", tbe->shortname.c_str());
            // we have one, update queue entry, will be picked up by thread when processed
            /*i->pparams_ = params;
            i->height_ = height; */
            i->priority_ = priority;
            i->serial = tbe->updateSerial.load();
            return;
        }
    }

    // create a new job and append to queue
    DEBUG("queueing job %s", tbe->shortname.c_str());
    impl_->jobs_.push_back(Impl::Job(tbe, priority, upgrade, forceUpgrade, l));
    impl_->jobs_.back().serial = tbe->updateSerial.load();

    DEBUG("adding run request %s", tbe->shortname.c_str());
    impl_->threadPool_->push(sigc::mem_fun(*impl_, &ThumbImageUpdater::Impl::processNextJob));
}

void ThumbImageUpdater::addAccurate(ThumbBrowserEntryBase *entry, std::atomic<bool> *priority, ThumbImageUpdateListener *listener)
{
    if (!listener) return;
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    for (auto &job : impl_->accurateJobs_)
        if (job.tbe_ == entry && job.listener_ == listener) {
            job.serial = entry->updateSerial.load();
            return;
        }
    Impl::Job job(entry, priority, false, false, listener);
    job.cancelled = std::make_shared<std::atomic<bool>>(false);
    job.serial = entry->updateSerial.load();
    impl_->accurateJobs_.push_back(std::move(job));
    impl_->accuratePool_->push(sigc::mem_fun(*impl_, &ThumbImageUpdater::Impl::processNextAccurateJob));
}

void ThumbImageUpdater::removeJobs(ThumbImageUpdateListener *listener)
{
    std::unique_lock<std::mutex> lock(impl_->mutex_);
    for (auto queue : {&impl_->jobs_, &impl_->accurateJobs_}) {
        for (auto job = queue->begin(); job != queue->end();) {
            if (job->listener_ == listener) job = queue->erase(job);
            else
                ++job;
        }
    }
    if (impl_->activeAccurateListener_ == listener && impl_->activeAccurateCancel_)
        impl_->activeAccurateCancel_->store(true);
    impl_->inactive_.wait(lock, [this, listener] { return impl_->activeListeners_.count(listener) == 0; });
}

void ThumbImageUpdater::removeAllJobs()
{
    std::unique_lock<std::mutex> lock(impl_->mutex_);
    impl_->jobs_.clear();
    impl_->accurateJobs_.clear();
    if (impl_->activeAccurateCancel_) impl_->activeAccurateCancel_->store(true);
    impl_->inactive_.wait(lock, [this] { return impl_->active_.load() == 0; });
}

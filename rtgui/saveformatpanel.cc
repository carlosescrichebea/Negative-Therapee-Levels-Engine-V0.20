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
#include <array>
#include <utility>

#include "saveformatpanel.h"
#include "jpegexport.h"
#include "thumbnail.h"
#include "thumbnailpreview.h"
#include <atomic>
#include <iomanip>
#include <glibmm/threadpool.h>
#include "multilangmgr.h"
#include "guiutils.h"

namespace
{

const std::array<std::pair<const char*, SaveFormat>, 7> sf_templates = {{
     {"JPEG (8-bit)", SaveFormat("jpg", 8, 8, false)},
     {"TIFF (8-bit)", SaveFormat("tif", 8, 8, false)},
     {"TIFF (16-bit)", SaveFormat("tif", 8, 16, false)},
     {"TIFF (16-bit float)", SaveFormat("tif", 8, 16, true)},
     {"TIFF (32-bit float)", SaveFormat("tif", 8, 32, true)},
     {"PNG (8-bit)", SaveFormat("png", 8, 8, false)},
     {"PNG (16-bit)", SaveFormat("png", 16, 8, false)}
}};

std::atomic<bool> jpegWorkersStopping{false};
std::unique_ptr<Glib::ThreadPool> jpegWorkers;

}

SaveFormatPanel::SaveFormatPanel () : listener (nullptr)
{


    // ---------------------  FILE FORMAT SELECTOR


    Gtk::Grid* hb1 = Gtk::manage (new Gtk::Grid ());
    hb1->set_column_spacing(5);
    hb1->set_row_spacing(5);
    setExpandAlignProperties(hb1, true, false, Gtk::ALIGN_FILL, Gtk::ALIGN_CENTER);
    Gtk::Label* flab = Gtk::manage (new Gtk::Label (M("SAVEDLG_FILEFORMAT") + ":"));
    setExpandAlignProperties(flab, false, false, Gtk::ALIGN_START, Gtk::ALIGN_CENTER);
    format = Gtk::manage (new MyComboBoxText ());
    setExpandAlignProperties(format, true, false, Gtk::ALIGN_FILL, Gtk::ALIGN_CENTER);
    format->signal_changed ().connect (sigc::mem_fun (*this, &SaveFormatPanel::formatChanged));

    for (const auto& sf_template : sf_templates) {
        format->append(sf_template.first);
    }

    hb1->attach (*flab, 0, 0, 1, 1);
    hb1->attach (*format, 1, 0, 1, 1);
    hb1->show_all();

    // ---------------------  JPEG OPTIONS


    jpegOpts = Gtk::manage (new Gtk::Grid ());
    jpegOpts->set_column_spacing(15);
    jpegOpts->set_row_spacing(5);
    setExpandAlignProperties(jpegOpts, true, false, Gtk::ALIGN_FILL, Gtk::ALIGN_CENTER);

    jpegQual = Gtk::manage (new Adjuster (M("SAVEDLG_JPEGQUAL"), 0, 100, 1, 100) );
    setExpandAlignProperties(jpegQual, true, false, Gtk::ALIGN_FILL, Gtk::ALIGN_CENTER);
    jpegQual->setAdjusterListener (this);

    jpegSubSampLabel = Gtk::manage (new Gtk::Label (M("SAVEDLG_SUBSAMP") + Glib::ustring(":")) );
    setExpandAlignProperties(jpegSubSampLabel, true, false, Gtk::ALIGN_START, Gtk::ALIGN_CENTER);

    jpegSubSamp = Gtk::manage (new MyComboBoxText ());
    setExpandAlignProperties(jpegSubSamp, true, false, Gtk::ALIGN_FILL, Gtk::ALIGN_CENTER);
    jpegSubSamp->append (M("SAVEDLG_SUBSAMP_1"));
    jpegSubSamp->append (M("SAVEDLG_SUBSAMP_2"));
    jpegSubSamp->append (M("SAVEDLG_SUBSAMP_3"));
    jpegSubSamp->set_tooltip_text (M("SAVEDLG_SUBSAMP_TOOLTIP"));
    jpegSubSamp->set_active (2);
    jpegSubSamp->signal_changed().connect( sigc::mem_fun(*this, &SaveFormatPanel::formatChanged) );

    jpegOpts->attach(*jpegQual, 0, 0, 1, 2);
    jpegOpts->attach(*jpegSubSampLabel, 1, 0, 1, 1);
    jpegOpts->attach(*jpegSubSamp, 1, 1, 1, 1);
    auto longLabel = Gtk::manage(new Gtk::Label(M("SAVEDLG_JPEG_LONG_EDGE")));
    longLabel->set_halign(Gtk::ALIGN_START);
    jpegLongEdge = Gtk::manage(new Gtk::SpinButton());
    jpegLongEdge->set_name("jpeg-long-edge");
    jpegLongEdge->set_range(0,65500);
    jpegLongEdge->set_increments(100,1000);
    jpegLongEdge->set_digits(0);
    jpegLongEdge->set_tooltip_text(M("SAVEDLG_JPEG_LONG_EDGE_TOOLTIP"));
    jpegLongEdge->signal_value_changed().connect(sigc::mem_fun(*this,&SaveFormatPanel::formatChanged));
    jpegEstimate = Gtk::manage(new Gtk::Label(M("SAVEDLG_JPEG_ESTIMATE_UNAVAILABLE")));
    jpegEstimate->set_name("jpeg-size-estimate");
    jpegEstimate->set_halign(Gtk::ALIGN_START);
    jpegEstimate->set_line_wrap(true);
    jpegEstimate->set_tooltip_text(M("SAVEDLG_JPEG_ESTIMATE_TOOLTIP"));
    jpegOpts->attach(*longLabel,0,2,2,1);
    jpegOpts->attach(*jpegLongEdge,0,3,2,1);
    jpegOpts->attach(*jpegEstimate,0,4,2,1);
    jpegOpts->show_all ();

    // ---------------------  TIFF OPTIONS


    tiffUncompressed = Gtk::manage (new Gtk::CheckButton (M("SAVEDLG_TIFFUNCOMPRESSED")) );
    setExpandAlignProperties(tiffUncompressed, true, false, Gtk::ALIGN_FILL, Gtk::ALIGN_CENTER);
    tiffUncompressed->signal_toggled().connect( sigc::mem_fun(*this, &SaveFormatPanel::formatChanged));
    tiffUncompressed->show_all();

    bigTiff = Gtk::manage (new Gtk::CheckButton (M("SAVEDLG_BIGTIFF")) );
    setExpandAlignProperties(bigTiff, true, false, Gtk::ALIGN_FILL, Gtk::ALIGN_CENTER);
    bigTiff->signal_toggled().connect( sigc::mem_fun(*this, &SaveFormatPanel::formatChanged));
    bigTiff->show_all();


    // ---------------------  MAIN BOX


    savesPP = Gtk::manage (new Gtk::CheckButton (M("SAVEDLG_SAVESPP")));
    savesPP->signal_toggled().connect( sigc::mem_fun(*this, &SaveFormatPanel::formatChanged));
    savesPP->show_all();

    set_column_spacing(5);
    set_row_spacing(5);

    attach (*hb1, 0, 0, 1, 1);
    attach (*jpegOpts, 0, 1, 1, 1);
    attach (*tiffUncompressed, 0, 2, 1, 1);
    attach (*bigTiff, 0, 3, 1, 1);
    attach (*savesPP, 0, 4, 1, 2);
    signal_map().connect(sigc::mem_fun(*this, &SaveFormatPanel::scheduleJpegEstimate));
}

struct SaveFormatPanel::JpegPreviewJob {
    std::shared_ptr<Thumbnail> thumbnail;
    const Glib::ustring filename;
    const bool raw;
    const rtengine::procparams::ProcParams params;
    const int width, height;
    bool started = false;
    std::atomic<bool> done{false}, cancelled{false};
    Glib::RefPtr<Gdk::Pixbuf> pixels;
    int sampleWidth = 0, sampleHeight = 0;

    JpegPreviewJob(Thumbnail* source, const rtengine::procparams::ProcParams& profile, int w, int h)
        : filename(source->getFileName()), raw(source->getType() == FT_Raw), params(profile), width(w), height(h)
    {
        source->increaseRef();
        thumbnail = std::shared_ptr<Thumbnail>(source, [](Thumbnail* value) { value->decreaseRef(); });
    }

    void prepare()
    {
        if (cancelled || jpegWorkersStopping) return;
        double scale = 1.;
        auto image = thumbnail->jpegEstimatePreview(params, scale);
        if (!image) {
            ThumbnailPreview::Image rendered;
            if (!ThumbnailPreview::render(filename, raw, params, [this] { return cancelled || jpegWorkersStopping; }, rendered)) return;
            image = rendered.pixels;
            scale = rendered.scale;
        }

        // Queue entries have thumbnail dimensions, so recover the full image
        // geometry from the scale of the uncropped preview.
        sampleWidth = width > 0 ? width : int(std::lround(image->get_width() * scale));
        sampleHeight = height > 0 ? height : int(std::lround(image->get_height() * scale));
        const auto& crop = params.crop;
        if (crop.enabled) {
            const int x = std::max(0, std::min(image->get_width() - 1, int(crop.x / scale)));
            const int y = std::max(0, std::min(image->get_height() - 1, int(crop.y / scale)));
            const int w = std::max(1, std::min(image->get_width() - x, int(std::lround(crop.w / scale))));
            const int h = std::max(1, std::min(image->get_height() - y, int(std::lround(crop.h / scale))));
            image = Gdk::Pixbuf::create_subpixbuf(image, x, y, w, h);
        }
        pixels = image;
    }
};

struct SaveFormatPanel::JpegEstimateJob {
    std::atomic<bool> done{false}, cancelled{false};
    JpegExport::Estimate result;
};

SaveFormatPanel::~SaveFormatPanel()
{
    estimateDelay.disconnect();
    estimatePoll.disconnect();
    if (jpegPreview) jpegPreview->cancelled = true;
    if (jpegJob) jpegJob->cancelled = true;
}

void SaveFormatPanel::shutdownJpegEstimates()
{
    jpegWorkersStopping = true;
    if (jpegWorkers) jpegWorkers->shutdown();
}

void SaveFormatPanel::setJpegSource(Thumbnail* thumbnail, const rtengine::procparams::ProcParams& params,
                                   int width, int height)
{
    if (jpegPreview && jpegPreview->thumbnail.get() == thumbnail && jpegPreview->width == width
        && jpegPreview->height == height && ThumbnailPreview::sameRenderingParams(jpegPreview->params, params)) {
        return;
    }
    if (jpegPreview) jpegPreview->cancelled = true;
    jpegPreview = thumbnail ? std::make_shared<JpegPreviewJob>(thumbnail, params, width, height) : nullptr;
    scheduleJpegEstimate();
}

void SaveFormatPanel::scheduleJpegEstimate()
{
    estimateDelay.disconnect();
    estimatePoll.disconnect();
    if (jpegJob) jpegJob->cancelled = true;
    if (!jpegPreview || getFormat().format != "jpg") {
        jpegEstimate->set_text(M("SAVEDLG_JPEG_ESTIMATE_UNAVAILABLE"));
        return;
    }
    jpegEstimate->set_text(M("SAVEDLG_JPEG_ESTIMATING"));
    if (!get_mapped()) return;

    estimateDelay = Glib::signal_timeout().connect([this]() -> bool {
        if (!get_mapped() || jpegWorkersStopping) return false;
        if (!jpegWorkers) jpegWorkers.reset(new Glib::ThreadPool(1, false));
        const auto preview = jpegPreview;
        if (!preview->started) {
            preview->started = true;
            jpegWorkers->push([preview]() {
                try { preview->prepare(); } catch (...) {}
                preview->done.store(true, std::memory_order_release);
            });
        }
        if (!preview->done.load(std::memory_order_acquire)) return true;
        if (!preview->pixels) {
            jpegEstimate->set_text(M("SAVEDLG_JPEG_ESTIMATE_UNAVAILABLE"));
            return false;
        }

        const auto format = getFormat();
        const auto size = JpegExport::dimensions(preview->params, format, preview->sampleWidth, preview->sampleHeight);
        jpegJob = std::make_shared<JpegEstimateJob>();
        const auto job = jpegJob;
        const auto pixels = preview->pixels;
        jpegWorkers->push([job, pixels, size, format]() {
            try {
                if (!job->cancelled && !jpegWorkersStopping) job->result = JpegExport::estimate(pixels, size, format.jpegQuality, format.jpegSubSamp);
            } catch (...) {
                job->result = {};
            }
            job->done.store(true, std::memory_order_release);
        });
        estimatePoll = Glib::signal_timeout().connect([this, job]() -> bool {
            if (!job->done.load(std::memory_order_acquire)) return true;
            if (job->cancelled || job != jpegJob) return false;
            if (job->result.bytes <= 0.) {
                jpegEstimate->set_text(M("SAVEDLG_JPEG_ESTIMATE_UNAVAILABLE"));
            } else {
                const bool kilo = job->result.bytes < 1024. * 1024.;
                const double divisor = kilo ? 1024. : 1024. * 1024.;
                const auto weight = [divisor](double bytes) {
                    return Glib::ustring::format(std::fixed, std::setprecision(1), bytes / divisor);
                };
                jpegEstimate->set_text(Glib::ustring::compose(M("SAVEDLG_JPEG_ESTIMATE_RANGE"),
                    weight(job->result.bytes * (1. - job->result.uncertainty)),
                    weight(job->result.bytes * (1. + job->result.uncertainty)), kilo ? "KB" : "MB"));
            }
            return false;
        }, 40);
        return false;
    }, 180);
}

void SaveFormatPanel::init (const SaveFormat &sf)
{
    FormatChangeListener* const tmp = listener;
    listener = nullptr;

    std::pair<int, std::size_t> index;

    for (std::size_t i = 0; i < sf_templates.size(); ++i) {
        // Without relating the other SaveFormat fields to the
        // SaveFormat::format by additional logic the best
        // way is computing a weight for fitting the input
        // to one of the sf_templates.
        // The format field must match exactly, tiffBits,
        // tiffFloat, and pngBits fields all weigh the same.
        // By providing sane sets of parameters in getFormat()
        // we have perfect matches. If the parameters were
        // tampered with, some entry within SaveFormat::format
        // will be selected, which will be consistent again.

        const int weight =
            10 * (sf.format == sf_templates[i].second.format)
            + (sf.tiffBits == sf_templates[i].second.tiffBits)
            + (sf.tiffFloat == sf_templates[i].second.tiffFloat)
            + (sf.pngBits == sf_templates[i].second.pngBits);

        if (weight > index.first) {
            index = {weight, i};
        }
    }

    format->set_active(index.second);

    jpegSubSamp->set_active(sf.jpegSubSamp - 1);
    jpegQual->setValue(sf.jpegQuality);
    jpegLongEdge->set_value(std::max(0,std::min(65500,sf.jpegLongEdge)));
    savesPP->set_active(sf.saveParams);
    tiffUncompressed->set_active(sf.tiffUncompressed);
    bigTiff->set_active(sf.bigTiff);

    listener = tmp;
}

void SaveFormatPanel::commitJpegLongEdge()
{
    if (jpegLongEdge->is_sensitive()) jpegLongEdge->update();
}

SaveFormat SaveFormatPanel::getFormat ()
{
    SaveFormat sf;

    const unsigned int sel = format->get_active_row_number();

    if (sel < sf_templates.size()) {
        sf = sf_templates[sel].second;
    }

    sf.jpegLongEdge = jpegLongEdge->get_value_as_int();
    sf.jpegQuality = jpegQual->getValue();
    sf.jpegSubSamp = jpegSubSamp->get_active_row_number() + 1;
    sf.tiffUncompressed = tiffUncompressed->get_active();
    sf.bigTiff = bigTiff->get_active();
    sf.saveParams = savesPP->get_active();

    return sf;
}

void SaveFormatPanel::formatChanged ()
{
    scheduleJpegEstimate();
    const unsigned int act = format->get_active_row_number();

    if (act >= sf_templates.size()) {
        return;
    }

    const Glib::ustring& fr = sf_templates[act].second.format;

    if (fr == "jpg") {
        jpegOpts->show_all();
        tiffUncompressed->hide();
        bigTiff->hide();
    } else if (fr == "png") {
        jpegOpts->hide();
        tiffUncompressed->hide();
        bigTiff->hide();
    } else if (fr == "tif") {
        jpegOpts->hide();
        tiffUncompressed->show_all();
        bigTiff->show_all();
    }

    if (listener) {
        listener->formatChanged (fr);
    }
}

void SaveFormatPanel::adjusterChanged(Adjuster* a, double newval)
{
    scheduleJpegEstimate();
    const unsigned int act = format->get_active_row_number();

    if (act >= sf_templates.size()) {
        return;
    }

    if (listener) {
        listener->formatChanged(sf_templates[act].second.format);
    }
}

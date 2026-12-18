/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "imagecomparison.h"

#include <algorithm>
#include <cmath>
#include <atomic>
#include <glibmm/threadpool.h>
#include "imagearea.h"
#include "multilangmgr.h"
#include "rtengine/refreshmap.h"

using rtengine::procparams::ProcParams;

// A loader owns no GTK objects and never calls back into an editor. A cancelled
// job frees its image itself, even if its tab closed before disk I/O finished.
// A single worker bounds transient RAW loads during rapid file/tab switching.
struct ImageComparison::LoadState {
    std::atomic<bool> done{false}, cancelled{false};
    rtengine::InitialImage* image = nullptr;
    int error = 0;
    ~LoadState() { if (image) image->decreaseRef(); }
};

ImageComparison::ImageComparison(ImageArea& imageArea) : area(imageArea)
{
}

ImageComparison::~ImageComparison()
{
    loadConnection.disconnect();
    if (loading) loading->cancelled = true;
    loading.reset();
    focusConnection.disconnect();
    cancelDrag();
    if (processor) processor->stopProcessing();
    crop.reset(); // Crop workers/listeners must go before their processor.
    if (processor) processor->setPreviewImageListener(nullptr);
    preview.reset();
    if (processor) rtengine::StagedImageProcessor::destroy(processor);
}

ProcParams ImageComparison::neutralParams(const ProcParams& current)
{
    ProcParams neutral; // Built-in neutral defaults, including camera WB.
    // Only spatial transforms follow the editor. All tonal, colour, negative,
    // local and scanner-look tools retain their disabled/neutral defaults.
    neutral.coarse = current.coarse;
    neutral.rotate = current.rotate;
    // The crop panel fills in dimensions even while disabled. Those inert
    // values must not invalidate the cached reference on unrelated edits.
    if (current.crop.enabled) neutral.crop = current.crop;
    neutral.commonTrans = current.commonTrans;
    neutral.distortion = current.distortion;
    // The perspective panel fills focal length from EXIF on its first write,
    // including when no perspective correction is in use. Cache only fields
    // used by the selected transform, not metadata/UI annotations. This follows
    // ImProcFunctions::needsPerspective and keeps the rendered geometry intact.
    const auto& perspective = current.perspective;
    if (perspective.method == "simple") {
        neutral.perspective.horizontal = perspective.horizontal;
        neutral.perspective.vertical = perspective.vertical;
    } else if (perspective.method == "camera_based" && perspective.render
        && (perspective.camera_pitch || perspective.camera_roll
            || perspective.camera_shift_horiz || perspective.camera_shift_vert
            || perspective.camera_yaw || perspective.projection_pitch
            || perspective.projection_rotate || perspective.projection_shift_horiz
            || perspective.projection_shift_vert || perspective.projection_yaw)) {
        neutral.perspective = perspective;
        neutral.perspective.horizontal = neutral.perspective.vertical = 0.;
        neutral.perspective.control_line_values.clear();
        neutral.perspective.control_line_types.clear();
    }
    neutral.lensProf = current.lensProf;
    neutral.lensProf.useVign = false;
    neutral.lensProf.useCA = false;
    neutral.raw.bayersensor.imageNum = current.raw.bayersensor.imageNum;
    return neutral;
}

bool ImageComparison::open(const Glib::ustring& source, bool raw,
                           const ProcParams& current, rtengine::StagedImageProcessor* after)
{
    if (!after || source.empty()) return false;
    edited = after;
    requested = neutralParams(current);
    edited->getMonitorProfile(monitor, intent);
    loading = std::make_shared<LoadState>();
    const auto job = loading;
    static Glib::ThreadPool loader(1, false);
    loader.push([job, source, raw]() {
        if (!job->cancelled) {
            try {
                job->image = rtengine::InitialImage::load(source, raw, &job->error, nullptr);
            } catch (...) {
                job->error = 1;
            }
        }
        job->done.store(true, std::memory_order_release);
    });
    loadConnection = Glib::signal_timeout().connect(sigc::mem_fun(*this, &ImageComparison::finishOpen), 20);
    return true;
}

bool ImageComparison::finishOpen()
{
    if ((!preloadAllowed && !active) || !loading->done.load(std::memory_order_acquire)) return true;
    if (!loading->image || loading->error) {
        failed = true;
        loading.reset();
        area.queue_draw();
        return false;
    }
    auto image = loading->image;
    loading->image = nullptr;
    loading.reset();
    processor = rtengine::StagedImageProcessor::create(image);
    processor->setPreviewThreadCount(1); // Leave CPU capacity to the edited RAW.
    preview.reset(new PreviewHandler);
    // Use the existing completed-frame delivery to reject obsolete geometry.
    // The 1px thumbnail is only a completion token; display pixels come from
    // the monitor-managed preview and DetailedCrop, never that thumbnail.
    preview->thumbnailWidth = preview->thumbnailHeight = 1;
    preview->thumbnailListener = [this](const Glib::RefPtr<Gdk::Pixbuf>&, const ProcParams& rendered, double) {
        // The engine resolves Camera WB into measured temperature/green and
        // writes them back into its private parameters. They are not a new
        // reference request: compare the immutable geometry/frame identity.
        if (neutralParams(rendered) == requested) {
            ready = true;
            rough.clear();
            area.queue_draw();
        }
    };
    processor->setPreviewScale(10);
    processor->setPreviewImageListener(preview.get());
    processor->setMonitorProfile(monitor, intent);
    crop.reset(new CropHandler);
    // No edit-data provider is required for the neutral reference. Register
    // this redraw-only display handler after creating the native crop.
    crop->newImage(processor, false);
    crop->setDisplayHandler(this);
    *processor->beginUpdateParams() = requested;
    processor->endUpdateParams(rtengine::EvPhotoLoaded);
    return false; // Remove the loader-completion timeout.
}

void ImageComparison::update(const ProcParams& current)
{
    if (!edited) return;
    const auto neutral = neutralParams(current);
    Glib::ustring profile;
    rtengine::RenderingIntent renderingIntent;
    edited->getMonitorProfile(profile, renderingIntent);
    if (neutral == requested && profile == monitor && renderingIntent == intent) return;
    monitor = profile;
    intent = renderingIntent;
    requested = neutral;
    if (!processor) return; // Finish the pending load with the latest geometry/profile.
    processor->setMonitorProfile(monitor, intent);
    ready = false;
    viewportValid = false;
    rough.clear();
    *processor->beginUpdateParams() = requested;
    processor->endUpdateParams(rtengine::EvProfileChanged);
    area.queue_draw();
}

void ImageComparison::setActive(bool value)
{
    cancelDrag();
    active = value;
    if (value) {
        position = .5;
        if (!focusConnection.connected()) {
            if (auto window = dynamic_cast<Gtk::Window*>(area.get_toplevel())) {
                focusConnection = window->property_is_active().signal_changed().connect([this, window]() {
                    if (!window->is_active()) cancelDrag();
                });
            }
        }
    }
    area.queue_draw();
}

void ImageComparison::setPosition(double value)
{
    position = std::max(0., std::min(1., value));
    area.queue_draw(); // No processor or viewport updates for divider motion.
}

void ImageComparison::paint(const Cairo::RefPtr<Cairo::Context>& cr, CropHandler& after,
                            hidpi::LogicalCoord offset, hidpi::LogicalSize clip, double zoom)
{
    if (!active && !preloadAllowed) return;
    // Synchronise the cached viewport when the editor has been idle.
    const int scale = after.getDeviceScale();
    const auto imageSize = after.getSize();
    bounds = Gdk::Rectangle(offset.x, offset.y,
        std::max(0, std::min(clip.width, int(std::ceil(imageSize.width * zoom / scale)))),
        std::max(0, std::min(clip.height, int(std::ceil(imageSize.height * zoom / scale)))));
    if (bounds.get_width() <= 0 || bounds.get_height() <= 0) return;
    if (!ready) {
        if (!active) return;
        // Never label the edited pixels as an original while loading or
        // waiting for newly aligned geometry.
        cr->save();
        cr->rectangle(bounds.get_x(), bounds.get_y(), bounds.get_width() * position, bounds.get_height());
        cr->set_source_rgb(.14, .14, .14);
        cr->fill();
        cr->restore();
        return;
    }

    const auto anchor = after.getAnchorPosition();
    const auto size = after.getDeviceWSize();
    const int czoom = zoom >= 1. ? int(std::lround(zoom * 1000)) : int(std::lround(10. / zoom));
    if (!viewportValid || anchor.x != viewAnchor.x || anchor.y != viewAnchor.y
        || size.width != viewSize.width || size.height != viewSize.height || scale != viewScale || czoom != viewZoom) {
        crop->setEnabled(false);
        crop->setDeviceScale(scale);
        crop->setWSize(hidpi::LogicalSize(size.width / scale, size.height / scale));
        crop->setZoom(czoom);
        crop->setAnchorPosition(anchor, false);
        crop->setEnabled(true);
        if (zoom >= 1. && !processor->getHighQualComputed()) {
            processor->setHighQualComputed();
            processor->startProcessing(M_HIGHQUAL);
        }
        viewAnchor = anchor; viewSize = size; viewScale = scale; viewZoom = czoom;
        viewportValid = true;
        rough.clear();
    }

    Glib::RefPtr<Gdk::Pixbuf> pixels;
    {
        MyMutex::MyLock lock(crop->cimg);
        const auto beforePos = crop->getPosition(), afterPos = after.getPosition();
        if (beforePos.x == afterPos.x && beforePos.y == afterPos.y) pixels = crop->cropPixbuf;
    }
    if (!pixels) {
        if (!rough) {
            rough = preview->getRoughImage(after.getPosition(),
                hidpi::LogicalSize(size.width / scale, size.height / scale).scaleToDevice(scale), zoom);
        }
        pixels = rough;
    }
    if (!pixels || !active) return;
    cr->save();
    cr->rectangle(bounds.get_x(), bounds.get_y(), bounds.get_width() * position, bounds.get_height());
    cr->clip();
    Gdk::Cairo::set_source_pixbuf(cr, pixels, offset.x, offset.y);
    const auto pattern = hidpi::getSourceForSurface(cr);
    hidpi::setDeviceScale(pattern->get_surface(), scale);
    cr->paint();
    cr->restore();
}

void ImageComparison::paintControls(const Cairo::RefPtr<Cairo::Context>& cr, int infoBottom)
{
    if (!active || bounds.get_width() <= 0 || bounds.get_height() <= 0) return;
    const double x = bounds.get_x() + position * bounds.get_width();
    const double top = bounds.get_y(), bottom = top + bounds.get_height(), middle = (top + bottom) / 2.;
    cr->save();
    cr->rectangle(bounds.get_x() - 13, top, bounds.get_width() + 26, bounds.get_height());
    cr->clip();
    cr->set_source_rgba(0., 0., 0., .6);
    cr->set_line_width(3.);
    cr->move_to(x, top); cr->line_to(x, bottom); cr->stroke();
    cr->set_source_rgba(1., 1., 1., .9);
    cr->set_line_width(1.);
    cr->move_to(x, top); cr->line_to(x, bottom); cr->stroke();
    cr->arc(x, middle, 11., 0., 2. * M_PI);
    cr->set_source_rgba(.12, .12, .12, .85); cr->fill_preserve();
    cr->set_source_rgba(1., 1., 1., .9); cr->stroke();
    for (int direction : {-1, 1}) {
        cr->move_to(x + direction * 3, middle - 3);
        cr->line_to(x + direction * 6, middle);
        cr->line_to(x + direction * 3, middle + 3);
        cr->stroke();
    }
    const double labelTop = std::max(top + 8., double(infoBottom + 6));
    auto label = [this, &cr, labelTop](const Glib::ustring& text, double left) {
        auto layout = area.create_pango_layout(text);
        int width, height; layout->get_pixel_size(width, height);
        cr->set_source_rgba(0., 0., 0., .55);
        cr->rectangle(left - 5, labelTop, width + 10, height + 6); cr->fill();
        cr->set_source_rgba(1., 1., 1., .9);
        cr->move_to(left, labelTop + 3); layout->show_in_cairo_context(cr);
    };
    cr->save();
    cr->rectangle(bounds.get_x(), top, bounds.get_width() * position, bounds.get_height()); cr->clip();
    label(M(failed ? "COMPARISON_FAILED" : ready ? "GENERAL_BEFORE" : "COMPARISON_LOADING"), bounds.get_x() + 12);
    cr->restore();
    cr->save();
    cr->rectangle(x, top, bounds.get_width() * (1. - position), bounds.get_height()); cr->clip();
    auto after = area.create_pango_layout(M("GENERAL_AFTER"));
    int width, height; after->get_pixel_size(width, height);
    label(M("GENERAL_AFTER"), bounds.get_x() + bounds.get_width() - width - 12);
    cr->restore();
    cr->restore();
}

bool ImageComparison::hit(double x, double y) const
{
    if (!active || bounds.get_width() <= 0 || bounds.get_height() <= 0) return false;
    const double divider = bounds.get_x() + position * bounds.get_width();
    const double middle = bounds.get_y() + bounds.get_height() / 2.;
    return y >= bounds.get_y() && y <= bounds.get_y() + bounds.get_height()
        && (std::abs(x - divider) <= 6 || (std::abs(x - divider) <= 12 && std::abs(y - middle) <= 12));
}

bool ImageComparison::press(GdkEventButton* event)
{
    if (event->button != 1 || !hit(event->x, event->y)) return false;
    if (event->type == GDK_2BUTTON_PRESS) {
        cancelDrag();
        setPosition(.5);
    } else if (event->type == GDK_BUTTON_PRESS) {
        dragging = true;
        gtk_grab_add(GTK_WIDGET(area.gobj()));
    }
    return true;
}

bool ImageComparison::motion(GdkEventMotion* event)
{
    if (!dragging) return false;
    if (!(event->state & GDK_BUTTON1_MASK)) {
        cancelDrag();
        return false;
    }
    setPosition((event->x - bounds.get_x()) / bounds.get_width());
    return true;
}

bool ImageComparison::release(GdkEventButton* event)
{
    if (!dragging || event->button != 1) return false;
    // Keep the last delivered motion. A release recovered from another
    // window can carry coordinates in that window's coordinate system.
    cancelDrag();
    return true;
}

void ImageComparison::cancelDrag()
{
    if (!dragging) return;
    dragging = false;
    if (gtk_widget_has_grab(GTK_WIDGET(area.gobj()))) gtk_grab_remove(GTK_WIDGET(area.gobj()));
}

void ImageComparison::cropImageUpdated()
{
    area.queue_draw(); // Also complete the warmed viewport while hidden.
}

bool ImageComparison::hasDetailedPreview() const
{
    if (!crop) return false;
    MyMutex::MyLock lock(crop->cimg);
    return bool(crop->cropPixbuf);
}

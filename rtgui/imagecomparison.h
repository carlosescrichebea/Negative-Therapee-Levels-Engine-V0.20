/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <memory>
#include "crophandler.h"
#include "previewhandler.h"

class ImageArea;

// Display-only reference. It owns a separate processor and never writes an
// editor profile, notifies history, or supplies an image to the export queue.
class ImageComparison final : public CropDisplayHandler
{
public:
    explicit ImageComparison(ImageArea& area);
    ~ImageComparison() override;
    bool open(const Glib::ustring& source, bool raw,
              const rtengine::procparams::ProcParams& current,
              rtengine::StagedImageProcessor* edited);
    static rtengine::procparams::ProcParams neutralParams(const rtengine::procparams::ProcParams& current);
    void update(const rtengine::procparams::ProcParams& current);
    void setActive(bool value);
    bool isActive() const { return active; }
    bool isReady() const { return ready; }
    bool hasFailed() const { return failed; }
    void setPreloadAllowed(bool allowed) { preloadAllowed = allowed; }
    bool hasDetailedPreview() const;
    double getPosition() const { return position; }
    void setPosition(double value);
    Gdk::Rectangle getBounds() const { return bounds; }
    void paint(const Cairo::RefPtr<Cairo::Context>& cr, CropHandler& after,
               hidpi::LogicalCoord offset, hidpi::LogicalSize clip, double zoom);
    void paintControls(const Cairo::RefPtr<Cairo::Context>& cr, int infoBottom);
    bool hit(double x, double y) const;
    bool press(GdkEventButton* event);
    bool motion(GdkEventMotion* event);
    bool release(GdkEventButton* event);
    void cancelDrag();
    void cropImageUpdated() override;

private:
    struct LoadState;
    std::shared_ptr<LoadState> loading;
    sigc::connection loadConnection;
    bool finishOpen();
    bool failed = false;
    bool preloadAllowed = true;
    ImageArea& area;
    rtengine::StagedImageProcessor* processor = nullptr;
    rtengine::StagedImageProcessor* edited = nullptr;
    std::unique_ptr<PreviewHandler> preview;
    std::unique_ptr<CropHandler> crop;
    rtengine::procparams::ProcParams requested;
    bool active = false, ready = false, dragging = false, viewportValid = false;
    double position = .5;
    Gdk::Rectangle bounds;
    ImageCoord viewAnchor;
    hidpi::DeviceSize viewSize;
    int viewScale = 0, viewZoom = 0;
    Glib::RefPtr<Gdk::Pixbuf> rough;
    Glib::ustring monitor;
    rtengine::RenderingIntent intent;
    sigc::connection focusConnection;
};

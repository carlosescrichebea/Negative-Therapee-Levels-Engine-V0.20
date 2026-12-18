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
#pragma once

#include <gtkmm.h>

#include "guiutils.h"
#include "options.h"
#include "widgets/basic/adjuster.h"

#include "rtengine/noncopyable.h"
#include "rtengine/procparams.h"
#include <memory>

class Thumbnail;

class FormatChangeListener
{
public:
    virtual ~FormatChangeListener() = default;
    virtual void formatChanged(const Glib::ustring& format) = 0;
};

class SaveFormatPanel : public Gtk::Grid, public AdjusterListener, public rtengine::NonCopyable
{

protected:
    struct JpegPreviewJob;
    struct JpegEstimateJob;
    std::shared_ptr<JpegPreviewJob> jpegPreview;
    std::shared_ptr<JpegEstimateJob> jpegJob;
    sigc::connection estimateDelay, estimatePoll;
    Gtk::SpinButton* jpegLongEdge;
    Gtk::Label* jpegEstimate;
    void scheduleJpegEstimate();
    Adjuster*           jpegQual;
    Gtk::CheckButton*   tiffUncompressed;
    Gtk::CheckButton*   bigTiff;
    MyComboBoxText*     format;
    MyComboBoxText*     jpegSubSamp;
    Gtk::Grid*          formatOpts;
    Gtk::Grid*          jpegOpts;
    Gtk::Label*         jpegSubSampLabel;
    FormatChangeListener* listener;
    Gtk::CheckButton*   savesPP;


public:

    SaveFormatPanel ();
    ~SaveFormatPanel () override;
    static void shutdownJpegEstimates();
    void        setListener     (FormatChangeListener* l)
    {
        listener = l;
    }

    void setJpegSource(Thumbnail* thumbnail, const rtengine::procparams::ProcParams& params,
                       int width = 0, int height = 0);
    void        init            (const SaveFormat& sf);
    SaveFormat  getFormat       ();
    void        commitJpegLongEdge();

    void        formatChanged   ();
    void        adjusterChanged (Adjuster* a, double newval) override;
};

/*
 *  This file is part of RawTherapee.
 *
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

#include "cachemanager.h"
#include "multilangmgr.h"
#include "thumbnail.h"
#include "virtualcopy.h"
#include "thumbnailpreview.h"
#include <sstream>
#include <iomanip>
#include <cstdio>
#include <cstdlib>
#include "rtengine/colortemp.h"
#include "rtengine/imagedata.h"
#include "rtengine/image8.h"
#include "rtengine/procparams.h"
#include "rtengine/rtthumbnail.h"
#include <glib/gstdio.h>
#include <glibmm/timezone.h>
#include <glibmm/spawn.h>
#include <giomm/appinfo.h>

#include "rtengine/dynamicprofile.h"
#include "rtengine/metadata.h"
#include "rtengine/profilestore.h"
#include "rtengine/settings.h"
#include "rtengine/utils.h"
#include "guiutils.h"
#include "batchqueue.h"
#include "extprog.h"
#include "md5helper.h"
#include "pathutils.h"
#include "paramsedited.h"
#include "ppversion.h"
#include "procparamchangers.h"
#include "version.h"

#ifdef _WIN32
#include "rtengine/leanwindows.h"
#include <shellapi.h>
#endif // _WIN32

namespace {

bool CPBDump(
    const Glib::ustring& commFName,
    const Glib::ustring& imageFName,
    const Glib::ustring& profileFName,
    const Glib::ustring& defaultPParams,
    const CacheImageData* cfs,
    bool flagMode
)
{
    const std::unique_ptr<Glib::KeyFile> kf(new Glib::KeyFile);

    if (!kf) {
        return false;
    }

    // open the file in write mode
    const std::unique_ptr<FILE, int (*)(FILE *)> f(g_fopen(commFName.c_str(), "wt"), &std::fclose);

    if (!f) {
        printf ("CPBDump(\"%s\") >>> Error: unable to open file with write access!\n", commFName.c_str());
        return false;
    }

    const auto& options = App::get().options();
    try {
        kf->set_string ("RT General", "CachePath", options.cacheBaseDir);
        kf->set_string ("RT General", "AppVersion", RTVERSION);
        kf->set_integer ("RT General", "ProcParamsVersion", PPVERSION);
        kf->set_string ("RT General", "ImageFileName", imageFName);
        kf->set_string ("RT General", "OutputProfileFileName", profileFName);
        kf->set_string ("RT General", "DefaultProcParams", defaultPParams);
        kf->set_boolean ("RT General", "FlaggingMode", flagMode);

        kf->set_integer ("Common Data", "FrameCount", cfs->frameCount);
        kf->set_integer ("Common Data", "SampleFormat", cfs->sampleFormat);
        kf->set_boolean ("Common Data", "IsHDR", cfs->isHDR);
        kf->set_boolean ("Common Data", "IsPixelShift", cfs->isPixelShift);
        kf->set_double ("Common Data", "FNumber", cfs->fnumber);
        kf->set_double ("Common Data", "Shutter", cfs->shutter);
        kf->set_double ("Common Data", "FocalLength", cfs->focalLen);
        kf->set_integer ("Common Data", "ISO", cfs->iso);
        kf->set_string ("Common Data", "Lens", cfs->lens);
        kf->set_string ("Common Data", "Make", cfs->camMake);
        kf->set_string ("Common Data", "Model", cfs->camModel);

    } catch (const Glib::KeyFileError&) {
    }

    try {
        fprintf (f.get(), "%s", kf->to_data().c_str());
    } catch (const Glib::KeyFileError&) {
    }

    return true;
}

/**
 * Gets the rank and color from the image metadata, if they exist.
 *
 * @param cfs The cached image data.
 * @param fname The image's file name.
 * @param rank Where the rank will be stored. If there is no rank in the
 * metadata, the value will not be changed.
 * @param color Where the color will be stored. If there is no color in the
 * metadata, the value will not be changed.
 * @param hasRankPtr Pointer to boolean that stores if the rank is in the
 * metadata. May be null.
 * @param hasColorPtr Pointer to boolean that stores if the color is in the
 * metadata. May be null.
 */
void getRankAndColorFromMetadata(
    const CacheImageData &cfs,
    const Glib::ustring &fname,
    int &rank,
    int &color,
    bool *hasRankPtr,
    bool *hasColorPtr)
{
    const auto setHasMetadataFlags = [=](bool has_rank, bool has_color) {
        if (hasRankPtr) {
            *hasRankPtr = has_rank;
        }
        if (hasColorPtr) {
            *hasColorPtr = has_color;
        }
    };

    if (cfs.exifValid) {
        rank = rtengine::LIM(cfs.getRating(), 0, 5);
        color = rtengine::LIM(cfs.getColorLabel(), 0, 5);
        setHasMetadataFlags(true, true);
        return;
    }
    const std::unique_ptr<const rtengine::FramesMetaData> md(rtengine::FramesMetaData::fromFile(fname));
    if (md && md->hasExif()) {
        rank = rtengine::LIM(md->getRating(), 0, 5);
        bool has_color = false;
        const auto color_label = md->getColorLabel();
        if (color_label >= 1 && color_label <= 5) {
            color = color_label;
            has_color = true;
        }
        setHasMetadataFlags(true, has_color);
        return;
    }
    setHasMetadataFlags(false, false);
}

/**
 * Gets the rank from the image metadata, if it exists.
 *
 * @param cfs The cached image data.
 * @param fname The image's file name.
 * @param rank Where the rank will be stored. If there is no rank in the
 * metadata, the value will not be changed.
 * @returns If the rank is in the metadata.
 */
bool getRankFromMetadata(
    const CacheImageData &cfs, const Glib::ustring &fname, int &rank)
{
    bool has_rank = false;
    int color;
    getRankAndColorFromMetadata(cfs, fname, rank, color, &has_rank, nullptr);
    return has_rank;
}

/**
 * Gets the rank from the XMP.
 *
 * @param xmp The XMP data.
 * @param rank Where the rank will be stored. If there is no rank in the XMP,
 * the value will not be changed.
 * @returns If the rank is in the XMP.
 */
bool getRankFromXmp(const Exiv2::XmpData &xmp, int &rank)
{
    auto pos = xmp.findKey(Exiv2::XmpKey("Xmp.xmp.Rating"));
    if (pos != xmp.end()) {
        int r = rtengine::to_long(pos);
        rank = rtengine::LIM(r, 0, 5);
        return true;
    }
    return false;
}

/**
 * Gets the rank from the XMP or image metadata.
 *
 * The priority is to load from the XMP. The XMP will only be used if the
 * option's thumbnail rank/color mode is set to XMP. If no rank is retrieved
 * from the XMP, an attempt to get the rank from the metadata will be made.
 *
 * @param options Options.
 * @param xmp The XMP data.
 * @param cfs The cached image data.
 * @param fname The image's file name.
 * @param rank Where the rank will be stored. If there is no rank retrieved from
 * the XMP and there is no rank in the metadata, the value will not be changed.
 * @returns If a rank was retrieved.
 */
bool getRankFromXmpOrMetadata(
    const Options &options,
    const Exiv2::XmpData &xmp,
    const CacheImageData &cfs,
    const Glib::ustring &fname,
    int &rank)
{
    bool got_rank_from_xmp = false;
    if (options.thumbnailRankColorMode == Options::ThumbnailPropertyMode::XMP) {
        try {
            got_rank_from_xmp = getRankFromXmp(xmp, rank);
        } catch (std::exception &exc) {
            std::cerr << "ERROR loading rank from "
                      << rtengine::Exiv2Metadata::xmpSidecarPath(fname)
                      << ": " << exc.what() << std::endl;
        }
    }
    return got_rank_from_xmp || getRankFromMetadata(cfs, fname, rank);
}

/**
 * Gets the color label from the XMP.
 *
 * @param xmp The XMP data.
 * @param color Where the color will be stored. If there is no color in the XMP,
 * the value will not be changed.
 * @returns If the color is in the XMP.
 */
bool getColorFromXmp(const Exiv2::XmpData &xmp, int &color)
{
    auto pos = xmp.findKey(Exiv2::XmpKey("Xmp.xmp.Label"));
    if (pos != xmp.end()) {
        color = rtengine::FramesData::xmp_label2color(pos->toString());
        return true;
    }
    return false;
}

/**
 * Gets the color label from the XMP.
 *
 * The XMP will only be used if the option's thumbnail rank/color mode is set to
 * XMP.
 *
 * @param options Options.
 * @param xmp The XMP data.
 * @param fname The image's file name.
 * @param color Where the color will be stored. If there is no color in the XMP,
 * the value will not be changed.
 * @returns If the color is in the XMP.
 */
bool getColorFromXmpOrNone(
    const Options &options,
    const Exiv2::XmpData &xmp,
    const Glib::ustring &fname,
    int &color)
{
    if (options.thumbnailRankColorMode == Options::ThumbnailPropertyMode::XMP) {
        try {
            return getColorFromXmp(xmp, color);
        } catch (std::exception &exc) {
            std::cerr << "ERROR loading color label from "
                      << rtengine::Exiv2Metadata::xmpSidecarPath(fname)
                      << ": " << exc.what() << std::endl;
        }
    }
    return false;
}

} // namespace

using namespace rtengine::procparams;

Thumbnail::Thumbnail(CacheManager* cm, const Glib::ustring& fname, CacheImageData* cf) :
    fname(VirtualCopy::source(fname)),
    identity(fname),
    cfs(*cf),
    cachemgr(cm),
    ref(1),
    enqueueNumber(0),
    tpp(nullptr),
    pparams(new ProcParams),
    pparamsValid(false),
    imageLoading(false),
    lastImg(nullptr),
    lastW(0),
    lastH(0),
    lastScale(0),
    initial_(false)
{

    loadProcParams ();

    // should be safe to use the unprotected version of loadThumbnail, since we are in the constructor
    if (!loadCachedGeometry()) {
        _loadThumbnail();
        if (tpp) {
            tw = tpp->getImageWidth(getProcParamsU(), th, imgRatio);
            geometryRotation = pparams->coarse.rotate;
        }
    }
    generateExifDateTimeStrings ();

    if (cfs.rankOld >= 0) {
        // rank and inTrash were found in cache (old style), move them over to pparams or xmp sidecar

        // try to load the last saved parameters from the cache or from the paramfile file
        createProcParamsForUpdate(false, false); // this can execute customprofilebuilder to generate param file

        // TODO? should we call notifylisterners_procParamsChanged here?

        setRank(cfs.rankOld);
        setTrashed(cfs.inTrashOld);
    }

    loadProperties();

    delete tpp;
    tpp = nullptr;
}

Thumbnail::Thumbnail(CacheManager* cm, const Glib::ustring& fname, const std::string& md5, const std::string &xmpSidecarMd5) :
    fname(VirtualCopy::source(fname)),
    identity(fname),
    cachemgr(cm),
    ref(1),
    enqueueNumber(0),
    tpp(nullptr),
    pparams(new ProcParams),
    pparamsValid(false),
    imageLoading(false),
    lastImg(nullptr),
    lastW(0),
    lastH(0),
    lastScale(0.0),
    initial_(true)
{


    cfs.md5 = md5;
    cfs.xmpSidecarMd5 = xmpSidecarMd5;
    loadProcParams ();
    _generateThumbnailImage ();
    cfs.recentlySaved = false;

    initial_ = false;

    loadProperties();

    delete tpp;
    tpp = nullptr;
}

Glib::ustring Thumbnail::xmpSidecarPath(const Glib::ustring &imagePath)
{
    return rtengine::Exiv2Metadata::xmpSidecarPath(imagePath);
}

void Thumbnail::_generateThumbnailImage()
{
    //  delete everything loaded into memory
    delete tpp;
    tpp = nullptr;
    delete[] lastImg;
    lastImg = nullptr;
    const auto& options = App::get().options();
    tw = options.maxThumbnailWidth;
    th = options.maxThumbnailHeight;
    imgRatio = -1.;

    // generate thumbnail image
    const std::string ext = getExtension(fname).lowercase();

    if (ext.empty()) {
        return;
    }

    cfs.supported = false;
    cfs.exifValid = false;
    cfs.timeValid = false;

    // this will load formats supported by imagio (jpg, png, jxl, and tiff)
    tpp = rtengine::Thumbnail::loadFromImage(fname, tw, th, -1, pparams->wb.equal, pparams->wb.observer);

    if (tpp) {
        cfs.format = FT_Custom;
        infoFromImage(fname);
    }

    if (!tpp) {
        // RAW works like this:
        //  1. if we are here it's because we aren't in the cache so load the JPG
        //     image out of the RAW. Mark as "quick".
        //  2. if we don't find that then just grab the real image.
        bool quick = false;

        rtengine::eSensorType sensorType = rtengine::ST_NONE;

        if (initial_ && options.internalThumbIfUntouched) {
            quick = true;
            tpp = rtengine::Thumbnail::loadQuickFromRaw(fname, sensorType, tw, th, 1, TRUE);
        }

        if (!tpp) {
            quick = false;
            tpp = rtengine::Thumbnail::loadFromRaw(fname, sensorType, tw, th, 1, pparams->wb.equal, pparams->wb.observer, TRUE, &(pparams->raw));
        }

        cfs.sensortype = sensorType;

        if (tpp) {
            cfs.format = FT_Raw;
            cfs.thumbImgType = quick ? CacheImageData::QUICK_THUMBNAIL : CacheImageData::FULL_THUMBNAIL;
            infoFromImage(fname);

            if (!quick) {
                cfs.width = tpp->full_width;
                cfs.height = tpp->full_height;
            }
        }
    }

    if (tpp) {
        tpp->getAutoWBMultipliers(cfs.redAWBMul, cfs.greenAWBMul, cfs.blueAWBMul);
        // A newly generated entry must have its edited orientation before the
        // first browser layout, including cold-cache virtual copies.
        tw = tpp->getImageWidth(*pparams, th, imgRatio);
        geometryRotation = pparams->coarse.rotate;
        _saveThumbnail();
        cfs.supported = true;

        cfs.save(getCacheFileName("data", ".txt"));

        generateExifDateTimeStrings();
    }
}

bool Thumbnail::isSupported () const
{
    return cfs.supported;
}

const ProcParams& Thumbnail::getProcParams ()
{
    MyMutex::MyLock lock(mutex);
    return getProcParamsU();
}

// Unprotected version of getProcParams, when
const ProcParams& Thumbnail::getProcParamsU ()
{
    if (pparamsValid) {
        return *pparams;
    } else {
        *pparams = *(ProfileStore::getInstance()->getDefaultProcParams (getType() == FT_Raw));
        const auto& options = App::get().options();
        if ((getType() == FT_Raw ? options.defProfRaw : options.defProfImg) == DEFPROFILE_DYNAMIC && cfs.exifValid) {
            const std::unique_ptr<const rtengine::FramesMetaData> metadata(rtengine::FramesMetaData::fromFile(fname));
            if (metadata) {
                auto dynamic = ProfileStore::getInstance()->loadDynamicProfile(metadata.get(), fname);
                if (dynamic) {
                    *pparams = *dynamic->pparams;
                    dynamic->deleteInstance();
                    delete dynamic;
                }
            }
        }

        if (pparams->wb.method == "Camera") {
            double ct;
            getCamWB (ct, pparams->wb.green, pparams->wb.observer);
            pparams->wb.temperature = ct;
        } else if (pparams->wb.method == "autold") {
            double ct;
            getAutoWB (ct, pparams->wb.green, pparams->wb.equal, pparams->wb.observer, pparams->wb.tempBias);
            pparams->wb.temperature = ct;
        }
    }

    return *pparams; // there is no valid pp to return, but we have to return something
}

/** @brief  Create default params on demand and returns a new updatable object
 *
 *  The loaded profile may be partial, but it return a complete ProcParams (i.e. without ParamsEdited)
 *
 *  @param returnParams Ask to return a pointer to a ProcParams object if true
 *  @param force True if the profile has to be re-generated even if it already exists
 *  @param flaggingMode True if the ProcParams will be created because the file browser is being flagging an image
 *                      (rank, to trash, color labels). This parameter is passed to the CPB.
 *
 *  @return Return a pointer to a ProcPamas structure to be updated if returnParams is true and if everything went fine, NULL otherwise.
 */
rtengine::procparams::ProcParams* Thumbnail::createProcParamsForUpdate(bool returnParams, bool force, bool flaggingMode)
{
    // try to load the last saved parameters from the cache or from the paramfile file
    ProcParams* ldprof = nullptr;

    const auto& options = App::get().options();
    Glib::ustring defProf = getType() == FT_Raw ? options.defProfRaw : options.defProfImg;

    const CacheImageData* cfs = getCacheImageData();
    Glib::ustring defaultPparamsPath = options.findProfilePath(defProf);
    const bool create = (!hasProcParams() || force);
    const bool run_cpb = !options.CPBPath.empty() && !defaultPparamsPath.empty() && cfs && cfs->exifValid && create;

    const Glib::ustring outFName =
        (isVirtualCopy() || (options.paramsLoadLocation == PLL_Input && options.saveParamsFile)) ?
        getProfilePath() :
        getCacheFileName("profiles", App::PARAM_FILE_EXTENSION);

    if (!run_cpb) {
        if (defProf == DEFPROFILE_DYNAMIC && create && cfs && cfs->exifValid) {
            const auto pp_deleter =
                [](PartialProfile* pp)
                {
                    pp->deleteInstance();
                    delete pp;
                };
            const std::unique_ptr<const rtengine::FramesMetaData> imageMetaData(rtengine::FramesMetaData::fromFile(fname));
            const std::unique_ptr<PartialProfile, decltype(pp_deleter)> pp(
                imageMetaData
                    ? ProfileStore::getInstance()->loadDynamicProfile(imageMetaData.get(), fname)
                    : nullptr,
                pp_deleter
            );
            if (pp && !pp->pparams->save(outFName)) {
                loadProcParams();
            }
        } else if (create && defProf != DEFPROFILE_DYNAMIC) {
            const PartialProfile* const p = ProfileStore::getInstance()->getProfile(defProf);
            if (p && !p->pparams->save(outFName)) {
                loadProcParams();
            }
        }
    } else {
        // First generate the communication file, with general values and EXIF metadata
        static int index = 0; // Will act as unique identifier during the session
        Glib::ustring tmpFileName( Glib::build_filename(options.cacheBaseDir, Glib::ustring::compose("CPB_temp_%1.txt", index++)) );

        CPBDump(tmpFileName, fname, outFName,
                defaultPparamsPath == DEFPROFILE_INTERNAL ? DEFPROFILE_INTERNAL : Glib::build_filename(defaultPparamsPath, Glib::path_get_basename(defProf) + App::PARAM_FILE_EXTENSION), cfs, flaggingMode);

        // For the filename etc. do NOT use streams, since they are not UTF8 safe
        Glib::ustring cmdLine = options.CPBPath + Glib::ustring(" \"") + tmpFileName + Glib::ustring("\"");

        if (rtengine::settings->verbose) {
            printf("Custom profile builder's command line: %s\n", Glib::ustring(cmdLine).c_str());
        }

        bool success = ExtProgStore::spawnCommandSync (cmdLine);

        // Now they SHOULD be there (and potentially "partial"), so try to load them and store it as a full procparam
        if (success) {
            loadProcParams();
        }

        g_remove (tmpFileName.c_str ());
    }

    if (returnParams && hasProcParams()) {
        ldprof = new ProcParams ();
        *ldprof = getProcParams ();
    }

    return ldprof;
}

void Thumbnail::notifylisterners_procParamsChanged(int whoChangedIt)
{
    for (size_t i = 0; i < listeners.size(); i++) {
        listeners[i]->procParamsChanged (this, whoChangedIt, false);
    }
}

/*
 * Load the procparams from the cache or from the sidecar file (priority set in
 * the Preferences).
 *
 * The result is a complete ProcParams with default values merged with the values
 * from the loaded ProcParams (sidecar or cache file).
*/
void Thumbnail::loadProcParams()
{
    MyMutex::MyLock lock(mutex);
    if (previewSource.empty()) previewSource = ThumbnailPreview::sourceKey(fname.raw());
    previewDiskChecked = previewPersisted = false;
    editorPreview.clear();
    editorPreviewParams.reset();

    pparamsValid = false;
    pparams->setDefaults();

    if (isVirtualCopy()) {
        // The persistent profile is the copy's identity, independent of cache
        // preferences. Never fall back to the original image's adjustments.
        pparamsValid = !pparams->load(getProfilePath()) && pparams->ppVersion >= 220;
    } else if (App::get().options().paramsLoadLocation == PLL_Input) {
        // try to load it from params file next to the image file
        const int ppres = pparams->load(fname + App::PARAM_FILE_EXTENSION);
        pparamsValid = !ppres && pparams->ppVersion >= 220;

        // if no success, try to load the cached version of the procparams
        if (!pparamsValid) {
            pparamsValid = !pparams->load(getCacheFileName("profiles", App::PARAM_FILE_EXTENSION));
        }
    } else {
        // try to load it from cache
        pparamsValid = !pparams->load(getCacheFileName("profiles", App::PARAM_FILE_EXTENSION));

        // if no success, try to load it from params file next to the image file
        if (!pparamsValid) {
            const int ppres = pparams->load(fname + App::PARAM_FILE_EXTENSION);
            pparamsValid = !ppres && pparams->ppVersion >= 220;
        }
    }
}

void Thumbnail::clearProcParams (int whoClearedIt)
{

    /*  Clarification on current "clear profile" functionality:
        a. if rank/colorlabel/inTrash are NOT set,
        the "clear profile" will delete the pp3 file (as before).

        b. if any of the rank/colorlabel/inTrash ARE set,
        the "clear profile" will lead to execution of ProcParams::setDefaults
        (the CPB is NOT called) to set the params values and will preserve
        rank/colorlabel/inTrash in the param file. */

    {
        MyMutex::MyLock lock(mutex);

        cfs.recentlySaved = false;
        pparamsValid = false;

        //TODO: run though customprofilebuilder?
        // probably not as this is the only option to set param values to default

        // reset the params to defaults
        pparams->setDefaults();
        editorPreview.clear();
        editorPreviewParams.reset();

        // preserve rank, colorlabel and inTrash across clear
        updateProcParamsProperties(true);

        // Clearing a virtual copy resets its edits, not its existence.
        if (isVirtualCopy()) pparamsValid = true;

        // params could get validated by updateProcParamsProperties
        if (pparamsValid) {
            updateCache();
        } else {
            // remove param file from cache
            Glib::ustring fname_ = getCacheFileName ("profiles", App::PARAM_FILE_EXTENSION);
            g_remove (fname_.c_str ());

            // remove param file located next to the file
            fname_ = fname + App::PARAM_FILE_EXTENSION;
            g_remove (fname_.c_str ());

            fname_ = removeExtension(fname) + App::PARAM_FILE_EXTENSION;
            g_remove (fname_.c_str ());

            if (cfs.format == FT_Raw && App::get().options().internalThumbIfUntouched && cfs.thumbImgType != CacheImageData::QUICK_THUMBNAIL) {
                // regenerate thumbnail, ie load the quick thumb again. For the rare formats not supporting quick thumbs this will
                // be a bit slow as a new full thumbnail will be generated unnecessarily, but currently there is no way to pre-check
                // if the format supports quick thumbs.
                initial_ = true;
                _generateThumbnailImage();
                initial_ = false;
            }
        }

    } // end of mutex lock

    for (size_t i = 0; i < listeners.size(); i++) {
        listeners[i]->procParamsChanged (this, whoClearedIt, false);
    }
}

bool Thumbnail::hasProcParams () const
{

    return pparamsValid;
}

ProcParams Thumbnail::snapshotProcParams(bool* saved) const
{
    MyMutex::MyLock lock(mutex);
    if (saved) *saved = pparamsValid;
    return *pparams;
}

void Thumbnail::setProcParams (const ProcParams& pp, ParamsEdited* pe, int whoChangedIt, bool updateCacheNow, bool resetToDefault)
{
    bool needsReprocessing = false, upgradeHint = false;

    {
        MyMutex::MyLock lock(mutex);
        const bool blackLevelChanged =
            pparams->raw.bayersensor.black0 != pp.raw.bayersensor.black0
            || pparams->raw.bayersensor.black1 != pp.raw.bayersensor.black1
            || pparams->raw.bayersensor.black2 != pp.raw.bayersensor.black2
            || pparams->raw.bayersensor.black3 != pp.raw.bayersensor.black3
            || pparams->raw.xtranssensor.blackred != pp.raw.xtranssensor.blackred
            || pparams->raw.xtranssensor.blackgreen != pp.raw.xtranssensor.blackgreen
            || pparams->raw.xtranssensor.blackblue != pp.raw.xtranssensor.blackblue;
        needsReprocessing = resetToDefault || !ThumbnailPreview::sameRenderingParams(*pparams, pp)
            || whoChangedIt == FILEBROWSER || whoChangedIt == BATCHEDITOR;
        upgradeHint = blackLevelChanged;


        if (*pparams != pp) {
            cfs.recentlySaved = false;
        } else if (pparamsValid && !updateCacheNow) {
            // nothing to do
            return;
        }

        if (pe) {
            pe->combine(*pparams, pp, true);
        } else {
            *pparams = pp;
        }

        pparamsValid = true;

        if (!editorPreviewParams || !ThumbnailPreview::sameRenderingParams(*editorPreviewParams, *pparams)) {
            editorPreview.clear();
            editorPreviewParams.reset();
            previewDiskChecked = previewPersisted = false;
        }

        // do not update rank, colorlabel and inTrash
        updateProcParamsProperties(true);

        if (updateCacheNow) {
            persistEditorPreview();
            updateCache();
        }
    } // end of mutex lock

    if (needsReprocessing) {
        for (size_t i = 0; i < listeners.size(); i++) {
            listeners[i]->procParamsChanged (this, whoChangedIt, upgradeHint);
        }
    }
}

bool Thumbnail::isRecentlySaved () const
{

    return cfs.recentlySaved;
}

void Thumbnail::imageDeveloped ()
{

    cfs.recentlySaved = true;
    cfs.save (getCacheFileName ("data", ".txt"));

    if (App::get().options().saveParamsCache) {
        pparams->save (getCacheFileName ("profiles", App::PARAM_FILE_EXTENSION));
    }
}

void Thumbnail::imageEnqueued ()
{

    enqueueNumber++;
}

void Thumbnail::imageRemovedFromQueue ()
{

    enqueueNumber--;
}

bool Thumbnail::isEnqueued () const
{

    return enqueueNumber > 0;
}

bool Thumbnail::isPixelShift () const
{
    return cfs.isPixelShift;
}
bool Thumbnail::isHDR () const
{
    return cfs.isHDR;
}

void Thumbnail::increaseRef ()
{
    MyMutex::MyLock lock(mutex);
    ++ref;
}

void Thumbnail::decreaseRef ()
{
    {
        MyMutex::MyLock lock(mutex);

        if ( ref == 0 ) {
            return;
        }

        if ( --ref != 0 ) {
            return;
        }
    }
    cachemgr->closeThumbnail (this);
}

int Thumbnail::decreaseRefCacheMgr ()
{
    MyMutex::MyLock lock(mutex);

    if ( ref == 0 ) {
        return 0;
    }

    return --ref;
}

void Thumbnail::getThumbnailSize(int &w, int &h, const rtengine::procparams::ProcParams *pparams)
{
    MyMutex::MyLock lock(mutex);

    int tw_ = tw;
    int th_ = th;

    float imgRatio_ = imgRatio;

    const auto desired = pparams ? pparams : this->pparams.get();
    // Cached geometry may precede the current parameters. Compare with the
    // rotation that actually produced it, not with the already updated profile.
    if (geometryRotation % 180 != desired->coarse.rotate % 180) {
        std::swap(th_, tw_);
        if (imgRatio_ >= 0.0001f) {
            imgRatio_ = 1.f / imgRatio_;
        }
    }

    if (imgRatio_ > 0.) {
        w = imgRatio_ * static_cast<float>(h);
    } else {
        w = tw_ * h / th_;
    }

    const auto& options = App::get().options();
    if (w > options.maxThumbnailWidth) {
        const float s = static_cast<float>(options.maxThumbnailWidth) / w;
        w = options.maxThumbnailWidth;
        h = std::max<int>(h * s, 1);
    }
}

void Thumbnail::getFinalSize (const rtengine::procparams::ProcParams& pparams, int& w, int& h)
{
    MyMutex::MyLock lock(mutex);

    // WARNING: When downscaled, the ratio have loosed a lot of precision, so we can't get back the exact initial dimensions
    double fw = lastW * lastScale;
    double fh = lastH * lastScale;

    if (pparams.coarse.rotate == 90 || pparams.coarse.rotate == 270) {
        fh = lastW * lastScale;
        fw = lastH * lastScale;
    }

    if (!pparams.resize.enabled) {
        w = fw;
        h = fh;
    } else {
        w = (int)(fw + 0.5);
        h = (int)(fh + 0.5);
    }
}

void Thumbnail::getOriginalSize (int& w, int& h) const
{
    w = tw;
    h = th;
}

Glib::RefPtr<Gdk::Pixbuf> Thumbnail::jpegEstimatePreview(const ProcParams& params, double& scale)
{
    Glib::ustring filename, cachePath;
    {
        MyMutex::MyLock lock(mutex);
        if (editorPreview && editorPreviewParams && previewColor == ThumbnailPreview::colorKey()
            && ThumbnailPreview::sameRenderingParams(*editorPreviewParams, params)) {
            scale = editorPreviewScale;
            return editorPreview;
        }
        filename = fname;
        cachePath = getCacheFileName("images", ".preview");
    }

    // Read the full cached preview without resizing or changing the display
    // thumbnail's state. Its pixels remain valid after the cache is released.
    ThumbnailPreview::Image cached;
    if (ThumbnailPreview::load(cachePath, ThumbnailPreview::sourceKey(filename.raw()), params, cached)) {
        scale = cached.scale;
        return cached.pixels;
    }
    return {};
}

void Thumbnail::setEditorPreview(const Glib::RefPtr<Gdk::Pixbuf>& image, const ProcParams& params, double scale)
{
    {
        MyMutex::MyLock lock(mutex);
        if (*pparams != params) return;
        editorPreview = image;
        editorPreviewParams.reset(new ProcParams(params));
        editorPreviewScale = scale;
        previewColor = ThumbnailPreview::colorKey();
        previewPersisted = false;
    }
    for (auto listener : listeners) {
        listener->procParamsChanged(this, EDITOR, false);
    }
}

rtengine::IImage8* Thumbnail::processEditorPreview(const ProcParams& params, int h, double& scale)
{
    requestedPreviewHeight = h;
    if (previewColor != ThumbnailPreview::colorKey()) {
        editorPreview.clear();
        editorPreviewParams.reset();
        previewDiskChecked = false;
        previewColor = ThumbnailPreview::colorKey();
    }
    if (!editorPreview && !previewDiskChecked) {
        previewDiskChecked = true;
        ThumbnailPreview::Image cached;
        if (previewSource == ThumbnailPreview::sourceKey(fname.raw())
            && ThumbnailPreview::load(getCacheFileName("images", ".preview"), previewSource, params, cached, h)) {
            editorPreview = cached.pixels;
            editorPreviewParams.reset(new ProcParams(params));
            editorPreviewScale = cached.scale;
            previewColor = ThumbnailPreview::colorKey();
            previewPersisted = true;
        }
    }
    if (!editorPreview || !editorPreviewParams || !ThumbnailPreview::sameRenderingParams(*editorPreviewParams, params)) return nullptr;
    h = std::max(1, h);
    const int w = std::max(1, int(double(editorPreview->get_width()) * h / editorPreview->get_height() + 0.5));
    const auto resized = editorPreview->scale_simple(w, h, Gdk::INTERP_BILINEAR);
    auto result = new rtengine::Image8(w, h);
    result->setSampleFormat(rtengine::IIOSF_UNSIGNED_CHAR);
    for (int y = 0; y < h; ++y) {
        result->setScanline(y, resized->get_pixels() + y * resized->get_rowstride(), 8, 3);
    }
    scale = editorPreviewScale * editorPreview->get_height() / h;
    lastW = w;
    lastH = h;
    if (params.coarse.rotate == 90 || params.coarse.rotate == 270) std::swap(lastW, lastH);
    lastScale = scale;
    if (previewPersisted) {
        editorPreview.clear();
        editorPreviewParams.reset();
        previewDiskChecked = false;
    }
    return result;
}

void Thumbnail::persistEditorPreview()
{
    if (!editorPreview || !editorPreviewParams || !ThumbnailPreview::sameRenderingParams(*editorPreviewParams, *pparams) || previewPersisted
        || previewColor != ThumbnailPreview::colorKey() || previewSource != ThumbnailPreview::sourceKey(fname.raw())) return;
    ThumbnailPreview::Image image;
    image.pixels = editorPreview;
    image.scale = editorPreviewScale;
    previewPersisted = ThumbnailPreview::save(getCacheFileName("images", ".preview"), previewSource, *editorPreviewParams, image, requestedPreviewHeight);
}

void Thumbnail::saveEditorPreview()
{
    MyMutex::MyLock lock(mutex);
    persistEditorPreview();
}

bool Thumbnail::matchesProcParams(const ProcParams& params) const
{
    MyMutex::MyLock lock(mutex);
    return ThumbnailPreview::sameRenderingParams(*pparams, params);
}

rtengine::IImage8* Thumbnail::processAccuratePreview(const ProcParams& params, int height, double& scale,
                                                   const std::function<bool()>& cancelled)
{
    std::string filename;
    bool raw = false;
    {
        MyMutex::MyLock lock(mutex);
        if (!ThumbnailPreview::sameRenderingParams(*pparams, params) || cancelled()) return nullptr;
        if (auto image = processEditorPreview(params, height, scale)) return image;
        if (isBeingEdited()) return nullptr;
        filename = fname.raw();
        raw = getType() == FT_Raw;
    }
    const auto source = ThumbnailPreview::sourceKey(filename);
    const auto color = ThumbnailPreview::colorKey();
    ThumbnailPreview::Image image;
    const auto obsolete = [&] { return cancelled() || isBeingEdited() || !matchesProcParams(params); };
    if (source.empty() || !ThumbnailPreview::render(filename, raw, params, obsolete, image)) return nullptr;
    MyMutex::MyLock lock(mutex);
    if (cancelled() || filename != fname || !ThumbnailPreview::sameRenderingParams(*pparams, params) || source != ThumbnailPreview::sourceKey(filename) || color != ThumbnailPreview::colorKey()) return nullptr;
    editorPreview = image.pixels;
    editorPreviewParams.reset(new ProcParams(params));
    editorPreviewScale = image.scale;
    previewSource = source;
    previewColor = color;
    previewPersisted = false;
    persistEditorPreview();
    return processEditorPreview(params, height, scale);
}

rtengine::IImage8* Thumbnail::processThumbImage (const rtengine::procparams::ProcParams& pparams, int h, double& scale, bool* accurate)
{

    MyMutex::MyLock lock(mutex);
    requestedPreviewHeight = h;

    if (accurate) *accurate = false;
    const bool embeddedOnly = !pparamsValid && App::get().options().internalThumbIfUntouched
        && cfs.thumbImgType == CacheImageData::QUICK_THUMBNAIL;
    if (!embeddedOnly) {
        if (auto image = processEditorPreview(pparams, h, scale)) {
            if (accurate) *accurate = true;
            return image;
        }
    }

    if (!tpp) {
        _loadThumbnail();

        if (!tpp) {
            return nullptr;
        }
    }

    // An edited photo must never fall back to the camera's embedded JPEG,
    // including requests that did not pass through the upgrade job queue.
    if (cfs.thumbImgType == CacheImageData::QUICK_THUMBNAIL && (pparamsValid || !App::get().options().internalThumbIfUntouched)) {
        _generateThumbnailImage();
        if (!tpp) return nullptr;
    }

    rtengine::IImage8* image = nullptr;

    if ( cfs.thumbImgType == CacheImageData::QUICK_THUMBNAIL ) {
        // RAW internal thumbnail, no profile yet: just do some rotation etc.
        image = tpp->quickProcessImage (pparams, h, rtengine::TI_Nearest);
    } else {
        // Full thumbnail: apply profile
        // image = tpp->processImage (pparams, h, rtengine::TI_Bilinear, cfs.getCamera(), cfs.focalLen, cfs.focalLen35mm, cfs.focusDist, cfs.shutter, cfs.fnumber, cfs.iso, cfs.expcomp, scale );
        image = tpp->processImage (pparams, static_cast<rtengine::eSensorType>(cfs.sensortype), h, rtengine::TI_Bilinear, &cfs, scale );
    }

    tpp->getDimensions(lastW, lastH, lastScale);

    delete tpp;
    tpp = nullptr;
    return image;
}

rtengine::IImage8* Thumbnail::upgradeThumbImage (const rtengine::procparams::ProcParams& pparams, int h, double& scale, bool forceUpgrade, bool* accurate)
{

    MyMutex::MyLock lock(mutex);

    if (accurate) *accurate = false;
    if (auto image = processEditorPreview(pparams, h, scale)) {
        if (accurate) *accurate = true;
        return image;
    }

    if ( cfs.thumbImgType != CacheImageData::QUICK_THUMBNAIL && !forceUpgrade ) {
        return nullptr;
    }

    _generateThumbnailImage();

    if (!tpp) {
        return nullptr;
    }

    // rtengine::IImage8* image = tpp->processImage (pparams, h, rtengine::TI_Bilinear, cfs.getCamera(), cfs.focalLen, cfs.focalLen35mm, cfs.focusDist, cfs.shutter, cfs.fnumber, cfs.iso, cfs.expcomp,  scale );
    rtengine::IImage8* image = tpp->processImage (pparams, static_cast<rtengine::eSensorType>(cfs.sensortype), h, rtengine::TI_Bilinear, &cfs, scale );
    tpp->getDimensions(lastW, lastH, lastScale);

    delete tpp;
    tpp = nullptr;
    return image;
}

void Thumbnail::generateExifDateTimeStrings ()
{
    const auto& options = App::get().options();
    if (cfs.timeValid) {
        std::string dateFormat = options.dateFormat;
        std::ostringstream ostr;
        bool spec = false;

        for (size_t i = 0; i < dateFormat.size(); i++)
            if (spec && dateFormat[i] == 'y') {
                ostr << cfs.year;
                spec = false;
            } else if (spec && dateFormat[i] == 'm') {
                ostr << (int)cfs.month;
                spec = false;
            } else if (spec && dateFormat[i] == 'd') {
                ostr << (int)cfs.day;
                spec = false;
            } else if (dateFormat[i] == '%') {
                spec = true;
            } else {
                ostr << (char)dateFormat[i];
                spec = false;
            }

        ostr << " " << (int)cfs.hour;
        ostr << ":" << std::setw(2) << std::setfill('0') << (int)cfs.min;
        ostr << ":" << std::setw(2) << std::setfill('0') << (int)cfs.sec;

        dateTimeString = ostr.str ();
        dateTime = Glib::DateTime::create_local(cfs.year, cfs.month, cfs.day,
                                                cfs.hour, cfs.min, cfs.sec);
    }

    if (!dateTime.gobj() || !cfs.timeValid) {
        dateTimeString = "";
        dateTime = Glib::DateTime::create_now_utc(0);
    }

    if (!cfs.exifValid) {
        exifString = "";
        return;
    }

    exifString = Glib::ustring::compose ("f/%1 %2s %3%4 %5mm", Glib::ustring(rtengine::FramesData::apertureToString(cfs.fnumber)), Glib::ustring(rtengine::FramesData::shutterToString(cfs.shutter)), M("QINFO_ISO"), cfs.iso, Glib::ustring::format(std::setw(3), std::fixed, std::setprecision(2), cfs.focalLen));

    if (options.fbShowExpComp && cfs.expcomp != "0.00" && !cfs.expcomp.empty()) { // don't show exposure compensation if it is 0.00EV;old cache files do not have ExpComp, so value will not be displayed.
        exifString = Glib::ustring::compose ("%1 %2EV", exifString, cfs.expcomp);    // append exposure compensation to exifString
    }
}

const Glib::ustring& Thumbnail::getExifString () const
{

    return exifString;
}

const Glib::ustring& Thumbnail::getDateTimeString () const
{

    return dateTimeString;
}

const Glib::DateTime& Thumbnail::getDateTime () const
{

    return dateTime;
}

void Thumbnail::getAutoWB (double& temp, double& green, double equal, rtengine::StandardObserver observer, double tempBias)
{
    if (cfs.redAWBMul != -1.0) {
        rtengine::ColorTemp ct(cfs.redAWBMul, cfs.greenAWBMul, cfs.blueAWBMul, equal, observer);
        temp = ct.getTemp();
        green = ct.getGreen();
    } else {
        temp = green = -1.0;
    }
}


ThFileType Thumbnail::getType () const
{

    return (ThFileType) cfs.format;
}

int Thumbnail::infoFromImage (const Glib::ustring& fname)
{
    return infoFromImage(fname, cfs);
}

int Thumbnail::infoFromImage(const Glib::ustring &fname, CacheImageData &cfs)
{
    std::unique_ptr<rtengine::FramesMetaData> idata(rtengine::FramesMetaData::fromFile (fname));

    if (!idata) {
        return 0;
    }

    int deg = 0;
    cfs.timeValid = false;
    cfs.exifValid = false;

    if (idata->getDateTimeAsTS() > 0) {
        cfs.year         = 1900 + idata->getDateTime().tm_year;
        cfs.month        = idata->getDateTime().tm_mon + 1;
        cfs.day          = idata->getDateTime().tm_mday;
        cfs.hour         = idata->getDateTime().tm_hour;
        cfs.min          = idata->getDateTime().tm_min;
        cfs.sec          = idata->getDateTime().tm_sec;
        cfs.timeValid    = true;
    }

    if (idata->hasExif()) {
        cfs.shutter      = idata->getShutterSpeed ();
        cfs.fnumber      = idata->getFNumber ();
        cfs.focalLen     = idata->getFocalLen ();
        cfs.focalLen35mm = idata->getFocalLen35mm ();
        cfs.focusDist    = idata->getFocusDist ();
        cfs.iso          = idata->getISOSpeed ();
        cfs.expcomp      = idata->expcompToString (idata->getExpComp(), false); // do not mask Zero expcomp
        cfs.isHDR        = idata->getHDR ();
        cfs.isPixelShift = idata->getPixelShift ();
        cfs.frameCount   = idata->getFrameCount ();
        cfs.sampleFormat = idata->getSampleFormat ();
        cfs.lens         = idata->getLens();
        cfs.camMake      = idata->getMake();
        cfs.camModel     = idata->getModel();
        cfs.rating       = idata->getRating();
        cfs.colorLabel   = idata->getColorLabel();
        cfs.exifValid    = true;

        if (idata->getOrientation() == "Rotate 90 CW") {
            deg = 90;
        } else if (idata->getOrientation() == "Rotate 180") {
            deg = 180;
        } else if (idata->getOrientation() == "Rotate 270 CW") {
            deg = 270;
        }
    } else {
        cfs.lens     = "Unknown";
        cfs.camMake  = "Unknown";
        cfs.camModel = "Unknown";
    }

    // get image filetype
    std::string::size_type idx;
    idx = fname.rfind('.');

    if(idx != std::string::npos) {
        cfs.filetype = fname.substr(idx + 1);
    } else {
        cfs.filetype = "";
    }

    idata->getDimensions(cfs.width, cfs.height);

    return deg;
}

/*
 * Read all thumbnail's data from the cache; build and save them if doesn't exist - NON PROTECTED
 * This includes:
 *  - image's bitmap (*.rtti)
 *  - auto exposure's histogram (full thumbnail only)
 *  - embedded profile (full thumbnail only)
 *  - LiveThumbData section of the data file
 */
bool Thumbnail::loadCachedGeometry()
{
    // Building a catalogue needs cached dimensions, not the bitmap. WB
    // multipliers are already loaded with the cache metadata; camera WB is
    // resolved by the pixel processor when it is actually used.
    const auto file = g_fopen(getCacheFileName("images", ".rtti").c_str(), "rb");
    if (!file) return false;
    char type[32] = {};
    guint32 width = 0, height = 0;
    const bool read = fgets(type, sizeof(type), file)
        && fread(&width, sizeof(width), 1, file) == 1
        && fread(&height, sizeof(height), 1, file) == 1;
    fclose(file);
    const std::string format(type);
    if (!read || (format != std::string(rtengine::sImage8) + "\n"
        && format != std::string(rtengine::sImage16) + "\n" && format != std::string(rtengine::sImagefloat) + "\n")
        || width == 0 || height == 0 || width > 32768 || height > 32768) return false;
    th = App::get().options().maxThumbnailHeight;
    if (!pparamsValid) getProcParamsU();
    imgRatio = pparams->coarse.rotate == 90 || pparams->coarse.rotate == 270
        ? float(height) / float(width) : float(width) / float(height);
    geometryRotation = pparams->coarse.rotate;
    tw = std::max(1, int(imgRatio * th));
    return true;
}

void Thumbnail::_loadThumbnail(bool firstTrial)
{

    tw = -1;
    th = App::get().options().maxThumbnailHeight;
    delete tpp;
    tpp = new rtengine::Thumbnail ();
    tpp->isRaw = (cfs.format == (int) FT_Raw);

    // load supplementary data
    bool succ = tpp->readData (getCacheFileName ("data", ".txt"));

    if (succ) {
        tpp->getAutoWBMultipliers(cfs.redAWBMul, cfs.greenAWBMul, cfs.blueAWBMul);
    }

    // thumbnail image
    succ = succ && tpp->readImage (getCacheFileName ("images", ""));

    if (!succ && firstTrial) {
        _generateThumbnailImage ();

        if (cfs.supported) {
            _loadThumbnail (false);
        }

        if (!tpp) {
            return;
        }
    } else if (!succ) {
        delete tpp;
        tpp = nullptr;
        return;
    }

    if ( cfs.thumbImgType == CacheImageData::FULL_THUMBNAIL ) {
        // load embedded profile
        tpp->readEmbProfile (getCacheFileName ("embprofiles", ".icc"));

        tpp->init ();
    }

    if (!initial_) {
        // Loading pixels must not change a profile already captured by an
        // asynchronous job. Defaults are resolved during construction / before
        // creating that snapshot, not halfway through rendering it.
        tw = tpp->getImageWidth (*pparams, th, imgRatio);
        geometryRotation = pparams->coarse.rotate;
    }
}

/*
 * Save thumbnail's data to the cache - NON PROTECTED
 * This includes:
 *  - image's bitmap (*.rtti)
 *  - auto exposure's histogram (full thumbnail only)
 *  - embedded profile (full thumbnail only)
 *  - LiveThumbData section of the data file
 */
void Thumbnail::_saveThumbnail ()
{

    if (!tpp) {
        return;
    }

    g_remove (getCacheFileName ("images", ".rtti").c_str ());

    // save thumbnail image
    tpp->writeImage (getCacheFileName ("images", ""));

    // save embedded profile
    tpp->writeEmbProfile (getCacheFileName ("embprofiles", ".icc"));

    // save supplementary data
    tpp->writeData (getCacheFileName ("data", ".txt"));
}

/*
 * Save thumbnail's data to the cache - MUTEX PROTECTED
 * This includes:
 *  - image's bitmap (*.rtti)
 *  - auto exposure's histogram (full thumbnail only)
 *  - embedded profile (full thumbnail only)
 *  - LiveThumbData section of the data file
 */
void Thumbnail::saveThumbnail ()
{
    MyMutex::MyLock lock(mutex);
    _saveThumbnail();
}

/*
 * Update the cached files
 *  - updatePParams==true (default)        : write the procparams file (sidecar or cache, depending on the options)
 *  - updateCacheImageData==true (default) : write the CacheImageData values in the cache folder,
 *                                           i.e. some General, DateTime, ExifInfo, File info and ExtraRawInfo,
 */
void Thumbnail::updateCache (bool updatePParams, bool updateCacheImageData)
{
    // A deleted copy can still be open in an editor or queued for export.
    // It must never be recreated by autosave or editor shutdown.
    if (isVirtualCopy() && !Glib::file_test(identity, Glib::FILE_TEST_IS_REGULAR)) return;
    updateProcParamsProperties();

    if (updatePParams && pparamsValid) {
        const auto& options = App::get().options();
        pparams->save (
            (isVirtualCopy() || options.saveParamsFile) ? getProfilePath() : "",
            options.saveParamsCache ? getCacheFileName ("profiles", App::PARAM_FILE_EXTENSION) : "",
            true
        );
    }

    if (updateCacheImageData) {
        cfs.save (getCacheFileName ("data", ".txt"));
    }

    if (updatePParams && pparamsValid) {
        saveMetadata();
    }

    saveXMPSidecarProperties();
}

Thumbnail::~Thumbnail ()
{
    mutex.lock();

    delete [] lastImg;
    delete tpp;
    mutex.unlock();
}

Glib::ustring Thumbnail::getCacheFileName (const Glib::ustring& subdir, const Glib::ustring& fext) const
{
    return cachemgr->getCacheFileName (subdir, identity, fext, cfs.md5);
}

bool Thumbnail::isVirtualCopy() const { return VirtualCopy::isCopy(identity); }
Glib::ustring Thumbnail::getProfilePath() const { return isVirtualCopy() ? identity : fname + App::PARAM_FILE_EXTENSION; }
Glib::ustring Thumbnail::getDisplayName() const { return VirtualCopy::displayName(identity); }
ProcParams Thumbnail::snapshotForCopy()
{
    if (editorSaveCallback) editorSaveCallback();
    MyMutex::MyLock lock(mutex);
    return getProcParamsU();
}

void Thumbnail::setFileName (const Glib::ustring &fn)
{
    {
        MyMutex::MyLock lock(mutex);
        identity = fn;
        fname = VirtualCopy::source(fn);
        cfs.md5 = ::getMD5(fname);
        const auto source = ThumbnailPreview::sourceKey(fname.raw());
        if (source != previewSource) {
            editorPreview.clear();
            editorPreviewParams.reset();
            previewPersisted = false;
        }
        previewSource = source;
        previewDiskChecked = false;
    }
    notifylisterners_procParamsChanged(-1);
}

int Thumbnail::getRank() const
{
    return properties.rank;
}

void Thumbnail::setRank(int rank)
{
    properties.rank = rank;
}

int Thumbnail::getColorLabel() const
{
    return properties.color;
}

void Thumbnail::setColorLabel(int colorlabel)
{
    properties.color = colorlabel;
}

bool Thumbnail::getTrashed() const
{
    return properties.trashed;
}

void Thumbnail::setTrashed(bool trashed)
{
    properties.trashed = trashed;
}

void Thumbnail::addThumbnailListener (ThumbnailListener* tnl)
{

    increaseRef();
    listeners.push_back (tnl);
}

void Thumbnail::removeThumbnailListener (ThumbnailListener* tnl)
{

    std::vector<ThumbnailListener*>::iterator f = std::find (listeners.begin(), listeners.end(), tnl);

    if (f != listeners.end()) {
        listeners.erase (f);
        decreaseRef();
    }
}

// Calculates the standard filename for the automatically named batch result
// and opens it in OS default viewer
// destination: 1=Batch conf. file; 2=batch out dir; 3=RAW dir
// Return: Success?
bool Thumbnail::openDefaultViewer(int destination)
{

#ifdef _WIN32
    Glib::ustring openFName;

    const auto& options = App::get().options();
    if (destination == 1) {
        openFName = Glib::ustring::compose ("%1.%2", BatchQueue::calcAutoFileNameBase(fname) + VirtualCopy::exportSuffix(identity), options.saveFormatBatch.format);

        if (Glib::file_test (openFName, Glib::FILE_TEST_EXISTS)) {
            wchar_t *wfilename = (wchar_t*)g_utf8_to_utf16 (openFName.c_str(), -1, NULL, NULL, NULL);
            ShellExecuteW(NULL, L"open", wfilename, NULL, NULL, SW_SHOWMAXIMIZED );
            g_free(wfilename);
        } else {
            printf("%s not found\n", openFName.data());
            return false;
        }
    } else {
        openFName = destination == 3 ? fname
                    : Glib::ustring::compose ("%1.%2", BatchQueue::calcAutoFileNameBase(fname) + VirtualCopy::exportSuffix(identity), options.saveFormatBatch.format);

        printf("Opening %s\n", openFName.c_str());

        if (Glib::file_test (openFName, Glib::FILE_TEST_EXISTS)) {
            // Output file exists, so open explorer and select output file
            wchar_t* org = (wchar_t*)g_utf8_to_utf16 (Glib::ustring::compose("/select,\"%1\"", openFName).c_str(), -1, NULL, NULL, NULL);
            wchar_t* par = new wchar_t[wcslen(org) + 1];
            wcscpy(par, org);

            // In this case the / disturbs
            wchar_t* p = par + 1; // skip the first backslash

            while (*p != 0) {
                if (*p == L'/') {
                    *p = L'\\';
                }

                p++;
            }

            ShellExecuteW(NULL, L"open", L"explorer.exe", par, NULL, SW_SHOWNORMAL );

            delete[] par;
            g_free(org);
        } else if (Glib::file_test (Glib::path_get_dirname(openFName), Glib::FILE_TEST_EXISTS)) {
            // Out file does not exist, but directory
            wchar_t *wfilename = (wchar_t*)g_utf8_to_utf16 (Glib::path_get_dirname(openFName).c_str(), -1, NULL, NULL, NULL);
            ShellExecuteW(NULL, L"explore", wfilename, NULL, NULL, SW_SHOWNORMAL );
            g_free(wfilename);
        } else {
            printf("File and dir not found\n");
            return false;
        }
    }

    return true;

#else
    // TODO: Add more OSes here
    printf("Automatic opening not supported on this OS\n");
    return false;
#endif

}

bool Thumbnail::showInFileManager()
{
    // fname always names the physical image, including for virtual copies.
    if (!Glib::file_test(fname, Glib::FILE_TEST_IS_REGULAR)) return false;
    try {
#ifdef __APPLE__
        const std::vector<std::string> arguments{
            "/usr/bin/open", "-R", Gio::File::create_for_path(fname)->get_path()
        };
        // Pass a vector of arguments; paths are never interpreted by a shell.
        Glib::spawn_async("", arguments);
        return true;
#elif defined(_WIN32)
        return openDefaultViewer(3);
#else
        const auto directory = Gio::File::create_for_path(fname)->get_parent();
        return directory && Gio::AppInfo::launch_default_for_uri(directory->get_uri());
#endif
    } catch (const Glib::Error& error) {
        std::cerr << "Unable to reveal image: " << error.what() << '\n';
        return false;
    }
}

bool Thumbnail::imageLoad(bool loading)
{
    MyMutex::MyLock lock(mutex);
    bool previous = imageLoading;

    if( loading && !previous ) {
        imageLoading = true;
        return true;
    } else if( !loading ) {
        imageLoading = false;
    }

    return false;
}

void Thumbnail::getCamWB(double& temp, double& green, rtengine::StandardObserver observer) const
{
    if (tpp) {
        tpp->getCamWB  (temp, green, observer);
    } else {
        temp = green = -1.0;
    }
}

void Thumbnail::loadProperties()
{
    properties = Properties();

    // get initial rank and color from cache or image metadata
    getRankAndColorFromMetadata(
        cfs, fname, properties.rank.value, properties.color.value, nullptr, nullptr);

    const auto& options = App::get().options();

    // update rank and color from procparams or xmp sidecar
    // load trash from procparams
    if (pparamsValid) {
        if (isVirtualCopy() || options.thumbnailRankColorMode == Options::ThumbnailPropertyMode::PROCPARAMS) {
            if (pparams->rank >= 0) {
                properties.rank.value = pparams->rank;
            }
        }

        properties.trashed.value = pparams->inTrash;
        properties.color.value = pparams->colorlabel;
    }

    if (!isVirtualCopy() && options.thumbnailRankColorMode == Options::ThumbnailPropertyMode::XMP) {
        try {
            auto xmp = rtengine::Exiv2Metadata::getXmpSidecar(fname);
            getRankFromXmp(xmp, properties.rank.value);
            getColorFromXmp(xmp, properties.color.value);
        } catch (std::exception &exc) {
            std::cerr << "ERROR loading thumbnail properties data from "
                      << rtengine::Exiv2Metadata::xmpSidecarPath(fname)
                      << ": " << exc.what() << std::endl;
        }
    }
}

void Thumbnail::updateProcParamsProperties(bool forceUpdate)
{
    if (!(properties.edited() || forceUpdate)) {
        return;
    }

    if ((properties.trashed.edited || forceUpdate) && properties.trashed != pparams->inTrash) {
        pparams->inTrash = properties.trashed;
        pparamsValid = true;
    }

    const rtengine::MemoizingSupplier<Exiv2::XmpData> getXmpSidecar([this]() {
        return rtengine::Exiv2Metadata::getXmpSidecar(fname);
    });

    const auto& options = App::get().options();

    // save procparams rank and color also when options.thumbnailRankColorMode == Options::ThumbnailPropertyMode::XMP
    // so they'll be kept in sync
    // Rank can be -1 to prioritize the rank in the metadata. If the metadata
    // rank doesn't exist, it is interpreted as 0.
    if ((properties.rank.edited || forceUpdate) &&
        rtengine::LIM(properties.rank.value, 0, 5) != rtengine::LIM(pparams->rank, 0, 5)) {
        pparams->rank = properties.rank;
        if (!forceUpdate) {
            pparamsValid |= properties.rank.edited;
        }
        else if (!pparamsValid && forceUpdate) {
            // When force-updating, the processing parameters' rank needs not be
            // used if the embedded rank is the same.
            int initial_rank = 0;
            bool has_initial_rank = getRankFromXmpOrMetadata(
                options, getXmpSidecar(), cfs, fname, initial_rank);
            pparamsValid |= !(has_initial_rank && properties.rank == initial_rank);
        }
    }

    if ((properties.color.edited || forceUpdate) && properties.color != pparams->colorlabel) {
        pparams->colorlabel = properties.color;
        if (!forceUpdate) {
            pparamsValid |= properties.color.edited;
        }
        else if (!pparamsValid && forceUpdate) {
            // When force-updating, the processing parameters' color label needs
            // not be used if the embedded color label is the same.
            int initial_color = 0;
            bool has_initial_color = getColorFromXmpOrNone(
                options, getXmpSidecar(), fname, initial_color);
            pparamsValid |= !(has_initial_color && properties.color == initial_color);
        }
    }
}

void Thumbnail::saveXMPSidecarProperties()
{
    if (isVirtualCopy()) return;
    if (!properties.edited()) {
        return;
    }

    if (App::get().options().thumbnailRankColorMode != Options::ThumbnailPropertyMode::XMP) {
        return;
    }

    auto fn = rtengine::Exiv2Metadata::xmpSidecarPath(fname);
    try {
        auto xmp = rtengine::Exiv2Metadata::getXmpSidecar(fname);
        if (properties.rank.edited) {
            xmp["Xmp.xmp.Rating"] = std::to_string(properties.rank);
        }
        if (properties.color.edited) {
            xmp["Xmp.xmp.Label"] = rtengine::FramesData::xmp_color2label(properties.color);
        }

        rtengine::Exiv2Metadata meta;
        meta.xmpData() = std::move(xmp);
        meta.saveToXmp(fn);
    } catch (std::exception &exc) {
        std::cerr << "ERROR saving thumbnail properties data to " << fn
                  << ": " << exc.what() << std::endl;
    }
}

void Thumbnail::saveMetadata()
{
    if (isVirtualCopy()) return;
    const auto& options = App::get().options();
    if (options.rtSettings.metadata_xmp_sync != rtengine::Settings::MetadataXmpSync::READ_WRITE) {
        return;
    }

    if (pparams->metadata.exif.empty() && pparams->metadata.iptc.empty()) {
        return;
    }

    auto fn = rtengine::Exiv2Metadata::xmpSidecarPath(fname);
    try {
        auto xmp = rtengine::Exiv2Metadata::getXmpSidecar(fname);
        rtengine::Exiv2Metadata meta;
        meta.xmpData() = std::move(xmp);
        meta.setExif(pparams->metadata.exif);
        meta.setIptc(pparams->metadata.iptc);
        meta.saveToXmp(fn);
        if (options.rtSettings.verbose) {
            std::cout << "saved edited metadata for " << fname << " to "
                      << fn << std::endl;
        }
    } catch (std::exception &exc) {
        std::cerr << "ERROR saving metadata for " << fname << " to " << fn
                  << ": " << exc.what() << std::endl;
    }
}
void Thumbnail::getSpotWB(int x, int y, int rect, double& temp, double& green)
{
    if (tpp) {
        tpp->getSpotWB (getProcParams(), x, y, rect, temp, green);
    } else {
        temp = green = -1.0;
    }
}

void Thumbnail::applyAutoExp (rtengine::procparams::ProcParams& pparams)
{
    if (tpp) {
        tpp->applyAutoExp (pparams);
    }
}

const CacheImageData* Thumbnail::getCacheImageData() const
{
    return &cfs;
}

std::string Thumbnail::getMD5() const
{
    return cfs.md5;
}

bool Thumbnail::isQuick() const
{
    MyMutex::MyLock lock(mutex);
    return !editorPreview && cfs.thumbImgType == CacheImageData::QUICK_THUMBNAIL;
}

bool Thumbnail::isPParamsValid() const
{
    return pparamsValid;
}

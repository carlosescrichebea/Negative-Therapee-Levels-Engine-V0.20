/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>
#include <glib/gstdio.h>
#include <gdkmm/pixbuf.h>
#include "options.h"
#include "rtengine/improcfun.h"
#include "rtengine/image8.h"

namespace JpegExport {
inline void configure(rtengine::procparams::ProcParams& params, const SaveFormat& format)
{
    params.resize.exportLongEdge = format.format == "jpg" ? std::max(0, std::min(65500, format.jpegLongEdge)) : 0;
}

inline std::array<int, 2> dimensions(rtengine::procparams::ProcParams params, const SaveFormat& format, int width, int height)
{
    if (width <= 0 || height <= 0) return {{0, 0}};

    configure(params, format);
    params.crop.trimToImage(width, height);
    rtengine::ImProcFunctions functions(&params, false);
    const auto frame = functions.outputFraming(width, height, params.crop.enabled ? params.crop.w : width,
                                                              params.crop.enabled ? params.crop.h : height);
    return {{frame.framedWidth, frame.framedHeight}};
}
// Compress only the available preview through the application's own encoder.
// This never loads or processes a RAW, and never modifies a source or sidecar.
inline std::size_t sampleBytes(const Glib::RefPtr<Gdk::Pixbuf>& pixels, int quality, int subsampling)
{
    gchar* path=nullptr;
    const int fd=g_file_open_tmp("codex-jpeg-estimate-XXXXXX",&path,nullptr);
    if(fd<0) return 0;
    g_close(fd,nullptr);
    struct File { gchar* path; ~File(){g_unlink(path);g_free(path);} } file{path};
    rtengine::Image8 image(pixels->get_width(),pixels->get_height());
    image.setSampleFormat(rtengine::IIOSF_UNSIGNED_CHAR);
    const int channels=pixels->get_n_channels();
    std::vector<unsigned char> row(image.getWidth()*3);
    for(int y=0;y<image.getHeight();++y){
        const auto src=pixels->get_pixels()+y*pixels->get_rowstride();auto dst=row.data();
        for(int x=0;x<image.getWidth();++x)for(int c=0;c<3;++c)dst[3*x+c]=src[channels*x+c];
        image.setScanline(y,row.data(),8,3);
    }
    if(image.saveAsJPEG(path,quality,subsampling)!=0)return 0;
    GStatBuf info;if(g_stat(path,&info)!=0)return 0;return info.st_size;
}
struct Estimate { double bytes, uncertainty; Estimate(double b=0., double u=.35):bytes(b),uncertainty(u){} };
inline Estimate estimate(const Glib::RefPtr<Gdk::Pixbuf>& input, std::array<int,2> size, int quality, int subsampling)
{
    if(!input || size[0]<=0 || size[1]<=0)return {};
    const double ratio=std::min(1.,960./std::max(input->get_width(),input->get_height()));
    auto large=input->scale_simple(std::max(1,int(input->get_width()*ratio)),std::max(1,int(input->get_height()*ratio)),Gdk::INTERP_BILINEAR);
    const double target=double(size[0])*size[1], area=double(large->get_width())*large->get_height();
    if(target<=area){
        auto exact=large->scale_simple(size[0],size[1],Gdk::INTERP_BILINEAR);
        const auto bytes=sampleBytes(exact,quality,subsampling);
        return bytes?Estimate(double(bytes)+8192.,.20):Estimate();
    }
    auto small=large->scale_simple(std::max(1,large->get_width()/2),std::max(1,large->get_height()/2),Gdk::INTERP_BILINEAR);
    const double a=sampleBytes(large,quality,subsampling),b=sampleBytes(small,quality,subsampling);
    if(a<=0||b<=0)return {};
    const double header=512.;
    const double exponent=std::max(.45,std::min(1.,std::log(std::max(1.,a-header)/std::max(1.,b-header))/std::log(area/(small->get_width()*small->get_height()))));
    return {std::max(1.,a-header)*std::pow(target/area,exponent)+header+8192.,.35};
}
}

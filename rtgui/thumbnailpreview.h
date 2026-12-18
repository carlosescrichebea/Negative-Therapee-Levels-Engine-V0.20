/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <functional>
#include <string>
#include <gdkmm/pixbuf.h>
#include "rtengine/procparams.h"

namespace ThumbnailPreview
{
struct Image {
    Glib::RefPtr<Gdk::Pixbuf> pixels;
    double scale = 1.;
};
std::string sourceKey(const std::string &path);
std::string colorKey();
std::string displaySettingsKey();
bool sameRenderingParams(const rtengine::procparams::ProcParams &a, const rtengine::procparams::ProcParams &b);
bool load(const std::string &base, const std::string &source,
    const rtengine::procparams::ProcParams &params, Image &image, int height = 0);
bool save(const std::string &base, const std::string &source,
    const rtengine::procparams::ProcParams &params, const Image &image, int height = 0);
bool render(const std::string &filename, bool raw,
    const rtengine::procparams::ProcParams &params,
    const std::function<bool()> &cancelled, Image &image);
} // namespace ThumbnailPreview

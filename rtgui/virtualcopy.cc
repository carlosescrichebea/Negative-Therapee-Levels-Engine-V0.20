/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "virtualcopy.h"

#include <algorithm>
#include <stdexcept>
#include <giomm/file.h>
#include <glibmm/fileutils.h>
#include <glibmm/miscutils.h>
#include <glib/gstdio.h>
#include "multilangmgr.h"
#include "rtengine/procparams.h"

namespace VirtualCopy {

bool parse(const Glib::ustring& identity, Glib::ustring& image, unsigned& number)
{
    const auto& text = identity.raw();
    const auto mark = text.rfind(".rtvc-");
    if (mark == std::string::npos || mark == 0 || text.size() < mark + 6 + 1 + 1 + 36 + 4
        || text.compare(text.size() - 4, 4, ".pp3")) return false;
    const auto dash = text.find('-', mark + 6);
    if (dash == std::string::npos || dash == mark + 6 || dash - mark - 6 > 9
        || text.size() - dash - 1 != 40) return false;
    unsigned value = 0;
    for (auto i = mark + 6; i < dash; ++i) {
        if (text[i] < '0' || text[i] > '9') return false;
        value = value * 10 + text[i] - '0';
    }
    if (!value) return false;
    const auto uuid = text.substr(dash + 1, 36);
    if (!g_uuid_string_is_valid(uuid.c_str())) return false;
    // The marker must be in the basename, never in a parent directory.
    const auto candidate = Glib::ustring(text.substr(0, mark));
    if (Glib::path_get_dirname(candidate) != Glib::path_get_dirname(identity)) return false;
    image = candidate;
    number = value;
    return true;
}

bool isCopy(const Glib::ustring& identity)
{
    Glib::ustring image; unsigned number;
    return parse(identity, image, number);
}

Glib::ustring source(const Glib::ustring& identity)
{
    Glib::ustring image; unsigned number;
    return parse(identity, image, number) ? image : identity;
}

Glib::ustring displayName(const Glib::ustring& identity)
{
    Glib::ustring image; unsigned number;
    if (!parse(identity, image, number)) return Glib::path_get_basename(identity);
    // Keep the version number visible even when a thumbnail label is truncated.
    return Glib::ustring::compose(M("VIRTUALCOPY_NAME"), number) + " · " + Glib::path_get_basename(image);
}

Glib::ustring displayPath(const Glib::ustring& identity)
{
    if (!isCopy(identity)) return identity;
    return Glib::build_filename(Glib::path_get_dirname(source(identity)), displayName(identity));
}

Glib::ustring exportSuffix(const Glib::ustring& identity)
{
    Glib::ustring image; unsigned number;
    if (!parse(identity, image, number)) return {};
    // Stable and distinct even if a deleted copy's number is reused later.
    const auto uuid = identity.raw().substr(identity.raw().size() - 40, 8);
    return "_copy-" + std::to_string(number) + "-" + uuid;
}

std::vector<Glib::ustring> list(const Glib::ustring& image)
{
    std::vector<Glib::ustring> copies;
    Glib::Dir dir(Glib::path_get_dirname(image));
    for (const auto& name : dir) {
        auto path = Glib::build_filename(Glib::path_get_dirname(image), name);
        Glib::ustring original; unsigned number;
        if (parse(path, original, number) && original == image
            && Glib::file_test(path, Glib::FILE_TEST_IS_REGULAR)) copies.push_back(path);
    }
    std::sort(copies.begin(), copies.end());
    return copies;
}

Glib::ustring create(const Glib::ustring& image, const rtengine::procparams::ProcParams& params)
{
    if (isCopy(image) || !Glib::file_test(image, Glib::FILE_TEST_IS_REGULAR))
        throw std::runtime_error("The source image is not available");
    unsigned next = 1;
    for (const auto& copy : list(image)) {
        Glib::ustring original; unsigned number;
        if (parse(copy, original, number)) next = std::max(next, number + 1);
    }
    if (next > 999999999) throw std::runtime_error("Too many virtual copies");
    gchar* uuid = g_uuid_string_random();
    const auto identity = image + ".rtvc-" + std::to_string(next) + "-" + uuid + ".pp3";
    g_free(uuid);
    const auto temporary = Gio::File::create_for_path(identity + ".pending");
    bool temporaryCreated = false;
    try {
        auto stream = temporary->create_file();
        temporaryCreated = true;
        stream->close();
        // Absolute auxiliary paths preserve every referenced calibration file.
        auto saved = params;
        if (saved.save(temporary->get_path(), "", true))
            throw std::runtime_error("Could not save the virtual copy's adjustments");
        temporary->move(Gio::File::create_for_path(identity));
    } catch (...) {
        if (temporaryCreated) g_remove(temporary->get_path().c_str());
        throw;
    }
    return identity;
}
}

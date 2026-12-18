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

#include <glibmm/convert.h>
#include <glibmm/miscutils.h>

#include "pathutils.h"
#include "config.h"

#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <glib/gstdio.h>
#include <cstdlib>
#include <stdexcept>
#include <vector>

Glib::ustring macOSExecutableDirectory()
{
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> path(size);
    if (_NSGetExecutablePath(path.data(), &size) != 0) {
        throw std::runtime_error("Could not locate the application executable");
    }
    // Resolve symlinks too, so launching through a symlink uses the app's resources.
    char* resolved = realpath(path.data(), nullptr);
    const auto directory = Glib::path_get_dirname(resolved ? resolved : path.data());
    free(resolved);
    return directory;
}

void configureMacOSBundleEnvironment()
{
#if defined(BUILD_BUNDLE) && !defined(OSX_DEV_BUILD)
    const std::string contents = Glib::path_get_dirname(macOSExecutableDirectory());
    const auto resources = Glib::build_filename(contents, "Resources");
    const auto databases = Glib::build_filename(resources, "etc", "gtk-3.0");
    if (!g_file_test(Glib::build_filename(databases, "gdk-pixbuf.loaders").c_str(), G_FILE_TEST_IS_REGULAR)) return;

    // GTK's databases require absolute paths. Expand immutable bundle templates
    // into a private, process-owned directory; never write into the signed app.
    struct Databases {
        std::string directory;
        ~Databases() {
            if (!directory.empty()) {
                g_unlink(Glib::build_filename(directory, "gdk-pixbuf.loaders").c_str());
                g_unlink(Glib::build_filename(directory, "gtk.immodules").c_str());
                g_rmdir(directory.c_str());
            }
        }
    };
    static Databases runtime;
    if (runtime.directory.empty()) {
        GError* error = nullptr;
        gchar* temporary = g_dir_make_tmp("rawtherapee-gtk-XXXXXX", &error);
        if (!temporary) {
            const std::string message = error ? error->message : "Could not prepare GTK databases";
            g_clear_error(&error);
            throw std::runtime_error(message);
        }
        runtime.directory = temporary;
        g_free(temporary);
    }
    std::string escaped;
    for (char c : contents) {
        if (c == '\\' || c == '"') escaped += '\\';
        escaped += c;
    }
    for (const char* database : {"gdk-pixbuf.loaders", "gtk.immodules"}) {
        gchar* bytes = nullptr;
        gsize length = 0;
        GError* error = nullptr;
        if (!g_file_get_contents(Glib::build_filename(databases, database).c_str(), &bytes, &length, &error)) {
            const std::string message = error ? error->message : "Could not read GTK database";
            g_clear_error(&error);
            throw std::runtime_error(message);
        }
        std::string text(bytes, length);
        g_free(bytes);
        const std::string token = "@RT_BUNDLE_CONTENTS@";
        for (std::size_t offset = 0; (offset = text.find(token, offset)) != std::string::npos; offset += escaped.size()) {
            text.replace(offset, token.size(), escaped);
        }
        const auto output = Glib::build_filename(runtime.directory, database);
        if (!g_file_set_contents(output.c_str(), text.data(), text.size(), &error)) {
            const std::string message = error ? error->message : "Could not write GTK database";
            g_clear_error(&error);
            throw std::runtime_error(message);
        }
    }
    const auto share = Glib::build_filename(resources, "share");
    g_setenv("XDG_DATA_DIRS", (share + ":/usr/share").c_str(), true);
    g_setenv("GSETTINGS_SCHEMA_DIR", Glib::build_filename(share, "glib-2.0", "schemas").c_str(), true);
    g_setenv("GTK_DATA_PREFIX", resources.c_str(), true);
    g_setenv("GTK_EXE_PREFIX", contents.c_str(), true);
    g_setenv("GDK_PIXBUF_MODULEDIR", Glib::build_filename(contents, "Frameworks").c_str(), true);
    g_setenv("GDK_PIXBUF_MODULE_FILE", Glib::build_filename(runtime.directory, "gdk-pixbuf.loaders").c_str(), true);
    g_setenv("GTK_IM_MODULE_FILE", Glib::build_filename(runtime.directory, "gtk.immodules").c_str(), true);
#endif
}

#endif


Glib::ustring removeExtension (const Glib::ustring& filename)
{

    Glib::ustring bname = Glib::path_get_basename(filename);
    size_t lastdot = bname.find_last_of ('.');
    size_t lastwhitespace = bname.find_last_of (" \t\f\v\n\r");

    if (lastdot != bname.npos && (lastwhitespace == bname.npos || lastdot > lastwhitespace)) {
        return filename.substr (0, filename.size() - (bname.size() - lastdot));
    } else {
        return filename;
    }
}

Glib::ustring getExtension (const Glib::ustring& filename)
{

    Glib::ustring bname = Glib::path_get_basename(filename);
    size_t lastdot = bname.find_last_of ('.');
    size_t lastwhitespace = bname.find_last_of (" \t\f\v\n\r");

    if (lastdot != bname.npos && (lastwhitespace == bname.npos || lastdot > lastwhitespace)) {
        return filename.substr (filename.size() - (bname.size() - lastdot) + 1, filename.npos);
    } else {
        return "";
    }
}


// For an unknown reason, Glib::filename_to_utf8 doesn't work on reliably Windows,
// so we're using Glib::filename_to_utf8 for Linux/Apple and Glib::locale_to_utf8 for Windows.
Glib::ustring fname_to_utf8(const std::string &fname)
{
#ifdef _WIN32

    try {
        return Glib::locale_to_utf8(fname);
    } catch (Glib::Error&) {
        return Glib::convert_with_fallback(fname, "UTF-8", "ISO-8859-1", "?");
    }

#else

    return Glib::filename_to_utf8(fname);

#endif
}

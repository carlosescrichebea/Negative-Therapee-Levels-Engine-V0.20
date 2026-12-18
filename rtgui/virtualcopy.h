/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <glibmm/ustring.h>
#include <vector>

namespace rtengine { namespace procparams { class ProcParams; } }

// A virtual copy is an ordinary PP3 next to its source. Its immutable UUID
// identifies the edit, while the source path always identifies the image data.
namespace VirtualCopy {
bool parse(const Glib::ustring& identity, Glib::ustring& source, unsigned& number);
bool isCopy(const Glib::ustring& identity);
Glib::ustring source(const Glib::ustring& identity);
Glib::ustring displayName(const Glib::ustring& identity);
Glib::ustring displayPath(const Glib::ustring& identity);
Glib::ustring exportSuffix(const Glib::ustring& identity);
std::vector<Glib::ustring> list(const Glib::ustring& source);
// Throws on failure; publishes a complete profile without replacing a file.
Glib::ustring create(const Glib::ustring& source, const rtengine::procparams::ProcParams& params);
}

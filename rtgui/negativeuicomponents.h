/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <gtkmm.h>
#include "guiutils.h"
#include "multilangmgr.h"
#include "rtimage.h"
#include "rtscalable.h"

// Shared presentation for the negative tools; no processing state lives here.
namespace NegativeUI {

inline Gtk::Box* heading(const Glib::ustring& title, const char* icon)
{
    auto row = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(6)));
    row->get_style_context()->add_class("negative-section-title");
    row->pack_start(*Gtk::manage(new RTImage(icon, Gtk::ICON_SIZE_BUTTON)), Gtk::PACK_SHRINK);
    auto label = Gtk::manage(new Gtk::Label(title));
    label->set_xalign(0.);
    label->set_ellipsize(Pango::ELLIPSIZE_END);
    row->pack_start(*label, Gtk::PACK_SHRINK);
    return row;
}

inline Gtk::Box* section(Gtk::Box& parent, const char* key, const char* icon)
{
    auto frame = Gtk::manage(new Gtk::Frame());
    frame->set_label_widget(*heading(M(key), icon));
    frame->get_style_context()->add_class("negative-section");
    auto content = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_VERTICAL, RTScalable::scalePixelSize(5)));
    content->set_border_width(RTScalable::scalePixelSize(4));
    frame->add(*content);
    parent.pack_start(*frame, Gtk::PACK_SHRINK);
    return content;
}

// Call content.show_all() after populating it. ExpanderBox owns the C++ box.
inline Gtk::Box* details(Gtk::Box& parent, const char* key, const char* icon, const char* styleClass = nullptr)
{
    auto expander = Gtk::manage(new MyExpander(false, heading(M(key), icon)));
    // These are inline disclosures, rather than another framed tool panel.
    expander->set_name("NegativeDetails");
    if (styleClass) expander->get_style_context()->add_class(styleClass);
    auto content = new Gtk::Box(Gtk::ORIENTATION_VERTICAL, RTScalable::scalePixelSize(4));
    expander->add(*content);
    expander->setLevel(2);
    content->get_parent()->set_no_show_all(true);
    expander->set_expanded(false);
    parent.pack_start(*expander, Gtk::PACK_SHRINK);
    return content;
}

inline void button(Gtk::Button& widget, const char* icon, bool primary = false)
{
    if (auto label = dynamic_cast<Gtk::Label*>(widget.get_child())) label->set_ellipsize(Pango::ELLIPSIZE_END);
    widget.set_image(*Gtk::manage(new RTImage(icon, Gtk::ICON_SIZE_BUTTON)));
    widget.set_always_show_image(true);
    widget.get_style_context()->add_class(primary ? "negative-primary" : "negative-action");
}

// Matching bottom action rows for the two linked 2D controls.
inline Gtk::Button* automaticActions(Gtk::Box& parent, Gtk::Button& reset, const char* name, const char* tooltipKey)
{
    auto row = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(6)));
    auto automatic = Gtk::manage(new Gtk::Button());
    automatic->set_name(name);
    automatic->set_size_request(RTScalable::scalePixelSize(32), -1);
    button(*automatic, "negative-auto-small");
    automatic->set_tooltip_text(M(tooltipKey));
    automatic->get_accessible()->set_name(M(tooltipKey));
    automatic->set_sensitive(false);
    row->pack_start(*automatic, Gtk::PACK_SHRINK);
    row->pack_start(reset, Gtk::PACK_EXPAND_WIDGET);
    parent.pack_start(*row, Gtk::PACK_SHRINK);
    return automatic;
}

inline void check(Gtk::Box& parent, Gtk::CheckButton& widget, const char* icon)
{
    auto row = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(6)));
    row->pack_start(widget, Gtk::PACK_EXPAND_WIDGET);
    row->pack_end(*Gtk::manage(new RTImage(icon, Gtk::ICON_SIZE_BUTTON)), Gtk::PACK_SHRINK);
    parent.pack_start(*row, Gtk::PACK_SHRINK);
}

} // namespace NegativeUI

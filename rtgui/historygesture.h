/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <cstdint>
#include <gtk/gtk.h>

// GUI-thread interaction identity, shared by all editing tools. Delayed GUI
// notifications carry the same identity as the input that scheduled them.
namespace HistoryGesture {

using Id = std::uint64_t;

struct State {
    Id sequence = 0;
    Id current = 0;
    unsigned scopes = 0;
    Id pointer = 0;
    unsigned buttons = 0;
    Id keyboard = 0;
    guint key = 0;
    Id scroll = 0;
    GdkWindow* scrollWindow = nullptr;
    guint scrollModifiers = 0;
    gint64 scrollTime = 0;
};

inline State& state()
{
    static thread_local State value;
    return value;
}

inline Id current()
{
    const auto& s = state();
    // GTK's own spin-button auto-repeat runs from a timer during the press.
    return s.scopes ? s.current : s.buttons ? s.pointer : 0;
}

class Scope {
    const Id previous;
public:
    explicit Scope(Id id) : previous(state().current) { state().current = id; ++state().scopes; }
    ~Scope() { state().current = previous; --state().scopes; }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};

inline Id forEvent(const GdkEvent& event)
{
    auto& s = state();
    switch (event.type) {
    case GDK_BUTTON_PRESS:
        if (!s.buttons) s.pointer = ++s.sequence;
        if (event.button.button > 0 && event.button.button <= 32) {
            s.buttons |= 1u << (event.button.button - 1);
        }
        return s.pointer;
    case GDK_2BUTTON_PRESS:
    case GDK_3BUTTON_PRESS:
        return s.pointer;
    case GDK_BUTTON_RELEASE: {
        const auto id = s.pointer;
        if (event.button.button > 0 && event.button.button <= 32) {
            s.buttons &= ~(1u << (event.button.button - 1));
        }
        return id;
    }
    case GDK_MOTION_NOTIFY:
        return s.buttons ? s.pointer : 0;
    case GDK_KEY_PRESS:
        // Modifier keys used for finer dragging belong to the same drag.
        if (s.buttons) return s.pointer;
        if (!s.key || s.key != event.key.keyval) s.keyboard = ++s.sequence;
        s.key = event.key.keyval;
        return s.keyboard;
    case GDK_KEY_RELEASE: {
        const auto id = s.buttons ? s.pointer : s.keyboard;
        if (s.key == event.key.keyval) s.key = 0;
        return id;
    }
    case GDK_SCROLL: {
        if (s.buttons) return s.pointer;
        const auto now = g_get_monotonic_time();
        const bool smooth = event.scroll.direction == GDK_SCROLL_SMOOTH;
        // Trackpads emit a stream rather than separate wheel clicks. Honor
        // their stop marker, with an inactivity fallback for other backends.
        if (!smooth || !s.scroll || now - s.scrollTime > 250000
            || s.scrollWindow != event.scroll.window || s.scrollModifiers != event.scroll.state) {
            s.scroll = ++s.sequence;
        }
        s.scrollWindow = event.scroll.window;
        s.scrollModifiers = event.scroll.state;
        s.scrollTime = now;
        const auto id = s.scroll;
        if (!smooth || event.scroll.is_stop) s.scroll = 0;
        return id;
    }
    case GDK_FOCUS_CHANGE:
        if (!event.focus_change.in) {
            s.buttons = 0;
            s.key = 0;
            s.scroll = 0;
        }
        return 0;
    case GDK_GRAB_BROKEN:
        s.buttons = 0;
        return 0;
    default:
        return 0;
    }
}

inline void install()
{
    static bool installed = false;
    if (installed) return;
    installed = true;
    gdk_event_handler_set([](GdkEvent* event, gpointer) {
        const Scope scope(forEvent(*event));
        gtk_main_do_event(event);
    }, nullptr, nullptr);
}

} // namespace HistoryGesture

/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pointerinteraction.h"
#include "historygesture.h"
#include <gtk/gtk.h>
#include <array>
#include <memory>

namespace PointerInteraction {
namespace {
bool& recovering() { static thread_local bool value = false; return value; }
struct RecoveryScope {
    bool previous;
    explicit RecoveryScope(bool value) : previous(recovering()) { recovering() = value; }
    ~RecoveryScope() { recovering() = previous; }
};
struct Press {
    GWeakRef widget, toplevel;
    GdkWindow* window;
    GdkDevice* device;
    guint button, state, time;
    double x, y;
    HistoryGesture::Id gesture;
    gulong unmapHandler = 0, activeHandler = 0;
    Press(GtkWidget* owner, const GdkEventButton& event, GdkDevice* pointer) :
        window(event.window ? GDK_WINDOW(g_object_ref(event.window)) : nullptr),
        device(pointer ? GDK_DEVICE(g_object_ref(pointer)) : nullptr),
        button(event.button), state(event.state), time(event.time), x(event.x), y(event.y),
        gesture(HistoryGesture::current())
    {
        g_weak_ref_init(&widget, G_OBJECT(owner));
        g_weak_ref_init(&toplevel, G_OBJECT(gtk_widget_get_toplevel(owner)));
    }
    ~Press()
    {
        auto disconnect = [](GWeakRef& ref, gulong handler) {
            if (auto object = g_weak_ref_get(&ref)) {
                if (handler && g_signal_handler_is_connected(object, handler)) g_signal_handler_disconnect(object, handler);
                g_object_unref(object);
            }
            g_weak_ref_clear(&ref);
        };
        disconnect(widget, unmapHandler);
        disconnect(toplevel, activeHandler);
        if (window) g_object_unref(window);
        if (device) g_object_unref(device);
    }
    bool owns(GtkWidget* owner)
    {
        auto object = g_weak_ref_get(&widget);
        const bool same = object == G_OBJECT(owner);
        if (object) g_object_unref(object);
        return same;
    }
    bool inWindow(GtkWidget* top)
    {
        auto object = g_weak_ref_get(&toplevel);
        const bool same = object == G_OBJECT(top);
        if (object) g_object_unref(object);
        return same;
    }
};

using Presses = std::array<std::unique_ptr<Press>, 3>;
Presses& presses() { static Presses value; return value; }
guint mask(unsigned index) { return GDK_BUTTON1_MASK << index; }

bool eligible(GtkWidget* widget)
{
    // Buttons and native drag-and-drop sources have their own activation/drop
    // semantics. Adjustment controls and editing canvases share release logic.
    return GTK_IS_RANGE(widget) || GTK_IS_SPIN_BUTTON(widget) || GTK_IS_PANED(widget)
        || (GTK_IS_DRAWING_AREA(widget) && !gtk_drag_source_get_target_list(widget));
}

void finish(unsigned index)
{
    // Detach before delivering: release handlers may hide/destroy widgets,
    // change focus or enter another GTK event loop.
    auto press = std::move(presses()[index]);
    if (!press) return;
    auto owner = GTK_WIDGET(g_weak_ref_get(&press->widget));
    if (!owner) return;
    if (gtk_widget_get_realized(owner) && press->window && !gdk_window_is_destroyed(press->window)) {
        auto event = gdk_event_new(GDK_BUTTON_RELEASE);
        event->button.window = GDK_WINDOW(g_object_ref(press->window));
        event->button.send_event = TRUE;
        event->button.time = press->time;
        event->button.button = press->button;
        event->button.state = press->state | mask(index);
        // Use the last position actually delivered to the owner, not a cursor
        // position from another window or after the button was released.
        event->button.x = press->x;
        event->button.y = press->y;
        if (press->device) gdk_event_set_device(event, press->device);
        const HistoryGesture::Scope scope(press->gesture);
        HistoryGesture::forEvent(*event);
        const RecoveryScope recovery(true);
        gtk_widget_event(owner, event);
        gdk_event_free(event);
    }
    g_object_unref(owner);
}

void finishWindow(GtkWidget* top)
{
    if (!top) return;
    for (unsigned i = 0; i < presses().size(); ++i)
        if (presses()[i] && presses()[i]->inWindow(top)) finish(i);
}

void unmapped(GtkWidget* widget, gpointer)
{
    for (unsigned i = 0; i < presses().size(); ++i)
        if (presses()[i] && presses()[i]->owns(widget)) finish(i);
}
void activeChanged(GObject* window, GParamSpec*, gpointer)
{
    if (!gtk_window_is_active(GTK_WINDOW(window))) finishWindow(GTK_WIDGET(window));
}

gboolean observe(GSignalInvocationHint*, guint count, const GValue* values, gpointer)
{
    if (count < 2) return TRUE;
    auto widget = GTK_WIDGET(g_value_get_object(&values[0]));
    auto event = static_cast<GdkEvent*>(g_value_get_boxed(&values[1]));
    if (!widget || !event) return TRUE;
    if (event->type == GDK_BUTTON_PRESS && event->button.button >= 1 && event->button.button <= 3 && eligible(widget)) {
        const unsigned index = event->button.button - 1;
        // The same press may propagate to ancestors after the original widget.
        // The first receiving adjustment widget owns it.
        if (!presses()[index]) {
            auto press = std::unique_ptr<Press>(new Press(widget, event->button, gdk_event_get_device(event)));
            press->unmapHandler = g_signal_connect(widget, "unmap", G_CALLBACK(unmapped), nullptr);
            auto top = gtk_widget_get_toplevel(widget);
            if (GTK_IS_WINDOW(top))
                press->activeHandler = g_signal_connect(top, "notify::is-active", G_CALLBACK(activeChanged), nullptr);
            presses()[index] = std::move(press);
        }
    } else if (event->type == GDK_BUTTON_RELEASE && event->button.button >= 1 && event->button.button <= 3) {
        const unsigned index = event->button.button - 1;
        if (presses()[index] && presses()[index]->owns(widget)) presses()[index].reset();
    } else if (event->type == GDK_MOTION_NOTIFY) {
        for (auto& press : presses()) if (press && press->owns(widget)) {
            press->x = event->motion.x; press->y = event->motion.y;
            press->state = event->motion.state; press->time = event->motion.time;
        }
    }
    return TRUE;
}

void before(GdkEvent* event)
{
    // Only the active interactions are visited; no polling or image work.
    if (event->type == GDK_BUTTON_PRESS && event->button.button >= 1 && event->button.button <= 3) {
        finish(event->button.button - 1);
    } else if (event->type == GDK_MOTION_NOTIFY) {
        auto device = gdk_event_get_device(event);
        for (unsigned i = 0; i < presses().size(); ++i) {
            auto& press = presses()[i];
            if (press && (!device || !press->device || device == press->device)
                && !(event->motion.state & mask(i))) finish(i);
        }
    } else if ((event->type == GDK_FOCUS_CHANGE && !event->focus_change.in)
        || (event->type == GDK_WINDOW_STATE
            && (event->window_state.changed_mask & GDK_WINDOW_STATE_FOCUSED)
            && !(event->window_state.new_window_state & GDK_WINDOW_STATE_FOCUSED))) {
        auto widget = gtk_get_event_widget(event);
        if (widget && GTK_IS_WINDOW(widget)) finishWindow(widget);
    } else if (event->type == GDK_GRAB_BROKEN || event->type == GDK_UNMAP || event->type == GDK_DESTROY) {
        auto widget = gtk_get_event_widget(event);
        for (unsigned i = 0; i < presses().size(); ++i) {
            auto& press = presses()[i];
            if (press && (press->window == event->any.window || (widget && (press->owns(widget) || press->inWindow(widget))))) finish(i);
        }
    }
}
} // namespace

void dispatch(GdkEvent* event)
{
    if (!event) return;
    // A genuine event in a nested GTK loop must retain normal click semantics.
    const RecoveryScope native(false);
    before(event);
    const HistoryGesture::Scope scope(HistoryGesture::forEvent(*event));
    gtk_main_do_event(event);
    // GTK may have routed this release to another widget/window. If the owner
    // saw it, the event emission hook already removed its record.
    if (event->type == GDK_BUTTON_RELEASE && event->button.button >= 1 && event->button.button <= 3)
        finish(event->button.button - 1);
}

bool isRecoveryRelease() { return recovering(); }

void install()
{
    static bool installed = false;
    if (installed) return;
    installed = true;
    HistoryGesture::install();
    auto widgetClass = g_type_class_ref(GTK_TYPE_WIDGET);
    const guint signal = g_signal_lookup("event", GTK_TYPE_WIDGET);
    g_signal_add_emission_hook(signal, 0, observe, nullptr, nullptr);
    g_type_class_unref(widgetClass);
    gdk_event_handler_set([](GdkEvent* event, gpointer) { dispatch(event); }, nullptr, nullptr);
}
} // namespace PointerInteraction

/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <gdk/gdk.h>

// Shared lifetime of mouse interactions. GTK still performs normal delivery;
// this closes an interaction when its release did not reach the original owner.
namespace PointerInteraction {
void install();
void dispatch(GdkEvent* event);
bool isRecoveryRelease();
}

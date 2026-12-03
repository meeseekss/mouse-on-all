/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QString>

class QWidget;

namespace deskflow::gui {

// Gives a top-level window the "Liquid Glass" look:
//  * macOS 26+: a native NSGlassEffectView behind the window content
//    (NSVisualEffectView on older macOS)
//  * Windows 11: the acrylic system backdrop
//  * everywhere: translucent, rounded controls on top of it
// Call from the window's constructor, before it is shown.
void applyLiquidGlass(QWidget *window);

// The style sheet used for the controls, exposed for tests and previews.
QString liquidGlassStyleSheet(bool dark, bool translucentWindow);

// implemented per platform; returns false when no native backdrop exists
bool installNativeGlassBackdrop(QWidget *window, bool dark);

} // namespace deskflow::gui

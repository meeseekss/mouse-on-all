/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "LiquidGlass.h"

#include <QWidget>

#import <Cocoa/Cocoa.h>

namespace deskflow::gui {

bool installNativeGlassBackdrop(QWidget *window, bool dark)
{
  NSView *qtView = reinterpret_cast<NSView *>(window->winId());
  if (qtView == nil || qtView.window == nil)
    return false;
  NSWindow *nsWindow = qtView.window;
  NSView *host = qtView.superview;
  if (host == nil)
    return false;

  nsWindow.opaque = NO;
  nsWindow.backgroundColor = [NSColor clearColor];
  nsWindow.titlebarAppearsTransparent = YES;
  nsWindow.appearance = [NSAppearance appearanceNamed:dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];

  NSView *glass = nil;
  // macOS 26: real Liquid Glass. Looked up at runtime so older SDKs build.
  if (Class glassClass = NSClassFromString(@"NSGlassEffectView")) {
    glass = [[glassClass alloc] initWithFrame:qtView.frame];
    if ([glass respondsToSelector:NSSelectorFromString(@"setCornerRadius:")])
      [glass setValue:@(18.0) forKey:@"cornerRadius"];
  } else {
    NSVisualEffectView *effect = [[NSVisualEffectView alloc] initWithFrame:qtView.frame];
    effect.material = NSVisualEffectMaterialUnderWindowBackground;
    effect.blendingMode = NSVisualEffectBlendingModeBehindWindow;
    effect.state = NSVisualEffectStateActive;
    glass = effect;
  }
  glass.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  [host addSubview:glass positioned:NSWindowBelow relativeTo:qtView];
#if !__has_feature(objc_arc)
  [glass release];
#endif
  return true;
}

} // namespace deskflow::gui

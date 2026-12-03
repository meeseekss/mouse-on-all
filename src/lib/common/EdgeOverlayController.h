/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "common/EdgeEffect.h"

#include <array>
#include <functional>

namespace deskflow::edge {

// What a platform has to provide to show the liquid edge: transparent,
// click-through, always-on-top windows (one per screen side) and the cursor.
// All calls happen on the thread that calls EdgeOverlayController::tick().
class IOverlayHost
{
public:
  virtual ~IOverlayHost() = default;
  // union of all displays, global logical coordinates, y grows downwards
  virtual Rect screenBounds() = 0;
  // pixels per logical unit for the window buffers
  virtual double pixelScale() = 0;
  // extra scale for sizes (e.g. Windows DPI when coordinates are physical)
  virtual double sizeScale()
  {
    return 1.0;
  }
  virtual bool cursorPosition(double &x, double &y) = 0;
  // show `frame` in window `slot` covering `window`
  virtual void show(int slot, const Rect &window, const Frame &frame) = 0;
  virtual void hide(int slot) = 0;
};

// Turns the events from EventBus into simulations and frames. Platform code
// calls tick() regularly (ideally once per display refresh) on its UI thread.
class EdgeOverlayController
{
public:
  using ParamsLoader = std::function<Params()>;

  explicit EdgeOverlayController(IOverlayHost &host, ParamsLoader loader = &Params::fromSettings);

  void tick(double dt);
  // true while anything is animating; hosts may slow down their timer otherwise
  bool isAnimating() const;
  void reloadParams();

private:
  void handle(const Event &event);
  static int slotOf(Side side)
  {
    return static_cast<int>(side);
  }

  IOverlayHost &m_host;
  ParamsLoader m_loader;
  Params m_params;
  std::array<Simulation, 4> m_sims;
  std::array<bool, 4> m_shown{};
  Frame m_frame;
  double m_sinceReload = 0;
};

} // namespace deskflow::edge

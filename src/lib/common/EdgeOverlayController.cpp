/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "common/EdgeOverlayController.h"

namespace deskflow::edge {

namespace {
constexpr std::array<Side, 4> kSides = {Side::Left, Side::Right, Side::Top, Side::Bottom};
}

EdgeOverlayController::EdgeOverlayController(IOverlayHost &host, ParamsLoader loader)
    : m_host(host),
      m_loader(std::move(loader))
{
  reloadParams();
}

void EdgeOverlayController::reloadParams()
{
  m_params = m_loader ? m_loader() : Params{};
  m_params.size *= m_host.sizeScale();
  m_sinceReload = 0;
}

bool EdgeOverlayController::isAnimating() const
{
  for (const auto &sim : m_sims)
    if (sim.isActive())
      return true;
  return false;
}

void EdgeOverlayController::handle(const Event &event)
{
  if (event.kind == Event::Kind::Enter || event.kind == Event::Kind::Leave)
    reloadParams(); // cheap enough, and picks up changes from the settings

  const Rect screen = m_host.screenBounds();
  auto &sim = m_sims.at(slotOf(event.side));
  const double along = toEdgeSpace(event.side, screen, event.x, event.y).along;

  switch (event.kind) {
  case Event::Kind::Press:
    sim.press(along, event.push);
    break;
  case Event::Kind::Release:
    sim.release();
    break;
  case Event::Kind::Leave:
    sim.breakThrough();
    break;
  case Event::Kind::Enter:
    sim.arrive(along);
    break;
  }
}

void EdgeOverlayController::tick(double dt)
{
  m_sinceReload += dt;
  if (m_sinceReload > 5.0 && !isAnimating())
    reloadParams();

  const auto events = EventBus::instance().drain();
  if (!m_params.enabled) {
    for (int i = 0; i < 4; ++i)
      if (m_shown[i]) {
        m_host.hide(i);
        m_shown[i] = false;
      }
    return;
  }

  for (const auto &event : events)
    handle(event);

  const Rect screen = m_host.screenBounds();
  double cx = 0, cy = 0;
  const bool haveCursor = m_host.cursorPosition(cx, cy);

  for (auto side : kSides) {
    const int slot = slotOf(side);
    auto &sim = m_sims[slot];
    if (sim.phase() == Simulation::Phase::Exit && haveCursor) {
      const auto e = toEdgeSpace(side, screen, cx, cy);
      sim.cursor(e.inward, e.along);
    }
    sim.step(dt, m_params);

    if (!sim.isActive()) {
      if (m_shown[slot]) {
        m_host.hide(slot);
        m_shown[slot] = false;
      }
      continue;
    }

    const Rect window = effectBounds(side, screen, sim, m_params);
    if (window.w < 1 || window.h < 1)
      continue;
    render(m_frame, side, screen, window, m_host.pixelScale(), sim, m_params);
    m_host.show(slot, window, m_frame);
    m_shown[slot] = true;
  }
}

} // namespace deskflow::edge

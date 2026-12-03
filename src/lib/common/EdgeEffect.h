/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

// Liquid edge effect: the screen edge behaves like a water surface.
//
//  * Pressing the cursor against an edge that leads to another computer dents
//    the surface locally and holds the cursor back until the push is strong
//    enough to break through (see EdgeResistance).
//  * On the computer the cursor arrives at, the surface clings to the cursor,
//    is stretched out as a glass "tongue" and finally snaps off as a wobbling
//    droplet.
//
// Nothing is drawn at rest; the effect only exists at the spot where the
// cursor enters or leaves. This file holds the portable parts (parameters,
// physics, CPU renderer, event bus). The overlay windows live in the platform
// library.

#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <vector>

namespace deskflow::edge {

enum class Side
{
  Left,
  Right,
  Top,
  Bottom
};

struct Params
{
  bool enabled = true;     // draw the overlay
  bool resistance = true;  // require a push to break through the edge
  double tension = 1.6;    // surface tension: push needed, how far the tongue stretches
  double viscosity = 0.22; // damping of the wobble (0 = jelly, 1 = honey)
  double refraction = 1.0; // strength of the glass shading
  double size = 1.0;       // overall scale

  // push (logical px) needed to break through the surface
  double breakPush() const
  {
    return 26.0 * tension * size;
  }
  // how far (logical px) the tongue follows the cursor before it snaps
  double snapDistance() const
  {
    return 55.0 * tension * size;
  }

  static Params fromSettings();
};

struct Rect
{
  double x = 0;
  double y = 0;
  double w = 0;
  double h = 0;
};

// Signed distance into the screen from `side` and position along the edge,
// for a point in global coordinates (y grows downwards).
struct EdgePoint
{
  double inward = 0; // 0 at the edge, positive inside the screen
  double along = 0;
};
EdgePoint toEdgeSpace(Side side, const Rect &screen, double x, double y);
void fromEdgeSpace(Side side, const Rect &screen, double inward, double along, double &x, double &y);

// The side of `screen` closest to (x, y), limited to `sidesMask`
// (bit 0 left, 1 right, 2 top, 3 bottom; 0 means all sides).
Side nearestSide(const Rect &screen, double x, double y, uint32_t sidesMask = 0);

// Physics of one edge, in edge space (logical px).
class Simulation
{
public:
  enum class Phase
  {
    Idle,  // nothing to show
    Press, // cursor pushes against the surface from inside this screen
    Exit,  // cursor came through and drags the surface with it
    Settle // free wobble after a break-through or a snap
  };

  // cursor presses against the edge at `along` with `push` px of overshoot
  void press(double along, double push);
  // the press ended without breaking through
  void release();
  // the cursor broke through and left this screen
  void breakThrough();
  // the cursor arrived through the edge at `along`
  void arrive(double along);
  // live cursor position, used while the tongue follows it
  void cursor(double inward, double along);

  void step(double dt, const Params &params);

  bool isActive() const;
  Phase phase() const
  {
    return m_phase;
  }

  // shape, all in logical px
  double dent() const
  {
    return m_dent;
  }
  double tongue() const
  {
    return m_tongue;
  }
  double center() const
  {
    return m_center;
  }
  double blobRadius() const
  {
    return m_blob > 0 ? m_blob : 0;
  }
  double cursorInward() const
  {
    return m_cursorInward;
  }
  double cursorAlong() const
  {
    return m_cursorAlong;
  }
  double velocityInward() const
  {
    return m_velInward;
  }
  double velocityAlong() const
  {
    return m_velAlong;
  }

private:
  Phase m_phase = Phase::Idle;
  double m_push = 0;
  double m_dent = 0, m_dentVel = 0;
  double m_tongue = 0, m_tongueVel = 0;
  double m_blob = 0, m_blobVel = 0;
  double m_droplet = 0; // pulse after the tongue snapped
  double m_center = 0;
  double m_cursorInward = 0, m_cursorAlong = 0;
  double m_velInward = 0, m_velAlong = 0;
  double m_deltaInward = 0, m_deltaAlong = 0;
  bool m_haveCursor = false;
};

// CPU renderer: draws the glass for one simulation into a premultiplied
// BGRA (little-endian 0xAARRGGBB) buffer that covers `window` (global logical
// coordinates) at `pixelScale` pixels per logical unit.
struct Frame
{
  int width = 0;
  int height = 0;
  std::vector<uint32_t> pixels;
};

// Region around the effect that needs a window, in global logical coordinates.
Rect effectBounds(Side side, const Rect &screen, const Simulation &sim, const Params &params);

void render(
    Frame &out, Side side, const Rect &screen, const Rect &window, double pixelScale, const Simulation &sim,
    const Params &params
);

// Thread safe queue that connects the server/client logic (which knows about
// presses and switches) with the overlay (which runs on the UI thread).
struct Event
{
  enum class Kind
  {
    Press,   // pushing against `side` (push in px) at global (x, y)
    Release, // stopped pushing
    Leave,   // cursor left this computer through `side` at (x, y)
    Enter    // cursor entered this computer through `side` at (x, y)
  };
  Kind kind = Kind::Press;
  Side side = Side::Left;
  double x = 0;
  double y = 0;
  double push = 0;
};

class EventBus
{
public:
  static EventBus &instance();
  void post(const Event &event);
  std::vector<Event> drain();

private:
  std::mutex m_mutex;
  std::deque<Event> m_events;
};

// Push-through accounting used by the switching logic: every mouse event that
// pushes against an edge adds to the push; the switch only happens once the
// push exceeds Params::breakPush().
class EdgeResistance
{
public:
  // returns true once the switch may happen
  // `notify` posts the press to the local overlay (only when the edge belongs
  // to this computer's own screen)
  bool push(Side side, double amount, double x, double y, const Params &params, bool notify = true);
  void reset();
  double current() const
  {
    return m_push;
  }

private:
  std::optional<Side> m_side;
  double m_push = 0;
  bool m_notified = false;
};

} // namespace deskflow::edge

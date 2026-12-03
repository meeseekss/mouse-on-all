/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "common/EdgeEffect.h"

#include <algorithm>
#include <cmath>

namespace deskflow::edge {

namespace {

double clamp01(double v)
{
  return std::clamp(v, 0.0, 1.0);
}

double smoothstep(double e0, double e1, double x)
{
  const double t = clamp01((x - e0) / (e1 - e0));
  return t * t * (3.0 - 2.0 * t);
}

double smin(double a, double b, double k)
{
  if (k <= 0)
    return std::min(a, b);
  const double h = clamp01(0.5 + 0.5 * (b - a) / k);
  return b + (a - b) * h - k * h * (1.0 - h);
}

// damped spring, integrated in small semi-implicit steps for stability
void spring(double &x, double &v, double target, double k, double zeta, double dt)
{
  const double c = 2.0 * std::sqrt(k) * zeta;
  v += (k * (target - x) - c * v) * dt;
  x += v * dt;
}

struct Shape
{
  double dent;
  double tongue;
  double center;
  double dentWidth;
  double tongueWidth;
  double blobRadius;
  double blobInward;
  double blobAlong;
  double velInward;
  double velAlong;
  double smooth;
  // optional precomputed surface heights (render hot path)
  std::vector<double> table;
  double tableStart = 0;
  double tableStep = 1;
};

double surfaceHeightExact(const Shape &s, double along)
{
  const double u = (along - s.center) / s.dentWidth;
  const double ut = (along - s.center) / s.tongueWidth;
  return s.dent * std::exp(-u * u) + s.tongue * std::exp(-ut * ut);
}

double surfaceHeight(const Shape &s, double along)
{
  if (!s.table.empty()) {
    const double f = (along - s.tableStart) / s.tableStep;
    if (f >= 0 && f < static_cast<double>(s.table.size() - 1)) {
      const auto i = static_cast<size_t>(f);
      const double t = f - static_cast<double>(i);
      return s.table[i] + (s.table[i + 1] - s.table[i]) * t;
    }
  }
  return surfaceHeightExact(s, along);
}

void buildTable(Shape &s, double a0, double a1)
{
  s.tableStep = 0.25;
  s.tableStart = a0 - 2.0;
  const auto n = static_cast<size_t>((a1 - a0 + 4.0) / s.tableStep) + 2;
  s.table.resize(n);
  for (size_t i = 0; i < n; ++i)
    s.table[i] = surfaceHeightExact(s, s.tableStart + static_cast<double>(i) * s.tableStep);
}

// signed distance (logical px) to the glass in edge space; negative inside
double distance(const Shape &s, double inward, double along)
{
  const double h = surfaceHeight(s, along);
  const double dh = (surfaceHeight(s, along + 1.0) - surfaceHeight(s, along - 1.0)) * 0.5;
  // where the surface is undisturbed (h ~ 0) there is no glass at all
  const double band = std::max({(inward - h) / std::sqrt(1.0 + dh * dh), -inward, 1.2 - h});
  if (s.blobRadius <= 0.01)
    return band;

  // droplet, stretched along its velocity
  const double qx = inward - s.blobInward;
  const double qy = along - s.blobAlong;
  const double speed = std::hypot(s.velInward, s.velAlong);
  double dx = 1, dy = 0;
  if (speed > 1.0) {
    dx = s.velInward / speed;
    dy = s.velAlong / speed;
  }
  const double stretch = std::clamp(speed * 0.0025, 0.0, 0.7);
  const double a = (qx * dx + qy * dy) / (1.0 + stretch);
  const double b = (-qx * dy + qy * dx) * (1.0 + stretch * 0.4);
  const double blob = std::hypot(a, b) - s.blobRadius;
  return smin(band, blob, s.smooth);
}

Shape shapeOf(const Simulation &sim, const Params &p)
{
  Shape s{};
  s.dent = std::max(0.0, sim.dent());
  s.tongue = std::max(0.0, sim.tongue());
  s.center = sim.center();
  s.dentWidth = 26.0 * p.size;
  s.tongueWidth = 15.0 * p.size;
  s.blobRadius = sim.blobRadius();
  s.blobInward = sim.cursorInward();
  s.blobAlong = sim.cursorAlong();
  s.velInward = sim.velocityInward();
  s.velAlong = sim.velocityAlong();
  s.smooth = (18.0 + 10.0 * p.tension) * p.size;
  return s;
}

uint32_t pack(double r, double g, double b, double a)
{
  auto c = [](double v) { return static_cast<uint32_t>(std::lround(clamp01(v) * 255.0)); };
  return (c(a) << 24) | (c(r) << 16) | (c(g) << 8) | c(b);
}

} // namespace

EdgePoint toEdgeSpace(Side side, const Rect &s, double x, double y)
{
  switch (side) {
  case Side::Left:
    return {x - s.x, y};
  case Side::Right:
    return {s.x + s.w - x, y};
  case Side::Top:
    return {y - s.y, x};
  case Side::Bottom:
    return {s.y + s.h - y, x};
  }
  return {};
}

void fromEdgeSpace(Side side, const Rect &s, double inward, double along, double &x, double &y)
{
  switch (side) {
  case Side::Left:
    x = s.x + inward;
    y = along;
    break;
  case Side::Right:
    x = s.x + s.w - inward;
    y = along;
    break;
  case Side::Top:
    x = along;
    y = s.y + inward;
    break;
  case Side::Bottom:
    x = along;
    y = s.y + s.h - inward;
    break;
  }
}

Side nearestSide(const Rect &s, double x, double y, uint32_t mask)
{
  if (mask == 0)
    mask = 0x0f;
  const std::pair<Side, double> candidates[] = {
      {Side::Left, x - s.x},
      {Side::Right, s.x + s.w - 1 - x},
      {Side::Top, y - s.y},
      {Side::Bottom, s.y + s.h - 1 - y},
  };
  std::optional<std::pair<Side, double>> best;
  for (int i = 0; i < 4; ++i) {
    if ((mask & (1u << i)) == 0)
      continue;
    if (!best || candidates[i].second < best->second)
      best = candidates[i];
  }
  return best ? best->first : Side::Left;
}

// --- Simulation ------------------------------------------------------------

void Simulation::press(double along, double push)
{
  if (m_phase == Phase::Exit)
    return;
  if (m_phase != Phase::Press)
    m_center = along;
  m_phase = Phase::Press;
  m_push = std::max(0.0, push);
  m_cursorAlong = along;
}

void Simulation::release()
{
  if (m_phase == Phase::Press) {
    m_phase = Phase::Settle;
    m_push = 0;
  }
}

void Simulation::breakThrough()
{
  if (m_phase == Phase::Press) {
    // the surface springs back past its rest position
    m_dentVel -= m_push * 3.0;
    m_phase = Phase::Settle;
    m_push = 0;
  }
}

void Simulation::arrive(double along)
{
  m_phase = Phase::Exit;
  m_center = along;
  m_tongue = 0;
  m_tongueVel = 0;
  m_cursorInward = 0;
  m_cursorAlong = along;
  m_velInward = 0;
  m_velAlong = 0;
  m_deltaInward = 0;
  m_deltaAlong = 0;
  m_haveCursor = false;
}

void Simulation::cursor(double inward, double along)
{
  if (m_haveCursor) {
    m_deltaInward += inward - m_cursorInward;
    m_deltaAlong += along - m_cursorAlong;
  }
  m_cursorInward = inward;
  m_cursorAlong = along;
  m_haveCursor = true;
}

void Simulation::step(double dt, const Params &p)
{
  if (dt <= 0)
    return;
  dt = std::min(dt, 1.0 / 20.0);

  // smoothed cursor velocity in px/s, used to stretch the droplet
  const double blend = std::min(1.0, dt * 12.0);
  m_velInward += (m_deltaInward / dt - m_velInward) * blend;
  m_velAlong += (m_deltaAlong / dt - m_velAlong) * blend;
  m_deltaInward = 0;
  m_deltaAlong = 0;

  double dentTarget = 0;
  double tongueTarget = 0;
  double blobTarget = 0;
  bool holdTongue = false;

  if (m_phase == Phase::Press) {
    dentTarget = std::min(m_push * 0.5, 16.0 * p.size);
    m_center += (m_cursorAlong - m_center) * std::min(1.0, dt * 25.0);
  } else if (m_phase == Phase::Exit) {
    const double out = m_cursorInward;
    if (out < 0) {
      m_phase = Phase::Settle; // went straight back
    } else if (out > p.snapDistance()) {
      m_phase = Phase::Settle;
      m_droplet = 1.0;
    } else {
      tongueTarget = out * 0.95;
      holdTongue = true;
      blobTarget = 11.0 * p.size;
      m_center += (m_cursorAlong - m_center) * std::min(1.0, dt * 14.0);
    }
  }

  blobTarget += 16.0 * m_droplet * p.size;
  m_droplet *= std::exp(-dt * 2.2);
  if (m_droplet < 0.005)
    m_droplet = 0;

  const double zeta = std::clamp(p.viscosity, 0.05, 0.95);
  constexpr double kStep = 1.0 / 240.0;
  for (double left = dt; left > 1e-9; left -= kStep) {
    const double h = std::min(kStep, left);
    spring(m_dent, m_dentVel, dentTarget, dentTarget > 0 ? 320 : 170, dentTarget > 0 ? 0.85 : zeta, h);
    spring(m_tongue, m_tongueVel, tongueTarget, holdTongue ? 520 : 130, holdTongue ? 0.85 : zeta, h);
    spring(m_blob, m_blobVel, blobTarget, 220, std::min(0.9, zeta + 0.08), h);
  }

  if (m_phase == Phase::Settle && !isActive())
    m_phase = Phase::Idle;
}

bool Simulation::isActive() const
{
  if (m_phase == Phase::Press || m_phase == Phase::Exit)
    return true;
  return std::abs(m_dent) > 0.2 || std::abs(m_dentVel) > 2 || std::abs(m_tongue) > 0.2 || std::abs(m_tongueVel) > 2 ||
         m_blob > 0.2 || std::abs(m_blobVel) > 2 || m_droplet > 0;
}

// --- Rendering -------------------------------------------------------------

Rect effectBounds(Side side, const Rect &screen, const Simulation &sim, const Params &p)
{
  const Shape s = shapeOf(sim, p);
  const double margin = 24.0 * p.size;
  const double depth =
      std::max({s.dent, s.tongue, s.blobInward + s.blobRadius * 1.8, 20.0 * p.size}) + s.smooth + margin;
  const double halfSpan = 3.0 * s.dentWidth + margin;
  const double a0 = std::min(s.center, s.blobAlong) - halfSpan - s.blobRadius * 1.8;
  const double a1 = std::max(s.center, s.blobAlong) + halfSpan + s.blobRadius * 1.8;

  double x0, y0, x1, y1;
  fromEdgeSpace(side, screen, 0, a0, x0, y0);
  fromEdgeSpace(side, screen, depth, a1, x1, y1);
  Rect r;
  r.x = std::floor(std::min(x0, x1));
  r.y = std::floor(std::min(y0, y1));
  r.w = std::ceil(std::max(x0, x1)) - r.x;
  r.h = std::ceil(std::max(y0, y1)) - r.y;

  // clip to the screen
  const double cx0 = std::max(r.x, screen.x), cy0 = std::max(r.y, screen.y);
  const double cx1 = std::min(r.x + r.w, screen.x + screen.w), cy1 = std::min(r.y + r.h, screen.y + screen.h);
  r = {cx0, cy0, std::max(0.0, cx1 - cx0), std::max(0.0, cy1 - cy0)};
  return r;
}

void render(
    Frame &out, Side side, const Rect &screen, const Rect &window, double scale, const Simulation &sim, const Params &p
)
{
  out.width = std::max(0, static_cast<int>(std::lround(window.w * scale)));
  out.height = std::max(0, static_cast<int>(std::lround(window.h * scale)));
  out.pixels.assign(static_cast<size_t>(out.width) * out.height, 0);
  if (out.width == 0 || out.height == 0)
    return;

  Shape s = shapeOf(sim, p);
  {
    const EdgePoint c0 = toEdgeSpace(side, screen, window.x, window.y);
    const EdgePoint c1 = toEdgeSpace(side, screen, window.x + window.w, window.y + window.h);
    buildTable(s, std::min(c0.along, c1.along), std::max(c0.along, c1.along));
  }
  const double rf = std::clamp(p.refraction, 0.0, 2.5);
  // light comes from the top left (y grows downwards)
  const double ll = std::sqrt(0.45 * 0.45 + 0.55 * 0.55 + 1.0);
  const double lx = 0.45 / ll, ly = 0.55 / ll, lz = -1.0 / ll;

  auto sdfAt = [&](double gx, double gy) {
    const EdgePoint e = toEdgeSpace(side, screen, gx, gy);
    return distance(s, e.inward, e.along);
  };

  // skip 8x8 pixel tiles that are clearly outside the glass
  constexpr int kTile = 8;
  const int tilesX = (out.width + kTile - 1) / kTile;
  const int tilesY = (out.height + kTile - 1) / kTile;
  std::vector<uint8_t> skip(static_cast<size_t>(tilesX) * tilesY, 0);
  const double tileRadius = kTile * 0.7072 / scale;
  for (int ty = 0; ty < tilesY; ++ty)
    for (int tx = 0; tx < tilesX; ++tx) {
      const double cx = window.x + (tx + 0.5) * kTile / scale;
      const double cy = window.y + (ty + 0.5) * kTile / scale;
      // the band distance is not exact; keep a generous margin
      skip[static_cast<size_t>(ty) * tilesX + tx] = sdfAt(cx, cy) > tileRadius * 1.5 + 3.0;
    }

  for (int j = 0; j < out.height; ++j) {
    const double gy = window.y + (j + 0.5) / scale;
    for (int i = 0; i < out.width; ++i) {
      if (skip[static_cast<size_t>(j / kTile) * tilesX + i / kTile])
        continue;
      const double gx = window.x + (i + 0.5) / scale;
      const double d = sdfAt(gx, gy);
      if (d > 1.0)
        continue;

      const double coverage = smoothstep(0.8, -0.8, d);
      if (coverage <= 0)
        continue;

      const double ddx = (sdfAt(gx + 1, gy) - sdfAt(gx - 1, gy)) * 0.5;
      const double ddy = (sdfAt(gx, gy + 1) - sdfAt(gx, gy - 1)) * 0.5;
      const double gl = std::max(std::hypot(ddx, ddy), 1e-4);
      const double gnx = ddx / gl, gny = ddy / gl; // outward direction

      // the glass is a soft dome: flat inside, steep at the rim
      const double thickness = std::max(s.blobRadius, 9.0);
      const double depth = clamp01(-d / thickness);
      const double slope = 1.0 - std::sqrt(1.0 - (1.0 - depth) * (1.0 - depth));

      double nx = -gnx * slope * 1.6 * rf, ny = -gny * slope * 1.6 * rf, nz = 1.0;
      const double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
      nx /= nl;
      ny /= nl;
      nz /= nl;
      const double dn = lx * nx + ly * ny + lz * nz;
      const double rz = lz - 2.0 * dn * nz;
      const double spec = std::pow(std::max(rz, 0.0), 28.0) * 0.5;

      // thin highlight just inside the rim: bright towards the light (top
      // left), a softer glint on the opposite side
      const double rimLine = std::exp(-std::pow((d + 1.1) / 0.85, 2.0));
      const double toLight = -0.6 * gnx - 0.8 * gny;
      const double glint = rimLine * (0.18 + 0.7 * std::max(toLight, 0.0) + 0.35 * std::max(-toLight, 0.0));
      const double shade = std::exp(-std::pow((d + 2.6) / 1.2, 2.0));

      double r = 0, g = 0, b = 0, a = 0;
      auto over = [&](double sr, double sg, double sb, double sa) {
        sa = clamp01(sa);
        r = sr * sa + r * (1 - sa);
        g = sg * sa + g * (1 - sa);
        b = sb * sa + b * (1 - sa);
        a = sa + a * (1 - sa);
      };
      const double strength = std::min(rf, 1.5);
      over(0.92, 0.96, 1.0, (0.07 + 0.30 * slope) * strength);
      over(0.0, 0.03, 0.08, 0.16 * shade * strength);
      over(1.0, 1.0, 1.0, glint + spec);

      out.pixels[static_cast<size_t>(j) * out.width + i] = pack(r * coverage, g * coverage, b * coverage, a * coverage);
    }
  }
}

// --- Events ----------------------------------------------------------------

EventBus &EventBus::instance()
{
  static EventBus bus;
  return bus;
}

void EventBus::post(const Event &event)
{
  std::scoped_lock lock(m_mutex);
  // keep only the newest press, older ones are stale
  if (event.kind == Event::Kind::Press && !m_events.empty() && m_events.back().kind == Event::Kind::Press)
    m_events.back() = event;
  else
    m_events.push_back(event);
  while (m_events.size() > 64)
    m_events.pop_front();
}

std::vector<Event> EventBus::drain()
{
  std::scoped_lock lock(m_mutex);
  std::vector<Event> events(m_events.begin(), m_events.end());
  m_events.clear();
  return events;
}

bool EdgeResistance::push(Side side, double amount, double x, double y, const Params &p, bool notify)
{
  if (!p.resistance)
    return true;

  if (m_side != side) {
    reset();
    m_side = side;
  }
  m_push += std::max(0.0, amount);
  if (m_push >= p.breakPush()) {
    m_push = 0;
    m_side.reset();
    return true;
  }
  if (notify)
    EventBus::instance().post({Event::Kind::Press, side, x, y, m_push});
  m_notified = notify;
  return false;
}

void EdgeResistance::reset()
{
  if (m_side && m_push > 0 && m_notified) {
    EventBus::instance().post({Event::Kind::Release, *m_side, 0, 0, 0});
  }
  m_side.reset();
  m_push = 0;
}

} // namespace deskflow::edge

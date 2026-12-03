/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "EdgeEffectTests.h"

#include "common/EdgeEffect.h"
#include "common/EdgeOverlayController.h"

using namespace deskflow::edge;

namespace {
const Rect kScreen{0, 0, 1920, 1080};

void run(Simulation &sim, const Params &p, double seconds)
{
  for (double t = 0; t < seconds; t += 1.0 / 120.0)
    sim.step(1.0 / 120.0, p);
}

int visiblePixels(const Frame &f)
{
  int n = 0;
  for (auto px : f.pixels)
    if ((px >> 24) > 8)
      ++n;
  return n;
}
} // namespace

void EdgeEffectTests::edgeSpaceRoundTrip()
{
  for (auto side : {Side::Left, Side::Right, Side::Top, Side::Bottom}) {
    const auto e = toEdgeSpace(side, kScreen, 100, 200);
    double x = 0, y = 0;
    fromEdgeSpace(side, kScreen, e.inward, e.along, x, y);
    QCOMPARE(x, 100.0);
    QCOMPARE(y, 200.0);
  }
  QCOMPARE(toEdgeSpace(Side::Right, kScreen, 1920, 10).inward, 0.0);
  QCOMPARE(toEdgeSpace(Side::Top, kScreen, 10, 5).inward, 5.0);
}

void EdgeEffectTests::nearestSide()
{
  QCOMPARE(deskflow::edge::nearestSide(kScreen, 1919, 500), Side::Right);
  QCOMPARE(deskflow::edge::nearestSide(kScreen, 3, 500), Side::Left);
  QCOMPARE(deskflow::edge::nearestSide(kScreen, 900, 1079), Side::Bottom);
  // only the left side is allowed
  QCOMPARE(deskflow::edge::nearestSide(kScreen, 1919, 500, 0x01), Side::Left);
}

void EdgeEffectTests::restIsInvisible()
{
  Simulation sim;
  Params p;
  run(sim, p, 0.5);
  QVERIFY(!sim.isActive());
  Frame f;
  render(f, Side::Right, kScreen, {1800, 400, 120, 200}, 1.0, sim, p);
  QCOMPARE(visiblePixels(f), 0);
}

void EdgeEffectTests::pressDentsAndSettles()
{
  Simulation sim;
  Params p;
  sim.press(500, 20);
  run(sim, p, 0.4);
  QVERIFY(sim.dent() > 5.0);
  QVERIFY(sim.dent() <= 16.5);
  sim.breakThrough();
  run(sim, p, 4.0);
  QVERIFY(!sim.isActive());
  QCOMPARE(sim.phase(), Simulation::Phase::Idle);
}

void EdgeEffectTests::tongueFollowsThenSnaps()
{
  Simulation sim;
  Params p;
  sim.arrive(300);
  // cursor moves slowly into the screen
  double inward = 0;
  while (inward < p.snapDistance() * 0.8) {
    inward += 1.0;
    sim.cursor(inward, 300);
    sim.step(1.0 / 120.0, p);
  }
  QCOMPARE(sim.phase(), Simulation::Phase::Exit);
  QVERIFY(sim.tongue() > p.snapDistance() * 0.5);
  QVERIFY(sim.blobRadius() > 5.0);

  // beyond the snap distance the tongue lets go and a droplet remains
  sim.cursor(p.snapDistance() + 10, 300);
  sim.step(1.0 / 120.0, p);
  QCOMPARE(sim.phase(), Simulation::Phase::Settle);
  run(sim, p, 0.3);
  QVERIFY(sim.tongue() < p.snapDistance() * 0.5);
  run(sim, p, 6.0);
  QVERIFY(!sim.isActive());
}

void EdgeEffectTests::renderOnlyNearEffect()
{
  Simulation sim;
  Params p;
  sim.press(540, 24);
  run(sim, p, 0.4);

  const Rect bounds = effectBounds(Side::Right, kScreen, sim, p);
  QVERIFY(bounds.w > 0 && bounds.h > 0);
  QVERIFY(bounds.x + bounds.w <= kScreen.w);
  QVERIFY(bounds.y < 540 && bounds.y + bounds.h > 540);
  QVERIFY(bounds.h < 400); // local, not along the whole edge

  Frame f;
  render(f, Side::Right, kScreen, bounds, 2.0, sim, p);
  QCOMPARE(f.width, static_cast<int>(bounds.w * 2));
  QVERIFY(visiblePixels(f) > 50);

  // far away along the same edge nothing is drawn
  Frame far;
  render(far, Side::Right, kScreen, {1800, 100, 120, 100}, 1.0, sim, p);
  QCOMPARE(visiblePixels(far), 0);
}

void EdgeEffectTests::resistanceNeedsPush()
{
  EdgeResistance r;
  Params p;
  EventBus::instance().drain();
  int events = 0;
  bool switched = false;
  while (!switched && events < 1000) {
    switched = r.push(Side::Right, 4.0, 1919, 500, p);
    ++events;
  }
  QVERIFY(switched);
  QVERIFY(events > 1);
  QVERIFY(events * 4.0 >= p.breakPush());
  QVERIFY(!EventBus::instance().drain().empty());

  p.resistance = false;
  QVERIFY(r.push(Side::Right, 0.0, 1919, 500, p));
}

namespace {
class FakeHost : public IOverlayHost
{
public:
  Rect screenBounds() override
  {
    return kScreen;
  }
  double pixelScale() override
  {
    return 1.0;
  }
  bool cursorPosition(double &x, double &y) override
  {
    x = cursorX;
    y = cursorY;
    return true;
  }
  void show(int slot, const Rect &, const Frame &frame) override
  {
    shown[slot] = !frame.pixels.empty();
  }
  void hide(int slot) override
  {
    shown[slot] = false;
  }
  double cursorX = 0;
  double cursorY = 500;
  bool shown[4] = {};
};
} // namespace

void EdgeEffectTests::controllerShowsAndHides()
{
  EventBus::instance().drain();
  FakeHost host;
  EdgeOverlayController controller(host, [] { return Params{}; });

  // the cursor arrives through the left edge and moves right
  EventBus::instance().post({Event::Kind::Enter, Side::Left, 0, 500, 0});
  for (int i = 0; i < 30; ++i) {
    host.cursorX = i * 1.5;
    controller.tick(1.0 / 120.0);
  }
  QVERIFY(host.shown[static_cast<int>(Side::Left)]);
  QVERIFY(!host.shown[static_cast<int>(Side::Right)]);

  host.cursorX = 600;
  for (int i = 0; i < 120 * 8; ++i)
    controller.tick(1.0 / 120.0);
  QVERIFY(!controller.isAnimating());
  QVERIFY(!host.shown[static_cast<int>(Side::Left)]);
}

QTEST_MAIN(EdgeEffectTests)

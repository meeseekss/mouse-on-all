/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "EdgeOverlay.h"

#include <QCursor>
#include <QGuiApplication>
#include <QPainter>
#include <QScreen>

#include <algorithm>
#include <cstring>

namespace deskflow::core {

namespace {
constexpr int kActiveIntervalMs = 8; // ~120 Hz while animating
constexpr int kIdleIntervalMs = 30;  // only waiting for events
} // namespace

GlassWindow::GlassWindow()
    : QWidget(
          nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool | Qt::WindowTransparentForInput |
                       Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint
      )
{
  setAttribute(Qt::WA_TranslucentBackground);
  setAttribute(Qt::WA_TransparentForMouseEvents);
  setAttribute(Qt::WA_ShowWithoutActivating);
  setAttribute(Qt::WA_MacAlwaysShowToolWindow);
  setAttribute(Qt::WA_NoSystemBackground);
  setFocusPolicy(Qt::NoFocus);
}

void GlassWindow::setFrame(const edge::Frame &frame, double pixelScale)
{
  if (m_image.width() != frame.width || m_image.height() != frame.height)
    m_image = QImage(frame.width, frame.height, QImage::Format_ARGB32_Premultiplied);
  // Format_ARGB32_Premultiplied stores 0xAARRGGBB words, the same as Frame
  for (int y = 0; y < frame.height; ++y)
    std::memcpy(m_image.scanLine(y), frame.pixels.data() + static_cast<size_t>(y) * frame.width, frame.width * 4);
  m_image.setDevicePixelRatio(pixelScale);
  update();
}

void GlassWindow::paintEvent(QPaintEvent *)
{
  QPainter painter(this);
  painter.setCompositionMode(QPainter::CompositionMode_Source);
  painter.drawImage(QPointF(0, 0), m_image);
}

bool EdgeOverlay::isSupported()
{
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
  return true;
#else
  // Wayland does not allow placing windows at global positions
  return QGuiApplication::platformName() == QStringLiteral("xcb");
#endif
}

EdgeOverlay::EdgeOverlay(QObject *parent) : QObject(parent)
{
  m_controller = std::make_unique<edge::EdgeOverlayController>(*this);
  m_timer.setTimerType(Qt::PreciseTimer);
  connect(&m_timer, &QTimer::timeout, this, &EdgeOverlay::onTick);
  m_clock.start();
  m_timer.start(kIdleIntervalMs);
}

EdgeOverlay::~EdgeOverlay() = default;

void EdgeOverlay::onTick()
{
  const double dt = std::clamp(m_clock.restart() / 1000.0, 0.0, 0.05);
  m_controller->tick(dt);
  const int interval = m_controller->isAnimating() ? kActiveIntervalMs : kIdleIntervalMs;
  if (m_timer.interval() != interval)
    m_timer.setInterval(interval);
}

edge::Rect EdgeOverlay::screenBounds()
{
  const auto *screen = QGuiApplication::primaryScreen();
  if (screen == nullptr)
    return {};
  const QRect r = screen->virtualGeometry();
  return {double(r.x()), double(r.y()), double(r.width()), double(r.height())};
}

double EdgeOverlay::pixelScale()
{
  // sharpest screen wins; a little oversampling on other screens is harmless
  double scale = 1.0;
  for (const auto *screen : QGuiApplication::screens())
    scale = std::max(scale, screen->devicePixelRatio());
  m_pixelScale = scale;
  return scale;
}

double EdgeOverlay::sizeScale()
{
#if defined(Q_OS_WIN)
  // the core runs without Qt high-DPI scaling on Windows, so coordinates are
  // physical pixels: grow the effect with the display scale instead
  if (const auto *screen = QGuiApplication::primaryScreen())
    return std::max(1.0, screen->logicalDotsPerInch() / 96.0);
#endif
  return 1.0;
}

bool EdgeOverlay::cursorPosition(double &x, double &y)
{
  const QPoint p = QCursor::pos();
  x = p.x();
  y = p.y();
  return true;
}

void EdgeOverlay::show(int slot, const edge::Rect &window, const edge::Frame &frame)
{
  auto &w = m_windows.at(slot);
  if (!w)
    w = std::make_unique<GlassWindow>();
  w->setGeometry(QRect(int(window.x), int(window.y), int(window.w), int(window.h)));
  w->setFrame(frame, m_pixelScale);
  if (!w->isVisible())
    w->show();
}

void EdgeOverlay::hide(int slot)
{
  if (auto &w = m_windows.at(slot); w && w->isVisible())
    w->hide();
}

} // namespace deskflow::core

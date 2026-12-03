/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "common/EdgeOverlayController.h"

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QTimer>
#include <QWidget>

#include <array>
#include <memory>

namespace deskflow::core {

// One transparent, click-through, always-on-top window showing a frame of
// the liquid edge.
class GlassWindow : public QWidget
{
  Q_OBJECT
public:
  GlassWindow();
  void setFrame(const edge::Frame &frame, double pixelScale);

protected:
  void paintEvent(QPaintEvent *event) override;

private:
  QImage m_image;
};

// Runs the liquid edge overlay on the GUI thread of deskflow-core. The core
// thread posts edge events to edge::EventBus; this class turns them into
// animated windows.
class EdgeOverlay : public QObject, public edge::IOverlayHost
{
  Q_OBJECT
public:
  explicit EdgeOverlay(QObject *parent = nullptr);
  ~EdgeOverlay() override;

  // the overlay is only available where global window placement works
  static bool isSupported();

private:
  void onTick();

  // IOverlayHost
  edge::Rect screenBounds() override;
  double pixelScale() override;
  double sizeScale() override;
  bool cursorPosition(double &x, double &y) override;
  void show(int slot, const edge::Rect &window, const edge::Frame &frame) override;
  void hide(int slot) override;

  std::unique_ptr<edge::EdgeOverlayController> m_controller;
  std::array<std::unique_ptr<GlassWindow>, 4> m_windows;
  QTimer m_timer;
  QElapsedTimer m_clock;
  double m_pixelScale = 1.0;
};

} // namespace deskflow::core

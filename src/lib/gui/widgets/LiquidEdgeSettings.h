/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "common/EdgeEffect.h"

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

class QCheckBox;
class QGridLayout;
class QLabel;
class QSlider;

namespace deskflow::gui {

// Live preview of the liquid edge between two pretend screens, driven by the
// same simulation and renderer the core uses.
class LiquidEdgePreview : public QWidget
{
  Q_OBJECT
public:
  explicit LiquidEdgePreview(QWidget *parent = nullptr);
  void setParams(const edge::Params &params);
  QSize sizeHint() const override;

protected:
  void paintEvent(QPaintEvent *event) override;
  void showEvent(QShowEvent *event) override;
  void hideEvent(QHideEvent *event) override;

private:
  void advance();

  edge::Params m_params;
  edge::Simulation m_outgoing; // right edge of the left screen
  edge::Simulation m_incoming; // left edge of the right screen
  QTimer m_timer;
  QElapsedTimer m_clock;
  double m_time = 0;
  double m_push = 0;
  bool m_crossed = false;
  QPointF m_cursor;
};

// "Liquid edge" page of the settings dialog.
class LiquidEdgeSettings : public QWidget
{
  Q_OBJECT
public:
  explicit LiquidEdgeSettings(QWidget *parent = nullptr);

  void load();
  void save() const;
  void resetToDefault();
  bool isModified() const;

Q_SIGNALS:
  void changed();

private:
  edge::Params current() const;
  void updateLabels();
  QSlider *addSlider(QGridLayout *grid, int row, const QString &text, int min, int max, QLabel **valueLabel);

  QCheckBox *m_enabled = nullptr;
  QCheckBox *m_resistance = nullptr;
  QSlider *m_tension = nullptr;
  QSlider *m_viscosity = nullptr;
  QSlider *m_refraction = nullptr;
  QSlider *m_size = nullptr;
  QLabel *m_tensionValue = nullptr;
  QLabel *m_viscosityValue = nullptr;
  QLabel *m_refractionValue = nullptr;
  QLabel *m_sizeValue = nullptr;
  LiquidEdgePreview *m_preview = nullptr;
};

} // namespace deskflow::gui

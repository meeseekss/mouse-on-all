/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "LiquidEdgeSettings.h"

#include "common/Settings.h"

#include <QCheckBox>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QSlider>
#include <QVBoxLayout>

#include <cmath>
#include <cstring>

namespace deskflow::gui {

using namespace deskflow::edge;

namespace {

constexpr double kSliderScale = 100.0;
constexpr double kLoopSeconds = 4.2;

QImage toImage(const Frame &frame, double dpr)
{
  QImage image(frame.width, frame.height, QImage::Format_ARGB32_Premultiplied);
  for (int y = 0; y < frame.height; ++y)
    std::memcpy(image.scanLine(y), frame.pixels.data() + static_cast<size_t>(y) * frame.width, frame.width * 4);
  image.setDevicePixelRatio(dpr);
  return image;
}

void drawScreen(QPainter &p, const QRectF &r, bool mac)
{
  QLinearGradient g(r.topLeft(), r.bottomRight());
  if (mac) {
    g.setColorAt(0, QColor(250, 120, 82));
    g.setColorAt(0.55, QColor(140, 76, 200));
    g.setColorAt(1, QColor(44, 30, 107));
  } else {
    g.setColorAt(0, QColor(4, 52, 140));
    g.setColorAt(1, QColor(2, 14, 46));
  }
  p.fillRect(r, g);

  // a window with text lines makes the glass readable
  const QRectF win = mac ? QRectF(r.right() - 150, r.top() + 34, 130, r.height() - 70)
                         : QRectF(r.left() + 20, r.top() + 30, 130, r.height() - 64);
  p.setPen(Qt::NoPen);
  p.setBrush(mac ? QColor(250, 250, 252) : QColor(38, 40, 48));
  p.drawRoundedRect(win, 8, 8);
  p.setBrush(mac ? QColor(190, 194, 204) : QColor(120, 150, 205));
  for (int i = 0; i < 5; ++i) {
    const double w = 100 - 14 * std::fmod(i * 1.7, 3.0);
    p.drawRoundedRect(QRectF(win.left() + 12, win.top() + 14 + i * 14, w, 5), 2, 2);
  }
}

void drawCursor(QPainter &p, const QPointF &at)
{
  QPainterPath arrow;
  arrow.moveTo(0, 0);
  arrow.lineTo(0, 16);
  arrow.lineTo(4.2, 12.2);
  arrow.lineTo(7, 18.5);
  arrow.lineTo(9.8, 17.3);
  arrow.lineTo(7.1, 11.2);
  arrow.lineTo(12.8, 11.2);
  arrow.closeSubpath();
  p.save();
  p.translate(at);
  p.setPen(QPen(Qt::black, 1.1));
  p.setBrush(Qt::white);
  p.drawPath(arrow);
  p.restore();
}

} // namespace

// --- preview ---------------------------------------------------------------

LiquidEdgePreview::LiquidEdgePreview(QWidget *parent) : QWidget(parent)
{
  setMinimumHeight(150);
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  m_timer.setTimerType(Qt::PreciseTimer);
  connect(&m_timer, &QTimer::timeout, this, &LiquidEdgePreview::advance);
}

QSize LiquidEdgePreview::sizeHint() const
{
  return {440, 160};
}

void LiquidEdgePreview::setParams(const Params &params)
{
  m_params = params;
  m_params.enabled = true;
}

void LiquidEdgePreview::showEvent(QShowEvent *event)
{
  QWidget::showEvent(event);
  m_clock.start();
  m_timer.start(16);
}

void LiquidEdgePreview::hideEvent(QHideEvent *event)
{
  QWidget::hideEvent(event);
  m_timer.stop();
}

void LiquidEdgePreview::advance()
{
  const double dt = std::clamp(m_clock.restart() / 1000.0, 0.0, 0.05);
  m_time += dt;
  const double seam = width() / 2.0;
  const double y = height() * 0.5;

  // one loop: glide to the edge, push through, travel on, rest
  const double t = std::fmod(m_time, kLoopSeconds);
  if (t < dt) {
    m_crossed = false;
    m_push = 0;
  }

  if (!m_crossed) {
    const double approach = std::min(1.0, t / 1.0);
    m_cursor = QPointF(seam - 110 + 110 * approach * approach * (3 - 2 * approach), y);
    if (approach >= 1.0) {
      m_push += dt * (m_params.resistance ? 55.0 : 1000.0);
      m_outgoing.press(y, m_push);
      if (m_push >= m_params.breakPush() || !m_params.resistance) {
        m_outgoing.breakThrough();
        m_incoming.arrive(y);
        m_crossed = true;
        m_push = 0;
      }
    }
  } else {
    // ease out on the other screen
    m_cursor.setX(std::min(m_cursor.x() + dt * 70.0, seam + 150));
    m_cursor.setY(y + 6 * std::sin(m_time * 2.0));
  }

  if (m_crossed)
    m_incoming.cursor(m_cursor.x() - seam, m_cursor.y());

  m_outgoing.step(dt, m_params);
  m_incoming.step(dt, m_params);
  update();
}

void LiquidEdgePreview::paintEvent(QPaintEvent *)
{
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);

  const double seam = width() / 2.0;
  const QRectF left(0, 0, seam - 1, height());
  const QRectF right(seam + 1, 0, width() - seam - 1, height());

  QPainterPath clip;
  clip.addRoundedRect(rect(), 14, 14);
  p.setClipPath(clip);
  drawScreen(p, left, true);
  drawScreen(p, right, false);
  p.fillRect(QRectF(seam - 1, 0, 2, height()), QColor(8, 8, 10));

  const double dpr = devicePixelRatioF();
  const Rect leftScreen{0, 0, seam, double(height())};
  const Rect rightScreen{seam, 0, width() - seam, double(height())};
  Frame frame;
  if (m_outgoing.isActive()) {
    const Rect w = effectBounds(Side::Right, leftScreen, m_outgoing, m_params);
    edge::render(frame, Side::Right, leftScreen, w, dpr, m_outgoing, m_params);
    p.drawImage(QPointF(w.x, w.y), toImage(frame, dpr));
  }
  if (m_incoming.isActive()) {
    const Rect w = effectBounds(Side::Left, rightScreen, m_incoming, m_params);
    edge::render(frame, Side::Left, rightScreen, w, dpr, m_incoming, m_params);
    p.drawImage(QPointF(w.x, w.y), toImage(frame, dpr));
  }

  // while pushing, the cursor sinks a little into the surface
  QPointF cursor = m_cursor;
  if (!m_crossed)
    cursor.setX(std::min(cursor.x(), seam - 2 - m_outgoing.dent() * 0.1));
  drawCursor(p, cursor);
}

// --- settings page ---------------------------------------------------------

LiquidEdgeSettings::LiquidEdgeSettings(QWidget *parent) : QWidget(parent)
{
  auto *layout = new QVBoxLayout(this);

  m_preview = new LiquidEdgePreview(this);
  layout->addWidget(m_preview);

  auto *intro = new QLabel(
      tr("The screen edge behaves like a water surface: push the cursor against it to break through, "
         "and the glass stretches out with it on the other computer."),
      this
  );
  intro->setWordWrap(true);
  layout->addWidget(intro);

  m_enabled = new QCheckBox(tr("Show the liquid glass effect"), this);
  m_resistance = new QCheckBox(tr("Resist at the edge (push to switch computers)"), this);
  layout->addWidget(m_enabled);
  layout->addWidget(m_resistance);

  auto *grid = new QGridLayout();
  m_tension = addSlider(grid, 0, tr("Surface tension"), 30, 300, &m_tensionValue);
  m_viscosity = addSlider(grid, 1, tr("Viscosity"), 5, 90, &m_viscosityValue);
  m_refraction = addSlider(grid, 2, tr("Light refraction"), 0, 250, &m_refractionValue);
  m_size = addSlider(grid, 3, tr("Droplet size"), 50, 200, &m_sizeValue);
  layout->addLayout(grid);
  layout->addStretch();

  for (auto *box : {m_enabled, m_resistance})
    connect(box, &QCheckBox::toggled, this, [this] {
      updateLabels();
      Q_EMIT changed();
    });

  load();
}

QSlider *
LiquidEdgeSettings::addSlider(QGridLayout *grid, int row, const QString &text, int min, int max, QLabel **value)
{
  auto *label = new QLabel(text, this);
  auto *slider = new QSlider(Qt::Horizontal, this);
  slider->setRange(min, max);
  slider->setMinimumHeight(28);
  *value = new QLabel(this);
  (*value)->setMinimumWidth(36);
  (*value)->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  label->setBuddy(slider);
  grid->addWidget(label, row, 0);
  grid->addWidget(slider, row, 1);
  grid->addWidget(*value, row, 2);
  connect(slider, &QSlider::valueChanged, this, [this] {
    updateLabels();
    Q_EMIT changed();
  });
  return slider;
}

Params LiquidEdgeSettings::current() const
{
  Params p;
  p.enabled = m_enabled->isChecked();
  p.resistance = m_resistance->isChecked();
  p.tension = m_tension->value() / kSliderScale;
  p.viscosity = m_viscosity->value() / kSliderScale;
  p.refraction = m_refraction->value() / kSliderScale;
  p.size = m_size->value() / kSliderScale;
  return p;
}

void LiquidEdgeSettings::updateLabels()
{
  const auto p = current();
  m_tensionValue->setText(QString::number(p.tension, 'f', 2));
  m_viscosityValue->setText(QString::number(p.viscosity, 'f', 2));
  m_refractionValue->setText(QString::number(p.refraction, 'f', 2));
  m_sizeValue->setText(QString::number(p.size, 'f', 2));
  for (auto *w :
       {static_cast<QWidget *>(m_tension), static_cast<QWidget *>(m_viscosity), static_cast<QWidget *>(m_refraction),
        static_cast<QWidget *>(m_size)})
    w->setEnabled(p.enabled || p.resistance);
  m_preview->setParams(p);
}

void LiquidEdgeSettings::load()
{
  const QSignalBlocker b1(m_enabled), b2(m_resistance), b3(m_tension), b4(m_viscosity), b5(m_refraction), b6(m_size);
  const auto p = Params::fromSettings();
  m_enabled->setChecked(p.enabled);
  m_resistance->setChecked(p.resistance);
  m_tension->setValue(static_cast<int>(std::lround(p.tension * kSliderScale)));
  m_viscosity->setValue(static_cast<int>(std::lround(p.viscosity * kSliderScale)));
  m_refraction->setValue(static_cast<int>(std::lround(p.refraction * kSliderScale)));
  m_size->setValue(static_cast<int>(std::lround(p.size * kSliderScale)));
  updateLabels();
}

void LiquidEdgeSettings::save() const
{
  const auto p = current();
  Settings::setValue(Settings::Core::EdgeEffectEnabled, p.enabled);
  Settings::setValue(Settings::Core::EdgeResistance, p.resistance);
  Settings::setValue(Settings::Core::EdgeTension, p.tension);
  Settings::setValue(Settings::Core::EdgeViscosity, p.viscosity);
  Settings::setValue(Settings::Core::EdgeRefraction, p.refraction);
  Settings::setValue(Settings::Core::EdgeSize, p.size);
}

void LiquidEdgeSettings::resetToDefault()
{
  const Params d;
  m_enabled->setChecked(d.enabled);
  m_resistance->setChecked(d.resistance);
  m_tension->setValue(static_cast<int>(std::lround(d.tension * kSliderScale)));
  m_viscosity->setValue(static_cast<int>(std::lround(d.viscosity * kSliderScale)));
  m_refraction->setValue(static_cast<int>(std::lround(d.refraction * kSliderScale)));
  m_size->setValue(static_cast<int>(std::lround(d.size * kSliderScale)));
}

bool LiquidEdgeSettings::isModified() const
{
  const auto saved = Params::fromSettings();
  const auto now = current();
  auto differs = [](double a, double b) { return std::abs(a - b) > 0.004; };
  return saved.enabled != now.enabled || saved.resistance != now.resistance || differs(saved.tension, now.tension) ||
         differs(saved.viscosity, now.viscosity) || differs(saved.refraction, now.refraction) ||
         differs(saved.size, now.size);
}

} // namespace deskflow::gui

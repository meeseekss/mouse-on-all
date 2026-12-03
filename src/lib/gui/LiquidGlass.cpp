/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "LiquidGlass.h"

#include "StyleUtils.h"

#include <QEvent>
#include <QPointer>
#include <QWidget>

#if defined(Q_OS_WIN)
#include <dwmapi.h>
#include <windows.h>
#endif

namespace deskflow::gui {

namespace {

constexpr bool kHasNativeBackdrop =
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    true;
#else
    false;
#endif

// installs the native backdrop once the window has a native handle
class GlassInstaller : public QObject
{
public:
  explicit GlassInstaller(QWidget *window) : QObject(window), m_window(window), m_dark(isDarkMode())
  {
  }

protected:
  bool eventFilter(QObject *watched, QEvent *event) override
  {
    if (watched == m_window && event->type() == QEvent::Show && !m_installed && m_window) {
      m_installed = true;
      if (!installNativeGlassBackdrop(m_window, isDarkMode())) {
        // no native glass: fall back to an opaque frosted look
        m_window->setAttribute(Qt::WA_TranslucentBackground, false);
        m_window->setStyleSheet(liquidGlassStyleSheet(isDarkMode(), false));
      }
    }
    // follow light/dark switches of the system; setStyleSheet() itself also
    // sends palette changes, so only react when the mode really flipped
    if (watched == m_window && event->type() == QEvent::ApplicationPaletteChange && m_window) {
      if (const bool dark = isDarkMode(); dark != m_dark) {
        m_dark = dark;
        m_window->setStyleSheet(liquidGlassStyleSheet(dark, m_window->testAttribute(Qt::WA_TranslucentBackground)));
      }
    }
    return QObject::eventFilter(watched, event);
  }

private:
  QPointer<QWidget> m_window;
  bool m_installed = false;
  bool m_dark = false;
};

} // namespace

QString liquidGlassStyleSheet(bool dark, bool translucentWindow)
{
  // fill: panels; edge: hairline highlight; hi: hover; accent: system blue
  const QString fill = dark ? QStringLiteral("rgba(255,255,255,0.07)") : QStringLiteral("rgba(255,255,255,0.38)");
  const QString fillStrong = dark ? QStringLiteral("rgba(255,255,255,0.13)") : QStringLiteral("rgba(255,255,255,0.62)");
  const QString hover = dark ? QStringLiteral("rgba(255,255,255,0.20)") : QStringLiteral("rgba(255,255,255,0.80)");
  const QString edge = dark ? QStringLiteral("rgba(255,255,255,0.16)") : QStringLiteral("rgba(255,255,255,0.85)");
  const QString shade = dark ? QStringLiteral("rgba(0,0,0,0.35)") : QStringLiteral("rgba(0,0,0,0.10)");
  const QString accent = QStringLiteral("rgba(10,132,255,0.92)");
  const QString window =
      translucentWindow ? QStringLiteral("transparent")
                        : (dark ? QStringLiteral("qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #23262d,stop:1 #15171b)")
                                : QStringLiteral("qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #eef3fa,stop:1 #dfe7f2)"));

  return QStringLiteral(R"(
QMainWindow, QDialog { background: %1; }
QMenuBar, QStatusBar, QToolBar, QDockWidget, QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }
QTabWidget::pane { border: 1px solid %5; border-radius: 16px; background: %2; top: -1px; padding: 6px; }
QTabBar::tab { padding: 6px 16px; margin: 3px 2px; border-radius: 13px; background: transparent; }
QTabBar::tab:hover { background: %2; }
QTabBar::tab:selected { background: %3; border: 1px solid %5; }
QGroupBox { border: 1px solid %5; border-radius: 16px; background: %2; margin-top: 1.5em; padding: 10px 8px 8px 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 14px; padding: 0 4px; }
QPushButton, QToolButton { border-radius: 14px; padding: 6px 16px; background: %3; border: 1px solid %5; border-bottom-color: %6; }
QPushButton:hover, QToolButton:hover { background: %4; }
QPushButton:pressed, QToolButton:pressed { background: %2; }
QPushButton:default { background: %7; color: white; border-color: rgba(255,255,255,0.45); }
QPushButton:disabled { color: palette(mid); }
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox { border-radius: 10px; padding: 4px 10px; background: %3; border: 1px solid %5; border-bottom-color: %6; }
QLineEdit:focus, QSpinBox:focus, QComboBox:focus { border: 1px solid %7; }
QComboBox::drop-down { border: none; width: 22px; }
QTextEdit, QPlainTextEdit, QListView, QTreeView, QTableView { background: %2; border-radius: 12px; border: 1px solid %5; }
QSlider::groove:horizontal { height: 6px; border-radius: 3px; background: %6; }
QSlider::sub-page:horizontal { background: %7; border-radius: 3px; }
QSlider::handle:horizontal { width: 24px; height: 24px; margin: -9px 0; border-radius: 12px; background: qradialgradient(cx:0.4,cy:0.35,radius:0.8,stop:0 white,stop:1 #e9eef5); border: 1px solid %6; }
QCheckBox::indicator, QRadioButton::indicator { width: 18px; height: 18px; }
QToolTip { border-radius: 8px; padding: 4px 8px; background: %3; border: 1px solid %5; }
)")
      .arg(window, fill, fillStrong, hover, edge, shade, accent);
}

void applyLiquidGlass(QWidget *window)
{
  if (window == nullptr)
    return;
  if (kHasNativeBackdrop)
    window->setAttribute(Qt::WA_TranslucentBackground, true);
  window->setStyleSheet(liquidGlassStyleSheet(isDarkMode(), kHasNativeBackdrop));
  window->installEventFilter(new GlassInstaller(window));
}

#if defined(Q_OS_WIN)
bool installNativeGlassBackdrop(QWidget *window, bool dark)
{
  // DWMWA_USE_IMMERSIVE_DARK_MODE = 20, DWMWA_SYSTEMBACKDROP_TYPE = 38 (Windows 11 22H2+)
  constexpr DWORD kDarkMode = 20;
  constexpr DWORD kBackdropType = 38;
  constexpr int kAcrylic = 3; // DWMSBT_TRANSIENTWINDOW
  const auto hwnd = reinterpret_cast<HWND>(window->winId());
  const BOOL useDark = dark ? TRUE : FALSE;
  DwmSetWindowAttribute(hwnd, kDarkMode, &useDark, sizeof(useDark));
  const MARGINS margins = {-1, -1, -1, -1};
  DwmExtendFrameIntoClientArea(hwnd, &margins);
  const int backdrop = kAcrylic;
  return SUCCEEDED(DwmSetWindowAttribute(hwnd, kBackdropType, &backdrop, sizeof(backdrop)));
}
#elif !defined(Q_OS_MACOS)
bool installNativeGlassBackdrop(QWidget *, bool)
{
  return false;
}
#endif

} // namespace deskflow::gui

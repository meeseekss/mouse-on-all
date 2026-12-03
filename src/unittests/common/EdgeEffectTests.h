/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <QTest>

class EdgeEffectTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void edgeSpaceRoundTrip();
  void nearestSide();
  void restIsInvisible();
  void pressDentsAndSettles();
  void tongueFollowsThenSnaps();
  void renderOnlyNearEffect();
  void resistanceNeedsPush();
  void controllerShowsAndHides();
};

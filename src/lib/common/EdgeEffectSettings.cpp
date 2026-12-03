/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "common/EdgeEffect.h"

#include "common/Settings.h"

#include <algorithm>

namespace deskflow::edge {

Params Params::fromSettings()
{
  Params p;
  p.enabled = Settings::value(Settings::Core::EdgeEffectEnabled).toBool();
  p.resistance = Settings::value(Settings::Core::EdgeResistance).toBool();
  p.tension = std::clamp(Settings::value(Settings::Core::EdgeTension).toDouble(), 0.3, 3.0);
  p.viscosity = std::clamp(Settings::value(Settings::Core::EdgeViscosity).toDouble(), 0.05, 0.9);
  p.refraction = std::clamp(Settings::value(Settings::Core::EdgeRefraction).toDouble(), 0.0, 2.5);
  p.size = std::clamp(Settings::value(Settings::Core::EdgeSize).toDouble(), 0.5, 2.0);
  return p;
}

} // namespace deskflow::edge

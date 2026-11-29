/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <QTest>

class DisplayLayoutTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void monitorsFromText_keepsPrimary();
  void position_roundTrips();
  void snap_pullsEdgeAgainstNeighbour();
  void snap_leavesFarPositionAlone();
  void resolve_pushesOutOfOverlap();
  void resolve_clearsSeveralComputers();
  void grid_placesComputersSideBySide();
  void monitorOffset_movesOneDisplay();
  void monitorOffset_resetKeepsComputerInPlace();
  void snapMonitor_pullsAgainstOwnSibling();
  void resolveMonitor_pushesOutOfSibling();
  void grid_usesMovedLayout();
};

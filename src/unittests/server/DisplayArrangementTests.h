/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <QTest>

class DisplayArrangementTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  // monitor types
  void normalize_dropsEmptyAndMirrored();
  void normalize_picksOnePrimary();
  void encode_roundTripsNegativeCoordinates();
  void decode_rejectsMalformed();
  void string_roundTripsAndSkipsGarbage();
  void clamp_movesGapPointToNearestMonitor();

  // arrangement
  void outerEdge_seamIsNotOuter();
  void outerEdge_exposedSideOfShorterMonitor();
  void neighbor_rightOfSecondMonitorKeepsRow();
  void neighbor_noneWhereNothingIsLevel();
  void neighbor_belowFirstMonitor();
  void neighbor_ownMonitorBlocksUnlessIncluded();
  void neighbor_entryInsetAndClamp();
  void neighbor_toleratesSmallOverlap();
  void neighbor_leftIntoNegativeCoordinates();
  void neighbor_ignoresComputersNotInCandidates();
  void neighbor_picksNearestOfSeveral();

  // displays moved apart from their OS layout
  void offsets_roundTripSortedAndSkipGarbage();
  void offsets_setKeepsOrderAndForgetsZero();
  void moved_onlyWhenMonitorsMoveApart();
  void move_followsCanvasInsteadOfOs();
  void move_unmovedMatchesOs();
  void neighbor_crossesGapToOwnMovedMonitor();
  void neighbor_entersMovedMonitorInOsCoordinates();
};

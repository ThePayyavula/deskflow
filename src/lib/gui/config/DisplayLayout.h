/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "common/MonitorTypes.h"

#include <QList>
#include <QPoint>
#include <QRect>
#include <QString>

#include <optional>

namespace deskflow::gui {

/**
 * @brief One computer on the display arrangement canvas.
 *
 * The monitors are in the computer's own coordinates, as its OS reports them.
 * The position is where that coordinate origin sits on the canvas, matching
 * the offset the server uses to route the cursor. Each monitor can also be
 * moved on its own, away from where the OS places it relative to the others.
 */
struct ArrangedComputer
{
  QString name;
  bool isServer = false;
  // false until the computer has connected once and reported its displays
  bool hasMonitorInfo = false;
  QList<QRect> monitors;
  int primaryIndex = 0;
  QPoint position;
  // how far monitors are moved from their OS layout, kept for monitors that are unplugged too
  deskflow::MonitorOffsets monitorOffsets;

  //! How far a monitor is moved from where its OS places it
  [[nodiscard]] QPoint monitorOffset(int index) const;
  void setMonitorOffset(int index, QPoint offset);
  //! Does any monitor sit differently from the OS layout?
  [[nodiscard]] bool hasMovedMonitors() const;
  //! Put every monitor back where the OS places it
  void resetMonitorOffsets();

  //! Monitors in the computer's own coordinates, each moved by its offset
  [[nodiscard]] QList<QRect> layoutMonitors() const;
  //! Monitors moved onto the canvas
  [[nodiscard]] QList<QRect> canvasMonitors() const;
  [[nodiscard]] QList<QRect> canvasMonitors(QPoint at) const;
  //! Bounding box of the monitors as laid out, in the computer's own coordinates
  [[nodiscard]] QRect localBounds() const;
};

//! A stand-in display for computers that have never reported theirs
QRect placeholderMonitor();

//! Parses the "x,y,w,h,p;..." text the core reports; primaryIndex receives the primary
QList<QRect> monitorsFromText(const QString &text, int *primaryIndex = nullptr);

//! Formats a canvas position for settings
QString positionToText(QPoint position);
//! Parses a canvas position from settings
std::optional<QPoint> positionFromText(const QString &text);

/**
 * @brief Pull a dragged computer onto nearby edges of the others.
 *
 * Within \p threshold canvas pixels, the computer's monitor edges are pulled
 * against or into line with the other computers' monitor edges, separately
 * along each axis, so displays can be made to touch without pixel hunting.
 */
QPoint snapPosition(const QList<ArrangedComputer> &computers, int index, QPoint proposed, int threshold);

/**
 * @brief Push a computer out of any overlap with the others.
 *
 * Tries the smallest single-axis moves that put each overlapping pair edge to
 * edge and keeps the shortest one that clears every overlap, so a dropped
 * computer ends up touching what it was dropped on.
 */
QPoint resolveOverlap(const QList<ArrangedComputer> &computers, int index, QPoint proposed);

/**
 * @brief Pull a dragged monitor onto nearby edges of every other monitor.
 *
 * Like snapPosition(), for one monitor moved on its own: it snaps to the other
 * computers' monitors and to the rest of its own computer's.
 * \p proposed is the monitor's offset from its OS position; the snapped offset is returned.
 */
QPoint
snapMonitorOffset(const QList<ArrangedComputer> &computers, int index, int monitor, QPoint proposed, int threshold);

/**
 * @brief Push a monitor out of any overlap with every other monitor.
 *
 * Like resolveOverlap(), for one monitor moved on its own. \p proposed is the
 * monitor's offset from its OS position; the resolved offset is returned.
 */
QPoint resolveMonitorOverlap(const QList<ArrangedComputer> &computers, int index, int monitor, QPoint proposed);

/**
 * @brief Positions that recreate the computers grid on the canvas.
 *
 * \p cells holds each computer's grid column and row. Columns are as wide as
 * their widest computer and rows as tall as their tallest; each computer is
 * centred in its cell, and the server's cell starts at the canvas origin.
 */
QList<QPoint> positionsFromGrid(const QList<ArrangedComputer> &computers, const QList<QPoint> &cells);

} // namespace deskflow::gui

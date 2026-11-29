/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DisplayLayout.h"

#include "common/MonitorTypes.h"

#include <QMap>
#include <QStringList>

#include <algorithm>
#include <cstdlib>
#include <limits>

namespace deskflow::gui {

namespace {

// QRect::right() is inclusive; the arrangement works with exclusive edges like the server does
int rightEdge(const QRect &r)
{
  return r.x() + r.width();
}
int bottomEdge(const QRect &r)
{
  return r.y() + r.height();
}

bool overlaps(const QRect &a, const QRect &b)
{
  return a.x() < rightEdge(b) && b.x() < rightEdge(a) && a.y() < bottomEdge(b) && b.y() < bottomEdge(a);
}

bool anyOverlap(const QList<QRect> &moving, const QList<QRect> &others, QPoint by)
{
  for (const auto &other : others) {
    for (const auto &m : moving) {
      if (overlaps(m.translated(by), other)) {
        return true;
      }
    }
  }
  return false;
}

// do two spans [a0, a1) and [b0, b1) overlap or come within slack of each other?
bool spansNear(int a0, int a1, int b0, int b1, int slack)
{
  return a0 < b1 + slack && b0 < a1 + slack;
}

// the move, within threshold, that pulls the moving rects against or into line with the others
QPoint snapDelta(const QList<QRect> &moving, const QList<QRect> &others, int threshold)
{
  int bestDx = threshold + 1;
  int bestDy = threshold + 1;

  auto consider = [](int delta, int &best) {
    if (std::abs(delta) < std::abs(best)) {
      best = delta;
    }
  };

  for (const auto &o : others) {
    for (const auto &m : moving) {
      if (spansNear(m.y(), bottomEdge(m), o.y(), bottomEdge(o), threshold)) {
        consider(rightEdge(o) - m.x(), bestDx);        // our left against their right
        consider(o.x() - rightEdge(m), bestDx);        // our right against their left
        consider(o.x() - m.x(), bestDx);               // left edges in line
        consider(rightEdge(o) - rightEdge(m), bestDx); // right edges in line
      }
      if (spansNear(m.x(), rightEdge(m), o.x(), rightEdge(o), threshold)) {
        consider(bottomEdge(o) - m.y(), bestDy);         // our top against their bottom
        consider(o.y() - bottomEdge(m), bestDy);         // our bottom against their top
        consider(o.y() - m.y(), bestDy);                 // tops in line
        consider(bottomEdge(o) - bottomEdge(m), bestDy); // bottoms in line
      }
    }
  }

  return {std::abs(bestDx) <= threshold ? bestDx : 0, std::abs(bestDy) <= threshold ? bestDy : 0};
}

/*
 * The move that clears the moving rects of every overlap with the others. Tries
 * the smallest single-axis moves that put each overlapping pair edge to edge and
 * keeps the shortest one that clears everything.
 */
QPoint clearOverlapDelta(const QList<QRect> &moving, const QList<QRect> &others)
{
  if (!anyOverlap(moving, others, {})) {
    return {};
  }

  // a single push can land on yet another rect, so take a few rounds
  QPoint current;
  for (int round = 0; round < 8; ++round) {
    QList<QPoint> moves;
    for (const auto &o : others) {
      for (const auto &r : moving) {
        const auto m = r.translated(current);
        if (overlaps(m, o)) {
          moves.append({rightEdge(o) - m.x(), 0});
          moves.append({o.x() - rightEdge(m), 0});
          moves.append({0, bottomEdge(o) - m.y()});
          moves.append({0, o.y() - bottomEdge(m)});
        }
      }
    }
    std::ranges::sort(moves, [](QPoint a, QPoint b) { return a.manhattanLength() < b.manhattanLength(); });

    for (const auto &move : moves) {
      if (!anyOverlap(moving, others, current + move)) {
        return current + move;
      }
    }
    if (moves.isEmpty()) {
      return current;
    }
    // nothing clears everything at once: take the smallest step and look again
    current += moves.first();
  }
  return current;
}

// every canvas monitor except those of computer \p skipComputer, or only its monitor \p skipMonitor when given
QList<QRect> otherMonitors(const QList<ArrangedComputer> &computers, int skipComputer, int skipMonitor = -1)
{
  QList<QRect> result;
  for (int i = 0; i < computers.size(); ++i) {
    const auto monitors = computers[i].canvasMonitors();
    for (int m = 0; m < monitors.size(); ++m) {
      if (i == skipComputer && (skipMonitor < 0 || m == skipMonitor)) {
        continue;
      }
      result.append(monitors[m]);
    }
  }
  return result;
}

deskflow::Monitor toMonitor(const QRect &r)
{
  return {r.x(), r.y(), r.width(), r.height(), false};
}

} // namespace

QPoint ArrangedComputer::monitorOffset(int index) const
{
  if (index < 0 || index >= monitors.size()) {
    return {};
  }
  const auto [dx, dy] = deskflow::offsetFor(monitorOffsets, toMonitor(monitors[index]));
  return {dx, dy};
}

void ArrangedComputer::setMonitorOffset(int index, QPoint offset)
{
  if (index >= 0 && index < monitors.size()) {
    deskflow::setOffset(monitorOffsets, toMonitor(monitors[index]), offset.x(), offset.y());
  }
}

bool ArrangedComputer::hasMovedMonitors() const
{
  for (int i = 1; i < monitors.size(); ++i) {
    if (monitorOffset(i) != monitorOffset(0)) {
      return true;
    }
  }
  return false;
}

void ArrangedComputer::resetMonitorOffsets()
{
  // keep the computer where it is on the canvas: fold a shared offset into its position
  if (!monitors.isEmpty()) {
    position += monitorOffset(0);
  }
  monitorOffsets.clear();
}

QList<QRect> ArrangedComputer::layoutMonitors() const
{
  QList<QRect> result;
  result.reserve(monitors.size());
  for (int i = 0; i < monitors.size(); ++i) {
    result.append(monitors[i].translated(monitorOffset(i)));
  }
  return result;
}

QList<QRect> ArrangedComputer::canvasMonitors() const
{
  return canvasMonitors(position);
}

QList<QRect> ArrangedComputer::canvasMonitors(QPoint at) const
{
  auto result = layoutMonitors();
  for (auto &m : result) {
    m.translate(at);
  }
  return result;
}

QRect ArrangedComputer::localBounds() const
{
  QRect bounds;
  for (const auto &m : layoutMonitors()) {
    bounds = bounds.united(m);
  }
  return bounds;
}

QRect placeholderMonitor()
{
  return {0, 0, 1920, 1080};
}

QList<QRect> monitorsFromText(const QString &text, int *primaryIndex)
{
  const auto monitors = deskflow::monitorsFromString(text.toStdString());
  QList<QRect> result;
  int primary = 0;
  for (const auto &m : monitors) {
    if (m.primary) {
      primary = static_cast<int>(result.size());
    }
    result.append(QRect(m.x, m.y, m.w, m.h));
  }
  if (primaryIndex != nullptr) {
    *primaryIndex = primary;
  }
  return result;
}

QString positionToText(QPoint position)
{
  return QStringLiteral("%1,%2").arg(position.x()).arg(position.y());
}

std::optional<QPoint> positionFromText(const QString &text)
{
  const auto parts = text.split(',');
  if (parts.size() != 2) {
    return std::nullopt;
  }
  bool okX = false;
  bool okY = false;
  const int x = parts[0].trimmed().toInt(&okX);
  const int y = parts[1].trimmed().toInt(&okY);
  if (!okX || !okY) {
    return std::nullopt;
  }
  return QPoint(x, y);
}

QPoint snapPosition(const QList<ArrangedComputer> &computers, int index, QPoint proposed, int threshold)
{
  return proposed + snapDelta(computers[index].canvasMonitors(proposed), otherMonitors(computers, index), threshold);
}

QPoint resolveOverlap(const QList<ArrangedComputer> &computers, int index, QPoint proposed)
{
  return proposed + clearOverlapDelta(computers[index].canvasMonitors(proposed), otherMonitors(computers, index));
}

QPoint
snapMonitorOffset(const QList<ArrangedComputer> &computers, int index, int monitor, QPoint proposed, int threshold)
{
  const auto &computer = computers[index];
  const QRect moving = computer.monitors[monitor].translated(computer.position + proposed);
  return proposed + snapDelta({moving}, otherMonitors(computers, index, monitor), threshold);
}

QPoint resolveMonitorOverlap(const QList<ArrangedComputer> &computers, int index, int monitor, QPoint proposed)
{
  const auto &computer = computers[index];
  const QRect moving = computer.monitors[monitor].translated(computer.position + proposed);
  return proposed + clearOverlapDelta({moving}, otherMonitors(computers, index, monitor));
}

QList<QPoint> positionsFromGrid(const QList<ArrangedComputer> &computers, const QList<QPoint> &cells)
{
  QMap<int, int> columnWidths;
  QMap<int, int> rowHeights;
  for (int i = 0; i < computers.size(); ++i) {
    const auto bounds = computers[i].localBounds();
    columnWidths[cells[i].x()] = std::max(columnWidths.value(cells[i].x()), bounds.width());
    rowHeights[cells[i].y()] = std::max(rowHeights.value(cells[i].y()), bounds.height());
  }

  // the server's cell sits at the origin so its own coordinates line up with the canvas
  QPoint origin(0, 0);
  for (int i = 0; i < computers.size(); ++i) {
    if (computers[i].isServer) {
      origin = cells[i];
    }
  }

  auto start = [](const QMap<int, int> &sizes, int from, int to) {
    int total = 0;
    if (to >= from) {
      for (auto it = sizes.cbegin(); it != sizes.cend(); ++it) {
        if (it.key() >= from && it.key() < to) {
          total += it.value();
        }
      }
    } else {
      for (auto it = sizes.cbegin(); it != sizes.cend(); ++it) {
        if (it.key() >= to && it.key() < from) {
          total -= it.value();
        }
      }
    }
    return total;
  };

  QList<QPoint> positions;
  for (int i = 0; i < computers.size(); ++i) {
    const auto bounds = computers[i].localBounds();
    const int column = cells[i].x();
    const int row = cells[i].y();
    const int cellX = start(columnWidths, origin.x(), column);
    const int cellY = start(rowHeights, origin.y(), row);
    const int x = cellX + (columnWidths.value(column) - bounds.width()) / 2;
    const int y = cellY + (rowHeights.value(row) - bounds.height()) / 2;
    positions.append(QPoint(x, y) - bounds.topLeft());
  }
  return positions;
}

} // namespace deskflow::gui

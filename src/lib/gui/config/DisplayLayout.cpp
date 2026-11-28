/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DisplayLayout.h"

#include "deskflow/MonitorTypes.h"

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

bool anyOverlap(const QList<ArrangedComputer> &computers, int index, QPoint at)
{
  const auto mine = computers[index].canvasMonitors(at);
  for (int i = 0; i < computers.size(); ++i) {
    if (i == index) {
      continue;
    }
    for (const auto &other : computers[i].canvasMonitors()) {
      for (const auto &m : mine) {
        if (overlaps(m, other)) {
          return true;
        }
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

} // namespace

QList<QRect> ArrangedComputer::canvasMonitors() const
{
  return canvasMonitors(position);
}

QList<QRect> ArrangedComputer::canvasMonitors(QPoint at) const
{
  QList<QRect> result;
  result.reserve(monitors.size());
  for (const auto &m : monitors) {
    result.append(m.translated(at));
  }
  return result;
}

QRect ArrangedComputer::localBounds() const
{
  QRect bounds;
  for (const auto &m : monitors) {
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
  const auto mine = computers[index].canvasMonitors(proposed);
  int bestDx = threshold + 1;
  int bestDy = threshold + 1;

  auto consider = [](int delta, int &best) {
    if (std::abs(delta) < std::abs(best)) {
      best = delta;
    }
  };

  for (int i = 0; i < computers.size(); ++i) {
    if (i == index) {
      continue;
    }
    for (const auto &o : computers[i].canvasMonitors()) {
      for (const auto &m : mine) {
        if (spansNear(m.y(), bottomEdge(m), o.y(), bottomEdge(o), threshold)) {
          consider(rightEdge(o) - m.x(), bestDx);         // our left against their right
          consider(o.x() - rightEdge(m), bestDx);         // our right against their left
          consider(o.x() - m.x(), bestDx);                // left edges in line
          consider(rightEdge(o) - rightEdge(m), bestDx);  // right edges in line
        }
        if (spansNear(m.x(), rightEdge(m), o.x(), rightEdge(o), threshold)) {
          consider(bottomEdge(o) - m.y(), bestDy);        // our top against their bottom
          consider(o.y() - bottomEdge(m), bestDy);        // our bottom against their top
          consider(o.y() - m.y(), bestDy);                // tops in line
          consider(bottomEdge(o) - bottomEdge(m), bestDy); // bottoms in line
        }
      }
    }
  }

  QPoint snapped = proposed;
  if (std::abs(bestDx) <= threshold) {
    snapped.rx() += bestDx;
  }
  if (std::abs(bestDy) <= threshold) {
    snapped.ry() += bestDy;
  }
  return snapped;
}

QPoint resolveOverlap(const QList<ArrangedComputer> &computers, int index, QPoint proposed)
{
  if (!anyOverlap(computers, index, proposed)) {
    return proposed;
  }

  // a single push can land on yet another computer, so take a few rounds
  QPoint current = proposed;
  for (int round = 0; round < 8; ++round) {
    QList<QPoint> moves;
    const auto mine = computers[index].canvasMonitors(current);
    for (int i = 0; i < computers.size(); ++i) {
      if (i == index) {
        continue;
      }
      for (const auto &o : computers[i].canvasMonitors()) {
        for (const auto &m : mine) {
          if (overlaps(m, o)) {
            moves.append({rightEdge(o) - m.x(), 0});
            moves.append({o.x() - rightEdge(m), 0});
            moves.append({0, bottomEdge(o) - m.y()});
            moves.append({0, o.y() - bottomEdge(m)});
          }
        }
      }
    }
    std::ranges::sort(moves, [](QPoint a, QPoint b) { return a.manhattanLength() < b.manhattanLength(); });

    for (const auto &move : moves) {
      if (!anyOverlap(computers, index, current + move)) {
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

/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "server/DisplayArrangement.h"

#include <algorithm>
#include <limits>

namespace deskflow::server {

namespace {

bool isHorizontal(Direction dir)
{
  return dir == Direction::Left || dir == Direction::Right;
}

deskflow::Monitor translated(const deskflow::Monitor &m, int32_t dx, int32_t dy)
{
  return {m.x + dx, m.y + dy, m.w, m.h, m.primary};
}

/**
 * Signed distance from the source monitor's edge to the start of \p m going in
 * \p dir, or nullopt when \p m is not beyond the edge. A small overlap (less
 * than half the narrower monitor) still counts as beyond, so arrangements that
 * were snapped a few pixels too far still connect.
 */
std::optional<int64_t> distanceBeyond(const deskflow::Monitor &source, const deskflow::Monitor &m, Direction dir)
{
  using enum Direction;
  const bool horizontal = isHorizontal(dir);
  const int32_t tolerance = horizontal ? std::min(source.w, m.w) / 2 : std::min(source.h, m.h) / 2;
  int64_t distance = 0;
  switch (dir) {
  case Left:
    distance = static_cast<int64_t>(source.x) - m.right();
    break;
  case Right:
    distance = static_cast<int64_t>(m.x) - source.right();
    break;
  case Top:
    distance = static_cast<int64_t>(source.y) - m.bottom();
    break;
  case Bottom:
    distance = static_cast<int64_t>(m.y) - source.bottom();
    break;
  case NoDirection:
    return std::nullopt;
  }
  if (distance < -tolerance) {
    return std::nullopt;
  }
  return std::max<int64_t>(distance, 0);
}

} // namespace

void DisplayArrangement::clear()
{
  m_computers.clear();
}

void DisplayArrangement::setComputer(
    const std::string &name, int32_t offsetX, int32_t offsetY, deskflow::MonitorList monitors,
    const deskflow::MonitorOffsets &monitorOffsets
)
{
  Placement placement;
  placement.canvas.reserve(monitors.size());
  for (const auto &m : monitors) {
    const auto [dx, dy] = deskflow::offsetFor(monitorOffsets, m);
    placement.canvas.push_back(translated(m, offsetX + dx, offsetY + dy));
  }
  placement.monitors = std::move(monitors);
  m_computers[name] = std::move(placement);
}

bool DisplayArrangement::contains(const std::string &name) const
{
  return m_computers.contains(name);
}

bool DisplayArrangement::hasMovedMonitors(const std::string &name) const
{
  const auto it = m_computers.find(name);
  if (it == m_computers.end()) {
    return false;
  }
  const auto &p = it->second;
  for (std::size_t i = 1; i < p.monitors.size(); ++i) {
    const auto index = static_cast<int>(i);
    if (p.dx(index) != p.dx(0) || p.dy(index) != p.dy(0)) {
      return true;
    }
  }
  return false;
}

bool DisplayArrangement::isOuterEdge(
    const deskflow::MonitorList &monitors, int index, Direction dir, int32_t x, int32_t y
)
{
  if (index < 0 || index >= static_cast<int>(monitors.size())) {
    return false;
  }
  const auto &m = monitors[index];
  const int32_t px = std::clamp(x, m.x, m.right() - 1);
  const int32_t py = std::clamp(y, m.y, m.bottom() - 1);

  using enum Direction;
  switch (dir) {
  case Left:
    return deskflow::monitorIndexAt(monitors, m.x - 1, py) < 0;
  case Right:
    return deskflow::monitorIndexAt(monitors, m.right(), py) < 0;
  case Top:
    return deskflow::monitorIndexAt(monitors, px, m.y - 1) < 0;
  case Bottom:
    return deskflow::monitorIndexAt(monitors, px, m.bottom()) < 0;
  case NoDirection:
    break;
  }
  return false;
}

std::optional<DisplayArrangement::Move>
DisplayArrangement::move(const std::string &name, int32_t x, int32_t y, int32_t dx, int32_t dy) const
{
  const auto it = m_computers.find(name);
  if (it == m_computers.end() || it->second.monitors.empty()) {
    return std::nullopt;
  }
  const auto &p = it->second;

  deskflow::clampToMonitors(p.monitors, x, y);
  const int index = deskflow::monitorIndexAt(p.monitors, x, y);
  if (index < 0) {
    return std::nullopt;
  }

  // the moved point on the canvas; 64 bit so a huge jump cannot overflow
  const int64_t cx = static_cast<int64_t>(x) + p.dx(index) + dx;
  const int64_t cy = static_cast<int64_t>(y) + p.dy(index) + dy;

  // still on the same monitor, or on another of ours, wherever the OS would have put it
  auto onCanvas = [&p, cx, cy](int i) {
    const auto &c = p.canvas[i];
    return cx >= c.x && cx < c.right() && cy >= c.y && cy < c.bottom();
  };
  int landed = onCanvas(index) ? index : -1;
  for (int i = 0; landed < 0 && i < static_cast<int>(p.canvas.size()); ++i) {
    if (onCanvas(i)) {
      landed = i;
    }
  }
  if (landed >= 0) {
    return Move{
        static_cast<int32_t>(cx - p.dx(landed)), static_cast<int32_t>(cy - p.dy(landed)), landed,
        Direction::NoDirection, Direction::NoDirection
    };
  }

  // left every monitor: slide along the edge of the one we were on and say which way we went
  const auto &c = p.canvas[index];
  Move result;
  result.monitor = index;
  using enum Direction;
  if (cx < c.x) {
    result.dirH = Left;
  } else if (cx >= c.right()) {
    result.dirH = Right;
  }
  if (cy < c.y) {
    result.dirV = Top;
  } else if (cy >= c.bottom()) {
    result.dirV = Bottom;
  }
  result.x = static_cast<int32_t>(std::clamp<int64_t>(cx, c.x, c.right() - 1) - p.dx(index));
  result.y = static_cast<int32_t>(std::clamp<int64_t>(cy, c.y, c.bottom() - 1) - p.dy(index));
  return result;
}

std::optional<DisplayArrangement::Target> DisplayArrangement::findNeighbor(
    const std::string &source, Direction dir, int32_t x, int32_t y, const Candidates &candidates
) const
{
  const auto sourceIt = m_computers.find(source);
  if (sourceIt == m_computers.end() || sourceIt->second.monitors.empty() || dir == Direction::NoDirection) {
    return std::nullopt;
  }
  const auto &src = sourceIt->second;

  deskflow::clampToMonitors(src.monitors, x, y);
  const int sourceIndex = deskflow::monitorIndexAt(src.monitors, x, y);
  if (sourceIndex < 0) {
    return std::nullopt;
  }
  const auto &sourceMonitor = src.canvas[sourceIndex];
  const int32_t gx = x + src.dx(sourceIndex);
  const int32_t gy = y + src.dy(sourceIndex);
  const bool horizontal = isHorizontal(dir);

  struct Hit
  {
    const std::string *computer = nullptr;
    const Placement *placement = nullptr;
    int index = -1;
  };
  std::optional<Hit> best;
  int64_t bestDistance = std::numeric_limits<int64_t>::max();

  for (const auto &[name, placement] : m_computers) {
    const bool isSource = (&placement == &src);
    if (!isSource && !candidates.contains(name)) {
      continue;
    }

    for (int i = 0; i < static_cast<int>(placement.canvas.size()); ++i) {
      if (isSource && i == sourceIndex) {
        continue;
      }
      const auto &m = placement.canvas[i];

      // must be level with the cursor, otherwise the straight path misses it
      const bool level = horizontal ? (gy >= m.y && gy < m.bottom()) : (gx >= m.x && gx < m.right());
      if (!level) {
        continue;
      }

      const auto distance = distanceBeyond(sourceMonitor, m, dir);
      // prefer the source's own monitors on a tie, they are physically in the way
      if (distance.has_value() && (*distance < bestDistance || (*distance == bestDistance && isSource))) {
        bestDistance = *distance;
        best = Hit{&name, &placement, i};
      }
    }
  }

  if (!best.has_value()) {
    return std::nullopt;
  }

  // one of our own monitors is in the way, and we were not asked to go there
  const auto inset = candidates.find(*best->computer);
  if (inset == candidates.end()) {
    return std::nullopt;
  }

  const auto &m = best->placement->canvas[best->index];
  const int32_t depth = std::max<int32_t>(inset->second, 0);
  int32_t tx = gx;
  int32_t ty = gy;
  using enum Direction;
  switch (dir) {
  case Left:
    tx = m.right() - 1 - depth;
    break;
  case Right:
    tx = m.x + depth;
    break;
  case Top:
    ty = m.bottom() - 1 - depth;
    break;
  case Bottom:
    ty = m.y + depth;
    break;
  case NoDirection:
    break;
  }
  tx = std::clamp(tx, m.x, m.right() - 1);
  ty = std::clamp(ty, m.y, m.bottom() - 1);

  return Target{
      *best->computer, tx - best->placement->dx(best->index), ty - best->placement->dy(best->index), best->index
  };
}

} // namespace deskflow::server

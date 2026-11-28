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
    const std::string &name, int32_t offsetX, int32_t offsetY, deskflow::MonitorList monitors
)
{
  m_computers[name] = Placement{offsetX, offsetY, std::move(monitors)};
}

bool DisplayArrangement::contains(const std::string &name) const
{
  return m_computers.contains(name);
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

std::optional<DisplayArrangement::Target> DisplayArrangement::findNeighbor(
    const std::string &source, Direction dir, int32_t x, int32_t y, const Candidates &candidates, bool includeSource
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
  const auto sourceMonitor = translated(src.monitors[sourceIndex], src.offsetX, src.offsetY);
  const int32_t gx = x + src.offsetX;
  const int32_t gy = y + src.offsetY;
  const bool horizontal = isHorizontal(dir);

  struct Hit
  {
    const std::string *computer = nullptr;
    const Placement *placement = nullptr;
    int index = -1;
    deskflow::Monitor global;
  };
  std::optional<Hit> best;
  int64_t bestDistance = std::numeric_limits<int64_t>::max();

  for (const auto &[name, placement] : m_computers) {
    const bool isSource = (&placement == &src);
    if (!isSource && !candidates.contains(name)) {
      continue;
    }

    for (int i = 0; i < static_cast<int>(placement.monitors.size()); ++i) {
      if (isSource && i == sourceIndex) {
        continue;
      }
      const auto m = translated(placement.monitors[i], placement.offsetX, placement.offsetY);

      // must be level with the cursor, otherwise the straight path misses it
      const bool level = horizontal ? (gy >= m.y && gy < m.bottom()) : (gx >= m.x && gx < m.right());
      if (!level) {
        continue;
      }

      const auto distance = distanceBeyond(sourceMonitor, m, dir);
      // prefer the source's own monitors on a tie, they are physically in the way
      if (distance.has_value() && (*distance < bestDistance || (*distance == bestDistance && isSource))) {
        bestDistance = *distance;
        best = Hit{&name, &placement, i, m};
      }
    }
  }

  if (!best.has_value()) {
    return std::nullopt;
  }

  const bool hitSource = (best->placement == &src);
  if (hitSource && !includeSource) {
    // one of our own monitors is in the way; the OS moves the cursor there itself
    return std::nullopt;
  }

  const auto &m = best->global;
  const int32_t inset = hitSource ? 0 : std::max<int32_t>(candidates.at(*best->computer), 0);
  int32_t tx = gx;
  int32_t ty = gy;
  using enum Direction;
  switch (dir) {
  case Left:
    tx = m.right() - 1 - inset;
    break;
  case Right:
    tx = m.x + inset;
    break;
  case Top:
    ty = m.bottom() - 1 - inset;
    break;
  case Bottom:
    ty = m.y + inset;
    break;
  case NoDirection:
    break;
  }
  tx = std::clamp(tx, m.x, m.right() - 1);
  ty = std::clamp(ty, m.y, m.bottom() - 1);

  return Target{*best->computer, tx - best->placement->offsetX, ty - best->placement->offsetY, best->index};
}

} // namespace deskflow::server

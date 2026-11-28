/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/DirectionTypes.h"
#include "base/String.h"
#include "deskflow/MonitorTypes.h"

#include <map>
#include <optional>
#include <string>

namespace deskflow::server {

/**
 * @brief Every computer's monitors placed on one shared canvas.
 *
 * Each computer keeps its own monitor coordinates; its canvas position is an
 * offset added to all of them. Moving off an outer edge of a monitor travels in
 * a straight line on the canvas to the nearest monitor beyond that edge, which
 * may belong to another computer. The coordinate along the edge is preserved,
 * so the cursor comes out level with where it left, just like dragging across
 * displays arranged in the operating system's own display settings.
 */
class DisplayArrangement
{
public:
  //! Where the cursor lands after crossing an edge, in the destination's own coordinates
  struct Target
  {
    std::string computer;
    int32_t x = 0;
    int32_t y = 0;
    int monitor = -1;
  };

  //! Computers that may be entered, each with how far inside the entry edge to place the cursor
  using Candidates = std::map<std::string, int32_t, deskflow::string::CaselessCmp>;

  void clear();

  //! Place a computer's monitors on the canvas at the given offset
  void setComputer(const std::string &name, int32_t offsetX, int32_t offsetY, deskflow::MonitorList monitors);

  [[nodiscard]] bool contains(const std::string &name) const;

  [[nodiscard]] bool isEmpty() const
  {
    return m_computers.empty();
  }

  /**
   * @brief Is the side of a monitor at (x, y) an edge the cursor cannot cross locally?
   *
   * True when the pixel just past the edge in \p dir, level with the point, is
   * not on any monitor of the same computer. Inner seams between a computer's
   * own monitors are never outer edges, while the exposed part of a taller or
   * offset monitor is, even though it is not on the computer's bounding box.
   */
  static bool isOuterEdge(const deskflow::MonitorList &monitors, int index, Direction dir, int32_t x, int32_t y);

  /**
   * @brief Find the monitor beyond the edge of the source monitor in \p dir.
   *
   * @param source Computer the cursor is on.
   * @param x,y Cursor position in the source's coordinates; snapped onto a monitor if it is in a gap.
   * @param candidates Computers that may be entered.
   * @param includeSource Also allow the source's other monitors, for moving between them by hotkey.
   *
   * Only monitors overlapping the cursor's row (or column) qualify, and the
   * source's own monitors block the way to anything behind them. Returns the
   * nearest qualifying monitor, or nullopt when nothing lies in that direction.
   */
  [[nodiscard]] std::optional<Target> findNeighbor(
      const std::string &source, Direction dir, int32_t x, int32_t y, const Candidates &candidates,
      bool includeSource = false
  ) const;

private:
  struct Placement
  {
    int32_t offsetX = 0;
    int32_t offsetY = 0;
    deskflow::MonitorList monitors;
  };

  std::map<std::string, Placement, deskflow::string::CaselessCmp> m_computers;
};

} // namespace deskflow::server

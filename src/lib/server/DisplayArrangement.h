/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/DirectionTypes.h"
#include "base/String.h"
#include "common/MonitorTypes.h"

#include <map>
#include <optional>
#include <string>

namespace deskflow::server {

/**
 * @brief Every computer's monitors placed on one shared canvas.
 *
 * Each computer keeps its own monitor coordinates; its canvas position is an
 * offset added to all of them, and each monitor may be moved further on its own
 * (see deskflow::MonitorOffset), so a computer's displays can sit on the canvas
 * differently from how its OS arranges them. All routing follows the canvas:
 * moving off the edge of a monitor travels in a straight line on the canvas to
 * the nearest monitor beyond that edge, which may be another of the same
 * computer's. The coordinate along the edge is preserved, so the cursor comes
 * out level with where it left, just like dragging across displays arranged in
 * the operating system's own display settings.
 *
 * Positions passed in and returned are always in the computer's own (OS)
 * coordinates; the canvas is only used internally.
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

  //! Computers that may be entered, each with how far inside the entry edge to place the cursor.
  //! Including the source computer allows moving to its own other monitors across the canvas.
  using Candidates = std::map<std::string, int32_t, deskflow::string::CaselessCmp>;

  //! Where a move on one computer ends up, see move()
  struct Move
  {
    //! The new position, in the computer's own coordinates, on monitor \c monitor
    int32_t x = 0;
    int32_t y = 0;
    int monitor = -1;
    //! The edges pushed through when the move left all of the computer's monitors
    Direction dirH = Direction::NoDirection;
    Direction dirV = Direction::NoDirection;

    [[nodiscard]] bool leftMonitors() const
    {
      return dirH != Direction::NoDirection || dirV != Direction::NoDirection;
    }
  };

  void clear();

  //! Place a computer's monitors on the canvas at the given offset, each moved by its own offset
  void setComputer(
      const std::string &name, int32_t offsetX, int32_t offsetY, deskflow::MonitorList monitors,
      const deskflow::MonitorOffsets &monitorOffsets = {}
  );

  [[nodiscard]] bool contains(const std::string &name) const;

  [[nodiscard]] bool isEmpty() const
  {
    return m_computers.empty();
  }

  /**
   * @brief Does any of the computer's monitors sit on the canvas differently from its OS layout?
   *
   * Only then can the cursor's path between its own monitors differ from the
   * one the OS takes.
   */
  [[nodiscard]] bool hasMovedMonitors(const std::string &name) const;

  /**
   * @brief Is the side of a monitor at (x, y) an edge the cursor cannot cross locally?
   *
   * True when the pixel just past the edge in \p dir, level with the point, is
   * not on any monitor of the same computer. Inner seams between a computer's
   * own monitors are never outer edges, while the exposed part of a taller or
   * offset monitor is, even though it is not on the computer's bounding box.
   * This looks at the OS layout: it tells where the OS stops the cursor.
   */
  static bool isOuterEdge(const deskflow::MonitorList &monitors, int index, Direction dir, int32_t x, int32_t y);

  /**
   * @brief Move the cursor by (dx, dy) on the canvas, staying on one computer.
   *
   * @param x,y Cursor position in the computer's own coordinates; snapped onto a monitor if it is in a gap.
   *
   * When the moved point is on one of the computer's monitors on the canvas, the
   * result is that point in the computer's own coordinates, which may be on a
   * different monitor from the one the OS would have reached. Otherwise the
   * cursor slides along the edge of the monitor it was on, and the result says
   * which edges it pushed through, for findNeighbor().
   * Returns nullopt for an unknown computer.
   */
  [[nodiscard]] std::optional<Move> move(const std::string &name, int32_t x, int32_t y, int32_t dx, int32_t dy) const;

  /**
   * @brief Find the monitor beyond the edge of the source monitor in \p dir.
   *
   * @param source Computer the cursor is on.
   * @param x,y Cursor position in the source's coordinates; snapped onto a monitor if it is in a gap.
   * @param candidates Computers that may be entered. Add the source to move between its own monitors.
   *
   * Only monitors overlapping the cursor's row (or column) qualify, and the
   * source's own monitors block the way to anything behind them. Returns the
   * nearest qualifying monitor, or nullopt when nothing lies in that direction
   * or the nearest is the source's own and the source is not a candidate.
   */
  [[nodiscard]] std::optional<Target>
  findNeighbor(const std::string &source, Direction dir, int32_t x, int32_t y, const Candidates &candidates) const;

private:
  struct Placement
  {
    // the OS layout, which positions in and out are in
    deskflow::MonitorList monitors;
    // the same monitors where they sit on the canvas
    deskflow::MonitorList canvas;

    // canvas offset of a monitor, for converting positions on it
    [[nodiscard]] int32_t dx(int index) const
    {
      return canvas[index].x - monitors[index].x;
    }
    [[nodiscard]] int32_t dy(int index) const
    {
      return canvas[index].y - monitors[index].y;
    }
  };

  std::map<std::string, Placement, deskflow::string::CaselessCmp> m_computers;
};

} // namespace deskflow::server

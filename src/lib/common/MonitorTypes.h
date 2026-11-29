/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace deskflow {

/**
 * @brief One physical display attached to a computer.
 *
 * The rectangle is in the same coordinate space as IComputer::getShape() and
 * the cursor position, so a computer's shape is the bounding box of its monitors.
 */
struct Monitor
{
  int32_t x = 0;
  int32_t y = 0;
  int32_t w = 0;
  int32_t h = 0;
  bool primary = false;

  [[nodiscard]] bool contains(int32_t px, int32_t py) const
  {
    return px >= x && px < x + w && py >= y && py < y + h;
  }
  [[nodiscard]] int32_t right() const
  {
    return x + w;
  }
  [[nodiscard]] int32_t bottom() const
  {
    return y + h;
  }
  [[nodiscard]] bool isValid() const
  {
    return w > 0 && h > 0;
  }

  bool operator==(const Monitor &) const = default;
};

using MonitorList = std::vector<Monitor>;

/**
 * @brief Upper bound on monitors accepted from a peer.
 *
 * Guards against a malformed or hostile peer sending a huge list.
 */
inline constexpr std::size_t kMaxMonitors = 64;

/**
 * @brief Cleans up a monitor list reported by the OS.
 *
 * Drops empty rectangles, collapses mirrored displays (identical rectangles),
 * keeps exactly one primary monitor and sorts left to right, top to bottom so
 * the order is stable between runs.
 */
MonitorList normalizeMonitors(MonitorList monitors);

/**
 * @brief Single monitor covering the given shape, for peers that cannot report monitors.
 */
MonitorList monitorsFromShape(int32_t x, int32_t y, int32_t w, int32_t h);

/**
 * @brief Index of the monitor containing the point, or -1 when it is in a gap.
 */
int monitorIndexAt(const MonitorList &monitors, int32_t x, int32_t y);

/**
 * @brief Closest point to (x, y) that lies on one of the monitors.
 *
 * Used to keep a tracked cursor out of the dead zones between monitors of
 * different sizes. Returns the point unchanged when it is already on a monitor.
 */
void clampToMonitors(const MonitorList &monitors, int32_t &x, int32_t &y);

/**
 * @brief Encodes monitors for the kMsgDMonitors protocol message.
 *
 * Each monitor is five 32-bit values: x, y, w, h, flags. Coordinates are
 * signed and travel as their two's complement bit pattern.
 */
std::vector<uint32_t> encodeMonitors(const MonitorList &monitors);

/**
 * @brief Decodes kMsgDMonitors data, or nullopt when it is malformed.
 */
std::optional<MonitorList> decodeMonitors(const std::vector<uint32_t> &data);

/**
 * @brief Text form used for IPC and settings: "x,y,w,h,p;x,y,w,h,p".
 */
std::string monitorsToString(const MonitorList &monitors);

/**
 * @brief Parses monitorsToString() output; invalid entries are skipped.
 */
MonitorList monitorsFromString(const std::string &text);

/**
 * @brief A display moved on the arrangement canvas away from where its OS places it.
 *
 * The display is identified by its rectangle in the computer's own coordinates,
 * so the move follows it across reconnects and is dropped when the OS layout
 * changes (the rectangle no longer matches). The offset is in canvas pixels,
 * relative to the rest of the computer's displays.
 */
struct MonitorOffset
{
  int32_t x = 0;
  int32_t y = 0;
  int32_t w = 0;
  int32_t h = 0;
  int32_t dx = 0;
  int32_t dy = 0;

  [[nodiscard]] bool sameMonitor(const MonitorOffset &other) const
  {
    return x == other.x && y == other.y && w == other.w && h == other.h;
  }

  bool operator==(const MonitorOffset &) const = default;
};

using MonitorOffsets = std::vector<MonitorOffset>;

/**
 * @brief Upper bound on remembered display offsets per computer.
 *
 * Offsets of displays that are currently unplugged are kept, so this is
 * larger than kMaxMonitors, but still bounded against a corrupt settings file.
 */
inline constexpr std::size_t kMaxMonitorOffsets = 256;

/**
 * @brief Text form for settings: "x,y,w,h,dx,dy;...". Zero offsets are left out.
 */
std::string monitorOffsetsToString(const MonitorOffsets &offsets);

/**
 * @brief Parses monitorOffsetsToString() output; invalid, zero and repeated entries are skipped.
 */
MonitorOffsets monitorOffsetsFromString(const std::string &text);

/**
 * @brief How far a monitor is moved from its OS position, or zero when it is not.
 */
std::pair<int32_t, int32_t> offsetFor(const MonitorOffsets &offsets, const Monitor &monitor);

/**
 * @brief Remember how far a monitor is moved; a zero offset forgets it.
 *
 * Offsets are kept sorted by monitor, as monitorOffsetsFromString() returns them,
 * so two lists describing the same moves are equal.
 */
void setOffset(MonitorOffsets &offsets, const Monitor &monitor, int32_t dx, int32_t dy);

} // namespace deskflow

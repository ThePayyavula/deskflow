/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "common/MonitorTypes.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <sstream>
#include <tuple>

namespace deskflow {

namespace {

constexpr uint32_t kPrimaryFlag = 1;
constexpr std::size_t kFieldsPerMonitor = 5;

bool parseInt(std::string_view text, int32_t &out)
{
  const auto *end = text.data() + text.size();
  const auto [ptr, ec] = std::from_chars(text.data(), end, out);
  return ec == std::errc() && ptr == end;
}

// splits "a,b,c" into exactly N integers
template <std::size_t N> bool parseFields(std::string_view entry, std::array<int32_t, N> &fields)
{
  std::size_t count = 0;
  for (;;) {
    const auto comma = entry.find(',');
    if (count == N || !parseInt(entry.substr(0, comma), fields[count])) {
      return false;
    }
    ++count;
    if (comma == std::string_view::npos) {
      return count == N;
    }
    entry = entry.substr(comma + 1);
  }
}

bool byMonitor(const MonitorOffset &a, const MonitorOffset &b)
{
  return std::tie(a.x, a.y, a.w, a.h) < std::tie(b.x, b.y, b.w, b.h);
}

// calls f on each ';' separated entry until it returns false
template <typename F> void forEachEntry(std::string_view text, F f)
{
  while (!text.empty()) {
    const auto end = text.find(';');
    if (!f(text.substr(0, end))) {
      return;
    }
    text = (end == std::string_view::npos) ? std::string_view() : text.substr(end + 1);
  }
}

} // namespace

MonitorList normalizeMonitors(MonitorList monitors)
{
  std::erase_if(monitors, [](const Monitor &m) { return !m.isValid(); });

  // mirrored displays report the same rectangle; keep one, preferring the primary
  MonitorList unique;
  for (const auto &m : monitors) {
    auto same = std::ranges::find_if(unique, [&m](const Monitor &u) {
      return u.x == m.x && u.y == m.y && u.w == m.w && u.h == m.h;
    });
    if (same == unique.end()) {
      unique.push_back(m);
    } else {
      same->primary = same->primary || m.primary;
    }
  }

  std::ranges::sort(unique, [](const Monitor &a, const Monitor &b) {
    if (a.x != b.x)
      return a.x < b.x;
    return a.y < b.y;
  });

  // exactly one primary: the first flagged one, else the one at the origin, else the first
  auto primary = std::ranges::find_if(unique, &Monitor::primary);
  if (primary == unique.end()) {
    primary = std::ranges::find_if(unique, [](const Monitor &m) { return m.contains(0, 0); });
  }
  if (primary == unique.end() && !unique.empty()) {
    primary = unique.begin();
  }
  for (auto it = unique.begin(); it != unique.end(); ++it) {
    it->primary = (it == primary);
  }

  return unique;
}

MonitorList monitorsFromShape(int32_t x, int32_t y, int32_t w, int32_t h)
{
  if (w <= 0 || h <= 0) {
    return {};
  }
  return {Monitor{x, y, w, h, true}};
}

int monitorIndexAt(const MonitorList &monitors, int32_t x, int32_t y)
{
  for (std::size_t i = 0; i < monitors.size(); ++i) {
    if (monitors[i].contains(x, y)) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

void clampToMonitors(const MonitorList &monitors, int32_t &x, int32_t &y)
{
  if (monitors.empty() || monitorIndexAt(monitors, x, y) >= 0) {
    return;
  }

  int64_t bestDistance = std::numeric_limits<int64_t>::max();
  int32_t bestX = x;
  int32_t bestY = y;
  for (const auto &m : monitors) {
    const int32_t cx = std::clamp(x, m.x, m.right() - 1);
    const int32_t cy = std::clamp(y, m.y, m.bottom() - 1);
    const int64_t dx = static_cast<int64_t>(cx) - x;
    const int64_t dy = static_cast<int64_t>(cy) - y;
    const int64_t distance = dx * dx + dy * dy;
    if (distance < bestDistance) {
      bestDistance = distance;
      bestX = cx;
      bestY = cy;
    }
  }
  x = bestX;
  y = bestY;
}

std::vector<uint32_t> encodeMonitors(const MonitorList &monitors)
{
  std::vector<uint32_t> data;
  data.reserve(std::min(monitors.size(), kMaxMonitors) * kFieldsPerMonitor);
  for (std::size_t i = 0; i < monitors.size() && i < kMaxMonitors; ++i) {
    const auto &m = monitors[i];
    data.push_back(static_cast<uint32_t>(m.x));
    data.push_back(static_cast<uint32_t>(m.y));
    data.push_back(static_cast<uint32_t>(m.w));
    data.push_back(static_cast<uint32_t>(m.h));
    data.push_back(m.primary ? kPrimaryFlag : 0);
  }
  return data;
}

std::optional<MonitorList> decodeMonitors(const std::vector<uint32_t> &data)
{
  if (data.empty() || data.size() % kFieldsPerMonitor != 0 || data.size() / kFieldsPerMonitor > kMaxMonitors) {
    return std::nullopt;
  }

  MonitorList monitors;
  for (std::size_t i = 0; i < data.size(); i += kFieldsPerMonitor) {
    Monitor m;
    m.x = static_cast<int32_t>(data[i]);
    m.y = static_cast<int32_t>(data[i + 1]);
    m.w = static_cast<int32_t>(data[i + 2]);
    m.h = static_cast<int32_t>(data[i + 3]);
    m.primary = (data[i + 4] & kPrimaryFlag) != 0;
    if (!m.isValid()) {
      return std::nullopt;
    }
    monitors.push_back(m);
  }
  return normalizeMonitors(std::move(monitors));
}

std::string monitorsToString(const MonitorList &monitors)
{
  std::ostringstream out;
  for (std::size_t i = 0; i < monitors.size(); ++i) {
    const auto &m = monitors[i];
    if (i > 0) {
      out << ';';
    }
    out << m.x << ',' << m.y << ',' << m.w << ',' << m.h << ',' << (m.primary ? 1 : 0);
  }
  return out.str();
}

MonitorList monitorsFromString(const std::string &text)
{
  MonitorList monitors;
  forEachEntry(text, [&monitors](std::string_view entry) {
    std::array<int32_t, kFieldsPerMonitor> fields{};
    if (parseFields(entry, fields)) {
      Monitor m{fields[0], fields[1], fields[2], fields[3], fields[4] != 0};
      if (m.isValid()) {
        monitors.push_back(m);
      }
    }
    return monitors.size() < kMaxMonitors;
  });
  return normalizeMonitors(std::move(monitors));
}

std::string monitorOffsetsToString(const MonitorOffsets &offsets)
{
  std::ostringstream out;
  bool first = true;
  for (const auto &o : offsets) {
    if (o.dx == 0 && o.dy == 0) {
      continue;
    }
    if (!first) {
      out << ';';
    }
    first = false;
    out << o.x << ',' << o.y << ',' << o.w << ',' << o.h << ',' << o.dx << ',' << o.dy;
  }
  return out.str();
}

MonitorOffsets monitorOffsetsFromString(const std::string &text)
{
  MonitorOffsets offsets;
  forEachEntry(text, [&offsets](std::string_view entry) {
    std::array<int32_t, 6> fields{};
    if (parseFields(entry, fields)) {
      const MonitorOffset o{fields[0], fields[1], fields[2], fields[3], fields[4], fields[5]};
      const bool duplicate = std::ranges::any_of(offsets, [&o](const MonitorOffset &e) { return e.sameMonitor(o); });
      if (o.w > 0 && o.h > 0 && (o.dx != 0 || o.dy != 0) && !duplicate) {
        offsets.push_back(o);
      }
    }
    return offsets.size() < kMaxMonitorOffsets;
  });
  std::ranges::sort(offsets, byMonitor);
  return offsets;
}

std::pair<int32_t, int32_t> offsetFor(const MonitorOffsets &offsets, const Monitor &monitor)
{
  for (const auto &o : offsets) {
    if (o.x == monitor.x && o.y == monitor.y && o.w == monitor.w && o.h == monitor.h) {
      return {o.dx, o.dy};
    }
  }
  return {0, 0};
}

void setOffset(MonitorOffsets &offsets, const Monitor &monitor, int32_t dx, int32_t dy)
{
  const MonitorOffset updated{monitor.x, monitor.y, monitor.w, monitor.h, dx, dy};
  std::erase_if(offsets, [&updated](const MonitorOffset &o) { return o.sameMonitor(updated); });
  if (dx != 0 || dy != 0) {
    // kept in order, so equal sets of offsets compare equal however they were made
    offsets.insert(std::ranges::upper_bound(offsets, updated, byMonitor), updated);
  }
}

} // namespace deskflow

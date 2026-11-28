/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/MonitorTypes.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <sstream>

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
  std::string_view rest(text);
  while (!rest.empty() && monitors.size() < kMaxMonitors) {
    const auto end = rest.find(';');
    const auto entry = rest.substr(0, end);
    rest = (end == std::string_view::npos) ? std::string_view() : rest.substr(end + 1);

    std::array<int32_t, kFieldsPerMonitor> fields{};
    std::size_t count = 0;
    bool ok = true;
    std::string_view fieldRest = entry;
    for (;;) {
      const auto comma = fieldRest.find(',');
      if (count == fields.size() || !parseInt(fieldRest.substr(0, comma), fields[count])) {
        ok = false;
        break;
      }
      ++count;
      if (comma == std::string_view::npos) {
        break;
      }
      fieldRest = fieldRest.substr(comma + 1);
    }
    if (!ok || count != fields.size()) {
      continue;
    }

    Monitor m{fields[0], fields[1], fields[2], fields[3], fields[4] != 0};
    if (m.isValid()) {
      monitors.push_back(m);
    }
  }
  return normalizeMonitors(std::move(monitors));
}

} // namespace deskflow

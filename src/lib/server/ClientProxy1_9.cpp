/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "server/ClientProxy1_9.h"

#include "base/Log.h"
#include "deskflow/ProtocolTypes.h"
#include "deskflow/ProtocolUtil.h"

#include <algorithm>
#include <cstring>

ClientProxy1_9::ClientProxy1_9(
    const std::string &name, deskflow::IStream *adoptedStream, Server *server, IEventQueue *events
)
    : ClientProxy1_8(name, adoptedStream, server, events)
{
}

deskflow::MonitorList ClientProxy1_9::getMonitors() const
{
  int32_t x = 0;
  int32_t y = 0;
  int32_t w = 0;
  int32_t h = 0;
  getShape(x, y, w, h);

  // the monitors must sit inside the shape that came with them; if a peer ever
  // disagrees with itself, trust the shape since every other path relies on it
  const bool insideShape = !m_monitors.empty() && std::ranges::all_of(m_monitors, [&](const deskflow::Monitor &m) {
    return m.x >= x && m.y >= y && m.right() <= x + w && m.bottom() <= y + h;
  });
  if (insideShape) {
    return m_monitors;
  }
  return deskflow::monitorsFromShape(x, y, w, h);
}

bool ClientProxy1_9::parseHandshakeMessage(const uint8_t *code)
{
  if (memcmp(code, kMsgDMonitors, 4) == 0) {
    return recvMonitors();
  }
  return ClientProxy1_8::parseHandshakeMessage(code);
}

bool ClientProxy1_9::parseMessage(const uint8_t *code)
{
  if (memcmp(code, kMsgDMonitors, 4) == 0) {
    return recvMonitors();
  }
  return ClientProxy1_8::parseMessage(code);
}

bool ClientProxy1_9::recvMonitors()
{
  std::vector<uint32_t> data;
  if (!ProtocolUtil::readf(getStream(), kMsgDMonitors + 4, &data)) {
    return false;
  }

  if (auto monitors = deskflow::decodeMonitors(data); monitors.has_value()) {
    m_monitors = std::move(*monitors);
    LOG_DEBUG(
        "received %d monitors from \"%s\": %s", m_monitors.size(), getName().c_str(),
        deskflow::monitorsToString(m_monitors).c_str()
    );
  } else {
    // keep the connection: a bad list only costs monitor awareness
    LOG_WARN("ignoring malformed monitor list from \"%s\"", getName().c_str());
    m_monitors.clear();
  }
  return true;
}

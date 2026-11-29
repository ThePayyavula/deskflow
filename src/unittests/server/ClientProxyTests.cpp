/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "ClientProxyTests.h"

#include "../deskflow/MockEventQueue.h"
#include "deskflow/AppUtil.h"
#include "deskflow/ProtocolTypes.h"
#include "io/IStream.h"
#include "server/ClientProxy1_0.h"
#include "server/ClientProxy1_1.h"
#include "server/ClientProxy1_6.h"
#include "server/ClientProxy1_7.h"
#include "server/ClientProxy1_8.h"
#include "server/ClientProxy1_9.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <QByteArray>
#include <QTest>

namespace {

class TestAppUtil : public AppUtil
{
public:
  int run() override
  {
    return 0;
  }

  std::vector<std::string> getKeyboardLayoutList() override
  {
    return {"en"};
  }

  std::string getCurrentLanguageCode() override
  {
    return "en";
  }
};

class CapturingStream : public deskflow::IStream
{
public:
  QByteArray take()
  {
    auto bytes = m_buffer;
    m_buffer.clear();
    return bytes;
  }

  void write(const void *buffer, uint32_t n) override
  {
    m_buffer.append(static_cast<const char *>(buffer), n);
  }

  //! queue bytes for the proxy to read
  void feed(const QByteArray &bytes)
  {
    m_input.append(bytes);
  }

  void close() override
  {
  }

  uint32_t read(void *buffer, uint32_t n) override
  {
    const auto count = std::min<qsizetype>(n, m_input.size());
    if (buffer != nullptr) {
      std::memcpy(buffer, m_input.constData(), count);
    }
    m_input.remove(0, count);
    return static_cast<uint32_t>(count);
  }

  void flush() override
  {
  }

  void shutdownInput() override
  {
  }

  void shutdownOutput() override
  {
  }

  void *getEventTarget() const override
  {
    return const_cast<CapturingStream *>(this);
  }

  bool isReady() const override
  {
    return false;
  }

  uint32_t getSize() const override
  {
    return 0;
  }

private:
  QByteArray m_buffer;
  QByteArray m_input;
};

// reaches the message parsers the stream-ready handler would call
class TestClientProxy1_9 : public ClientProxy1_9
{
public:
  using ClientProxy1_9::ClientProxy1_9;
  bool handshake(const char *code)
  {
    return parseHandshakeMessage(reinterpret_cast<const uint8_t *>(code));
  }
  bool message(const char *code)
  {
    return parseMessage(reinterpret_cast<const uint8_t *>(code));
  }
};

QByteArray int16(int v)
{
  QByteArray b(2, 0);
  b[0] = static_cast<char>((v >> 8) & 0xff);
  b[1] = static_cast<char>(v & 0xff);
  return b;
}

QByteArray int32(int64_t v)
{
  const auto u = static_cast<uint32_t>(v);
  QByteArray b(4, 0);
  for (int i = 0; i < 4; ++i) {
    b[i] = static_cast<char>((u >> (24 - 8 * i)) & 0xff);
  }
  return b;
}

// DMON payload: element count, then x, y, w, h, flags per monitor
QByteArray monitorsPayload(const std::vector<std::array<int, 5>> &monitors)
{
  QByteArray b = int32(static_cast<int64_t>(monitors.size() * 5));
  for (const auto &m : monitors) {
    for (const int v : m) {
      b += int32(v);
    }
  }
  return b;
}

// DINF payload: shape, a reserved word and the cursor
QByteArray infoPayload(int x, int y, int w, int h)
{
  return int16(x) + int16(y) + int16(w) + int16(h) + int16(0) + int16(x + 1) + int16(y + 1);
}

std::unique_ptr<ClientProxy> makeProxy(int minor, deskflow::IStream *stream, IEventQueue *events)
{
  // the 1.4 and later constructors assert the server pointer is non-null but only store it
  auto *server = reinterpret_cast<Server *>(0x1);

  std::unique_ptr<ClientProxy> proxy;
  switch (minor) {
  case 0:
    proxy = std::make_unique<ClientProxy1_0>("client", stream, events);
    break;
  case 1:
    proxy = std::make_unique<ClientProxy1_1>("client", stream, events);
    break;
  case 6:
    proxy = std::make_unique<ClientProxy1_6>("client", stream, server, events);
    break;
  case 7:
    proxy = std::make_unique<ClientProxy1_7>("client", stream, server, events);
    break;
  case 8:
    proxy = std::make_unique<ClientProxy1_8>("client", stream, server, events);
    break;
  default:
    break;
  }
  return proxy;
}

struct ProxyUnderTest
{
  MockEventQueue events;
  CapturingStream *stream = new CapturingStream;
  std::unique_ptr<ClientProxy> proxy;

  explicit ProxyUnderTest(int minor) : proxy(makeProxy(minor, stream, &events))
  {
    // drop the query-info and layout-sync messages the constructors send
    stream->take();
  }
};

const KeyID kKey = 0x61;
const KeyModifierMask kMask = 0;
const KeyButton kButton = 0x1e;
const int32_t kCount = 3;
const std::string kLang = "en";

} // namespace

void ClientProxyTests::initTestCase()
{
  // the 1.8 constructor reads the keyboard layouts through AppUtil::instance()
  static TestAppUtil appUtil;
}

// These formats are frozen because shipped third-party clients parse them byte
// for byte: Synergy 1.4 through 1.14.1 negotiate 1.4 through 1.7, Barrier and
// Input Leap negotiate 1.6, and Synergy 1.14.2 onwards and Deskflow negotiate 1.8.
void ClientProxyTests::keyDown_data()
{
  QTest::addColumn<int>("minor");
  QTest::addColumn<QByteArray>("expected");

  QTest::newRow("1.0") << 0 << "DKDN" + QByteArray::fromHex("0061 0000");
  QTest::newRow("1.1") << 1 << "DKDN" + QByteArray::fromHex("0061 0000 001e");
  QTest::newRow("1.6") << 6 << "DKDN" + QByteArray::fromHex("0061 0000 001e");
  QTest::newRow("1.7") << 7 << "DKDN" + QByteArray::fromHex("0061 0000 001e");
  QTest::newRow("1.8") << 8 << "DKDL" + QByteArray::fromHex("0061 0000 001e 00000002") + "en";
}

void ClientProxyTests::keyDown()
{
  QFETCH(int, minor);
  QFETCH(QByteArray, expected);

  ProxyUnderTest test(minor);
  test.proxy->keyDown(kKey, kMask, kButton, kLang);
  QCOMPARE(test.stream->take(), expected);
}

void ClientProxyTests::keyRepeat_data()
{
  QTest::addColumn<int>("minor");
  QTest::addColumn<QByteArray>("expected");

  QTest::newRow("1.0") << 0 << "DKRP" + QByteArray::fromHex("0061 0000 0003");
  QTest::newRow("1.1") << 1 << "DKRP" + QByteArray::fromHex("0061 0000 0003 001e");
  QTest::newRow("1.6") << 6 << "DKRP" + QByteArray::fromHex("0061 0000 0003 001e");
  QTest::newRow("1.7") << 7 << "DKRP" + QByteArray::fromHex("0061 0000 0003 001e");
  QTest::newRow("1.8") << 8 << "DKRP" + QByteArray::fromHex("0061 0000 0003 001e 00000002") + "en";
}

void ClientProxyTests::keyRepeat()
{
  QFETCH(int, minor);
  QFETCH(QByteArray, expected);

  ProxyUnderTest test(minor);
  test.proxy->keyRepeat(kKey, kMask, kCount, kButton, kLang);
  QCOMPARE(test.stream->take(), expected);
}

void ClientProxyTests::keyUp_data()
{
  QTest::addColumn<int>("minor");
  QTest::addColumn<QByteArray>("expected");

  QTest::newRow("1.0") << 0 << "DKUP" + QByteArray::fromHex("0061 0000");
  QTest::newRow("1.1") << 1 << "DKUP" + QByteArray::fromHex("0061 0000 001e");
  QTest::newRow("1.6") << 6 << "DKUP" + QByteArray::fromHex("0061 0000 001e");
  QTest::newRow("1.7") << 7 << "DKUP" + QByteArray::fromHex("0061 0000 001e");
  QTest::newRow("1.8") << 8 << "DKUP" + QByteArray::fromHex("0061 0000 001e");
}

void ClientProxyTests::keyUp()
{
  QFETCH(int, minor);
  QFETCH(QByteArray, expected);

  ProxyUnderTest test(minor);
  test.proxy->keyUp(kKey, kMask, kButton);
  QCOMPARE(test.stream->take(), expected);
}

void ClientProxyTests::monitors_receivedBeforeInfo()
{
  MockEventQueue events;
  auto *stream = new CapturingStream;
  TestClientProxy1_9 proxy("client", stream, reinterpret_cast<Server *>(0x1), &events);
  stream->take();

  // a display left of the main one gives the shape a negative origin
  stream->feed(monitorsPayload({{-1920, 120, 1920, 1080, 0}, {0, 0, 2560, 1440, 1}}));
  QVERIFY(proxy.message(kMsgDMonitors));
  stream->feed(infoPayload(-1920, 0, 4480, 1440));
  QVERIFY(proxy.message(kMsgDInfo));

  const auto monitors = proxy.getMonitors();
  QCOMPARE(monitors.size(), 2);
  QCOMPARE(monitors[0], (deskflow::Monitor{-1920, 120, 1920, 1080, false}));
  QCOMPARE(monitors[1], (deskflow::Monitor{0, 0, 2560, 1440, true}));
}

void ClientProxyTests::monitors_malformedFallsBackToShape()
{
  MockEventQueue events;
  auto *stream = new CapturingStream;
  TestClientProxy1_9 proxy("client", stream, reinterpret_cast<Server *>(0x1), &events);
  stream->take();

  // four values is not a whole monitor: ignored, but the connection carries on
  QByteArray bad = int32(4) + int32(0) + int32(0) + int32(10) + int32(10);
  stream->feed(bad);
  QVERIFY(proxy.message(kMsgDMonitors));
  stream->feed(infoPayload(0, 0, 1920, 1080));
  QVERIFY(proxy.message(kMsgDInfo));
  QCOMPARE(proxy.getMonitors(), (deskflow::MonitorList{{0, 0, 1920, 1080, true}}));

  // monitors that do not fit the shape they came with are not trusted
  stream->feed(monitorsPayload({{0, 0, 4000, 1080, 1}}));
  QVERIFY(proxy.message(kMsgDMonitors));
  QCOMPARE(proxy.getMonitors(), (deskflow::MonitorList{{0, 0, 1920, 1080, true}}));
}

QTEST_MAIN(ClientProxyTests)

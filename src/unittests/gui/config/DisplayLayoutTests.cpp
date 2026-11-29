/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DisplayLayoutTests.h"

#include "gui/config/DisplayLayout.h"

using namespace deskflow::gui;

namespace {

ArrangedComputer computer(const QString &name, QList<QRect> monitors, QPoint position, bool server = false)
{
  ArrangedComputer c;
  c.name = name;
  c.isServer = server;
  c.hasMonitorInfo = true;
  c.monitors = std::move(monitors);
  c.position = position;
  return c;
}

// a laptop display with a larger external display its OS places on the right
const QList<QRect> kLaptop = {{0, 0, 1920, 1080}, {1920, 0, 2560, 1440}};

} // namespace

void DisplayLayoutTests::monitorsFromText_keepsPrimary()
{
  int primary = -1;
  const auto monitors = monitorsFromText("2560,0,1920,1080,0;0,0,2560,1440,1", &primary);
  QCOMPARE(monitors.size(), 2);
  QCOMPARE(monitors[primary], QRect(0, 0, 2560, 1440));
  QVERIFY(monitorsFromText("garbage").isEmpty());
}

void DisplayLayoutTests::position_roundTrips()
{
  QCOMPARE(positionFromText(positionToText({-1920, 300})), QPoint(-1920, 300));
  QVERIFY(!positionFromText("").has_value());
  QVERIFY(!positionFromText("1,2,3").has_value());
  QVERIFY(!positionFromText("a,2").has_value());
}

void DisplayLayoutTests::snap_pullsEdgeAgainstNeighbour()
{
  const QList<ArrangedComputer> computers = {
      computer("mac", {{0, 0, 1920, 1080}}, {0, 0}, true), computer("pc", {{0, 0, 1920, 1080}}, {1950, 25})
  };
  // 30 px gap on the right and 25 px down: both within the 40 px threshold
  QCOMPARE(snapPosition(computers, 1, {1950, 25}, 40), QPoint(1920, 0));
}

void DisplayLayoutTests::snap_leavesFarPositionAlone()
{
  const QList<ArrangedComputer> computers = {
      computer("mac", {{0, 0, 1920, 1080}}, {0, 0}, true), computer("pc", {{0, 0, 1920, 1080}}, {2500, 25})
  };
  QCOMPARE(snapPosition(computers, 1, {2500, 300}, 40), QPoint(2500, 300));
}

void DisplayLayoutTests::resolve_pushesOutOfOverlap()
{
  const QList<ArrangedComputer> computers = {
      computer("mac", {{0, 0, 1920, 1080}}, {0, 0}, true), computer("pc", {{0, 0, 1920, 1080}}, {1800, 100})
  };
  // overlapping by 120 px horizontally; the shortest way out is to the right
  QCOMPARE(resolveOverlap(computers, 1, {1800, 100}), QPoint(1920, 100));
  // no overlap: unchanged
  QCOMPARE(resolveOverlap(computers, 1, {1920, 100}), QPoint(1920, 100));
}

void DisplayLayoutTests::resolve_clearsSeveralComputers()
{
  const QList<ArrangedComputer> computers = {
      computer("mac", {{0, 0, 1920, 1080}}, {0, 0}, true), computer("pc", {{0, 0, 1920, 1080}}, {1920, 0}),
      computer("laptop", {{0, 0, 1440, 900}}, {1800, 50})
  };
  const auto resolved = resolveOverlap(computers, 2, {1800, 50});
  auto moved = computers;
  moved[2].position = resolved;
  for (const auto &m : moved[2].canvasMonitors()) {
    for (int i = 0; i < 2; ++i) {
      for (const auto &o : computers[i].canvasMonitors()) {
        QVERIFY(!m.intersects(o));
      }
    }
  }
}

void DisplayLayoutTests::grid_placesComputersSideBySide()
{
  // a two-display server with a smaller client to its right and a laptop below
  const QList<ArrangedComputer> computers = {
      computer("mac", {{0, 0, 2560, 1440}, {2560, 0, 1920, 1080}}, {}, true), computer("pc", {{0, 0, 1920, 1080}}, {}),
      computer("laptop", {{0, 0, 1440, 900}}, {})
  };
  const auto positions = positionsFromGrid(computers, {{2, 1}, {3, 1}, {2, 2}});
  QCOMPARE(positions[0], QPoint(0, 0));
  // right of the 4480 wide server column, centred in the 1440 tall row
  QCOMPARE(positions[1], QPoint(4480, 180));
  // below the server row, centred in the server's column
  QCOMPARE(positions[2], QPoint((4480 - 1440) / 2, 1440));
}

QTEST_MAIN(DisplayLayoutTests)

void DisplayLayoutTests::monitorOffset_movesOneDisplay()
{
  auto laptop = computer("laptop", kLaptop, {100, 0});
  QVERIFY(!laptop.hasMovedMonitors());

  laptop.setMonitorOffset(1, {-4480, 0});
  QVERIFY(laptop.hasMovedMonitors());
  QCOMPARE(laptop.monitorOffset(1), QPoint(-4480, 0));
  QCOMPARE(laptop.monitorOffset(0), QPoint());
  QCOMPARE(laptop.canvasMonitors(), (QList<QRect>{{100, 0, 1920, 1080}, {-2460, 0, 2560, 1440}}));
  QCOMPARE(laptop.localBounds(), QRect(-2560, 0, 4480, 1440));

  // out of range is ignored rather than crashing
  laptop.setMonitorOffset(5, {1, 1});
  QCOMPARE(laptop.monitorOffset(5), QPoint());

  // back where the OS has it, nothing is remembered
  laptop.setMonitorOffset(1, {});
  QVERIFY(laptop.monitorOffsets.empty());
}

void DisplayLayoutTests::monitorOffset_resetKeepsComputerInPlace()
{
  auto laptop = computer("laptop", kLaptop, {0, 0});
  laptop.setMonitorOffset(0, {30, 40});
  laptop.setMonitorOffset(1, {-4480, 0});
  laptop.resetMonitorOffsets();
  QVERIFY(laptop.monitorOffsets.empty());
  // the first display stays put and the rest return around it
  QCOMPARE(laptop.canvasMonitors().first(), QRect(30, 40, 1920, 1080));
  QCOMPARE(laptop.canvasMonitors().last(), QRect(1950, 40, 2560, 1440));
}

void DisplayLayoutTests::snapMonitor_pullsAgainstOwnSibling()
{
  const QList<ArrangedComputer> computers = {computer("laptop", kLaptop, {0, 0})};
  // dropped a little short of the laptop display's left edge, and a little low
  const auto snapped = snapMonitorOffset(computers, 0, 1, {-4470, 15}, 40);
  QCOMPARE(snapped, QPoint(-4480, 0));

  // far away is left alone
  QCOMPARE(snapMonitorOffset(computers, 0, 1, {-9000, 15}, 40), QPoint(-9000, 15));
}

void DisplayLayoutTests::resolveMonitor_pushesOutOfSibling()
{
  // a pc sits under the external display
  const QList<ArrangedComputer> computers = {
      computer("laptop", kLaptop, {0, 0}), computer("pc", {{0, 0, 1920, 1080}}, {1920, 1440})
  };
  // dropped mostly on top of the laptop display: pushed out the shortest way, which is to the right
  QCOMPARE(resolveMonitorOverlap(computers, 0, 1, {-1000, 0}), QPoint(0, 0));
  // dropped onto the pc below: pushed up clear of it
  QCOMPARE(resolveMonitorOverlap(computers, 0, 1, {0, 100}), QPoint(0, 0));
  // somewhere clear stays put
  QCOMPARE(resolveMonitorOverlap(computers, 0, 1, {-4480, 0}), QPoint(-4480, 0));
}

void DisplayLayoutTests::grid_usesMovedLayout()
{
  auto laptop = computer("laptop", kLaptop, {}, true);
  // the external display stacked under the laptop display makes the laptop narrower
  laptop.setMonitorOffset(1, {-1920, 1080});
  const QList<ArrangedComputer> computers = {laptop, computer("pc", {{0, 0, 1000, 1000}}, {})};
  const auto positions = positionsFromGrid(computers, {{0, 0}, {1, 0}});
  QCOMPARE(positions[1].x(), 2560);
}

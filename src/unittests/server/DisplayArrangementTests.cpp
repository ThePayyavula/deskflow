/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DisplayArrangementTests.h"

#include "common/MonitorTypes.h"
#include "server/DisplayArrangement.h"

using deskflow::Monitor;
using deskflow::MonitorList;
using deskflow::MonitorOffset;
using deskflow::MonitorOffsets;
using deskflow::server::DisplayArrangement;

namespace {

// a 2560x1440 main display with a shorter 1920x1080 display on its right, tops aligned
const MonitorList kDesk = {{0, 0, 2560, 1440, true}, {2560, 0, 1920, 1080, false}};
const MonitorList kSingle = {{0, 0, 1920, 1080, true}};

DisplayArrangement makeArrangement()
{
  DisplayArrangement arrangement;
  arrangement.setComputer("desk", 0, 0, kDesk);
  // directly right of the shorter display
  arrangement.setComputer("pc", 4480, 0, kSingle);
  // directly below the main display
  arrangement.setComputer("laptop", 0, 1440, {{0, 0, 1440, 900, true}});
  return arrangement;
}

const DisplayArrangement::Candidates kAll = {{"desk", 0}, {"pc", 0}, {"laptop", 0}};

// a laptop with a larger external display that its OS places on the right
const MonitorList kLaptop = {{0, 0, 1920, 1080, true}, {1920, 0, 2560, 1440, false}};
// the external display moved to the left of the laptop on the canvas, leaving a gap of \p gap
MonitorOffsets externalOnLeft(int32_t gap = 0)
{
  return {{1920, 0, 2560, 1440, -4480 - gap, 0}};
}

} // namespace

void DisplayArrangementTests::normalize_dropsEmptyAndMirrored()
{
  const auto result = deskflow::normalizeMonitors(
      {{1920, 0, 1920, 1080, false}, {0, 0, 0, 1080, false}, {0, 0, 1920, 1080, false}, {0, 0, 1920, 1080, true}}
  );
  QCOMPARE(result.size(), 2);
  QCOMPARE(result[0], (Monitor{0, 0, 1920, 1080, true}));
  QCOMPARE(result[1], (Monitor{1920, 0, 1920, 1080, false}));
}

void DisplayArrangementTests::normalize_picksOnePrimary()
{
  // none flagged: the one at the origin wins
  auto result = deskflow::normalizeMonitors({{-1920, 0, 1920, 1080, false}, {0, 0, 1920, 1080, false}});
  QVERIFY(!result[0].primary);
  QVERIFY(result[1].primary);

  // several flagged: only the first survives
  result = deskflow::normalizeMonitors({{0, 0, 10, 10, true}, {10, 0, 10, 10, true}});
  QVERIFY(result[0].primary);
  QVERIFY(!result[1].primary);
}

void DisplayArrangementTests::encode_roundTripsNegativeCoordinates()
{
  const MonitorList monitors = {{-1920, -200, 1920, 1080, false}, {0, 0, 2560, 1440, true}};
  const auto decoded = deskflow::decodeMonitors(deskflow::encodeMonitors(monitors));
  QVERIFY(decoded.has_value());
  QCOMPARE(*decoded, monitors);
}

void DisplayArrangementTests::decode_rejectsMalformed()
{
  QVERIFY(!deskflow::decodeMonitors({}).has_value());
  QVERIFY(!deskflow::decodeMonitors({0, 0, 100, 100}).has_value());
  QVERIFY(!deskflow::decodeMonitors({0, 0, 0, 100, 1}).has_value());
  QVERIFY(!deskflow::decodeMonitors({0, 0, 100, static_cast<uint32_t>(-5), 1}).has_value());

  std::vector<uint32_t> tooMany;
  for (std::size_t i = 0; i <= deskflow::kMaxMonitors; ++i) {
    tooMany.insert(tooMany.end(), {static_cast<uint32_t>(i * 10), 0, 10, 10, 0});
  }
  QVERIFY(!deskflow::decodeMonitors(tooMany).has_value());
}

void DisplayArrangementTests::string_roundTripsAndSkipsGarbage()
{
  QCOMPARE(deskflow::monitorsFromString(deskflow::monitorsToString(kDesk)), kDesk);
  QCOMPARE(deskflow::monitorsToString(kDesk), "0,0,2560,1440,1;2560,0,1920,1080,0");

  const auto parsed = deskflow::monitorsFromString("nope;0,0,1920,1080,1;1,2,3;1,2,3,4,5,6;9,9,9,x,0");
  QCOMPARE(parsed, kSingle);
  QVERIFY(deskflow::monitorsFromString("").empty());
}

void DisplayArrangementTests::clamp_movesGapPointToNearestMonitor()
{
  // below the shorter display, in the dead zone of the bounding box: its bottom edge is closest
  int32_t x = 3000;
  int32_t y = 1300;
  deskflow::clampToMonitors(kDesk, x, y);
  QCOMPARE(x, 3000);
  QCOMPARE(y, 1079);

  // just right of the main display: its side is closest
  x = 2600;
  y = 1300;
  deskflow::clampToMonitors(kDesk, x, y);
  QCOMPARE(x, 2559);
  QCOMPARE(y, 1300);

  // already on a monitor: unchanged
  x = 100;
  y = 100;
  deskflow::clampToMonitors(kDesk, x, y);
  QCOMPARE(x, 100);
  QCOMPARE(y, 100);
}

void DisplayArrangementTests::outerEdge_seamIsNotOuter()
{
  QVERIFY(!DisplayArrangement::isOuterEdge(kDesk, 0, Direction::Right, 2559, 500));
  QVERIFY(!DisplayArrangement::isOuterEdge(kDesk, 1, Direction::Left, 2560, 500));
  QVERIFY(DisplayArrangement::isOuterEdge(kDesk, 1, Direction::Right, 4479, 500));
  QVERIFY(DisplayArrangement::isOuterEdge(kDesk, 0, Direction::Left, 0, 500));
}

void DisplayArrangementTests::outerEdge_exposedSideOfShorterMonitor()
{
  // the main display's right side below the shorter display has nothing next to it
  QVERIFY(DisplayArrangement::isOuterEdge(kDesk, 0, Direction::Right, 2559, 1200));
  // and the shorter display's bottom is outer even though it is not on the bounding box
  QVERIFY(DisplayArrangement::isOuterEdge(kDesk, 1, Direction::Bottom, 3000, 1079));
}

void DisplayArrangementTests::neighbor_rightOfSecondMonitorKeepsRow()
{
  const auto arrangement = makeArrangement();
  const auto target = arrangement.findNeighbor("desk", Direction::Right, 4479, 500, kAll);
  QVERIFY(target.has_value());
  QCOMPARE(target->computer, "pc");
  QCOMPARE(target->x, 0);
  QCOMPARE(target->y, 500);
  QCOMPARE(target->monitor, 0);

  // and back again, landing on the shorter display level with where we left
  const auto back = arrangement.findNeighbor("pc", Direction::Left, 0, 700, kAll);
  QVERIFY(back.has_value());
  QCOMPARE(back->computer, "desk");
  QCOMPARE(back->x, 4479);
  QCOMPARE(back->y, 700);
}

void DisplayArrangementTests::neighbor_noneWhereNothingIsLevel()
{
  const auto arrangement = makeArrangement();
  // exposed side of the main display: nothing to the right at this height
  QVERIFY(!arrangement.findNeighbor("desk", Direction::Right, 2559, 1200, kAll).has_value());
  // below the shorter display: the laptop is only under the main display
  QVERIFY(!arrangement.findNeighbor("desk", Direction::Bottom, 3000, 1079, kAll).has_value());
  QVERIFY(!arrangement.findNeighbor("desk", Direction::Top, 100, 0, kAll).has_value());
}

void DisplayArrangementTests::neighbor_belowFirstMonitor()
{
  const auto arrangement = makeArrangement();
  const auto target = arrangement.findNeighbor("desk", Direction::Bottom, 100, 1439, kAll);
  QVERIFY(target.has_value());
  QCOMPARE(target->computer, "laptop");
  QCOMPARE(target->x, 100);
  QCOMPARE(target->y, 0);

  // past the laptop's width: nothing below
  QVERIFY(!arrangement.findNeighbor("desk", Direction::Bottom, 2000, 1439, kAll).has_value());
}

void DisplayArrangementTests::neighbor_ownMonitorBlocksUnlessIncluded()
{
  const auto arrangement = makeArrangement();
  // from the main display's seam the next thing right is our own second display
  QVERIFY(!arrangement.findNeighbor("desk", Direction::Right, 2559, 500, {{"pc", 0}, {"laptop", 0}}).has_value());

  const auto own = arrangement.findNeighbor("desk", Direction::Right, 2559, 500, kAll);
  QVERIFY(own.has_value());
  QCOMPARE(own->computer, "desk");
  QCOMPARE(own->monitor, 1);
  QCOMPARE(own->x, 2560);
}

void DisplayArrangementTests::neighbor_entryInsetAndClamp()
{
  const auto arrangement = makeArrangement();
  const DisplayArrangement::Candidates candidates = {{"desk", 3}, {"pc", 0}};
  const auto target = arrangement.findNeighbor("pc", Direction::Left, 0, 10, candidates);
  QVERIFY(target.has_value());
  QCOMPARE(target->x, 4479 - 3);

  // a gap point is snapped onto the source first
  const auto snapped = arrangement.findNeighbor("desk", Direction::Right, 9000, 500, kAll);
  QVERIFY(snapped.has_value());
  QCOMPARE(snapped->computer, "pc");
}

void DisplayArrangementTests::neighbor_toleratesSmallOverlap()
{
  DisplayArrangement arrangement;
  arrangement.setComputer("a", 0, 0, kSingle);
  arrangement.setComputer("b", 1910, 40, kSingle);
  const auto target = arrangement.findNeighbor("a", Direction::Right, 1919, 500, {{"b", 0}});
  QVERIFY(target.has_value());
  QCOMPARE(target->computer, "b");
  QCOMPARE(target->x, 0);
  QCOMPARE(target->y, 460);
}

void DisplayArrangementTests::neighbor_leftIntoNegativeCoordinates()
{
  // a windows machine whose secondary display sits left of its primary
  DisplayArrangement arrangement;
  arrangement.setComputer("win", 0, 0, {{-1920, 0, 1920, 1080, false}, {0, 0, 2560, 1440, true}});
  arrangement.setComputer("mac", 2560, 200, kSingle);

  const auto target = arrangement.findNeighbor("mac", Direction::Left, 0, 100, {{"win", 0}});
  QVERIFY(target.has_value());
  QCOMPARE(target->computer, "win");
  QCOMPARE(target->x, 2559);
  QCOMPARE(target->y, 300);

  // the arrangement is relative, so a negative canvas offset works the same way
  arrangement.setComputer("mac", -3840, 0, kSingle);
  const auto left = arrangement.findNeighbor("win", Direction::Left, -1920, 50, {{"mac", 0}});
  QVERIFY(left.has_value());
  QCOMPARE(left->computer, "mac");
  QCOMPARE(left->x, 1919);
  QCOMPARE(left->y, 50);
}

void DisplayArrangementTests::neighbor_ignoresComputersNotInCandidates()
{
  const auto arrangement = makeArrangement();
  QVERIFY(!arrangement.findNeighbor("desk", Direction::Right, 4479, 500, {{"laptop", 0}}).has_value());
  QVERIFY(!arrangement.findNeighbor("unknown", Direction::Right, 0, 0, kAll).has_value());
}

void DisplayArrangementTests::neighbor_picksNearestOfSeveral()
{
  DisplayArrangement arrangement;
  arrangement.setComputer("a", 0, 0, kSingle);
  arrangement.setComputer("far", 5000, 0, kSingle);
  arrangement.setComputer("near", 2500, 0, kSingle);
  const auto target = arrangement.findNeighbor("a", Direction::Right, 1919, 500, {{"far", 0}, {"near", 0}});
  QVERIFY(target.has_value());
  QCOMPARE(target->computer, "near");
}

void DisplayArrangementTests::offsets_roundTripSortedAndSkipGarbage()
{
  const MonitorOffsets offsets = {{1920, 0, 2560, 1440, -4480, 0}, {0, 0, 1920, 1080, 10, -20}};
  const auto text = deskflow::monitorOffsetsToString(offsets);
  QCOMPARE(text, "1920,0,2560,1440,-4480,0;0,0,1920,1080,10,-20");

  const auto parsed =
      deskflow::monitorOffsetsFromString(text + ";junk;1,2,3;0,0,0,0,5,5;5,5,10,10,0,0;0,0,1920,1080,1,1");
  QCOMPARE(parsed.size(), 2);
  // sorted by monitor, the first of a repeated monitor wins, zero and empty entries are dropped
  QCOMPARE(parsed[0], (MonitorOffset{0, 0, 1920, 1080, 10, -20}));
  QCOMPARE(parsed[1], (MonitorOffset{1920, 0, 2560, 1440, -4480, 0}));
  QVERIFY(deskflow::monitorOffsetsFromString("").empty());
}

void DisplayArrangementTests::offsets_setKeepsOrderAndForgetsZero()
{
  MonitorOffsets offsets;
  deskflow::setOffset(offsets, kLaptop[1], 5, 0);
  deskflow::setOffset(offsets, kLaptop[0], 0, 7);
  QCOMPARE(offsets.size(), 2);
  QCOMPARE(offsets[0].x, 0);
  QCOMPARE(deskflow::offsetFor(offsets, kLaptop[1]), std::make_pair(5, 0));

  // moving back to where the OS has it forgets the monitor
  deskflow::setOffset(offsets, kLaptop[1], 0, 0);
  QCOMPARE(offsets.size(), 1);
  QCOMPARE(deskflow::offsetFor(offsets, kLaptop[1]), std::make_pair(0, 0));

  // a monitor is known by its whole rectangle, so a resized one starts afresh
  QCOMPARE(deskflow::offsetFor(offsets, Monitor{0, 0, 1280, 800, true}), std::make_pair(0, 0));
}

void DisplayArrangementTests::moved_onlyWhenMonitorsMoveApart()
{
  DisplayArrangement arrangement;
  arrangement.setComputer("laptop", 0, 0, kLaptop);
  QVERIFY(!arrangement.hasMovedMonitors("laptop"));

  // every monitor moved by the same amount is the same as moving the computer
  arrangement.setComputer("laptop", 0, 0, kLaptop, {{0, 0, 1920, 1080, 50, 50}, {1920, 0, 2560, 1440, 50, 50}});
  QVERIFY(!arrangement.hasMovedMonitors("laptop"));

  arrangement.setComputer("laptop", 0, 0, kLaptop, externalOnLeft());
  QVERIFY(arrangement.hasMovedMonitors("laptop"));
  QVERIFY(!arrangement.hasMovedMonitors("unknown"));
}

void DisplayArrangementTests::move_followsCanvasInsteadOfOs()
{
  DisplayArrangement arrangement;
  arrangement.setComputer("laptop", 0, 0, kLaptop, externalOnLeft());

  // left off the laptop lands on the external display, at its right edge in OS coordinates
  auto move = arrangement.move("laptop", 2, 500, -5, 0);
  QVERIFY(move.has_value());
  QVERIFY(!move->leftMonitors());
  QCOMPARE(move->monitor, 1);
  QCOMPARE(move->x, 1920 + 2560 - 3);
  QCOMPARE(move->y, 500);

  // right off the laptop, where the OS has the external display, now leads off the canvas
  move = arrangement.move("laptop", 1918, 500, 5, 0);
  QVERIFY(move.has_value());
  QVERIFY(move->leftMonitors());
  QCOMPARE(move->dirH, Direction::Right);
  QCOMPARE(move->dirV, Direction::NoDirection);
  QCOMPARE(move->monitor, 0);
  QCOMPARE(move->x, 1919);
  QCOMPARE(move->y, 500);

  // moves within a monitor are unchanged
  move = arrangement.move("laptop", 3000, 1200, 10, 100);
  QVERIFY(move.has_value());
  QVERIFY(!move->leftMonitors());
  QCOMPARE(move->monitor, 1);
  QCOMPARE(move->x, 3010);
  QCOMPARE(move->y, 1300);

  QVERIFY(!arrangement.move("unknown", 0, 0, 1, 1).has_value());
}

void DisplayArrangementTests::move_unmovedMatchesOs()
{
  DisplayArrangement arrangement;
  arrangement.setComputer("laptop", 100, 100, kLaptop);

  // across the seam onto the external display, overshoot kept, as the OS does
  auto move = arrangement.move("laptop", 1915, 500, 10, 0);
  QVERIFY(move.has_value());
  QVERIFY(!move->leftMonitors());
  QCOMPARE(move->monitor, 1);
  QCOMPARE(move->x, 1925);

  // below the shorter laptop display is outside every monitor: slide along its bottom
  move = arrangement.move("laptop", 500, 1070, 3, 50);
  QVERIFY(move.has_value());
  QCOMPARE(move->dirV, Direction::Bottom);
  QCOMPARE(move->dirH, Direction::NoDirection);
  QCOMPARE(move->x, 503);
  QCOMPARE(move->y, 1079);
}

void DisplayArrangementTests::neighbor_crossesGapToOwnMovedMonitor()
{
  DisplayArrangement arrangement;
  arrangement.setComputer("laptop", 0, 0, kLaptop, externalOnLeft(100));
  arrangement.setComputer("pc", 1920, 0, kSingle);

  // left across the gap to our own external display, inset like any other entry
  const auto own = arrangement.findNeighbor("laptop", Direction::Left, 0, 500, {{"laptop", 4}, {"pc", 0}});
  QVERIFY(own.has_value());
  QCOMPARE(own->computer, "laptop");
  QCOMPARE(own->monitor, 1);
  QCOMPARE(own->x, 1920 + 2560 - 1 - 4);
  QCOMPARE(own->y, 500);

  // right from the laptop display reaches the pc now that the external display is out of the way
  const auto pc = arrangement.findNeighbor("laptop", Direction::Right, 1919, 500, {{"laptop", 0}, {"pc", 0}});
  QVERIFY(pc.has_value());
  QCOMPARE(pc->computer, "pc");
  QCOMPARE(pc->x, 0);

  // and from the pc, back left onto the laptop display, not the external one
  const auto back = arrangement.findNeighbor("pc", Direction::Left, 0, 500, {{"laptop", 0}});
  QVERIFY(back.has_value());
  QCOMPARE(back->monitor, 0);
  QCOMPARE(back->x, 1919);
}

void DisplayArrangementTests::neighbor_entersMovedMonitorInOsCoordinates()
{
  DisplayArrangement arrangement;
  // the external display moved down by 200 relative to the laptop display
  arrangement.setComputer("laptop", 0, 0, kLaptop, {{1920, 0, 2560, 1440, 0, 200}});
  arrangement.setComputer("pc", 4480, 0, kSingle);

  const auto target = arrangement.findNeighbor("pc", Direction::Left, 0, 700, {{"laptop", 0}});
  QVERIFY(target.has_value());
  QCOMPARE(target->computer, "laptop");
  QCOMPARE(target->monitor, 1);
  QCOMPARE(target->x, 4479);
  QCOMPARE(target->y, 500);

  // above the moved display, the laptop display behind it is level instead
  const auto behind = arrangement.findNeighbor("pc", Direction::Left, 0, 100, {{"laptop", 0}});
  QVERIFY(behind.has_value());
  QCOMPARE(behind->monitor, 0);
  QCOMPARE(behind->x, 1919);
  QCOMPARE(behind->y, 100);
}

QTEST_MAIN(DisplayArrangementTests)

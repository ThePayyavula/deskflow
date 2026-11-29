/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DisplayArrangementViewTests.h"

#include "gui/widgets/DisplayArrangementView.h"

#include <QSignalSpy>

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

enum
{
  Desk = 0,
  Laptop = 1
};

bool anyOverlap(const QList<ArrangedComputer> &computers)
{
  QList<QRect> all;
  for (const auto &c : computers) {
    all.append(c.canvasMonitors());
  }
  for (int i = 0; i < all.size(); ++i) {
    for (int j = i + 1; j < all.size(); ++j) {
      if (all[i].intersects(all[j])) {
        return true;
      }
    }
  }
  return false;
}

} // namespace

void DisplayArrangementViewTests::init()
{
  m_view = new DisplayArrangementView;
  m_view->resize(800, 400);
  // a desk display, and a laptop to its right whose OS puts a large external display on the laptop's right
  m_view->setComputers(
      {computer("desk", {{0, 0, 2560, 1440}}, {0, 0}, true),
       computer("laptop", {{0, 0, 1920, 1080}, {1920, 0, 2560, 1440}}, {2560, 0})}
  );
  m_view->show();
  QVERIFY(QTest::qWaitForWindowExposed(m_view));
}

void DisplayArrangementViewTests::cleanup()
{
  delete m_view;
  m_view = nullptr;
}

QPoint DisplayArrangementViewTests::centreOf(int computer, int monitor) const
{
  return m_view->toView(m_view->computers()[computer].canvasMonitors()[monitor]).center().toPoint();
}

void DisplayArrangementViewTests::drag(QPoint from, QPoint to, Qt::KeyboardModifiers modifiers)
{
  QTest::mousePress(m_view, Qt::LeftButton, modifiers, from);
  // a few steps, like a real drag
  for (int step = 1; step <= 4; ++step) {
    QTest::mouseMove(m_view, from + (to - from) * step / 4);
  }
  QTest::mouseRelease(m_view, Qt::LeftButton, modifiers, to);
}

void DisplayArrangementViewTests::drag_movesOnlyThatDisplay()
{
  QSignalSpy changed(m_view, &DisplayArrangementView::arrangementChanged);
  // drag the external display down below the laptop's own display
  const auto from = centreOf(Laptop, 1);
  const auto to = from + (centreOf(Laptop, 0) - from) + QPoint(0, 120);
  drag(from, to);

  const auto &laptop = m_view->computers()[Laptop];
  QCOMPARE(laptop.position, QPoint(2560, 0));
  QCOMPARE(laptop.monitorOffset(0), QPoint());
  QVERIFY(laptop.monitorOffset(1) != QPoint());
  QVERIFY(laptop.hasMovedMonitors());
  QCOMPARE(m_view->computers()[Desk].position, QPoint(0, 0));
  QVERIFY(!anyOverlap(m_view->computers()));
  QCOMPARE(changed.count(), 1);
}

void DisplayArrangementViewTests::shiftDrag_movesWholeComputer()
{
  const auto from = centreOf(Laptop, 1);
  drag(from, from + QPoint(0, 60), Qt::ShiftModifier);

  const auto &laptop = m_view->computers()[Laptop];
  QVERIFY(laptop.position.y() > 0);
  QVERIFY(laptop.monitorOffsets.empty());
}

void DisplayArrangementViewTests::drag_singleDisplayMovesComputer()
{
  const auto from = centreOf(Desk, 0);
  drag(from, from + QPoint(0, 60));

  const auto &desk = m_view->computers()[Desk];
  QVERIFY(desk.position.y() > 0);
  QVERIFY(desk.monitorOffsets.empty());
}

void DisplayArrangementViewTests::drop_onAnotherDisplayIsPushedClear()
{
  // drop the laptop's own display straight onto the desk display
  drag(centreOf(Laptop, 0), centreOf(Desk, 0));
  QVERIFY(m_view->computers()[Laptop].monitorOffset(0) != QPoint());
  QVERIFY(!anyOverlap(m_view->computers()));
}

void DisplayArrangementViewTests::arrows_nudgeDisplayAndCtrlNudgesComputer()
{
  QTest::mouseClick(m_view, Qt::LeftButton, Qt::NoModifier, centreOf(Laptop, 1));
  QTest::keyClick(m_view, Qt::Key_Down);
  QCOMPARE(m_view->computers()[Laptop].monitorOffset(1), QPoint(0, 10));
  QCOMPARE(m_view->computers()[Laptop].position, QPoint(2560, 0));

  QTest::keyClick(m_view, Qt::Key_Down, Qt::ControlModifier);
  QCOMPARE(m_view->computers()[Laptop].position, QPoint(2560, 10));
  QCOMPARE(m_view->computers()[Laptop].monitorOffset(1), QPoint(0, 10));
}

void DisplayArrangementViewTests::restore_putsDisplaysBack()
{
  drag(centreOf(Laptop, 1), centreOf(Laptop, 1) + QPoint(0, 150));
  QVERIFY(m_view->computers()[Laptop].hasMovedMonitors());

  QSignalSpy changed(m_view, &DisplayArrangementView::arrangementChanged);
  m_view->restoreLayout(Laptop);
  QVERIFY(!m_view->computers()[Laptop].hasMovedMonitors());
  QVERIFY(m_view->computers()[Laptop].monitorOffsets.empty());
  QVERIFY(!anyOverlap(m_view->computers()));
  QCOMPARE(changed.count(), 1);
}

QTEST_MAIN(DisplayArrangementViewTests)

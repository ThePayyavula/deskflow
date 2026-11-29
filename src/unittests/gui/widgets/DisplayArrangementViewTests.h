/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <QTest>

class DisplayArrangementView;

class DisplayArrangementViewTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void init();
  void cleanup();
  void drag_movesOnlyThatDisplay();
  void shiftDrag_movesWholeComputer();
  void drag_singleDisplayMovesComputer();
  void drop_onAnotherDisplayIsPushedClear();
  void arrows_nudgeDisplayAndCtrlNudgesComputer();
  void restore_putsDisplaysBack();

private:
  // view coordinates of the centre of a computer's display
  QPoint centreOf(int computer, int monitor) const;
  void drag(QPoint from, QPoint to, Qt::KeyboardModifiers modifiers = Qt::NoModifier);

  DisplayArrangementView *m_view = nullptr;
};

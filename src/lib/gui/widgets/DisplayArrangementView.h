/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "gui/config/DisplayLayout.h"

#include <QWidget>

/**
 * @brief Canvas showing every computer's displays, dragged to match the desk.
 *
 * Each computer's monitors keep the layout its OS gives them and move as one
 * group. Groups snap against each other's edges and are pushed apart if dropped
 * on top of one another. Arrow keys nudge the selected computer.
 */
class DisplayArrangementView : public QWidget
{
  Q_OBJECT

public:
  explicit DisplayArrangementView(QWidget *parent = nullptr);

  void setComputers(const QList<deskflow::gui::ArrangedComputer> &computers);
  [[nodiscard]] const QList<deskflow::gui::ArrangedComputer> &computers() const
  {
    return m_computers;
  }

  //! Live update of one computer's displays; its position is kept
  void updateMonitors(const QString &name, const QList<QRect> &monitors, int primaryIndex);

  //! Replace every position, e.g. when rebuilding from the grid
  void setPositions(const QList<QPoint> &positions);

  [[nodiscard]] QSize sizeHint() const override;
  [[nodiscard]] QSize minimumSizeHint() const override;

Q_SIGNALS:
  void arrangementChanged();

protected:
  void paintEvent(QPaintEvent *event) override;
  void resizeEvent(QResizeEvent *event) override;
  void mousePressEvent(QMouseEvent *event) override;
  void mouseMoveEvent(QMouseEvent *event) override;
  void mouseReleaseEvent(QMouseEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;
  void changeEvent(QEvent *event) override;
  bool event(QEvent *event) override;

private:
  struct HitResult
  {
    int computer = -1;
    int monitor = -1;
  };

  void fitToView();
  [[nodiscard]] QRectF toView(const QRect &canvasRect) const;
  [[nodiscard]] HitResult hitTest(const QPointF &viewPos) const;
  [[nodiscard]] QColor colorFor(int index) const;
  void moveSelected(QPoint position, bool snap);
  void finishMove();

  QList<deskflow::gui::ArrangedComputer> m_computers;
  int m_selected = -1;

  // canvas to view transform: view = canvas * m_scale + m_offset
  double m_scale = 0.05;
  QPointF m_offset;

  bool m_dragging = false;
  QPointF m_dragStartView;
  QPoint m_dragStartPosition;
};

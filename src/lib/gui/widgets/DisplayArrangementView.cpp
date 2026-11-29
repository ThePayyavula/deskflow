/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DisplayArrangementView.h"

#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include <algorithm>
#include <array>
#include <cmath>

using namespace deskflow::gui;

namespace {

constexpr int kMargin = 24;
// how close, in view pixels, an edge has to come before it snaps
constexpr int kSnapDistance = 10;
constexpr int kNudge = 10;
constexpr int kBigNudge = 100;

// distinct hues that stay readable on light and dark palettes
constexpr std::array<int, 7> kHues = {212, 28, 160, 275, 345, 95, 48};

bool isDark(const QPalette &palette)
{
  return palette.color(QPalette::Window).lightness() < 128;
}

QString resolutionText(const QRect &m)
{
  //: width and height of a display in pixels, e.g. 2560 × 1440
  return DisplayArrangementView::tr("%1 × %2").arg(m.width()).arg(m.height());
}

QString compactResolutionText(const QRect &m)
{
  //: width and height of a display in pixels without spacing, for small displays, e.g. 1512×982
  return DisplayArrangementView::tr("%1×%2").arg(m.width()).arg(m.height());
}

// does the display share an edge with another of the same computer's displays?
bool touchesSibling(const QList<QRect> &monitors, int index)
{
  const auto &a = monitors[index];
  const auto spansMeet = [](int a0, int a1, int b0, int b1) { return a0 < b1 && b0 < a1; };
  for (int i = 0; i < monitors.size(); ++i) {
    if (i == index) {
      continue;
    }
    const auto &b = monitors[i];
    const int aRight = a.x() + a.width();
    const int aBottom = a.y() + a.height();
    const int bRight = b.x() + b.width();
    const int bBottom = b.y() + b.height();
    const bool sideBySide = (aRight == b.x() || bRight == a.x()) && spansMeet(a.y(), aBottom, b.y(), bBottom);
    const bool stacked = (aBottom == b.y() || bBottom == a.y()) && spansMeet(a.x(), aRight, b.x(), bRight);
    if (sideBySide || stacked) {
      return true;
    }
  }
  return false;
}

} // namespace

DisplayArrangementView::DisplayArrangementView(QWidget *parent) : QWidget(parent)
{
  setFocusPolicy(Qt::StrongFocus);
  setMouseTracking(true);
  setAttribute(Qt::WA_Hover);
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  setAccessibleName(tr("Display arrangement"));
}

QSize DisplayArrangementView::sizeHint() const
{
  return {560, 320};
}

QSize DisplayArrangementView::minimumSizeHint() const
{
  return {320, 200};
}

void DisplayArrangementView::setComputers(const QList<ArrangedComputer> &computers)
{
  const QString selectedName = (m_selected >= 0 && m_selected < m_computers.size()) ? m_computers[m_selected].name : "";
  m_computers = computers;
  m_selected = -1;
  for (int i = 0; i < m_computers.size(); ++i) {
    if (m_computers[i].name == selectedName) {
      m_selected = i;
    }
  }
  if (m_selected < 0 || m_selectedMonitor >= m_computers[m_selected].monitors.size()) {
    m_selectedMonitor = -1;
  }
  m_dragging = false;
  fitToView();
  update();
}

void DisplayArrangementView::updateMonitors(const QString &name, const QList<QRect> &monitors, int primaryIndex)
{
  for (int i = 0; i < m_computers.size(); ++i) {
    auto &computer = m_computers[i];
    if (computer.name != name || monitors.isEmpty()) {
      continue;
    }
    if (computer.monitors == monitors && computer.primaryIndex == primaryIndex && computer.hasMonitorInfo) {
      return;
    }
    computer.monitors = monitors;
    computer.primaryIndex = primaryIndex;
    computer.hasMonitorInfo = true;
    if (i == m_selected && m_selectedMonitor >= monitors.size()) {
      m_selectedMonitor = -1;
    }
    if (!m_dragging) {
      fitToView();
    }
    update();
    return;
  }
}

void DisplayArrangementView::setPositions(const QList<QPoint> &positions)
{
  for (int i = 0; i < m_computers.size() && i < positions.size(); ++i) {
    m_computers[i].position = positions[i];
  }
  fitToView();
  update();
  Q_EMIT arrangementChanged();
}

void DisplayArrangementView::fitToView()
{
  QRect bounds;
  for (const auto &computer : std::as_const(m_computers)) {
    for (const auto &m : computer.canvasMonitors()) {
      bounds = bounds.united(m);
    }
  }
  if (bounds.isEmpty()) {
    m_scale = 0.05;
    m_offset = QPointF(width() / 2.0, height() / 2.0);
    return;
  }

  // leave room around the edges so a computer can be dragged outwards before the view refits
  const double availableWidth = std::max(1, width() - 2 * kMargin);
  const double availableHeight = std::max(1, height() - 2 * kMargin);
  m_scale = std::min(availableWidth / bounds.width(), availableHeight / bounds.height()) * 0.85;
  const QPointF centre = QRectF(bounds).center();
  m_offset = QPointF(width() / 2.0, height() / 2.0) - centre * m_scale;
}

QRectF DisplayArrangementView::toView(const QRect &canvasRect) const
{
  return {
      canvasRect.x() * m_scale + m_offset.x(), canvasRect.y() * m_scale + m_offset.y(), canvasRect.width() * m_scale,
      canvasRect.height() * m_scale
  };
}

DisplayArrangementView::HitResult DisplayArrangementView::hitTest(const QPointF &viewPos) const
{
  // topmost first: the selected computer is painted last
  QList<int> order;
  for (int i = 0; i < m_computers.size(); ++i) {
    if (i != m_selected) {
      order.prepend(i);
    }
  }
  if (m_selected >= 0) {
    order.prepend(m_selected);
  }

  for (const int i : order) {
    const auto monitors = m_computers[i].canvasMonitors();
    for (int m = 0; m < monitors.size(); ++m) {
      if (toView(monitors[m]).contains(viewPos)) {
        return {i, m};
      }
    }
  }
  return {};
}

QColor DisplayArrangementView::colorFor(int index) const
{
  const int hue = kHues[static_cast<std::size_t>(index) % kHues.size()];
  return isDark(palette()) ? QColor::fromHsl(hue, 90, 70) : QColor::fromHsl(hue, 150, 218);
}

void DisplayArrangementView::paintEvent(QPaintEvent *)
{
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  const auto &pal = palette();
  const bool dark = isDark(pal);

  // canvas
  const QRectF canvas = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
  painter.setPen(QPen(pal.color(QPalette::Mid), 1));
  painter.setBrush(pal.color(QPalette::Base));
  painter.drawRoundedRect(canvas, 6, 6);

  if (m_computers.isEmpty()) {
    painter.setPen(pal.color(QPalette::PlaceholderText));
    painter.drawText(rect(), Qt::AlignCenter, tr("Add computers on the Computers tab to arrange their displays."));
    return;
  }

  // paint the selected computer last so it sits on top while dragging
  QList<int> order;
  for (int i = 0; i < m_computers.size(); ++i) {
    if (i != m_selected) {
      order.append(i);
    }
  }
  if (m_selected >= 0) {
    order.append(m_selected);
  }

  QFont nameFont = font();
  nameFont.setBold(true);
  QFont detailFont = font();
  detailFont.setPointSizeF(std::max(7.0, font().pointSizeF() - 1.5));
  const QColor textColor = dark ? QColor::fromHsl(0, 0, 235) : QColor::fromHsl(0, 0, 30);

  for (const int i : order) {
    const auto &computer = m_computers[i];
    const bool selected = (i == m_selected);
    const QColor fill = colorFor(i);
    const QColor edge = dark ? fill.lighter(150) : fill.darker(150);
    const auto monitors = computer.canvasMonitors();

    // the largest display carries the computer's name
    int labelIndex = 0;
    for (int m = 1; m < monitors.size(); ++m) {
      const auto area = [](const QRect &rect) { return static_cast<qint64>(rect.width()) * rect.height(); };
      if (area(monitors[m]) > area(monitors[labelIndex])) {
        labelIndex = m;
      }
    }

    for (int m = 0; m < monitors.size(); ++m) {
      // a small gap keeps touching displays visibly separate
      const QRectF r = toView(monitors[m]).adjusted(1.5, 1.5, -1.5, -1.5);
      if (r.width() < 2 || r.height() < 2) {
        continue;
      }

      QColor body = fill;
      QPen pen(edge, 1.2);
      if (!computer.hasMonitorInfo) {
        body.setAlpha(110);
        pen.setStyle(Qt::DashLine);
      }
      if (selected) {
        // the selected display stands out; the rest of its computer is outlined more lightly
        const bool selectedMonitor = (m_selectedMonitor < 0 || m == m_selectedMonitor);
        pen = QPen(pal.color(QPalette::Highlight), selectedMonitor ? 2.2 : 1.2);
      }
      painter.setPen(pen);
      painter.setBrush(body);
      painter.drawRoundedRect(r, 4, 4);

      const bool primary = (m == computer.primaryIndex);
      if (primary && computer.hasMonitorInfo && r.height() > 20) {
        // a menu bar strip marks the primary display, as OS display settings do
        QPainterPath clip;
        clip.addRoundedRect(r, 4, 4);
        painter.save();
        painter.setClipPath(clip);
        painter.fillRect(QRectF(r.left(), r.top(), r.width(), std::min(6.0, r.height() / 8)), edge);
        painter.restore();
      }

      // labels: the name goes on the computer's largest display where it has the most room; lower priority
      // lines are shortened, then dropped, rather than cut mid-word when a display is small
      const QRectF textRect = r.adjusted(4, 8, -4, -4);
      const int textWidth = static_cast<int>(textRect.width());
      struct Line
      {
        QStringList variants; // longest first
        const QFont *font;
        int priority; // higher is dropped first
      };
      QList<Line> lines;
      // a display moved away from the rest of its computer is named too, so it is clear whose it is
      const bool detached = (m != labelIndex && !touchesSibling(monitors, m));
      if (m == labelIndex) {
        lines.append({{computer.name}, &nameFont, 0});
        if (computer.isServer) {
          lines.append({{tr("This computer"), tr("This PC")}, &detailFont, 2});
        }
      } else if (detached) {
        lines.append({{computer.name}, &nameFont, 1});
      }
      if (computer.hasMonitorInfo) {
        lines.append(
            {{resolutionText(computer.monitors[m]), compactResolutionText(computer.monitors[m])},
             &detailFont,
             detached ? 2 : 1}
        );
      } else {
        lines.append({{tr("Not connected yet"), tr("Not connected"), tr("Offline")}, &detailFont, 1});
      }

      // pick the longest variant that fits; a detail line with none that fits is dropped
      QList<QPair<QString, const QFont *>> shown;
      QList<int> priorities;
      for (const auto &line : lines) {
        const QFontMetrics metrics(*line.font);
        QString chosen;
        for (const auto &variant : line.variants) {
          if (metrics.horizontalAdvance(variant) <= textWidth) {
            chosen = variant;
            break;
          }
        }
        if (chosen.isEmpty() && line.priority == 0) {
          chosen = metrics.elidedText(line.variants.first(), Qt::ElideRight, textWidth);
        }
        if (!chosen.isEmpty()) {
          shown.append({chosen, line.font});
          priorities.append(line.priority);
        }
      }

      auto heightOf = [&shown] {
        double total = 0;
        for (const auto &line : shown) {
          total += QFontMetrics(*line.second).height();
        }
        return total;
      };
      while (!shown.isEmpty() && heightOf() > textRect.height()) {
        const auto worst = std::ranges::max_element(priorities) - priorities.begin();
        shown.removeAt(worst);
        priorities.removeAt(worst);
      }

      painter.setPen(textColor);
      double y = textRect.center().y() - heightOf() / 2;
      for (const auto &[text, lineFont] : shown) {
        const QFontMetrics metrics(*lineFont);
        painter.setFont(*lineFont);
        painter.drawText(
            QRectF(textRect.left(), y, textRect.width(), metrics.height()), Qt::AlignHCenter | Qt::AlignVCenter, text
        );
        y += metrics.height();
      }
    }
  }
}

void DisplayArrangementView::resizeEvent(QResizeEvent *event)
{
  QWidget::resizeEvent(event);
  if (!m_dragging) {
    fitToView();
  }
}

void DisplayArrangementView::changeEvent(QEvent *event)
{
  QWidget::changeEvent(event);
  if (event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange) {
    update();
  }
}

void DisplayArrangementView::mousePressEvent(QMouseEvent *event)
{
  if (event->button() != Qt::LeftButton && event->button() != Qt::RightButton) {
    QWidget::mousePressEvent(event);
    return;
  }
  const auto hit = hitTest(event->position());
  m_selected = hit.computer;
  m_selectedMonitor = hit.monitor;
  if (m_selected >= 0 && event->button() == Qt::LeftButton) {
    m_dragging = true;
    m_movingComputer = movesWholeComputer(event->modifiers(), Qt::ShiftModifier);
    m_dragStartView = event->position();
    m_dragStartPosition =
        m_movingComputer ? m_computers[m_selected].position : m_computers[m_selected].monitorOffset(m_selectedMonitor);
    setCursor(Qt::ClosedHandCursor);
  }
  update();
}

void DisplayArrangementView::mouseMoveEvent(QMouseEvent *event)
{
  if (!m_dragging || m_selected < 0) {
    setCursor(hitTest(event->position()).computer >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
    return;
  }
  const QPointF delta = (event->position() - m_dragStartView) / m_scale;
  const QPoint proposed = m_dragStartPosition + QPoint(qRound(delta.x()), qRound(delta.y()));
  // holding Alt places freely, without snapping
  const bool snap = !(event->modifiers() & Qt::AltModifier);
  if (m_movingComputer) {
    moveSelected(proposed, snap);
  } else {
    moveSelectedMonitor(proposed, snap);
  }
}

void DisplayArrangementView::mouseReleaseEvent(QMouseEvent *event)
{
  if (event->button() != Qt::LeftButton || !m_dragging) {
    QWidget::mouseReleaseEvent(event);
    return;
  }
  m_dragging = false;
  setCursor(Qt::OpenHandCursor);
  finishMove();
}

void DisplayArrangementView::keyPressEvent(QKeyEvent *event)
{
  if (m_computers.isEmpty()) {
    QWidget::keyPressEvent(event);
    return;
  }

  if (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab) {
    QWidget::keyPressEvent(event);
    return;
  }

  // space or enter steps through every display in turn, so the canvas works without a mouse
  if (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
    if (m_selected >= 0 && m_selectedMonitor + 1 < m_computers[m_selected].monitors.size()) {
      ++m_selectedMonitor;
    } else {
      m_selected = (m_selected + 1) % static_cast<int>(m_computers.size());
      m_selectedMonitor = 0;
    }
    update();
    return;
  }

  const int step = (event->modifiers() & Qt::ShiftModifier) ? kBigNudge : kNudge;
  QPoint delta;
  switch (event->key()) {
  case Qt::Key_Left:
    delta = {-step, 0};
    break;
  case Qt::Key_Right:
    delta = {step, 0};
    break;
  case Qt::Key_Up:
    delta = {0, -step};
    break;
  case Qt::Key_Down:
    delta = {0, step};
    break;
  default:
    QWidget::keyPressEvent(event);
    return;
  }
  if (m_selected < 0) {
    m_selected = 0;
    m_selectedMonitor = 0;
  }
  m_movingComputer = movesWholeComputer(event->modifiers(), Qt::ControlModifier);
  if (m_movingComputer) {
    moveSelected(m_computers[m_selected].position + delta, false);
  } else {
    moveSelectedMonitor(m_computers[m_selected].monitorOffset(m_selectedMonitor) + delta, false);
  }
  finishMove();
}

void DisplayArrangementView::contextMenuEvent(QContextMenuEvent *event)
{
  const int computer = event->reason() == QContextMenuEvent::Mouse ? hitTest(event->pos()).computer : m_selected;
  if (computer < 0 || !m_computers[computer].hasMovedMonitors()) {
    QWidget::contextMenuEvent(event);
    return;
  }
  QMenu menu(this);
  const auto *restore = menu.addAction(
      //: puts a computer's displays back where its operating system has them relative to each other
      tr("Restore %1's display layout").arg(m_computers[computer].name)
  );
  const QPoint at = event->reason() == QContextMenuEvent::Mouse
                        ? event->globalPos()
                        : mapToGlobal(toView(m_computers[computer].canvasMonitors().first()).center().toPoint());
  if (menu.exec(at) == restore) {
    restoreLayout(computer);
  }
}

bool DisplayArrangementView::event(QEvent *event)
{
  if (event->type() == QEvent::ToolTip) {
    const auto *help = static_cast<QHelpEvent *>(event);
    const auto hit = hitTest(help->pos());
    if (hit.computer < 0) {
      QToolTip::hideText();
      event->ignore();
      return true;
    }
    const auto &computer = m_computers[hit.computer];
    QString text;
    if (!computer.hasMonitorInfo) {
      text = tr("%1\nDisplays are shown once this computer connects.").arg(computer.name);
    } else {
      const auto &m = computer.monitors[hit.monitor];
      text = tr("%1, display %2 of %3\n%4 at %5, %6%7")
                 .arg(computer.name)
                 .arg(hit.monitor + 1)
                 .arg(computer.monitors.size())
                 .arg(resolutionText(m))
                 .arg(m.x())
                 .arg(m.y())
                 .arg(hit.monitor == computer.primaryIndex ? tr(" (main)") : QString());
    }
    QToolTip::showText(help->globalPos(), text, this);
    return true;
  }
  return QWidget::event(event);
}

bool DisplayArrangementView::movesWholeComputer(
    Qt::KeyboardModifiers modifiers, Qt::KeyboardModifier wholeModifier
) const
{
  // a computer with one display, or one that has not reported its displays, has nothing to move apart
  const auto &computer = m_computers[m_selected];
  return (modifiers & wholeModifier) || m_selectedMonitor < 0 || computer.monitors.size() < 2 ||
         !computer.hasMonitorInfo;
}

void DisplayArrangementView::moveSelected(QPoint position, bool snap)
{
  if (m_selected < 0) {
    return;
  }
  if (snap) {
    const int threshold = std::max(1, static_cast<int>(std::lround(kSnapDistance / m_scale)));
    position = snapPosition(m_computers, m_selected, position, threshold);
  }
  m_computers[m_selected].position = position;
  update();
}

void DisplayArrangementView::moveSelectedMonitor(QPoint offset, bool snap)
{
  if (m_selected < 0 || m_selectedMonitor < 0) {
    return;
  }
  if (snap) {
    const int threshold = std::max(1, static_cast<int>(std::lround(kSnapDistance / m_scale)));
    offset = snapMonitorOffset(m_computers, m_selected, m_selectedMonitor, offset, threshold);
  }
  m_computers[m_selected].setMonitorOffset(m_selectedMonitor, offset);
  update();
}

void DisplayArrangementView::finishMove()
{
  if (m_selected < 0) {
    return;
  }
  auto &computer = m_computers[m_selected];
  if (m_movingComputer || m_selectedMonitor < 0) {
    computer.position = resolveOverlap(m_computers, m_selected, computer.position);
  } else {
    computer.setMonitorOffset(
        m_selectedMonitor,
        resolveMonitorOverlap(m_computers, m_selected, m_selectedMonitor, computer.monitorOffset(m_selectedMonitor))
    );
  }
  fitToView();
  update();
  Q_EMIT arrangementChanged();
}

void DisplayArrangementView::restoreLayout(int index)
{
  auto &computer = m_computers[index];
  computer.resetMonitorOffsets();
  computer.position = resolveOverlap(m_computers, index, computer.position);
  fitToView();
  update();
  Q_EMIT arrangementChanged();
}

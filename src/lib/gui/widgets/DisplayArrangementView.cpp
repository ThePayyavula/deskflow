/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DisplayArrangementView.h"

#include <QHelpEvent>
#include <QKeyEvent>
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
  m_dragging = false;
  fitToView();
  update();
}

void DisplayArrangementView::updateMonitors(const QString &name, const QList<QRect> &monitors, int primaryIndex)
{
  for (auto &computer : m_computers) {
    if (computer.name != name || monitors.isEmpty()) {
      continue;
    }
    if (computer.monitors == monitors && computer.primaryIndex == primaryIndex && computer.hasMonitorInfo) {
      return;
    }
    computer.monitors = monitors;
    computer.primaryIndex = primaryIndex;
    computer.hasMonitorInfo = true;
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
        pen = QPen(pal.color(QPalette::Highlight), 2.2);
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

      // labels, dropped when the display is too small to hold them
      const QRectF textRect = r.adjusted(6, 8, -6, -4);
      painter.setPen(textColor);
      QStringList lines;
      QList<const QFont *> fonts;
      if (primary) {
        lines << computer.name;
        fonts << &nameFont;
        if (computer.isServer) {
          lines << tr("This computer");
          fonts << &detailFont;
        }
      }
      lines << (computer.hasMonitorInfo ? resolutionText(computer.monitors[m]) : tr("Not connected yet"));
      fonts << &detailFont;

      double needed = 0;
      for (const auto *f : fonts) {
        needed += QFontMetrics(*f).height();
      }
      while (!lines.isEmpty() && needed > textRect.height()) {
        needed -= QFontMetrics(*fonts.last()).height();
        lines.removeLast();
        fonts.removeLast();
      }
      double y = textRect.center().y() - needed / 2;
      for (int l = 0; l < lines.size(); ++l) {
        const QFontMetrics metrics(*fonts[l]);
        painter.setFont(*fonts[l]);
        const QString text = metrics.elidedText(lines[l], Qt::ElideRight, static_cast<int>(textRect.width()));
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
  if (event->button() != Qt::LeftButton) {
    QWidget::mousePressEvent(event);
    return;
  }
  const auto hit = hitTest(event->position());
  m_selected = hit.computer;
  if (m_selected >= 0) {
    m_dragging = true;
    m_dragStartView = event->position();
    m_dragStartPosition = m_computers[m_selected].position;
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
  moveSelected(proposed, !(event->modifiers() & Qt::AltModifier));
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

  // space or enter cycles the selection, so the canvas works without a mouse
  if (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
    m_selected = (m_selected + 1) % static_cast<int>(m_computers.size());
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
  }
  moveSelected(m_computers[m_selected].position + delta, false);
  finishMove();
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

void DisplayArrangementView::finishMove()
{
  if (m_selected < 0) {
    return;
  }
  auto &computer = m_computers[m_selected];
  computer.position = resolveOverlap(m_computers, m_selected, computer.position);
  fitToView();
  update();
  Q_EMIT arrangementChanged();
}

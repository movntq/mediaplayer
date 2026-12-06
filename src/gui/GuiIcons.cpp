#include "StdPrelude.h"
#include "GuiIcons.h"
#include <QPainter>
#include <QPixmap>
#include <QPainterPath>
#include <QRectF>
#include <QColor>

namespace mp::gui {
QIcon makeIcon(IconKind kind) {
  QIcon icon;
  for (int size : {16, 32, 64}) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const double u = size / 64.0;
    if (kind == IconKind::App) {
      p.setBrush(QColor(38, 132, 196));
      p.setPen(Qt::NoPen);
      p.drawRoundedRect(QRectF(2 * u, 2 * u, 60 * u, 60 * u), 12 * u, 12 * u);
      p.setBrush(Qt::white);
      QPainterPath tri;
      tri.moveTo(24 * u, 18 * u); tri.lineTo(24 * u, 46 * u); tri.lineTo(48 * u, 32 * u);
      tri.closeSubpath();
      p.drawPath(tri);
    } else {
      p.setBrush(QColor(200, 210, 220));
      p.setPen(Qt::NoPen);
      switch (kind) {
      case IconKind::Play: {
        QPainterPath t; t.moveTo(18 * u, 12 * u); t.lineTo(18 * u, 52 * u); t.lineTo(52 * u, 32 * u);
        t.closeSubpath(); p.drawPath(t); break;
      }
      case IconKind::Pause:
        p.drawRect(QRectF(16 * u, 12 * u, 12 * u, 40 * u));
        p.drawRect(QRectF(36 * u, 12 * u, 12 * u, 40 * u)); break;
      case IconKind::Stop: p.drawRect(QRectF(14 * u, 14 * u, 36 * u, 36 * u)); break;
      case IconKind::Prev:
        p.drawRect(QRectF(12 * u, 12 * u, 6 * u, 40 * u));
        { QPainterPath t; t.moveTo(52 * u, 12 * u); t.lineTo(52 * u, 52 * u); t.lineTo(22 * u, 32 * u);
          t.closeSubpath(); p.drawPath(t); } break;
      case IconKind::Next:
        p.drawRect(QRectF(46 * u, 12 * u, 6 * u, 40 * u));
        { QPainterPath t; t.moveTo(12 * u, 12 * u); t.lineTo(12 * u, 52 * u); t.lineTo(42 * u, 32 * u);
          t.closeSubpath(); p.drawPath(t); } break;
      case IconKind::Open:
        p.drawRect(QRectF(8 * u, 20 * u, 48 * u, 32 * u));
        p.drawRect(QRectF(8 * u, 12 * u, 22 * u, 10 * u)); break;
      default: break;
      }
    }
    icon.addPixmap(pm);
  }
  return icon;
}
} // namespace mp::gui
#include "StdPrelude.h"
#include "VisualizationWidget.h"
#include <QPainter>
#include <QPolygonF>
#include <cmath>
import mediaplayer.application;
import mediaplayer.domain;
import mediaplayer.ui;

VisualizationWidget::VisualizationWidget(mp::visualization::VisualizationEngine& engine,
                                         mp::audio::VisualizationTap& tap, QWidget* parent)
    : QWidget(parent), engine_(engine), tap_(tap) {
  setAccessibleName(tr("Audio visualization"));
  setMinimumSize(320, 180);
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  timer_.setInterval(33);
  connect(&timer_, &QTimer::timeout, this, &VisualizationWidget::tick);
  timer_.start();
}

void VisualizationWidget::setClock(const mp::application::IMediaBackend* b,
                                   mp::application::PlaybackState s) {
  backend_ = b; state_ = s;
}

void VisualizationWidget::tick() {
  tap_.snapshot(wave_);
  mp::audio::spectrum(wave_, fft_);
  for (std::size_t i = 0; i < bars_.size(); ++i) {
    float sum = 0;
    for (std::size_t j = 0; j < 8; ++j) sum += fft_[i * 8 + j];
    bars_[i] = sum / 8.f;
  }
  for (std::size_t i = 0; i < waveOut_.size(); ++i) waveOut_[i] = wave_[i * 2];
  double level = 0;
  for (float v : waveOut_) level += static_cast<double>(v) * v;
  level = std::sqrt(level / static_cast<double>(waveOut_.size()));
  mp::visualization::VizInput in;
  in.time = backend_ ? backend_->position() : 0;
  in.duration = backend_ ? backend_->duration() : 0;
  in.level = level;
  in.width = width(); in.height = height();
  in.playing = state_ == mp::domain::PlaybackState::Playing;
  in.waveform = waveOut_;
  in.spectrum = bars_;
  list_ = engine_.render(in);
  update();
}

void VisualizationWidget::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.fillRect(rect(), QColor(18, 18, 20));
  p.setRenderHint(QPainter::Antialiasing);
  for (const auto& c : list_.cmds) {
    const QColor col = QColor::fromRgba(c.rgba);
    switch (c.kind) {
    case mp::visualization::DrawCmd::Kind::Rect:
      p.fillRect(QRectF(c.a, c.b, c.c, c.d), col); break;
    case mp::visualization::DrawCmd::Kind::Ellipse:
      p.setPen(Qt::NoPen); p.setBrush(col);
      p.drawEllipse(QRectF(c.a, c.b, c.c, c.d)); break;
    case mp::visualization::DrawCmd::Kind::Line:
      p.setPen(QPen(col, 1.5)); p.drawLine(QPointF(c.a, c.b), QPointF(c.c, c.d)); break;
    case mp::visualization::DrawCmd::Kind::Polyline: {
      QPolygonF poly;
      for (std::size_t i = 0; i + 1 < c.pts.size(); i += 2)
        poly << QPointF(c.pts[i], c.pts[i + 1]);
      p.setPen(QPen(col, 1.5)); p.setBrush(Qt::NoBrush);
      p.drawPolyline(poly); break;
    }
    }
  }
}

#include "moc_VisualizationWidget.cpp"
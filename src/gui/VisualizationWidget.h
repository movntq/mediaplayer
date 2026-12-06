#pragma once
#include <QWidget>
#include <QTimer>
#include <array>
#ifndef Q_MOC_RUN
import mediaplayer.visualization;
import mediaplayer.audio;
import mediaplayer.application;
import mediaplayer.domain;
#endif

/// @brief Центральная страница визуализаций: 30 FPS, Lua DrawList -> QPainter.
class VisualizationWidget final : public QWidget {
  Q_OBJECT
public:
  VisualizationWidget(mp::visualization::VisualizationEngine& engine,
                      mp::audio::VisualizationTap& tap, QWidget* parent = nullptr);
  void setClock(const mp::application::IMediaBackend* backend,
                mp::application::PlaybackState state);
protected:
  void paintEvent(QPaintEvent*) override;
private:
  void tick();
  mp::visualization::VisualizationEngine& engine_;
  mp::audio::VisualizationTap& tap_;
  const mp::application::IMediaBackend* backend_ = nullptr;
  mp::application::PlaybackState state_ = mp::domain::PlaybackState::Stopped;
  QTimer timer_;
  mp::visualization::DrawList list_;
  std::array<float, 1024> wave_{};
  std::array<float, 512> fft_{};
  std::array<float, 64> bars_{};
  std::array<float, 512> waveOut_{};
};
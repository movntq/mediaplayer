#pragma once
#include <QAudioSink>
#include <QIODevice>
#include <QObject>
#include <QTimer>
#include <atomic>
#include <memory>
#ifndef Q_MOC_RUN
import mediaplayer.application;
import mediaplayer.audio;
import mediaplayer.domain;
#endif

/// @brief Аудиовыход ТОЛЬКО средствами Qt (QAudioSink, pull-mode QIODevice).
/// Потоковая модель: write/writable/processedUSecs/pendingBytes/flush — любой поток;
/// open/close/pause/resume/setVolume — GUI-поток. processedUSecs кэшируется таймером 10 мс.
class PullDevice final : public QIODevice {
  Q_OBJECT
public:
  explicit PullDevice(mp::audio::AudioRingBuffer& ring, QObject* parent = nullptr);
  qint64 readData(char* data, qint64 maxlen) override;
  qint64 writeData(const char*, qint64) override { return -1; }
  qint64 bytesAvailable() const override;
  bool isSequential() const override { return true; }
  void notifyData();
private:
  mp::audio::AudioRingBuffer& ring_;
};

class QtAudioSink final : public QObject, public mp::application::IAudioSink {
  Q_OBJECT
public:
  explicit QtAudioSink(QObject* parent = nullptr);
  ~QtAudioSink() override;
  mp::domain::Result<mp::application::AudioFormat> open(const mp::application::AudioFormat&) override;
  void write(std::span<const std::byte> pcm) override;
  std::size_t writable() const override;
  std::int64_t processedUSecs() const override;
  std::size_t pendingBytes() const override;
  void flush() override;
  void pause() override;
  void resume() override;
  void close() override;
  void setVolume(double linear) override;
private:
  void poll();
  mp::audio::AudioRingBuffer ring_{256 * 1024};
  std::unique_ptr<QAudioSink> sink_;
  PullDevice* device_ = nullptr;
  QTimer pollTimer_;
  std::atomic<std::int64_t> processed_{0}, baseUs_{0};
  std::atomic<std::size_t> pending_{0};
};
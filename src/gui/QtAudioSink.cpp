#include "StdPrelude.h"
#include "QtAudioSink.h"
#include <QAudioFormat>
#include <QMediaDevices>
#include <QAudioDevice>
#include <QMetaObject>
#include <QtGlobal>
import mediaplayer.domain;

using mp::application::AudioFormat;

PullDevice::PullDevice(mp::audio::AudioRingBuffer& ring, QObject* parent)
    : QIODevice(parent), ring_(ring) {}

qint64 PullDevice::readData(char* data, qint64 maxlen) {
  return static_cast<qint64>(
		ring_.read(std::span(reinterpret_cast<std::byte*>(data), static_cast<std::size_t>(maxlen))));
}
qint64 PullDevice::bytesAvailable() const { return static_cast<qint64>(ring_.used()); }
void PullDevice::notifyData() {
  // readyRead — сигнал QIODevice; кросс-поток через queued invoke.
  QMetaObject::invokeMethod(this, "readyRead", Qt::QueuedConnection);
}

QtAudioSink::QtAudioSink(QObject* parent) : QObject(parent) {
	pollTimer_.setInterval(10);
	connect(&pollTimer_, &QTimer::timeout, this, &QtAudioSink::poll);
}
QtAudioSink::~QtAudioSink() { close(); }

mp::domain::Result<AudioFormat> QtAudioSink::open(const AudioFormat& requested) {
  close();
  const QAudioDevice dev = QMediaDevices::defaultAudioOutput();
  if (dev.isNull())
    return mp::domain::fail<AudioFormat>(mp::domain::ErrorCode::Unsupported, "No audio output device");
  QAudioFormat fmt;
  fmt.setSampleRate(requested.sampleRate);
  fmt.setChannelCount(requested.channels);
  fmt.setSampleFormat(QAudioFormat::Int16);
  if (!dev.isFormatSupported(fmt)) {
    fmt = dev.preferredFormat();
    fmt.setSampleFormat(QAudioFormat::Int16);
    if (!dev.isFormatSupported(fmt))
      return mp::domain::fail<AudioFormat>(mp::domain::ErrorCode::Unsupported, "S16 output unsupported");
  }
  sink_ = std::make_unique<QAudioSink>(dev, fmt, this);
  sink_->setBufferSize(fmt.sampleRate() * fmt.channelCount() * 2 / 4); // ~250 мс
  device_ = new PullDevice(ring_, this);
  device_->open(QIODevice::ReadOnly);
  sink_->start(device_);
  if (sink_->error() != QtAudio::NoError) {
    close();
    return mp::domain::fail<AudioFormat>(mp::domain::ErrorCode::Unsupported, "QAudioSink start failed");
  }
  processed_ = 0; baseUs_ = 0; pending_ = 0;
  pollTimer_.start();
  return AudioFormat{fmt.sampleRate(), fmt.channelCount()};
}

void QtAudioSink::write(std::span<const std::byte> pcm) {
  const auto n = ring_.write(pcm);
  if (n > 0 && device_) device_->notifyData();
}
std::size_t QtAudioSink::writable() const { return ring_.capacity() - ring_.used(); }

std::int64_t QtAudioSink::processedUSecs() const {
  const auto v = processed_.load() - baseUs_.load();
  return v > 0 ? v : 0;
}
std::size_t QtAudioSink::pendingBytes() const { return pending_.load(); }

void QtAudioSink::flush() {
  // База часов: сыгранные + сброшенные байты. reset() асинхронен (queued) —
  // точность синхронизации после seek ±30 мс (документировано).
  baseUs_.store(processed_.load() + static_cast<std::int64_t>(pending_.load()));
  ring_.reset();
  if (sink_) QMetaObject::invokeMethod(sink_.get(), "reset", Qt::QueuedConnection);
  pending_ = 0;
}
void QtAudioSink::pause() { if (sink_) sink_->suspend(); }
void QtAudioSink::resume() { if (sink_) sink_->resume(); }
void QtAudioSink::setVolume(double v) { if (sink_) sink_->setVolume(v); }

void QtAudioSink::close() {
  pollTimer_.stop();
  if (sink_) { sink_->reset(); sink_.reset(); }
  if (device_) { device_->close(); device_->deleteLater(); device_ = nullptr; }
  ring_.reset();
}

void QtAudioSink::poll() {
  if (!sink_) return;
  processed_.store(sink_->processedUSecs());
  const auto inDevice = sink_->bufferSize() - sink_->bytesFree();
  pending_.store(ring_.used() + static_cast<std::size_t>(std::max<qsizetype>(0, inDevice)));
}

#include "moc_QtAudioSink.cpp"
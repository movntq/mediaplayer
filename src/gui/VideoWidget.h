#pragma once
#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QOpenGLTexture>
#include <mutex>
#include <memory>
#ifndef Q_MOC_RUN
import mediaplayer.application;
import mediaplayer.video;
#endif

/// @brief Видео через QOpenGLWidget: текстура RGBA + letterbox-квад.
/// present() вызывается video-render потоком; кадр хранится под mutex, аплоад — в paintGL.
class VideoWidget final : public QOpenGLWidget, protected QOpenGLFunctions,
                          public mp::application::IVideoSink {
  Q_OBJECT
public:
  explicit VideoWidget(QWidget* parent = nullptr);
  ~VideoWidget() override;
  void present(mp::video::VideoFramePtr frame) override;
  void clear() override;
signals:
  void fullscreenRequested();
protected:
  void initializeGL() override;
  void paintGL() override;
  void mouseDoubleClickEvent(QMouseEvent*) override;
private:
  std::mutex m_;
  mp::video::VideoFramePtr frame_;
  const void* uploaded_ = nullptr;
  QOpenGLShaderProgram program_;
  QOpenGLBuffer vbo_{QOpenGLBuffer::VertexBuffer};
  GLuint tex_ = 0;
  int texW_ = 0, texH_ = 0;
};
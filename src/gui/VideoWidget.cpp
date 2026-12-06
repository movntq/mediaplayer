#include "StdPrelude.h"
#include "VideoWidget.h"
#include <QMetaObject>
#include <QSurfaceFormat>
import mediaplayer.video;

namespace {
constexpr const char* kVert = R"gl(
#version 120
attribute vec2 pos; attribute vec2 uv; varying vec2 vUv;
void main() { vUv = uv; gl_Position = vec4(pos, 0.0, 1.0); }
)gl";
constexpr const char* kFrag = R"gl(
#version 120
varying vec2 vUv; uniform sampler2D tex;
void main() { gl_FragColor = texture2D(tex, vUv); }
)gl";
} // namespace

VideoWidget::VideoWidget(QWidget* parent) : QOpenGLWidget(parent) {
  setMinimumSize(320, 180);
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  setAccessibleName(tr("Video output"));
  setFocusPolicy(Qt::StrongFocus);
}
VideoWidget::~VideoWidget() {
  makeCurrent();
  if (tex_) glDeleteTextures(1, &tex_);
  doneCurrent();
}

void VideoWidget::present(mp::video::VideoFramePtr frame) {
  { std::lock_guard lk(m_); frame_ = std::move(frame); }
  QMetaObject::invokeMethod(this, "update", Qt::QueuedConnection);
}
void VideoWidget::clear() {
  { std::lock_guard lk(m_); frame_.reset(); uploaded_ = nullptr; }
  QMetaObject::invokeMethod(this, "update", Qt::QueuedConnection);
}

void VideoWidget::initializeGL() {
  initializeOpenGLFunctions();
  program_.addShaderFromSourceCode(QOpenGLShader::Vertex, kVert);
  program_.addShaderFromSourceCode(QOpenGLShader::Fragment, kFrag);
  program_.bindAttributeLocation("pos", 0);
  program_.bindAttributeLocation("uv", 1);
  program_.link();
  vbo_.create();
  vbo_.bind();
  vbo_.allocate(16 * sizeof(float));
  vbo_.release();
  glGenTextures(1, &tex_);
  glBindTexture(GL_TEXTURE_2D, tex_);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);
  glDisable(GL_DEPTH_TEST);
}

void VideoWidget::paintGL() {
  const qreal dpr = devicePixelRatioF();
  glViewport(0, 0, static_cast<GLsizei>(width() * dpr), static_cast<GLsizei>(height() * dpr));
  glClearColor(0.f, 0.f, 0.f, 1.f);
  glClear(GL_COLOR_BUFFER_BIT);
  mp::video::VideoFramePtr frame;
  { std::lock_guard lk(m_); frame = frame_; }
  if (!frame || frame->width <= 0) return;
  glBindTexture(GL_TEXTURE_2D, tex_);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (frame->width != texW_ || frame->height != texH_ || frame.get() != uploaded_) {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, frame->width, frame->height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, frame->rgba.data());
    texW_ = frame->width; texH_ = frame->height; uploaded_ = frame.get();
  }
  const auto r = mp::video::letterbox(frame->width, frame->height, width(), height());
  const auto nx = [&](double x) { return static_cast<float>(x / width() * 2.0 - 1.0); };
  const auto ny = [&](double y) { return static_cast<float>(1.0 - y / height() * 2.0); };
  const float x0 = nx(r.x), x1 = nx(r.x + r.w), y0 = ny(r.y + r.h), y1 = ny(r.y);
  const float verts[16] = {x0, y0, 0, 1, x1, y0, 1, 1, x0, y1, 0, 0, x1, y1, 1, 0};
  program_.bind();
  program_.setUniformValue("tex", 0);
  vbo_.bind();
  vbo_.write(0, verts, sizeof(verts));
  program_.enableAttributeArray(0);
  program_.enableAttributeArray(1);
  program_.setAttributeBuffer(0, GL_FLOAT, 0, 2, 4 * sizeof(float));
  program_.setAttributeBuffer(1, GL_FLOAT, 2 * sizeof(float), 2, 4 * sizeof(float));
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  program_.disableAttributeArray(0);
  program_.disableAttributeArray(1);
  vbo_.release();
  program_.release();
  glBindTexture(GL_TEXTURE_2D, 0);
}

void VideoWidget::mouseDoubleClickEvent(QMouseEvent*) { emit fullscreenRequested(); }

#include "moc_VideoWidget.cpp"
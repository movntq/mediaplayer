#pragma once
#include <QImage>
#include <cstddef>
#include <cstring>
#ifndef Q_MOC_RUN
import mediaplayer.artwork;
#endif
namespace mp::gui {
inline QImage toQImage(const artwork::Image& im) {
  QImage q(im.width, im.height, QImage::Format_RGBA8888);
  for (int y = 0; y < im.height; ++y)
    std::memcpy(q.scanLine(y), im.rgba.data() + std::size_t(y) * std::size_t(im.width) * 4,
                std::size_t(im.width) * 4);
  return q;
}
}
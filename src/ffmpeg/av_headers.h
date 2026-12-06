#pragma once
// Единая точка подключения C API FFmpeg для всех модульных TU.
// (1) C++-обёртки стандартных заголовков — ДО extern "C", чтобы libstdc++
//     получил C++-линковку и не конфликтовал с импортированными модулями.
#include <cassert>
#include <cerrno>
#include <climits>
#include <cinttypes>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
// (2) Сами FFmpeg-заголовки — с C-линковкой.
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
#include <libavutil/error.h>
#include <libavutil/log.h>
#include <libavutil/dict.h>
#include <libavutil/rational.h>
#include <libavutil/mathematics.h>
#include <libavutil/buffer.h>
#include <libavutil/frame.h>
#include <libavutil/channel_layout.h>
#include <libavutil/samplefmt.h>
#include <libavutil/pixfmt.h>
#include <libavutil/opt.h>
#include <libavutil/imgutils.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
}

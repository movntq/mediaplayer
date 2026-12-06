#pragma once
#include <QIcon>
namespace mp::gui {
enum class IconKind { App, Play, Pause, Stop, Prev, Next, Open };
QIcon makeIcon(IconKind kind);
}
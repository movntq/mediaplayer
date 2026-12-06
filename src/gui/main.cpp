#include "StdPrelude.h"
#include <QApplication>
#include <QtGlobal>
#include "GuiIcons.h"
#include "MainWindow.h"
import mediaplayer.domain;
import mediaplayer.ffmpeg;
import mediaplayer.ui;

int main(int argc, char** argv) {
  QApplication app(argc, argv); // High DPI в Qt6 включён по умолчанию
  QCoreApplication::setOrganizationName("MediaPlayer");
  QCoreApplication::setApplicationName("MediaPlayer");
  QCoreApplication::setApplicationVersion("1.0.0");
  mp::domain::setLogSink([](std::string_view msg) { qWarning().noquote() << QString::fromUtf8(msg); });
  mp::ffmpeg::installAvLog();
	QApplication::setWindowIcon(mp::gui::makeIcon(mp::gui::IconKind::App));
  MainWindow window;
  window.show();
  return QApplication::exec();
}
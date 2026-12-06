#pragma once
#include <QMainWindow>
#include <QSystemTrayIcon>
#include <QTranslator>
#include <filesystem>
#include <memory>
#include "QtAudioSink.h"
#include "VideoWidget.h"
#include "VisualizationWidget.h"
#include "PlaylistModel.h"
#include "LuaEditor.h"
#ifndef Q_MOC_RUN
import mediaplayer.application;
import mediaplayer.ffmpeg;
import mediaplayer.playlist;
import mediaplayer.metadata;
import mediaplayer.artwork;
import mediaplayer.visualization;
import mediaplayer.persistence;
#endif

class QSortFilterProxyModel; class QTableView; class QSlider; class QComboBox;
class QDockWidget; class QStackedWidget; class QLabel; class QLineEdit; class QMenu;
class QActionGroup; class QPlainTextEdit;

/// @brief Композиционный корень: владеет портами/бэкендом/контроллером, QAction, треем.
/// Закрытие окна скрывает его; «Выход» в трее завершает приложение.
class MainWindow final : public QMainWindow {
  Q_OBJECT
public:
  MainWindow();
  ~MainWindow() override;
protected:
  void closeEvent(QCloseEvent*) override;
  void dragEnterEvent(QDragEnterEvent*) override;
  void dropEvent(QDropEvent*) override;
private slots:
  void openFiles();
  void loadPlaylistFrom(const std::filesystem::path& p);
  void openFolder();
  void loadPlaylist();
  void savePlaylist();
  void quitApp();
  void toggleFullscreen();
  void onTick();
  void onTrackChanged(int oldIndex, double oldPos, int newIndex);
  void onStateChanged(mp::domain::PlaybackState state);
  void onError(const mp::domain::Error& error);
  void showTagEditor();
  void backupTags();
  void restoreTags();
  void importCsv();
  void exportCsv();
  void importArtwork();
  void showSettings();
  void onLuaValidated(const QString& script);
private:
  void buildActions();
  void buildUi();
  void buildTray();
  void retranslateUi();
  void installTranslators();
  void openPaths(const QStringList& paths);
  void playIndex(int index);
  void saveAll();
  void refreshProfileList();
  std::filesystem::path configDir() const;
  std::filesystem::path profilesDir() const;

  mp::persistence::AppSettings settings_;
  mp::persistence::PositionStore positions_;
  mp::playlist::PlaylistStore store_;
  mp::artwork::ArtworkCache artworkCache_;
  mp::audio::VisualizationTap tap_;
  mp::visualization::VisualizationEngine vizEngine_;

  QtAudioSink audioSink_;                    // объявлен ДО backend_: порядок разрушения безопасен
  std::unique_ptr<mp::ffmpeg::FFmpegBackend> backend_;
  std::unique_ptr<mp::application::PlaybackController> controller_;

  PlaylistModel* model_ = nullptr;
  QSortFilterProxyModel* proxy_ = nullptr;
  QTableView* view_ = nullptr;
  VideoWidget* video_ = nullptr;
  VisualizationWidget* viz_ = nullptr;
  QStackedWidget* central_ = nullptr;
  QDockWidget* playlistDock_ = nullptr;
  QDockWidget* luaDock_ = nullptr;
  LuaEditor* luaEditor_ = nullptr;
  QComboBox* profileCombo_ = nullptr;
  QLabel* luaStatus_ = nullptr;
  QLabel* coverLabel_ = nullptr;
  QLineEdit* search_ = nullptr;
  QSlider* seekSlider_ = nullptr;
  QSlider* volumeSlider_ = nullptr;
  QComboBox* speedCombo_ = nullptr;
  QLabel* timeLabel_ = nullptr;
  QSystemTrayIcon* tray_ = nullptr;
  QMenu* trayMenu_ = nullptr;
  QTimer* tickTimer_ = nullptr;
  QTranslator appTranslator_, qtTranslator_;

  QAction *aOpen_ = nullptr, *aOpenFolder_ = nullptr, *aLoadPl_ = nullptr, *aSavePl_ = nullptr,
          *aQuit_ = nullptr, *aPlay_ = nullptr, *aStop_ = nullptr, *aPrev_ = nullptr, *aNext_ = nullptr,
          *aBack_ = nullptr, *aFwd_ = nullptr, *aFull_ = nullptr, *aMute_ = nullptr,
          *aRepeatOff_ = nullptr, *aRepeatAll_ = nullptr, *aRepeatOne_ = nullptr,
          *aSetA_ = nullptr, *aSetB_ = nullptr, *aClearAB_ = nullptr,
          *aTags_ = nullptr, *aBackup_ = nullptr, *aRestore_ = nullptr, *aCsvIn_ = nullptr,
          *aCsvOut_ = nullptr, *aArtwork_ = nullptr, *aSettings_ = nullptr, *aAbout_ = nullptr,
          *aCheckAvail_ = nullptr, *aShowHide_ = nullptr;
  bool quitting_ = false;
  bool fullscreen_ = false;
  bool trayHintShown_ = false;
  int tickCount_ = 0;
  QString currentProfile_;
};
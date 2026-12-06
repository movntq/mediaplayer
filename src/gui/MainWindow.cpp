#include "StdPrelude.h"
#include "MainWindow.h"

#include "ArtworkQt.h"
#include "Dialogs.h"
#include "GuiIcons.h"

#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLibraryInfo>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QSlider>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyleHints>
#include <QTableView>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
import mediaplayer.ui;
import mediaplayer.domain;

namespace fs = std::filesystem;
using mp::domain::PlaybackState;
using mp::domain::RepeatMode;

MainWindow::MainWindow() {
  const auto cfg = configDir();
  if (auto s = mp::persistence::loadSettings(cfg / "settings.json")) settings_ = *s;
  (void)positions_.load(cfg / "positions.json");
  artworkCache_.setBudget(settings_.artworkCacheBytes);
  installTranslators();
  mp::ui::applyTheme(settings_.theme);

  model_ = new PlaylistModel(store_, this);
  proxy_ = new QSortFilterProxyModel(this);
  proxy_->setSourceModel(model_);
  proxy_->setFilterKeyColumn(-1);
  proxy_->setFilterCaseSensitivity(Qt::CaseInsensitive);
  proxy_->setSortRole(Qt::UserRole);

  video_ = new VideoWidget(this);
  viz_ = new VisualizationWidget(vizEngine_, tap_, this);
  backend_ = std::make_unique<mp::ffmpeg::FFmpegBackend>(
      audioSink_, *video_, tap_,
      mp::application::BackendEvents{[this](const mp::domain::Error& e) {
        QMetaObject::invokeMethod(this, [this, e] { onError(e); }, Qt::QueuedConnection);
      }});
  controller_ = std::make_unique<mp::application::PlaybackController>(
      *backend_, audioSink_, store_,
      mp::application::ControllerEvents{
          [this](int o, double p, int n) { onTrackChanged(o, p, n); },
          [this](PlaybackState s) { onStateChanged(s); },
          [this](const mp::domain::Error& e) { onError(e); }});
  controller_->setRepeat(settings_.repeat);
  controller_->setVolume(settings_.volume);
  controller_->setMuted(settings_.muted);
  controller_->setSpeed(settings_.speed);

  buildActions();
  buildUi();
  buildTray();
  retranslateUi();

  tickTimer_ = new QTimer(this);
  tickTimer_->setInterval(100);
  connect(tickTimer_, &QTimer::timeout, this, &MainWindow::onTick);
  tickTimer_->start();

  QSettings qs("MediaPlayer", "MediaPlayer");
  restoreGeometry(qs.value("geometry").toByteArray());
  restoreState(qs.value("windowState").toByteArray());
  trayHintShown_ = qs.value("trayHintShown", false).toBool();
  setAcceptDrops(true);
  connect(video_, &VideoWidget::fullscreenRequested, this, &MainWindow::toggleFullscreen);
  connect(qApp->styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
    if (settings_.theme == mp::domain::Theme::System) mp::ui::applyTheme(settings_.theme);
  });
  if (auto p = mp::visualization::loadProfile(profilesDir(), settings_.visualizationProfile))
    (void)vizEngine_.setScript(p->script);
  refreshProfileList();
}

MainWindow::~MainWindow() {
  controller_->stop(); // джойны потоков до разрушения audioSink_
}

fs::path MainWindow::configDir() const {
  return fs::path(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation).toUtf8().toStdString());
}
fs::path MainWindow::profilesDir() const { return configDir() / "visualizations"; }

void MainWindow::installTranslators() {
  QString locale = settings_.locale == "system" ? QLocale::system().name() : QString::fromUtf8(settings_.locale.c_str());
  locale = locale.split('_').front();
  qApp->removeTranslator(&appTranslator_);
  qApp->removeTranslator(&qtTranslator_);
  if (appTranslator_.load(":/i18n/mediaplayer_" + locale + ".qm")) qApp->installTranslator(&appTranslator_);
  const QString qtDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
  if (qtTranslator_.load("qtbase_" + locale, qtDir)) qApp->installTranslator(&qtTranslator_);
}

void MainWindow::buildActions() {
  const auto mk = [&](QAction** a, const QKeySequence& seq = {}) {
    *a = new QAction(this);
    if (!seq.isEmpty()) {
      (*a)->setShortcut(seq);
      (*a)->setShortcutContext(Qt::ApplicationShortcut);
    }
    addAction(*a);
    return *a;
  };
  mk(&aOpen_, QKeySequence::Open);
  mk(&aOpenFolder_, QKeySequence("Ctrl+Shift+O"));
  mk(&aLoadPl_);
  mk(&aSavePl_, QKeySequence::Save);
  mk(&aQuit_, QKeySequence::Quit);
  mk(&aPlay_, QKeySequence(Qt::Key_MediaPlay));
  mk(&aStop_, QKeySequence(Qt::Key_MediaStop));
  mk(&aPrev_, QKeySequence(Qt::Key_MediaPrevious));
  mk(&aNext_, QKeySequence(Qt::Key_MediaNext));
  mk(&aBack_, QKeySequence("Left"));
  mk(&aFwd_, QKeySequence("Right"));
  mk(&aFull_, QKeySequence("F11"));
  mk(&aMute_, QKeySequence("M"));
  aBack_->setShortcutContext(Qt::WindowShortcut);
  aFwd_->setShortcutContext(Qt::WindowShortcut);
  auto* repeatGroup = new QActionGroup(this);
  for (auto* a : {mk(&aRepeatOff_), mk(&aRepeatAll_), mk(&aRepeatOne_)}) {
    a->setCheckable(true);
    repeatGroup->addAction(a);
  }
  aRepeatOff_->setChecked(settings_.repeat == RepeatMode::Off);
  aRepeatAll_->setChecked(settings_.repeat == RepeatMode::All);
  aRepeatOne_->setChecked(settings_.repeat == RepeatMode::One);
  mk(&aSetA_, QKeySequence("["));
  mk(&aSetB_, QKeySequence("]"));
  mk(&aClearAB_);
  mk(&aTags_, QKeySequence("Ctrl+T"));
  mk(&aBackup_);
  mk(&aRestore_);
  mk(&aCsvIn_);
  mk(&aCsvOut_);
  mk(&aArtwork_);
  mk(&aCheckAvail_);
  mk(&aSettings_, QKeySequence::Preferences);
  mk(&aAbout_);
  mk(&aShowHide_);
  aPlay_->setIcon(mp::gui::makeIcon(mp::gui::IconKind::Play));
  aStop_->setIcon(mp::gui::makeIcon(mp::gui::IconKind::Stop));
  aPrev_->setIcon(mp::gui::makeIcon(mp::gui::IconKind::Prev));
  aNext_->setIcon(mp::gui::makeIcon(mp::gui::IconKind::Next));
  aOpen_->setIcon(mp::gui::makeIcon(mp::gui::IconKind::Open));
  aMute_->setCheckable(true);
  aMute_->setChecked(settings_.muted);

  connect(aOpen_, &QAction::triggered, this, &MainWindow::openFiles);
  connect(aOpenFolder_, &QAction::triggered, this, &MainWindow::openFolder);
  connect(aLoadPl_, &QAction::triggered, this, &MainWindow::loadPlaylist);
  connect(aSavePl_, &QAction::triggered, this, &MainWindow::savePlaylist);
  connect(aQuit_, &QAction::triggered, this, &MainWindow::quitApp);
  connect(aPlay_, &QAction::triggered, this, [this] { controller_->playPause(); });
  connect(aStop_, &QAction::triggered, this, [this] { controller_->stop(); });
  connect(aPrev_, &QAction::triggered, this, [this] { controller_->previous(); });
  connect(aNext_, &QAction::triggered, this, [this] { controller_->next(); });
  connect(aBack_, &QAction::triggered, this, [this] { controller_->seekBy(-10); });
  connect(aFwd_, &QAction::triggered, this, [this] { controller_->seekBy(+10); });
  connect(aFull_, &QAction::triggered, this, &MainWindow::toggleFullscreen);
  connect(aMute_, &QAction::toggled, this, [this](bool m) {
    controller_->setMuted(m); settings_.muted = m;
  });
  const auto setRepeat = [this](RepeatMode m) {
    controller_->setRepeat(m); settings_.repeat = m;
  };
  connect(aRepeatOff_, &QAction::triggered, this, [setRepeat] { setRepeat(RepeatMode::Off); });
  connect(aRepeatAll_, &QAction::triggered, this, [setRepeat] { setRepeat(RepeatMode::All); });
  connect(aRepeatOne_, &QAction::triggered, this, [setRepeat] { setRepeat(RepeatMode::One); });
  connect(aSetA_, &QAction::triggered, this, [this] {
    const auto ab = controller_->ab();
    controller_->setAB(controller_->position(), ab ? std::max(ab->second, controller_->position() + 1)
                                                   : controller_->position() + 30);
    statusBar()->showMessage(tr("A-B loop: A set"), 2000);
  });
  connect(aSetB_, &QAction::triggered, this, [this] {
    const auto ab = controller_->ab();
    if (ab) controller_->setAB(ab->first, controller_->position());
  });
  connect(aClearAB_, &QAction::triggered, this, [this] { controller_->clearAB(); });
  connect(aTags_, &QAction::triggered, this, &MainWindow::showTagEditor);
  connect(aBackup_, &QAction::triggered, this, &MainWindow::backupTags);
  connect(aRestore_, &QAction::triggered, this, &MainWindow::restoreTags);
  connect(aCsvIn_, &QAction::triggered, this, &MainWindow::importCsv);
  connect(aCsvOut_, &QAction::triggered, this, &MainWindow::exportCsv);
  connect(aArtwork_, &QAction::triggered, this, &MainWindow::importArtwork);
  connect(aCheckAvail_, &QAction::triggered, this, [this] {
    store_.refreshAvailability(); model_->refresh();
  });
  connect(aSettings_, &QAction::triggered, this, &MainWindow::showSettings);
  connect(aShowHide_, &QAction::triggered, this, [this] {
    if (isVisible() && !isMinimized()) hide(); else { showNormal(); activateWindow(); }
  });
  connect(aAbout_, &QAction::triggered, this, [this] {
    QMessageBox::about(this, tr("About Media Player"),
        tr("Media Player 1.0\nQt %1, FFmpeg (libav), TagLib, Lua.\nLicensed under MIT; see THIRD_PARTY_NOTICES.md.")
            .arg(QT_VERSION_STR));
  });
  auto* esc = new QAction(this);
  esc->setShortcut(QKeySequence(Qt::Key_Escape));
  connect(esc, &QAction::triggered, this, [this] { if (fullscreen_) toggleFullscreen(); });
  addAction(esc);
}

void MainWindow::buildUi() {
  central_ = new QStackedWidget(this);
  central_->addWidget(video_);
  central_->addWidget(viz_);
  central_->setCurrentWidget(viz_);
  setCentralWidget(central_);

  auto* fileMenu = menuBar()->addMenu(QString());
  fileMenu->addActions({aOpen_, aOpenFolder_});
  fileMenu->addSeparator();
  fileMenu->addActions({aLoadPl_, aSavePl_});
  fileMenu->addSeparator();
  fileMenu->addAction(aQuit_);
  auto* playMenu = menuBar()->addMenu(QString());
  playMenu->addActions({aPlay_, aStop_, aPrev_, aNext_, aBack_, aFwd_});
  playMenu->addSeparator();
  playMenu->addActions({aRepeatOff_, aRepeatAll_, aRepeatOne_});
  playMenu->addSeparator();
  playMenu->addActions({aSetA_, aSetB_, aClearAB_});
  playMenu->addSeparator();
  playMenu->addActions({aMute_, aFull_});
  auto* toolsMenu = menuBar()->addMenu(QString());
  toolsMenu->addActions({aTags_, aArtwork_, aBackup_, aRestore_, aCsvIn_, aCsvOut_, aCheckAvail_});
  toolsMenu->addSeparator();
  toolsMenu->addAction(aSettings_);
  auto* viewMenu = menuBar()->addMenu(QString());
  auto* helpMenu = menuBar()->addMenu(QString());
  helpMenu->addAction(aAbout_);
  // ссылки на меню хранятся в property для retranslate
  setProperty("menus", QVariant::fromValue(QList{fileMenu, playMenu, toolsMenu, viewMenu, helpMenu}));

  auto* toolbar = addToolBar("main");
  toolbar->setObjectName("mainToolbar");
  toolbar->setMovable(false);
  toolbar->addActions({aOpen_, aPrev_, aPlay_, aStop_, aNext_});
  seekSlider_ = new QSlider(Qt::Horizontal);
  seekSlider_->setRange(0, 0);
  seekSlider_->setAccessibleName(tr("Seek"));
  seekSlider_->setMinimumWidth(160);
  toolbar->addWidget(seekSlider_);
  timeLabel_ = new QLabel("0:00 / 0:00");
  toolbar->addWidget(timeLabel_);
  volumeSlider_ = new QSlider(Qt::Horizontal);
  volumeSlider_->setRange(0, 100);
  volumeSlider_->setValue(static_cast<int>(settings_.volume * 100));
  volumeSlider_->setFixedWidth(90);
  volumeSlider_->setAccessibleName(tr("Volume"));
  toolbar->addWidget(volumeSlider_);
  toolbar->addAction(aMute_);
  speedCombo_ = new QComboBox;
  for (double v : {0.5, 0.75, 1.0, 1.25, 1.5, 2.0})
    speedCombo_->addItem(QString::number(v) + "×", v);
  speedCombo_->setCurrentIndex(2);
  speedCombo_->setAccessibleName(tr("Playback speed"));
  toolbar->addWidget(speedCombo_);
  connect(seekSlider_, &QSlider::sliderMoved, this, [this](int v) { controller_->seekTo(v / 10.0); });
  connect(volumeSlider_, &QSlider::valueChanged, this, [this](int v) {
    controller_->setVolume(v / 100.0); settings_.volume = v / 100.0;
  });
  connect(speedCombo_, &QComboBox::currentIndexChanged, this, [this](int) {
    const double s = speedCombo_->currentData().toDouble();
    controller_->setSpeed(s); settings_.speed = s;
  });

  // ---- Dock: плейлист ----
  playlistDock_ = new QDockWidget(this);
  playlistDock_->setObjectName("playlistDock");
  auto* plWidget = new QWidget;
  auto* plLayout = new QVBoxLayout(plWidget);
  search_ = new QLineEdit;
  search_->setPlaceholderText(tr("Search playlist…"));
  search_->setClearButtonEnabled(true);
  search_->setAccessibleName(tr("Playlist search"));
  plLayout->addWidget(search_);
  view_ = new QTableView;
  view_->setModel(proxy_);
  view_->setSortingEnabled(true);
  view_->setSelectionBehavior(QAbstractItemView::SelectRows);
  view_->setSelectionMode(QAbstractItemView::ExtendedSelection);
  view_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  view_->horizontalHeader()->setStretchLastSection(true);
  view_->setColumnHidden(PlaylistModel::Path, true);
  view_->setAccessibleName(tr("Playlist"));
  view_->sortByColumn(PlaylistModel::Num, Qt::AscendingOrder);
  plLayout->addWidget(view_);
  coverLabel_ = new QLabel;
  coverLabel_->setFixedHeight(120);
  coverLabel_->setAlignment(Qt::AlignCenter);
  coverLabel_->setAccessibleName(tr("Current track cover"));
  plLayout->addWidget(coverLabel_);
  playlistDock_->setWidget(plWidget);
  addDockWidget(Qt::RightDockWidgetArea, playlistDock_);
  connect(search_, &QLineEdit::textChanged, proxy_, &QSortFilterProxyModel::setFilterFixedString);
  connect(view_, &QTableView::doubleClicked, this, [this](const QModelIndex& idx) {
    playIndex(proxy_->mapToSource(idx).row());
  });

  // ---- Dock: Lua-редактор ----
  luaDock_ = new QDockWidget(this);
  luaDock_->setObjectName("luaDock");
  auto* luaWidget = new QWidget;
  auto* luaLayout = new QVBoxLayout(luaWidget);
  auto* profileRow = new QHBoxLayout;
  profileCombo_ = new QComboBox;
  profileCombo_->setAccessibleName(tr("Visualization profile"));
  profileRow->addWidget(profileCombo_, 1);
  auto* saveProfileBtn = new QPushButton(tr("Save as…"));
  profileRow->addWidget(saveProfileBtn);
  auto* exportBtn = new QPushButton(tr("Export…"));
  profileRow->addWidget(exportBtn);
  auto* importBtn = new QPushButton(tr("Import…"));
  profileRow->addWidget(importBtn);
  luaLayout->addLayout(profileRow);
  luaEditor_ = new LuaEditor;
  luaLayout->addWidget(luaEditor_, 1);
  luaStatus_ = new QLabel;
  luaStatus_->setWordWrap(true);
  luaLayout->addWidget(luaStatus_);
  luaDock_->setWidget(luaWidget);
  addDockWidget(Qt::BottomDockWidgetArea, luaDock_);
  luaDock_->hide();
  connect(luaEditor_, &LuaEditor::scriptValidated, this, &MainWindow::onLuaValidated);
  connect(luaEditor_, &LuaEditor::diagnosticChanged, this, [this](const QString& msg) {
    luaStatus_->setText(msg.isEmpty() ? tr("Script OK — live preview active")
                                      : tr("Lua error: %1").arg(msg));
  });
  connect(profileCombo_, &QComboBox::currentIndexChanged, this, [this](int) {
    const auto name = profileCombo_->currentText().toUtf8().toStdString();
    if (name.empty()) return;
    if (auto p = mp::visualization::loadProfile(profilesDir(), name)) {
      currentProfile_ = QString::fromUtf8(name.c_str());
      luaEditor_->setPlainText(QString::fromUtf8(p->script.c_str()));
      settings_.visualizationProfile = name;
    }
  });
  connect(saveProfileBtn, &QPushButton::clicked, this, [this] {
    const QString name = QInputDialog::getText(this, tr("Save profile"), tr("Name (letters, digits, _ -):"))
                             .trimmed();
    if (name.isEmpty()) return;
    mp::visualization::Profile p{name.toUtf8().toStdString(), luaEditor_->toPlainText().toUtf8().toStdString()};
    if (auto r = mp::visualization::saveProfile(profilesDir(), p); !r)
      QMessageBox::warning(this, tr("Profiles"), QString::fromUtf8(r.error().message.c_str()));
    else { refreshProfileList(); profileCombo_->setCurrentText(name); }
  });
  connect(exportBtn, &QPushButton::clicked, this, [this] {
    const auto path = QFileDialog::getSaveFileName(this, tr("Export profile"), {}, "JSON (*.json)");
    if (path.isEmpty()) return;
    mp::visualization::Profile p{"export", luaEditor_->toPlainText().toUtf8().toStdString()};
    QJsonObject o; o["version"] = 1; o["name"] = "export";
    o["script"] = QString::fromUtf8(p.script.c_str());
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(o).toJson()); f.commit(); }
  });
  connect(importBtn, &QPushButton::clicked, this, [this] {
    const auto path = QFileDialog::getOpenFileName(this, tr("Import profile"), {}, "JSON (*.json)");
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return;
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject() || doc.object().value("version").toInt() != 1) {
      QMessageBox::warning(this, tr("Profiles"), tr("Bad profile file")); return;
    }
    const QString name = QFileInfo(path).completeBaseName();
    mp::visualization::Profile p{name.toUtf8().toStdString(),
                                 doc.object().value("script").toString().toUtf8().toStdString()};
    if (auto r = mp::visualization::saveProfile(profilesDir(), p); !r)
      QMessageBox::warning(this, tr("Profiles"), QString::fromUtf8(r.error().message.c_str()));
    else { refreshProfileList(); profileCombo_->setCurrentText(name); }
  });
}

void MainWindow::buildTray() {
  tray_ = new QSystemTrayIcon(mp::gui::makeIcon(mp::gui::IconKind::App), this);
  trayMenu_ = new QMenu(this);
  trayMenu_->addAction(aShowHide_);
  trayMenu_->addSeparator();
  trayMenu_->addActions({aPlay_, aPrev_, aNext_});
  trayMenu_->addSeparator();
  trayMenu_->addAction(aQuit_); // «Выход» — завершает приложение
  tray_->setContextMenu(trayMenu_);
  connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
    if (r == QSystemTrayIcon::Trigger) aShowHide_->trigger();
  });
  tray_->show();
}

void MainWindow::retranslateUi() {
  setWindowTitle(tr("Media Player"));
  const auto menus = property("menus").value<QList<QMenu*>>();
  const QString titles[] = {tr("&File"), tr("&Playback"), tr("&Tools"), tr("&View"), tr("&Help")};
  for (int i = 0; i < menus.size() && i < 5; ++i) menus[i]->setTitle(titles[i]);
  if (menus.size() > 3) {
    menus[3]->clear();
    menus[3]->addAction(playlistDock_->toggleViewAction());
    menus[3]->addAction(luaDock_->toggleViewAction());
    menus[3]->addAction(aFull_);
  }
  aOpen_->setText(tr("Open files…"));
  aOpenFolder_->setText(tr("Open folder…"));
  aLoadPl_->setText(tr("Load playlist…"));
  aSavePl_->setText(tr("Save playlist…"));
  aQuit_->setText(tr("Quit"));
  aPlay_->setText(tr("Play/Pause"));
  aStop_->setText(tr("Stop"));
  aPrev_->setText(tr("Previous"));
  aNext_->setText(tr("Next"));
  aBack_->setText(tr("Back 10 s"));
  aFwd_->setText(tr("Forward 10 s"));
  aFull_->setText(tr("Fullscreen"));
  aMute_->setText(tr("Mute"));
  aRepeatOff_->setText(tr("Repeat: off"));
  aRepeatAll_->setText(tr("Repeat: playlist"));
  aRepeatOne_->setText(tr("Repeat: track"));
  aSetA_->setText(tr("A-B: set A"));
  aSetB_->setText(tr("A-B: set B"));
  aClearAB_->setText(tr("A-B: clear"));
  aTags_->setText(tr("Tag editor…"));
  aBackup_->setText(tr("Backup tags to JSON…"));
  aRestore_->setText(tr("Restore tags from JSON…"));
  aCsvIn_->setText(tr("Import CSV…"));
  aCsvOut_->setText(tr("Export CSV…"));
  aArtwork_->setText(tr("Import cover art…"));
  aCheckAvail_->setText(tr("Check availability"));
  aSettings_->setText(tr("Settings…"));
  aAbout_->setText(tr("About…"));
  aShowHide_->setText(tr("Show/Hide window"));
  playlistDock_->setWindowTitle(tr("Playlist"));
  luaDock_->setWindowTitle(tr("Lua visualization editor"));
  tray_->setToolTip(tr("Media Player"));
  model_->retranslate();
}

void MainWindow::refreshProfileList() {
  const auto profiles = mp::visualization::listProfiles(profilesDir());
  QSignalBlocker block(profileCombo_);
  profileCombo_->clear();
  for (const auto& p : *profiles) profileCombo_->addItem(QString::fromUtf8(p.c_str()));
  const QString want = QString::fromUtf8(settings_.visualizationProfile.c_str());
  profileCombo_->setCurrentText(want);
  currentProfile_ = profileCombo_->currentText();
  if (auto p = mp::visualization::loadProfile(profilesDir(), currentProfile_.toUtf8().toStdString()))
    luaEditor_->setPlainText(QString::fromUtf8(p->script.c_str()));
}

void MainWindow::openPaths(const QStringList& paths) {
  std::vector<fs::path> files;
  int firstAdded = -1;
  for (const auto& p : paths) {
    const fs::path fp(p.toUtf8().toStdString());
    std::error_code ec;
    if (fs::is_directory(fp, ec)) {
      if (auto scanned = mp::playlist::scanFolder(fp)) {
        const int before = static_cast<int>(store_.tracks().size());
        const int added = store_.addPaths(*scanned);
        if (added > 0 && firstAdded < 0) firstAdded = before;
        statusBar()->showMessage(tr("%1 files added (%2 duplicates skipped)")
                                     .arg(added).arg(static_cast<int>(scanned->size()) - added), 4000);
      } else onError(scanned.error());
    } else {
      files.push_back(fp);
    }
  }
  if (!files.empty()) {
    const int before = static_cast<int>(store_.tracks().size());
    const int added = store_.addPaths(files);
    if (added > 0 && firstAdded < 0) firstAdded = before;
  }
  store_.refreshAvailability();
  model_->refresh();
  for (std::size_t i = 0; i < store_.tracks().size(); ++i) {
    auto& t = store_.tracks()[i];
    if (t.duration <= 0) {
      if (auto d = mp::metadata::readDuration(t.path)) t.duration = *d;
      if (auto tags = mp::metadata::readTags(t.path)) {
        if (t.title.empty()) t.title = tags->title;
        t.artist = tags->artist; t.album = tags->album; t.genre = tags->genre;
        t.year = tags->year; t.trackNo = tags->trackNo;
      }
    }
  }
  model_->refresh();
  if (firstAdded >= 0) playIndex(firstAdded);
}

void MainWindow::playIndex(int index) {
  std::optional<double> resume;
  if (settings_.resumePosition && index >= 0 && index < static_cast<int>(store_.tracks().size())) {
    const double pos = positions_.recall(store_.tracks()[static_cast<std::size_t>(index)].path.string());
    if (pos > 0) resume = pos;
  }
  (void)controller_->openIndex(index, resume, settings_.hwDecode);
}

void MainWindow::openFiles() {
  const auto files = QFileDialog::getOpenFileNames(this, tr("Open media"), {},
      tr("Media (*.mp3 *.flac *.ogg *.oga *.opus *.m4a *.mp4 *.mkv *.webm *.wav *.aac *.wma *.avi *.mov *.mka);;"
         "Playlists (*.json *.m3u *.m3u8 *.pls);;All files (*)"));
  for (const auto& f : files) {
    const fs::path p(f.toUtf8().toStdString());
    if (mp::playlist::formatForPath(p)) { loadPlaylistFrom(p); continue; }
  }
  QStringList media;
  for (const auto& f : files)
    if (!mp::playlist::formatForPath(fs::path(f.toUtf8().toStdString()))) media << f;
  if (!media.isEmpty()) openPaths(media);
}

void MainWindow::loadPlaylistFrom(const fs::path& p) {
  auto loaded = mp::playlist::loadPlaylist(p);
  if (!loaded) { onError(loaded.error()); return; }
  std::vector<fs::path> paths;
  for (const auto& t : *loaded) paths.push_back(t.path);
  store_.addPaths(paths);
  store_.refreshAvailability();
  model_->refresh();
}

void MainWindow::openFolder() {
  const auto dir = QFileDialog::getExistingDirectory(this, tr("Open folder"));
  if (!dir.isEmpty()) openPaths({dir});
}

void MainWindow::loadPlaylist() {
  const auto file = QFileDialog::getOpenFileName(this, tr("Load playlist"), {},
                                                 tr("Playlists (*.json *.m3u *.m3u8 *.pls)"));
  if (!file.isEmpty()) loadPlaylistFrom(fs::path(file.toUtf8().toStdString()));
}

void MainWindow::savePlaylist() {
  const auto file = QFileDialog::getSaveFileName(this, tr("Save playlist"), {},
                                                 tr("JSON (*.json);;M3U8 (*.m3u8);;PLS (*.pls)"));
  if (file.isEmpty()) return;
  if (auto r = mp::playlist::savePlaylist(fs::path(file.toUtf8().toStdString()), store_.tracks()); !r)
    onError(r.error());
}

void MainWindow::quitApp() {
  quitting_ = true;
  saveAll();
  close();
  qApp->quit();
}

void MainWindow::toggleFullscreen() {
  fullscreen_ = !fullscreen_;
  menuBar()->setVisible(!fullscreen_);
  for (auto* tb : findChildren<QToolBar*>()) tb->setVisible(!fullscreen_);
  statusBar()->setVisible(!fullscreen_);
  playlistDock_->setVisible(!fullscreen_);
  luaDock_->setVisible(false);
  if (fullscreen_) showFullScreen(); else showNormal();
}

void MainWindow::onTick() {
  const double pos = controller_->tick();
  const double dur = controller_->duration();
  if (!seekSlider_->isSliderDown()) {
    seekSlider_->setRange(0, static_cast<int>(dur * 10));
    seekSlider_->setValue(static_cast<int>(pos * 10));
  }
	timeLabel_->setText(QString::fromUtf8(mp::ui::formatTime(pos).c_str()) + " / " +
					  QString::fromUtf8(mp::ui::formatTime(dur).c_str()));
  viz_->setClock(backend_.get(), controller_->state());
  if (++tickCount_ % 50 == 0 && controller_->state() == PlaybackState::Playing &&
      controller_->currentIndex() >= 0) {
    positions_.remember(store_.tracks()[static_cast<std::size_t>(controller_->currentIndex())].path.string(), pos, dur);
  }
}

void MainWindow::onTrackChanged(int oldIndex, double oldPos, int newIndex) {
  if (oldIndex >= 0 && oldIndex < static_cast<int>(store_.tracks().size()))
    positions_.remember(store_.tracks()[static_cast<std::size_t>(oldIndex)].path.string(), oldPos,
                        store_.tracks()[static_cast<std::size_t>(oldIndex)].duration);
  const auto& t = store_.tracks()[static_cast<std::size_t>(newIndex)];
  setWindowTitle(QString::fromUtf8(t.displayName().c_str()) + " — " + tr("Media Player"));
  tray_->setToolTip(QString::fromUtf8(t.displayName().c_str()));
  central_->setCurrentWidget(backend_->hasVideo() ? static_cast<QWidget*>(video_)
                                                  : static_cast<QWidget*>(viz_));
  const auto sourceIdx = model_->index(newIndex, 0);
  view_->setCurrentIndex(proxy_->mapFromSource(sourceIdx));
  coverLabel_->clear();
  if (auto pics = mp::metadata::readPictures(t.path); pics && !pics->empty()) {
    QImage img;
    if (img.loadFromData(pics->front().data.data(), static_cast<int>(pics->front().data.size())))
      coverLabel_->setPixmap(QPixmap::fromImage(img).scaledToHeight(120, Qt::SmoothTransformation));
  } else if (auto candidates = mp::artwork::findArtworkCandidates(t.path.parent_path());
             !candidates.empty()) {
  	if (auto img = artworkCache_.get(candidates.front()))
  		coverLabel_->setPixmap(QPixmap::fromImage(mp::gui::toQImage(*img))
									 .scaledToHeight(120, Qt::SmoothTransformation));
  }
}

void MainWindow::onStateChanged(PlaybackState state) {
  aPlay_->setIcon(mp::gui::makeIcon(state == PlaybackState::Playing ? mp::gui::IconKind::Pause
                                                                   : mp::gui::IconKind::Play));
  const char* msg = state == PlaybackState::Playing ? QT_TR_NOOP("Playing")
                  : state == PlaybackState::Paused ? QT_TR_NOOP("Paused") : QT_TR_NOOP("Stopped");
  statusBar()->showMessage(tr(msg), 2000);
}

void MainWindow::onError(const mp::domain::Error& e) {
  const QString text = QString::fromUtf8(e.message.c_str());
  statusBar()->showMessage(tr("Error: %1").arg(text), 8000);
  mp::domain::log(e.message);
}

void MainWindow::showTagEditor() {
  const int idx = controller_->currentIndex();
  const auto sel = view_->selectionModel()->selectedRows();
  const int row = !sel.isEmpty() ? proxy_->mapToSource(sel.front()).row() : idx;
  if (row < 0 || row >= static_cast<int>(store_.tracks().size())) return;
  TagEditorDialog dlg(store_.tracks()[static_cast<std::size_t>(row)].path, artworkCache_, this);
  if (dlg.exec() == QDialog::Accepted) {
    if (auto tags = mp::metadata::readTags(store_.tracks()[static_cast<std::size_t>(row)].path)) {
      auto& t = store_.tracks()[static_cast<std::size_t>(row)];
      t.title = tags->title; t.artist = tags->artist; t.album = tags->album;
      t.genre = tags->genre; t.year = tags->year; t.trackNo = tags->trackNo;
    }
    model_->refresh();
  }
}

void MainWindow::backupTags() {
  const auto file = QFileDialog::getSaveFileName(this, tr("Backup tags"), {}, "JSON (*.json)");
  if (file.isEmpty()) return;
  std::vector<fs::path> paths;
  for (const auto& t : store_.tracks()) paths.push_back(t.path);
  auto json = mp::metadata::backupTags(paths);
  if (!json) { onError(json.error()); return; }
  QSaveFile f(file);
  if (f.open(QIODevice::WriteOnly)) { f.write(QByteArray::fromStdString(*json)); f.commit(); }
}

void MainWindow::restoreTags() {
  const auto file = QFileDialog::getOpenFileName(this, tr("Restore tags"), {}, "JSON (*.json)");
  if (file.isEmpty()) return;
  QFile f(file);
  if (!f.open(QIODevice::ReadOnly)) return;
  const auto json = f.readAll().toStdString();
  auto preview = mp::metadata::restoreTags(json, true);
  if (!preview) { onError(preview.error()); return; }
  if (QMessageBox::question(this, tr("Restore tags"),
        tr("%1 files will be modified. Continue?").arg(preview->changed)) != QMessageBox::Yes)
    return;
  auto report = mp::metadata::restoreTags(json, false);
  if (!report) { onError(report.error()); return; }
  statusBar()->showMessage(tr("Restored %1 files, %2 errors").arg(report->changed).arg(report->errors.size()), 5000);
  model_->refresh();
}

void MainWindow::importCsv() {
  const auto file = QFileDialog::getOpenFileName(this, tr("Import CSV"), {}, "CSV (*.csv)");
  if (file.isEmpty()) return;
  CsvImportDialog dlg(fs::path(file.toUtf8().toStdString()), this);
  dlg.exec();
  model_->refresh();
}

void MainWindow::exportCsv() {
  const auto file = QFileDialog::getSaveFileName(this, tr("Export CSV"), {}, "CSV (*.csv)");
  if (file.isEmpty()) return;
  auto csv = mp::metadata::csvExport(store_.tracks());
  if (!csv) { onError(csv.error()); return; }
  QSaveFile f(file);
  if (f.open(QIODevice::WriteOnly)) { f.write(QByteArray::fromStdString(*csv)); f.commit(); }
}

void MainWindow::importArtwork() {
  const int row = controller_->currentIndex();
  if (row < 0) return;
  ArtworkImportDialog dlg(store_.tracks()[static_cast<std::size_t>(row)].path, this);
  dlg.exec();
}

void MainWindow::showSettings() {
  SettingsDialog dlg(settings_, this);
  connect(&dlg, &SettingsDialog::applied, this, [this] {
    mp::ui::applyTheme(settings_.theme);
    artworkCache_.setBudget(settings_.artworkCacheBytes);
    installTranslators();
    retranslateUi();
  });
  dlg.exec();
}

void MainWindow::onLuaValidated(const QString& script) {
  (void)vizEngine_.setScript(script.toUtf8().toStdString()); // hot reload / live preview
  // Автосохранение: правки встроенного профиля уходят в пользовательский "custom".
  std::string name = currentProfile_.toUtf8().toStdString();
  if (mp::visualization::isBuiltinProfile(name)) name = "custom";
  mp::visualization::Profile p{name, script.toUtf8().toStdString()};
  (void)mp::visualization::saveProfile(profilesDir(), p);
}

void MainWindow::saveAll() {
  settings_.repeat = controller_->repeat();
  (void)mp::persistence::saveSettings(configDir() / "settings.json", settings_);
  if (controller_->currentIndex() >= 0)
    positions_.remember(store_.tracks()[static_cast<std::size_t>(controller_->currentIndex())].path.string(),
                        controller_->position(), controller_->duration());
  (void)positions_.save(configDir() / "positions.json");
  QSettings qs("MediaPlayer", "MediaPlayer");
  qs.setValue("geometry", saveGeometry());
  qs.setValue("windowState", saveState());
  qs.setValue("trayHintShown", trayHintShown_);
}

void MainWindow::closeEvent(QCloseEvent* event) {
  saveAll();
  if (quitting_) { event->accept(); return; }
  // Закрытие окна скрывает приложение; воспроизведение продолжается.
  event->ignore();
  hide();
  if (!trayHintShown_ && tray_->isVisible()) {
    tray_->showMessage(tr("Media Player"),
                       tr("The player keeps running in the tray. Use \"Quit\" in the tray menu to exit."),
                       QSystemTrayIcon::Information, 4000);
    trayHintShown_ = true;
  }
}

void MainWindow::dragEnterEvent(QDragEnterEvent* e) {
  if (e->mimeData()->hasUrls()) e->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent* e) {
  QStringList paths;
  for (const auto& url : e->mimeData()->urls())
    if (url.isLocalFile()) paths << url.toLocalFile();
  if (!paths.isEmpty()) openPaths(paths);
}

#include "moc_MainWindow.cpp"
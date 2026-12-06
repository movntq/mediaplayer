#include <QtTest/QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <filesystem>
import mediaplayer.playlist;
import mediaplayer.domain;

namespace fs = std::filesystem;

class TestPlaylist : public QObject {
  Q_OBJECT
private slots:
  void m3uRoundtrip() {
    QTemporaryDir dir; QVERIFY(dir.isValid());
    const fs::path pl = fs::path(dir.path().toStdString()) / "list.m3u8";
    std::vector<mp::domain::Track> tracks(2);
    tracks[0].path = fs::path(dir.path().toStdString()) / "a.mp3"; tracks[0].title = "A"; tracks[0].duration = 100;
    tracks[1].path = "relative/b.flac"; tracks[1].title = "B";
    QVERIFY(mp::playlist::savePlaylist(pl, tracks).has_value());
    auto loaded = mp::playlist::loadPlaylist(pl);
    QVERIFY(loaded.has_value());
    QCOMPARE(loaded->size(), std::size_t(2));
    QCOMPARE(loaded->at(0).title, std::string("A"));
    QVERIFY(loaded->at(1).path.is_absolute()); // относительная запись разрешена от каталога плейлиста
  }
  void plsAndJson() {
    QTemporaryDir dir; QVERIFY(dir.isValid());
    for (const char* ext : {"list.pls", "list.json"}) {
      const fs::path pl = fs::path(dir.path().toStdString()) / ext;
      std::vector<mp::domain::Track> tracks(1);
      tracks[0].path = fs::path(dir.path().toStdString()) / "x.mp3";
      tracks[0].title = "X";
      QVERIFY(mp::playlist::savePlaylist(pl, tracks).has_value());
      auto loaded = mp::playlist::loadPlaylist(pl);
      QVERIFY(loaded.has_value());
      QCOMPARE(loaded->size(), std::size_t(1));
    }
  }
  void duplicatesAndScan() {
    QTemporaryDir dir; QVERIFY(dir.isValid());
    const fs::path root = fs::path(dir.path().toStdString());
    QFile f(QString::fromStdString((root / "a.mp3").string()));
    QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();
    fs::create_directories(root / "sub");
    QFile f2(QString::fromStdString((root / "sub" / "b.flac").string()));
    QVERIFY(f2.open(QIODevice::WriteOnly)); f2.write("x"); f2.close();
    // symlink-цикл: sub/loop -> root (сканирование не должно зависнуть)
    std::error_code ec;
    fs::create_directory_symlink(root, root / "sub" / "loop", ec); // на Windows может не создаться — не критично
    auto scanned = mp::playlist::scanFolder(root);
    QVERIFY(scanned.has_value());
    QCOMPARE(scanned->size(), std::size_t(2));
    mp::playlist::PlaylistStore store;
    QCOMPARE(store.addPaths(*scanned), 2);
    QCOMPARE(store.addPaths(*scanned), 0); // дубликаты отсеяны
    store.refreshAvailability();
    QVERIFY(store.tracks()[0].available);
    fs::remove(root / "a.mp3", ec);
    store.refreshAvailability();
    const int idx = store.indexOf(root / "a.mp3");
    QVERIFY(idx >= 0);
    QVERIFY(!store.tracks()[std::size_t(idx)].available);
  }
};
QTEST_GUILESS_MAIN(TestPlaylist)
#include "test_playlist.moc"
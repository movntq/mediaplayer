#include <QtTest/QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <filesystem>
import mediaplayer.metadata;
import mediaplayer.persistence;
import mediaplayer.domain;

namespace fs = std::filesystem;

class TestBackup : public QObject {
  Q_OBJECT
private slots:
  void versionedRoundtrip() {
    QTemporaryDir dir; QVERIFY(dir.isValid());
    const fs::path wav = fs::path(dir.path().toStdString()) / "b.wav";
    { // минимальный WAV
      QByteArray h("RIFF\0\0\0\0WAVEfmt ", 16);
      quint32 fmtSz = 16; h.append(reinterpret_cast<const char*>(&fmtSz), 4);
      quint16 pcm = 1, ch = 1, align = 2, bits = 16; quint32 rate = 8000, br = 16000, dataSz = 100;
      h.append(reinterpret_cast<const char*>(&pcm), 2); h.append(reinterpret_cast<const char*>(&ch), 2);
      h.append(reinterpret_cast<const char*>(&rate), 4); h.append(reinterpret_cast<const char*>(&br), 4);
      h.append(reinterpret_cast<const char*>(&align), 2); h.append(reinterpret_cast<const char*>(&bits), 2);
      h.append("data"); h.append(reinterpret_cast<const char*>(&dataSz), 4);
      h.append(QByteArray(100, '\0'));
      QFile f(QString::fromStdString(wav.string()));
      QVERIFY(f.open(QIODevice::WriteOnly)); f.write(h);
    }
    QVERIFY(mp::metadata::writeTags(wav, {"Title", "Artist", "Album", "Rock", "c", 2020, 3}).has_value());
    auto json = mp::metadata::backupTags({wav});
    QVERIFY(json.has_value());
    const auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(*json));
    QCOMPARE(doc.object().value("schema").toString().toStdString(), std::string("mediaplayer.tagbackup"));
    QCOMPARE(doc.object().value("version").toInt(), 1);
    QVERIFY(mp::metadata::writeTags(wav, {"Changed", "", "", "", "", 0, 0}).has_value());
    auto dry = mp::metadata::restoreTags(*json, true);
    QVERIFY(dry.has_value());
    QCOMPARE(mp::metadata::readTags(wav)->title, std::string("Changed"));
    auto applied = mp::metadata::restoreTags(*json, false);
    QVERIFY(applied.has_value());
    QCOMPARE(mp::metadata::readTags(wav)->title, std::string("Title"));
    QVERIFY(!mp::metadata::restoreTags(R"({"schema":"x","version":99})", true).has_value());
  }
  void positionStore() {
    QTemporaryDir dir; QVERIFY(dir.isValid());
    const fs::path file = fs::path(dir.path().toStdString()) / "positions.json";
    mp::persistence::PositionStore s;
    s.remember("/music/a.mp3", 42.0, 200.0);
    s.remember("/music/b.mp3", 3.0, 200.0);  // < 5 c — не запоминается
    s.remember("/music/c.mp3", 195.0, 200.0); // конец — не запоминается
    QVERIFY(s.save(file).has_value());
    mp::persistence::PositionStore loaded;
    QVERIFY(loaded.load(file).has_value());
    QVERIFY(qAbs(loaded.recall("/music/a.mp3") - 42.0) < 1e-9);
    QCOMPARE(loaded.recall("/music/b.mp3"), 0.0);
  }
  void settingsDefaults() {
    QTemporaryDir dir; QVERIFY(dir.isValid());
    const fs::path file = fs::path(dir.path().toStdString()) / "settings.json";
    auto s = mp::persistence::loadSettings(file); // нет файла -> дефолты
    QVERIFY(s.has_value());
    QCOMPARE(s->repeat, mp::domain::RepeatMode::Off);
    s->repeat = mp::domain::RepeatMode::All;
    QVERIFY(mp::persistence::saveSettings(file, *s).has_value());
    QCOMPARE(mp::persistence::loadSettings(file)->repeat, mp::domain::RepeatMode::All);
  }
};
QTEST_GUILESS_MAIN(TestBackup)
#include "test_backup.moc"
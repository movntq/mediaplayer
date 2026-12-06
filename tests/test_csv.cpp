#include <QtTest/QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <filesystem>
import mediaplayer.metadata;
import mediaplayer.domain;

namespace fs = std::filesystem;

/// Минимальный WAV (RIFF) — TagLib пишет в него ID3v2.
static void writeWav(const fs::path& p) {
  QByteArray h;
  h.append("RIFF"); quint32 sz = 36 + 1000; h.append(reinterpret_cast<const char*>(&sz), 4);
  h.append("WAVEfmt "); quint32 fmtSz = 16; h.append(reinterpret_cast<const char*>(&fmtSz), 4);
  quint16 pcm = 1, ch = 1; quint32 rate = 8000, byteRate = 16000; quint16 align = 2, bits = 16;
  h.append(reinterpret_cast<const char*>(&pcm), 2); h.append(reinterpret_cast<const char*>(&ch), 2);
  h.append(reinterpret_cast<const char*>(&rate), 4); h.append(reinterpret_cast<const char*>(&byteRate), 4);
  h.append(reinterpret_cast<const char*>(&align), 2); h.append(reinterpret_cast<const char*>(&bits), 2);
  h.append("data"); quint32 dataSz = 1000; h.append(reinterpret_cast<const char*>(&dataSz), 4);
  h.append(QByteArray(1000, '\0'));
  QFile f(QString::fromStdString(p.string()));
  QVERIFY(f.open(QIODevice::WriteOnly));
  f.write(h);
}

class TestCsv : public QObject {
  Q_OBJECT
private slots:
  void injectionGuard() {
    QCOMPARE(mp::metadata::csvEscapeCell("=cmd|' /C calc'!A0").front(), '\'');
    QCOMPARE(mp::metadata::csvEscapeCell("+1"), std::string("'+1"));
    QCOMPARE(mp::metadata::csvEscapeCell("a,b"), std::string("\"a,b\""));
    QCOMPARE(mp::metadata::csvEscapeCell("say \"hi\""), std::string("\"say \"\"hi\"\"\""));
  }
  void parseQuotedCrlf() {
    auto t = mp::metadata::csvParse("path,title\r\n\"a,b\",\"say \"\"hi\"\"\"\r\n");
    QVERIFY(t.has_value());
    QCOMPARE(t->headers.size(), std::size_t(2));
    QCOMPARE(t->rows.at(0).at(0), std::string("a,b"));
    QCOMPARE(t->rows.at(0).at(1), std::string("say \"hi\""));
  }
  void dryRunDoesNotWrite() {
    QTemporaryDir dir; QVERIFY(dir.isValid());
    const fs::path wav = fs::path(dir.path().toStdString()) / "t.wav";
    writeWav(wav);
    QVERIFY(mp::metadata::writeTags(wav, {"Old", "", "", "", "", 0, 0}).has_value());
    mp::metadata::CsvTable table;
    table.headers = {"path", "title"};
    table.rows = {{wav.string(), "New"}};
    auto dry = mp::metadata::csvApply(table, true);
    QVERIFY(dry.has_value());
    QCOMPARE(dry->changes.size(), std::size_t(1));
    auto tags = mp::metadata::readTags(wav);
    QVERIFY(tags.has_value());
    QCOMPARE(tags->title, std::string("Old")); // dry-run не изменил файл
    auto apply = mp::metadata::csvApply(table, false);
    QVERIFY(apply.has_value());
    tags = mp::metadata::readTags(wav);
    QCOMPARE(tags->title, std::string("New"));
  }
};
QTEST_GUILESS_MAIN(TestCsv)
#include "test_csv.moc"
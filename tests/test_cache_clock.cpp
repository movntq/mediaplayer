#include <QtTest/QtTest>
#include <QTemporaryDir>
#include <QImage>
#include <filesystem>
import mediaplayer.artwork;
import mediaplayer.audio;
import mediaplayer.video;

namespace fs = std::filesystem;

class TestCacheClock : public QObject {
  Q_OBJECT
private slots:
  void lruEviction() {
    QTemporaryDir dir; QVERIFY(dir.isValid());
    const fs::path root = fs::path(dir.path().toStdString());
    QImage img(64, 64, QImage::Format_ARGB32);
    img.fill(Qt::red);
    for (int i = 0; i < 4; ++i)
      QVERIFY(img.save(QString::fromStdString((root / (std::to_string(i) + ".png")).string())));
    mp::artwork::ArtworkCache cache(1); // бюджет 1 байт -> setBudget поднимет до 1 МБ
    cache.setBudget(1); // 1 МБ минимум
    for (int i = 0; i < 4; ++i) QVERIFY(cache.get(root / (std::to_string(i) + ".png")).has_value());
    QVERIFY(cache.usedBytes() <= cache.budget());
    QVERIFY(cache.get(root / "0.png").has_value()); // повторная загрузка допустима
  }
  void oversizedArtworkRejected() {
    QTemporaryDir dir; QVERIFY(dir.isValid());
    const fs::path big = fs::path(dir.path().toStdString()) / "big.png";
    QImage img(9000, 9000, QImage::Format_ARGB32); // > 8192
    img.fill(Qt::blue);
    QVERIFY(img.save(QString::fromStdString(big.string())));
    auto r = mp::artwork::loadArtworkFile(big);
    QVERIFY(!r.has_value());
  }
  void letterbox() {
    const auto r = mp::video::letterbox(1920, 1080, 800, 600);
    QVERIFY(qAbs(r.w - 800) < 1e-9);
    QVERIFY(qAbs(r.h - 450) < 1e-9);
    QVERIFY(qAbs(r.y - 75) < 1e-9);
  }
  void audioClockSpeed() {
    mp::audio::AudioClock c;
    c.reset(10.0, 1'000'000);
    c.speed = 2.0;
    QVERIFY(qAbs(c.at(2'000'000) - 12.0) < 1e-9);
  }
  void wallClockPause() {
    mp::audio::WallClock w;
    w.reset(5.0);
    QTest::qWait(30);
    w.pause();
    const double p = w.at();
    QTest::qWait(30);
    QVERIFY(qAbs(w.at() - p) < 1e-9);
    w.resume();
    QVERIFY(w.at() >= p);
  }
  void fftPeak() {
    std::array<float, 1024> in{};
    std::array<float, 512> out{};
    for (int i = 0; i < 1024; ++i)
      in[std::size_t(i)] = std::sin(2.0 * 3.14159265358979 * 8.0 * i / 1024.0);
    mp::audio::spectrum(in, out);
    const auto peak = std::max_element(out.begin(), out.end()) - out.begin();
    QCOMPARE(peak, 8);
  }
};
QTEST_GUILESS_MAIN(TestCacheClock)
#include "test_cache_clock.moc"
#include <QtTest/QtTest>
#include <atomic>
#include <thread>
import mediaplayer.ffmpeg;

class TestQueue : public QObject {
  Q_OBJECT
private slots:
  void throughputAndBackpressure() {
    mp::ffmpeg::BoundedQueue<int> q(4, 1000);
    std::atomic<int> consumed{0};
    std::jthread prod([&](std::stop_token st) {
      for (int i = 0; i < 5000; ++i) if (!q.push(i, 0, 4, st)) return;
      q.close();
    });
    std::jthread cons([&](std::stop_token st) {
      mp::ffmpeg::BoundedQueue<int>::Item it;
      while (q.pop(it, st)) { QCOMPARE(it.serial, 0); ++consumed; }
    });
    cons.join(); prod.join();
    QCOMPARE(consumed.load(), 5000);
  }
  void stopWakesBlockedPush() {
    mp::ffmpeg::BoundedQueue<int> q(1, 8);
    std::stop_source ss;
    QVERIFY(q.push(1, 0, 4, ss.get_token()));
    std::jthread t([&](std::stop_token) { QVERIFY(!q.push(2, 0, 4, ss.get_token())); });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    ss.request_stop();
    t.join();
    QCOMPARE(q.size(), std::size_t(1));
  }
  void closeWakesPop() {
    mp::ffmpeg::BoundedQueue<int> q(2, 100);
    std::jthread t([&](std::stop_token st) {
      mp::ffmpeg::BoundedQueue<int>::Item it;
      QVERIFY(!q.pop(it, st));
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    q.close();
    t.join();
  }
  void serialClear() {
    mp::ffmpeg::BoundedQueue<int> q(4, 100);
    QVERIFY(q.push(7, 3, 4, {}));
    q.clear();
    QVERIFY(q.push(8, 4, 4, {}));
    mp::ffmpeg::BoundedQueue<int>::Item it;
    QVERIFY(q.pop(it, {}));
    QCOMPARE(it.value, 8);
    QCOMPARE(it.serial, 4);
  }
};
QTEST_GUILESS_MAIN(TestQueue)
#include "test_queue.moc"
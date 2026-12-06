#include <QtTest/QtTest>
import mediaplayer.visualization;
import mediaplayer.domain;

class TestLua : public QObject {
  Q_OBJECT
private slots:
  void sandboxRemovesDangerousLibs() {
    mp::visualization::LuaSandbox sb;
    auto r = sb.load(R"lua(
      assert(io == nil and os == nil and package == nil and debug == nil)
      assert(dofile == nil and loadfile == nil and string.dump == nil)
      assert(load("\27Lua") == nil) -- бинарный chunk запрещён режимом "t"
      function draw(input) return {} end
    )lua");
    QVERIFY(r.has_value());
  }
  void instructionBudget() {
    mp::visualization::LuaLimits lim; lim.instructions = 200000; lim.wallMs = 2000;
    mp::visualization::LuaSandbox sb(lim);
    auto r = sb.load("function draw(input) while true do end end");
    QVERIFY(r.has_value());
    mp::visualization::VizInput in;
    auto d = sb.callDraw(in);
    QVERIFY(!d.has_value()); // budget exceeded, хост жив
    QVERIFY(QString::fromStdString(d.error().message).contains("budget"));
  }
  void memoryLimit() {
    mp::visualization::LuaLimits lim; lim.memoryBytes = 256 * 1024;
    mp::visualization::LuaSandbox sb(lim);
    auto r = sb.load(R"lua(
      local t = {}
      for i = 1, 1000000 do t[i] = string.rep("x", 1024) end
      function draw(input) return {} end
    )lua");
    QVERIFY(!r.has_value()); // LUA_ERRMEM перехвачен
  }
  void drawIsolationAndFallback() {
    mp::visualization::VisualizationEngine engine;
    QVERIFY(engine.setScript("function draw(input) error('boom') end").has_value());
    mp::visualization::VizInput in;
    std::array<float, 64> bars{}; in.spectrum = bars; in.width = 400; in.height = 200;
    const auto list = engine.render(in); // не бросает; fallback-бары
    QVERIFY(!engine.lastError().empty());
    QVERIFY(engine.setScript("syntax error !!!").has_value() == false);
    QVERIFY(engine.setScript(std::string(mp::visualization::kWaveform)).has_value());
  }
  void validScriptsProduceCommands() {
    for (auto script : {mp::visualization::kWaveform, mp::visualization::kSpectrumBars, mp::visualization::kRadial}) {
      mp::visualization::LuaSandbox sb;
      QVERIFY(sb.load(std::string(script)).has_value());
      mp::visualization::VizInput in;
      std::array<float, 512> wave{}; std::array<float, 64> bars{};
      bars[3] = 0.8f;
      in.waveform = wave; in.spectrum = bars; in.width = 640; in.height = 360;
      auto d = sb.callDraw(in);
      QVERIFY(d.has_value());
      QVERIFY(!d->cmds.empty());
    }
  }
};
QTEST_GUILESS_MAIN(TestLua)
#include "test_lua.moc"
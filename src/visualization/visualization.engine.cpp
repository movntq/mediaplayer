module;
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QFile>
#include <QSaveFile>
#include <QDir>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>
module mediaplayer.visualization;
import mediaplayer.domain;

namespace mp::visualization {
namespace fs = std::filesystem;
namespace dom = domain;

VisualizationEngine::VisualizationEngine() {
  (void)setScript(std::string(kSpectrumBars));
}

dom::Result<void> VisualizationEngine::setScript(const std::string& script) {
  auto fresh = std::make_unique<LuaSandbox>();
  if (auto r = fresh->load(script); !r) return r;
  std::lock_guard lk(m_);
  sandbox_ = std::move(fresh);
  errorStreak_ = 0;
  lastError_.clear();
  return {};
}

DrawList VisualizationEngine::fallback(const VizInput& in) const {
  DrawList l;
  const std::size_t bars = std::min<std::size_t>(48, in.spectrum.size());
  if (bars == 0 || in.width <= 0) return l;
  const double bw = static_cast<double>(in.width) / static_cast<double>(bars);
  for (std::size_t i = 0; i < bars; ++i) {
    const double v = in.spectrum[i * in.spectrum.size() / bars];
    const double h = std::max(2.0, v * in.height * 0.95);
    DrawCmd c;
    c.kind = DrawCmd::Kind::Rect;
    c.a = static_cast<double>(i) * bw + 1; c.b = in.height - h; c.c = bw - 2; c.d = h;
    c.rgba = 0x607D8BFF;
    l.cmds.push_back(c);
  }
  return l;
}

DrawList VisualizationEngine::render(const VizInput& input) {
  std::lock_guard lk(m_);
  if (!sandbox_) return fallback(input);
  auto r = sandbox_->callDraw(input);
  if (!r) {
    lastError_ = r.error().message;
    if (++errorStreak_ > 30) { // скрипт стабильно ломается -> отключаем до перезагрузки
      sandbox_.reset();
      dom::log("visualization disabled: " + lastError_);
    }
    return fallback(input);
  }
  errorStreak_ = 0;
  return *r;
}

std::string VisualizationEngine::lastError() const {
  std::lock_guard lk(m_);
  return lastError_;
}

// ---- Профили ----
namespace {
bool validName(const std::string& n) {
  return !n.empty() && n.size() <= 64 &&
         std::all_of(n.begin(), n.end(), [](unsigned char c) {
           return std::isalnum(c) || c == ' ' || c == '_' || c == '-';
         });
}
} // namespace

bool isBuiltinProfile(const std::string& name) {
  return name == "waveform" || name == "spectrum" || name == "radial";
}
std::string builtinScript(const std::string& name) {
  if (name == "waveform") return std::string(kWaveform);
  if (name == "radial") return std::string(kRadial);
  return std::string(kSpectrumBars);
}

dom::Result<std::vector<std::string>> listProfiles(const fs::path& dir) {
  std::vector<std::string> out{"waveform", "spectrum", "radial"};
  std::error_code ec;
  if (fs::is_directory(dir, ec))
    for (const auto& e : fs::directory_iterator(dir, ec)) {
      if (e.path().extension() == ".json") {
        const auto stem = e.path().stem().string();
        if (validName(stem) && !isBuiltinProfile(stem)) out.push_back(stem);
      }
    }
  return out;
}

dom::Result<Profile> loadProfile(const fs::path& dir, const std::string& name) {
  if (isBuiltinProfile(name)) return Profile{name, builtinScript(name)};
  if (!validName(name)) return dom::fail<Profile>(dom::ErrorCode::Invalid, "Bad profile name");
  QFile f(QString::fromUtf8((dir / (name + ".json")).string().c_str()));
  if (!f.open(QIODevice::ReadOnly))
    return dom::fail<Profile>(dom::ErrorCode::Io, "Profile not found: " + name);
  const auto doc = QJsonDocument::fromJson(f.readAll());
  if (!doc.isObject() || doc.object().value("version").toInt() != 1)
    return dom::fail<Profile>(dom::ErrorCode::Format, "Bad profile file");
  return Profile{name, doc.object().value("script").toString().toUtf8().toStdString()};
}

dom::Result<void> saveProfile(const fs::path& dir, const Profile& p) {
  if (!validName(p.name) || isBuiltinProfile(p.name))
    return dom::fail<void>(dom::ErrorCode::Invalid, "Bad or builtin profile name");
  std::error_code ec;
  fs::create_directories(dir, ec);
  QJsonObject o;
  o["version"] = 1;
  o["name"] = QString::fromUtf8(p.name);
  o["script"] = QString::fromUtf8(p.script);
  QSaveFile f(QString::fromUtf8((dir / (p.name + ".json")).string().c_str()));
  if (!f.open(QIODevice::WriteOnly)) return dom::fail<void>(dom::ErrorCode::Io, "Cannot save profile");
  f.write(QJsonDocument(o).toJson());
  if (!f.commit()) return dom::fail<void>(dom::ErrorCode::Io, "Commit failed");
  return {};
}
} // namespace mp::visualization

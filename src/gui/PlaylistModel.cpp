#include "StdPrelude.h"
#include "PlaylistModel.h"
import mediaplayer.ui;

PlaylistModel::PlaylistModel(mp::playlist::PlaylistStore& store, QObject* parent)
    : QAbstractTableModel(parent), store_(store) {}

int PlaylistModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : static_cast<int>(store_.tracks().size());
}
int PlaylistModel::columnCount(const QModelIndex&) const { return ColumnCount; }

QVariant PlaylistModel::data(const QModelIndex& idx, int role) const {
  if (!idx.isValid() || idx.row() >= rowCount()) return {};
  const auto& t = store_.tracks()[static_cast<std::size_t>(idx.row())];
  if (role == Qt::UserRole) { // сортировка
    switch (idx.column()) {
    case Num: return idx.row();
    case Duration: return t.duration;
    case Size: return static_cast<qlonglong>(t.size);
    case Available: return t.available ? 1 : 0;
    default: return QString::fromUtf8(t.displayName().c_str()).toLower();
    }
  }
  if (role == Qt::ToolTipRole) return QString::fromUtf8(t.path.string().c_str());
  if (role != Qt::DisplayRole) return {};
  switch (idx.column()) {
  case Num: return idx.row() + 1;
  case Title: return QString::fromUtf8(t.displayName().c_str());
  case Artist: return QString::fromUtf8(t.artist.c_str());
  case Album: return QString::fromUtf8(t.album.c_str());
  case Duration: return t.duration > 0 ? QString::fromStdString(mp::ui::formatTime(t.duration)) : QString();
  case Size: return t.size > 0 ? QString::number(t.size / (1024 * 1024.0), 'f', 1) + " MB" : QString();
  case Available: return t.available ? QStringLiteral("✓") : QStringLiteral("✗");
  case Path: return QString::fromUtf8(t.path.string().c_str());
  default: return {};
  }
}

QVariant PlaylistModel::headerData(int s, Qt::Orientation o, int role) const {
  if (o != Qt::Horizontal || role != Qt::DisplayRole) return {};
  switch (s) {
  case Num: return QStringLiteral("#");
  case Title: return tr("Title");
  case Artist: return tr("Artist");
  case Album: return tr("Album");
  case Duration: return tr("Duration");
  case Size: return tr("Size");
  case Available: return tr("Available");
  case Path: return tr("Path");
  default: return {};
  }
}

Qt::ItemFlags PlaylistModel::flags(const QModelIndex& idx) const {
  auto f = QAbstractTableModel::flags(idx);
  if (idx.isValid() && !store_.tracks()[static_cast<std::size_t>(idx.row())].available) f &= ~Qt::ItemIsEnabled;
  return f;
}

void PlaylistModel::refresh() {
  beginResetModel();
  endResetModel();
}
void PlaylistModel::retranslate() {
  emit headerDataChanged(Qt::Horizontal, 0, ColumnCount - 1);
}

#include "moc_PlaylistModel.cpp"
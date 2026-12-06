#pragma once
#include <QAbstractTableModel>
#ifndef Q_MOC_RUN
import mediaplayer.playlist;
#endif

/// @brief Qt Model/View: таблица плейлиста. UserRole — сырые значения для сортировки прокси.
class PlaylistModel final : public QAbstractTableModel {
  Q_OBJECT
public:
  enum Column { Num, Title, Artist, Album, Duration, Size, Available, Path, ColumnCount };
  explicit PlaylistModel(mp::playlist::PlaylistStore& store, QObject* parent = nullptr);
  int rowCount(const QModelIndex& = {}) const override;
  int columnCount(const QModelIndex& = {}) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  QVariant headerData(int section, Qt::Orientation o, int role) const override;
  Qt::ItemFlags flags(const QModelIndex&) const override;
  void refresh();
  void retranslate();
private:
  mp::playlist::PlaylistStore& store_;
};
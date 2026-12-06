#pragma once
#include <QDialog>
#include <filesystem>
#ifndef Q_MOC_RUN
import mediaplayer.domain;
import mediaplayer.metadata;
import mediaplayer.artwork;
import mediaplayer.persistence;
#endif

class QLineEdit; class QSpinBox; class QLabel; class QTableWidget; class QCheckBox;
class QComboBox; class QListWidget; class QPushButton;

/// Редактор тегов + обложка текущего трека.
class TagEditorDialog final : public QDialog {
  Q_OBJECT
public:
  TagEditorDialog(const std::filesystem::path& file, mp::artwork::ArtworkCache& cache,
                  QWidget* parent = nullptr);
private:
  void save();
  void replaceCover();
  std::filesystem::path file_;
  mp::artwork::ArtworkCache& cache_;
  QLineEdit *title_, *artist_, *album_, *genre_, *comment_;
  QSpinBox *year_, *track_;
  QLabel* cover_;
};

/// CSV-импорт: dry-run по умолчанию, предпросмотр изменений, Apply применяет.
class CsvImportDialog final : public QDialog {
  Q_OBJECT
public:
  explicit CsvImportDialog(const std::filesystem::path& csvFile, QWidget* parent = nullptr);
private:
  void refresh();
  std::filesystem::path file_;
  mp::metadata::CsvTable table_;
  QTableWidget* preview_;
  QCheckBox* dryRun_;
  QLabel* summary_;
  QPushButton* apply_;
};

/// Импорт обложки с ручным разрешением неоднозначностей (список кандидатов).
class ArtworkImportDialog final : public QDialog {
  Q_OBJECT
public:
  ArtworkImportDialog(const std::filesystem::path& mediaFile, QWidget* parent = nullptr);
private:
  void browse();
  void apply();
  std::filesystem::path media_;
  QListWidget* candidates_;
  QString chosen_;
};

class SettingsDialog final : public QDialog {
  Q_OBJECT
public:
  explicit SettingsDialog(mp::persistence::AppSettings& settings, QWidget* parent = nullptr);
signals:
  void applied();
private:
  mp::persistence::AppSettings& s_;
  QComboBox *theme_, *locale_;
  QSpinBox* cacheMb_;
  QCheckBox *hw_, *resume_;
};
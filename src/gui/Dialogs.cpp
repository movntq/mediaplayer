#include "StdPrelude.h"
#include "ArtworkQt.h"
#include "Dialogs.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLineEdit>
#include <QSpinBox>
#include <QLabel>
#include <QTableWidget>
#include <QHeaderView>
#include <QCheckBox>
#include <QComboBox>
#include <QListWidget>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QPixmap>
#include <QImage>
import mediaplayer.metadata;
import mediaplayer.artwork;
import mediaplayer.persistence;

namespace fs = std::filesystem;

// ---- TagEditorDialog ----
TagEditorDialog::TagEditorDialog(const fs::path& file, mp::artwork::ArtworkCache& cache, QWidget* parent)
    : QDialog(parent), file_(file), cache_(cache) {
  setWindowTitle(tr("Tag Editor — %1").arg(QString::fromUtf8(file.filename().string().c_str())));
  auto* layout = new QVBoxLayout(this);
  auto* form = new QFormLayout;
  const auto tags = mp::metadata::readTags(file);
  const auto val = [&](const std::string& s) { return QString::fromUtf8(s.c_str()); };
  title_ = new QLineEdit(tags ? val(tags->title) : QString());
  artist_ = new QLineEdit(tags ? val(tags->artist) : QString());
  album_ = new QLineEdit(tags ? val(tags->album) : QString());
  genre_ = new QLineEdit(tags ? val(tags->genre) : QString());
  comment_ = new QLineEdit(tags ? val(tags->comment) : QString());
  year_ = new QSpinBox; year_->setRange(0, 9999); year_->setValue(tags ? tags->year : 0);
  track_ = new QSpinBox; track_->setRange(0, 9999); track_->setValue(tags ? tags->trackNo : 0);
  form->addRow(tr("Title"), title_);
  form->addRow(tr("Artist"), artist_);
  form->addRow(tr("Album"), album_);
  form->addRow(tr("Genre"), genre_);
  form->addRow(tr("Year"), year_);
  form->addRow(tr("Track"), track_);
  form->addRow(tr("Comment"), comment_);
  layout->addLayout(form);
  cover_ = new QLabel;
  cover_->setFixedSize(160, 160);
  cover_->setScaledContents(true);
  cover_->setAccessibleName(tr("Cover art"));
  if (auto pics = mp::metadata::readPictures(file); pics && !pics->empty()) {
    QImage img;
    if (img.loadFromData(pics->front().data.data(), static_cast<int>(pics->front().data.size())))
      cover_->setPixmap(QPixmap::fromImage(img));
  }
  auto* coverRow = new QHBoxLayout;
  coverRow->addWidget(cover_);
  auto* replace = new QPushButton(tr("Replace cover…"));
  connect(replace, &QPushButton::clicked, this, &TagEditorDialog::replaceCover);
  coverRow->addWidget(replace);
  coverRow->addStretch();
  layout->addLayout(coverRow);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
  connect(buttons, &QDialogButtonBox::accepted, this, &TagEditorDialog::save);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  layout->addWidget(buttons);
}

void TagEditorDialog::save() {
  mp::domain::TagData t;
  t.title = title_->text().toUtf8().toStdString();
  t.artist = artist_->text().toUtf8().toStdString();
  t.album = album_->text().toUtf8().toStdString();
  t.genre = genre_->text().toUtf8().toStdString();
  t.comment = comment_->text().toUtf8().toStdString();
  t.year = year_->value();
  t.trackNo = track_->value();
  if (auto r = mp::metadata::writeTags(file_, t); !r) {
    QMessageBox::warning(this, tr("Tag Editor"), QString::fromUtf8(r.error().message.c_str()));
    return;
  }
  accept();
}

void TagEditorDialog::replaceCover() {
  const auto path = QFileDialog::getOpenFileName(this, tr("Choose image"), {},
                                                 tr("Images (*.jpg *.jpeg *.png *.webp *.bmp)"));
  if (path.isEmpty()) return;
  auto img = mp::artwork::loadArtworkFile(path.toUtf8().toStdString());
  if (!img) { QMessageBox::warning(this, tr("Artwork"), QString::fromUtf8(img.error().message.c_str())); return; }
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return;
  const auto bytes = f.readAll();
  mp::domain::Picture pic;
  pic.mime = path.endsWith(".png") ? "image/png" : "image/jpeg";
  pic.data.assign(bytes.begin(), bytes.end());
  if (auto r = mp::metadata::embedPicture(file_, pic); !r) {
    QMessageBox::warning(this, tr("Artwork"), QString::fromUtf8(r.error().message.c_str()));
    return;
  }
	cover_->setPixmap(QPixmap::fromImage(mp::gui::toQImage(*img)));
}

// ---- CsvImportDialog ----
CsvImportDialog::CsvImportDialog(const fs::path& csvFile, QWidget* parent)
    : QDialog(parent), file_(csvFile) {
  setWindowTitle(tr("CSV Import — preview"));
  resize(760, 480);
  auto* layout = new QVBoxLayout(this);
  QFile f(QString::fromUtf8(csvFile.string().c_str()));
  QString error;
  if (f.open(QIODevice::ReadOnly)) {
    auto parsed = mp::metadata::csvParse(f.readAll().toStdString());
    if (parsed) table_ = std::move(*parsed);
    else error = QString::fromUtf8(parsed.error().message.c_str());
  } else error = tr("Cannot read file");
  summary_ = new QLabel(error.isEmpty() ? tr("Parsing…") : error);
  layout->addWidget(summary_);
  preview_ = new QTableWidget;
  preview_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  preview_->horizontalHeader()->setStretchLastSection(true);
  layout->addWidget(preview_);
  dryRun_ = new QCheckBox(tr("Dry run (preview only, no writes)"));
  dryRun_->setChecked(true);
  connect(dryRun_, &QCheckBox::toggled, this, &CsvImportDialog::refresh);
  layout->addWidget(dryRun_);
  auto* buttons = new QDialogButtonBox;
  apply_ = buttons->addButton(tr("Apply"), QDialogButtonBox::ActionRole);
  buttons->addButton(QDialogButtonBox::Close);
  connect(apply_, &QPushButton::clicked, this, [this] {
    dryRun_->setChecked(false);
    refresh();
    accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  layout->addWidget(buttons);
  refresh();
}

void CsvImportDialog::refresh() {
  apply_->setEnabled(!dryRun_->isChecked());
  auto report = mp::metadata::csvApply(table_, true); // предпросмотр всегда dry-run
  if (!report) { summary_->setText(QString::fromUtf8(report.error().message.c_str())); return; }
  summary_->setText(tr("%1 changes, %2 rows skipped, %3 errors")
                        .arg(report->changes.size()).arg(report->skipped).arg(report->errors.size()));
  preview_->clear();
  preview_->setColumnCount(4);
  preview_->setHorizontalHeaderLabels({tr("File"), tr("Field"), tr("Old"), tr("New")});
  const int n = static_cast<int>(std::min<std::size_t>(report->changes.size(), 200));
  preview_->setRowCount(n);
  for (int i = 0; i < n; ++i) {
    const auto& c = report->changes[static_cast<std::size_t>(i)];
    preview_->setItem(i, 0, new QTableWidgetItem(QString::fromUtf8(c.path.c_str())));
    preview_->setItem(i, 1, new QTableWidgetItem(QString::fromUtf8(c.field.c_str())));
    preview_->setItem(i, 2, new QTableWidgetItem(QString::fromUtf8(c.oldValue.c_str())));
    preview_->setItem(i, 3, new QTableWidgetItem(QString::fromUtf8(c.newValue.c_str())));
  }
}

// ---- ArtworkImportDialog ----
ArtworkImportDialog::ArtworkImportDialog(const fs::path& mediaFile, QWidget* parent)
    : QDialog(parent), media_(mediaFile) {
  setWindowTitle(tr("Import cover art"));
  auto* layout = new QVBoxLayout(this);
  layout->addWidget(new QLabel(tr("Multiple images found — choose the cover manually:")));
  candidates_ = new QListWidget;
  candidates_->setViewMode(QListView::IconMode);
  candidates_->setIconSize(QSize(96, 96));
  candidates_->setResizeMode(QListView::Adjust);
  const auto list = mp::artwork::findArtworkCandidates(mediaFile.parent_path());
  for (const auto& p : list) {
    auto img = mp::artwork::loadArtworkFile(p);
    auto* item = new QListWidgetItem(QString::fromUtf8(p.filename().string().c_str()), candidates_);
    item->setData(Qt::UserRole, QString::fromUtf8(p.string().c_str()));
  	if (img)
  		item->setIcon(QIcon(QPixmap::fromImage(mp::gui::toQImage(*img))
								  .scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
  }
  if (candidates_->count() > 0) candidates_->setCurrentRow(0);
  layout->addWidget(candidates_);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  auto* browse = buttons->addButton(tr("Browse…"), QDialogButtonBox::ActionRole);
  connect(browse, &QPushButton::clicked, this, &ArtworkImportDialog::browse);
  connect(buttons, &QDialogButtonBox::accepted, this, &ArtworkImportDialog::apply);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  layout->addWidget(buttons);
}

void ArtworkImportDialog::browse() {
  chosen_ = QFileDialog::getOpenFileName(this, tr("Choose image"), {},
                                         tr("Images (*.jpg *.jpeg *.png *.webp *.bmp)"));
  if (!chosen_.isEmpty()) apply();
}

void ArtworkImportDialog::apply() {
  QString path = chosen_;
  if (path.isEmpty() && candidates_->currentItem())
    path = candidates_->currentItem()->data(Qt::UserRole).toString();
  if (path.isEmpty()) return;
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return;
  const auto bytes = f.readAll();
  if (static_cast<std::size_t>(bytes.size()) > mp::metadata::kMaxArtworkBytes) {
    QMessageBox::warning(this, tr("Artwork"), tr("Image exceeds the 16 MiB limit"));
    return;
  }
  mp::domain::Picture pic;
  pic.mime = path.endsWith(".png") ? "image/png" : "image/jpeg";
  pic.data.assign(bytes.begin(), bytes.end());
  if (auto r = mp::metadata::embedPicture(media_, pic); !r) {
    QMessageBox::warning(this, tr("Artwork"), QString::fromUtf8(r.error().message.c_str()));
    return;
  }
  accept();
}

// ---- SettingsDialog ----
SettingsDialog::SettingsDialog(mp::persistence::AppSettings& s, QWidget* parent)
    : QDialog(parent), s_(s) {
  setWindowTitle(tr("Settings"));
  auto* layout = new QVBoxLayout(this);
  auto* form = new QFormLayout;
  theme_ = new QComboBox;
  theme_->addItems({tr("System"), tr("Light"), tr("Dark")});
  theme_->setCurrentIndex(static_cast<int>(s.theme));
  locale_ = new QComboBox;
  locale_->addItems({"System", "English", "Русский"});
  locale_->setCurrentIndex(s.locale == "en" ? 1 : s.locale == "ru" ? 2 : 0);
  cacheMb_ = new QSpinBox;
  cacheMb_->setRange(1, 1024);
  cacheMb_->setValue(static_cast<int>(s.artworkCacheBytes >> 20));
  hw_ = new QCheckBox(tr("Hardware decoding (fallback to software on failure)"));
  hw_->setChecked(s.hwDecode);
  resume_ = new QCheckBox(tr("Remember track position"));
  resume_->setChecked(s.resumePosition);
  form->addRow(tr("Theme"), theme_);
  form->addRow(tr("Language"), locale_);
  form->addRow(tr("Artwork cache, MB"), cacheMb_);
  form->addRow(hw_);
  form->addRow(resume_);
  layout->addLayout(form);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  connect(buttons, &QDialogButtonBox::accepted, this, [this] {
    s_.theme = static_cast<mp::domain::Theme>(theme_->currentIndex());
    s_.locale = locale_->currentIndex() == 1 ? "en" : locale_->currentIndex() == 2 ? "ru" : "system";
    s_.artworkCacheBytes = static_cast<std::int64_t>(cacheMb_->value()) << 20;
    s_.hwDecode = hw_->isChecked();
    s_.resumePosition = resume_->isChecked();
    emit applied();
    accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  layout->addWidget(buttons);
}

#include "moc_Dialogs.cpp"
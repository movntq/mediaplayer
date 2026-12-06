#include "StdPrelude.h"
#include "LuaEditor.h"
#include <QPainter>
#include <QTextBlock>
#include <QRegularExpression>
#include <QKeyEvent>
#include <QScrollBar>
#include <QToolTip>
import mediaplayer.visualization;

class LuaHighlighter final : public QSyntaxHighlighter {
public:
  explicit LuaHighlighter(QTextDocument* doc) : QSyntaxHighlighter(doc) {
    QTextCharFormat kw; kw.setForeground(QColor(86, 156, 214)); kw.setFontWeight(QFont::Bold);
    QTextCharFormat str; str.setForeground(QColor(206, 145, 120));
    QTextCharFormat com; com.setForeground(QColor(106, 153, 85));
    QTextCharFormat num; num.setForeground(QColor(181, 206, 168));
    const QStringList keywords{"function", "end", "local", "if", "then", "else", "elseif",
                               "for", "while", "do", "repeat", "until", "return", "break",
                               "and", "or", "not", "true", "false", "nil", "in"};
    for (const auto& k : keywords)
      rules_.push_back({QRegularExpression("\\b" + k + "\\b"), kw});
    rules_.push_back({QRegularExpression("\"[^\"]*\"|'[^']*'"), str});
    rules_.push_back({QRegularExpression("\\b[0-9]+(\\.[0-9]+)?\\b"), num});
    rules_.push_back({QRegularExpression("--[^\n]*"), com});
  }
protected:
  void highlightBlock(const QString& text) override {
    for (const auto& [re, fmt] : rules_) {
      auto it = re.globalMatch(text);
      while (it.hasNext()) {
        const auto m = it.next();
        setFormat(static_cast<int>(m.capturedStart()), static_cast<int>(m.capturedLength()), fmt);
      }
    }
  }
private:
  std::vector<std::pair<QRegularExpression, QTextCharFormat>> rules_;
};

/// Кликабельная полоса: номера строк + маркеры сворачивания.
class LuaEditorMargin final : public QWidget {
public:
  explicit LuaEditorMargin(LuaEditor* editor) : QWidget(editor), editor_(editor) {}
  QSize sizeHint() const override { return {editor_->lineNumberAreaWidth(), 0}; }
protected:
  void paintEvent(QPaintEvent* e) override { editor_->lineNumberAreaPaint(e); }
  void mousePressEvent(QMouseEvent* e) override {
    const auto block = editor_->firstVisibleBlock();
    int top = static_cast<int>(
		editor_->blockBoundingGeometry(block).translated(editor_->contentOffset()).top());
    for (auto b = block; b.isValid(); b = b.next()) {
      const int bottom = top + static_cast<int>(editor_->blockBoundingRect(b).height());
      if (e->position().y() >= top && e->position().y() < bottom) {
        editor_->toggleFoldAt(b.blockNumber());
        break;
      }
      if (bottom > editor_->viewport()->height()) break;
      top = bottom;
    }
  }
private:
  LuaEditor* editor_;
};

LuaEditor::LuaEditor(QWidget* parent) : QPlainTextEdit(parent) {
  setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  setLineWrapMode(QPlainTextEdit::NoWrap);
  setAccessibleName(tr("Lua visualization editor"));
  setTabStopDistance(4 * fontMetrics().horizontalAdvance(' '));
  margin_ = new LuaEditorMargin(this);
  highlighter_ = new LuaHighlighter(document());
  validateTimer_.setSingleShot(true);
  validateTimer_.setInterval(400);
  connect(&validateTimer_, &QTimer::timeout, this, &LuaEditor::validate);
  connect(this, &QPlainTextEdit::textChanged, this, [this] {
    validateTimer_.start();
    rebuildFolds();
  });
  connect(this, &QPlainTextEdit::cursorPositionChanged, this, &LuaEditor::highlightCurrentAndBrackets);
  connect(this, &QPlainTextEdit::blockCountChanged, this, [this] {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
  });
  connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect& r, int dy) {
    if (dy) margin_->scroll(0, dy); else margin_->update(0, r.y(), margin_->width(), r.height());
  });
  setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

int LuaEditor::lineNumberAreaWidth() const {
  int digits = 1;
  for (int m = std::max(1, blockCount()); m >= 10; m /= 10) ++digits;
  return 14 + fontMetrics().horizontalAdvance('9') * digits + 12;
}

void LuaEditor::resizeEvent(QResizeEvent* e) {
  QPlainTextEdit::resizeEvent(e);
  const auto cr = contentsRect();
  margin_->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void LuaEditor::keyPressEvent(QKeyEvent* e) {
  if (e->key() == Qt::Key_Tab) { insertPlainText("  "); return; }
  QPlainTextEdit::keyPressEvent(e);
}

void LuaEditor::lineNumberAreaPaint(QPaintEvent* event) {
  QPainter p(margin_);
  p.fillRect(event->rect(), QColor(30, 30, 30));
  auto block = firstVisibleBlock();
  int top = static_cast<int>(blockBoundingGeometry(block).translated(contentOffset()).top());
  int bottom = top + static_cast<int>(blockBoundingRect(block).height());
  while (block.isValid() && top <= event->rect().bottom()) {
    if (block.isVisible() && bottom >= event->rect().top()) {
      const int num = block.blockNumber() + 1;
      p.setPen(block.blockNumber() == errorLine_ ? QColor(255, 90, 90) : QColor(130, 130, 130));
      p.drawText(0, top, margin_->width() - 14, fontMetrics().height(), Qt::AlignRight,
                 QString::number(num));
      for (const auto& f : folds_)
        if (f.start == block.blockNumber()) {
          p.setPen(QColor(180, 180, 180));
          p.drawText(margin_->width() - 12, top, 12, fontMetrics().height(), Qt::AlignCenter,
                     f.folded ? QStringLiteral("▸") : QStringLiteral("▾"));
        }
    }
    block = block.next();
    top = bottom;
    bottom = top + static_cast<int>(blockBoundingRect(block).height());
  }
}

void LuaEditor::rebuildFolds() {
  // Регион: строка, оканчивающаяся на function/then/do (без end на той же строке) -> парный end/until.
  const bool wasFolded = !folds_.empty();
  std::vector<int> oldFolded;
  if (wasFolded) for (const auto& f : folds_) if (f.folded) oldFolded.push_back(f.start);
  folds_.clear();
  std::vector<int> stack;
  const QRegularExpression opener(R"(\b(function|then|do)\s*(--.*)?$)");
  const QRegularExpression closer(R"(^\s*(end|until)\b)");
  for (auto b = document()->begin(); b.isValid(); b = b.next()) {
    const QString text = b.text();
    if (text.contains(closer) && !stack.empty()) {
      folds_.push_back(Fold{stack.back(), b.blockNumber(), false});
      stack.pop_back();
    }
    if (text.contains(opener) && !text.contains(QRegularExpression(R"(\bend\b)")))
      stack.push_back(b.blockNumber());
  }
  for (int start : oldFolded)
    for (auto& f : folds_)
      if (f.start == start) { f.folded = true; toggleFoldAt(start); }
}

void LuaEditor::toggleFoldAt(int line) {
  for (auto& f : folds_) {
    if (f.start != line) continue;
    f.folded = !f.folded;
    for (auto b = document()->findBlockByNumber(f.start + 1);
         b.isValid() && b.blockNumber() <= f.end; b = b.next()) {
      b.setVisible(!f.folded);
      b.setLineCount(f.folded ? 0 : 1);
    }
    document()->markContentsDirty(document()->findBlockByNumber(f.start).position(), 1);
    viewport()->update();
    margin_->update();
    return;
  }
}

void LuaEditor::highlightCurrentAndBrackets() {
  QList<QTextEdit::ExtraSelection> extra;
  QTextEdit::ExtraSelection line;
  line.format.setBackground(QColor(40, 40, 44));
  line.format.setProperty(QTextFormat::FullWidthSelection, true);
  line.cursor = textCursor();
  line.cursor.clearSelection();
  extra.append(line);
  // Парные скобки: поиск в пределах 10k символов.
  const QString text = toPlainText();
  const int pos = textCursor().position();
  const auto match = [&](int at, QChar open, QChar close, int dir) {
    if (at < 0 || at >= text.size() || text[at] != open) return -1;
    int depth = 0;
    for (int i = at, steps = 0; i >= 0 && i < text.size() && steps < 10000; i += dir, ++steps) {
      if (text[i] == open) depth += dir;
      else if (text[i] == close) depth -= dir;
      if (depth == 0) return i;
    }
    return -1;
  };
  for (const auto &[o, c] : {std::pair{'(', ')'}, {'{', '}'}, {'[', ']'}}) {
    for (int at : {pos - 1, pos}) {
      int other = match(at, o, c, +1);
      if (other < 0) other = match(at, c, o, -1);
      if (other >= 0) {
        for (int idx : {at, other}) {
          QTextEdit::ExtraSelection sel;
          sel.format.setBackground(QColor(70, 90, 120));
          auto cur = textCursor();
          cur.setPosition(idx);
          cur.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
          sel.cursor = cur;
          extra.append(sel);
        }
        break;
      }
    }
  }
  if (errorLine_ >= 0) {
    QTextEdit::ExtraSelection err;
    err.format.setUnderlineColor(QColor(255, 80, 80));
    err.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
    auto b = document()->findBlockByNumber(errorLine_);
    if (b.isValid()) {
      QTextCursor cur(b);
      cur.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
      err.cursor = cur;
      extra.append(err);
    }
  }
  setExtraSelections(extra);
}

void LuaEditor::validate() {
  mp::visualization::LuaSandbox probe; // диагностика в отдельной песочнице
  const auto script = toPlainText().toUtf8().toStdString();
  auto r = probe.load(script);
  errorLine_ = -1;
  if (!r) {
    diagnostic_ = QString::fromUtf8(r.error().message.c_str());
    const QRegularExpression re(":([0-9]+):");
    const auto m = re.match(diagnostic_);
    if (m.hasMatch()) errorLine_ = m.captured(1).toInt() - 1;
  } else {
    diagnostic_.clear();
    emit scriptValidated(toPlainText()); // live preview + автосохранение (MainWindow)
  }
  highlightCurrentAndBrackets();
  emit diagnosticChanged(diagnostic_);
}

#include "moc_LuaEditor.cpp"
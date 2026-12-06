#pragma once
#include <QPlainTextEdit>
#include <QSyntaxHighlighter>
#include <QWidget>
#include <QTimer>
#include <vector>
#ifndef Q_MOC_RUN
import mediaplayer.visualization;
#endif

class LuaHighlighter;

/// @brief Встроенный Lua-редактор: подсветка, номера строк, folding, парные скобки,
/// диагностика (песочная компиляция), автосохранение и live preview.
class LuaEditor final : public QPlainTextEdit {
  Q_OBJECT
public:
  explicit LuaEditor(QWidget* parent = nullptr);
  void lineNumberAreaPaint(QPaintEvent* event);
  int lineNumberAreaWidth() const;
  /// Диагностическое сообщение последней проверки (пусто = ОК).
  QString diagnostic() const { return diagnostic_; }
signals:
  void scriptValidated(const QString& script);
  void diagnosticChanged(const QString& message);
protected:
  void resizeEvent(QResizeEvent*) override;
  void keyPressEvent(QKeyEvent*) override;
private slots:
  void validate();
  void highlightCurrentAndBrackets();
private:
  friend class LuaEditorMargin;
  struct Fold { int start = 0, end = 0; bool folded = false; };
  void rebuildFolds();
  void toggleFoldAt(int line);
  QWidget* margin_;
  LuaHighlighter* highlighter_;
  QTimer validateTimer_;
  QString diagnostic_;
  std::vector<Fold> folds_;
  int errorLine_ = -1;
};
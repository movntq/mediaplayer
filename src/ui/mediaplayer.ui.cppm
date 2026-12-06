module;
#include <string>
/// @file mediaplayer.ui — не-QObject помощники. Интерфейс Qt-free;
/// Qt-реализация (темы) — в implementation-unit, иконки — на GUI-границе (GuiIcons).
export module mediaplayer.ui;
import mediaplayer.domain;

export namespace mp::ui {
	void applyTheme(domain::Theme theme);
	std::string formatTime(double seconds);
} // namespace mp::ui
module;
#include <QApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QStyleHints>
#include <QColor>
#include <cmath>
#include <cstdio>
#include <string>
module mediaplayer.ui;
import mediaplayer.domain;

namespace mp::ui {

	void applyTheme(domain::Theme theme) {
		auto* app = qApp;
		if (!app) return;
		if (theme == domain::Theme::Dark) {
			app->setStyle("Fusion");
			QPalette p;
			p.setColor(QPalette::Window, QColor(45, 45, 48));
			p.setColor(QPalette::WindowText, Qt::white);
			p.setColor(QPalette::Base, QColor(30, 30, 30));
			p.setColor(QPalette::AlternateBase, QColor(45, 45, 48));
			p.setColor(QPalette::Text, Qt::white);
			p.setColor(QPalette::Button, QColor(53, 53, 56));
			p.setColor(QPalette::ButtonText, Qt::white);
			p.setColor(QPalette::Highlight, QColor(38, 132, 196));
			p.setColor(QPalette::HighlightedText, Qt::white);
			p.setColor(QPalette::ToolTipBase, QColor(60, 60, 60));
			p.setColor(QPalette::ToolTipText, Qt::white);
			p.setColor(QPalette::PlaceholderText, QColor(160, 160, 160));
			p.setColor(QPalette::Disabled, QPalette::Text, QColor(120, 120, 120));
			p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(120, 120, 120));
			app->setPalette(p);
		} else {
			app->setPalette(QPalette{});
			app->setStyle("Fusion");
			app->styleHints()->setColorScheme(theme == domain::Theme::Light ? Qt::ColorScheme::Light
																		  : Qt::ColorScheme::Unknown);
		}
	}

	std::string formatTime(double seconds) {
		if (seconds < 0 || !std::isfinite(seconds)) seconds = 0;
		const int total = int(seconds);
		const int h = total / 3600, m = (total % 3600) / 60, s = total % 60;
		char buf[32];
		if (h > 0) std::snprintf(buf, sizeof buf, "%d:%02d:%02d", h, m, s);
		else std::snprintf(buf, sizeof buf, "%d:%02d", m, s);
		return std::string(buf);
	}
} // namespace mp::ui
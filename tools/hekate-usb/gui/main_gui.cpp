/*
 * Copyright (C) 2026 SylveonDeko
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <QApplication>
#include <QPalette>
#include <QStyle>
#include <QStyleHints>

#include "mainwindow.hpp"

static QPalette darkPalette()
{
	QPalette p;
	QColor bg(0x2D, 0x2D, 0x2D), base(0x1F, 0x1F, 0x1F), text(0xE8, 0xE8, 0xE8), accent(0x00, 0xC9, 0xA7);
	p.setColor(QPalette::Window, bg);
	p.setColor(QPalette::WindowText, text);
	p.setColor(QPalette::Base, base);
	p.setColor(QPalette::AlternateBase, bg);
	p.setColor(QPalette::ToolTipBase, base);
	p.setColor(QPalette::ToolTipText, text);
	p.setColor(QPalette::Text, text);
	p.setColor(QPalette::Button, bg);
	p.setColor(QPalette::ButtonText, text);
	p.setColor(QPalette::Highlight, accent);
	p.setColor(QPalette::HighlightedText, Qt::black);
	p.setColor(QPalette::PlaceholderText, QColor(0x90, 0x90, 0x90));
	p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x80, 0x80, 0x80));
	p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x80, 0x80, 0x80));
	p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x80, 0x80, 0x80));
	return p;
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	app.setStyle("Fusion");

	auto apply = [&app] {
		if (app.styleHints()->colorScheme() == Qt::ColorScheme::Dark)
			app.setPalette(darkPalette());
		else
			app.setPalette(app.style()->standardPalette());
	};
	apply();
	QObject::connect(app.styleHints(), &QStyleHints::colorSchemeChanged, &app, [apply](Qt::ColorScheme) { apply(); });

	MainWindow w;
	w.show();
	return app.exec();
}

/* Qualitron by DarthPoti - captura del panel sin OBS (para revisar el diseño)
 * Uso: vista_panel es-ES.ini salida-prefijo
 * Copyright (C) 2026 DarthPoti. SPDX-License-Identifier: GPL-3.0-or-later */
#include "../src/ui-qt.h"
#include <QApplication>
#include <QComboBox>
#include <QPalette>
#include <QFile>
#include <QHash>
#include <QTextStream>
#include <QWidget>
#include <QPixmap>
#include <QTimer>
#include <QTabBar>
#include <cstring>

static QHash<QByteArray, QByteArray> texts;
static const char *text(const char *k)
{
	auto it = texts.find(k);
	return it == texts.end() ? k : it->constData();
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	/* tema oscuro parecido al de OBS */
	app.setStyle("Fusion");
	QPalette pal;
	pal.setColor(QPalette::Window, QColor(0x1f, 0x22, 0x2a));
	pal.setColor(QPalette::WindowText, QColor(0xe6, 0xeb, 0xf0));
	pal.setColor(QPalette::Base, QColor(0x2b, 0x2e, 0x38));
	pal.setColor(QPalette::AlternateBase, QColor(0x25, 0x28, 0x31));
	pal.setColor(QPalette::Text, QColor(0xe6, 0xeb, 0xf0));
	pal.setColor(QPalette::Button, QColor(0x3c, 0x40, 0x4b));
	pal.setColor(QPalette::ButtonText, QColor(0xe6, 0xeb, 0xf0));
	pal.setColor(QPalette::Highlight, QColor(0x28, 0x4c, 0xb8));
	pal.setColor(QPalette::PlaceholderText, QColor(0x7d, 0x88, 0x96));
	pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x7d, 0x88, 0x96));
	app.setPalette(pal);
	QFile f(argv[1]);
	f.open(QIODevice::ReadOnly);
	while (!f.atEnd()) {
		QByteArray l = f.readLine().trimmed();
		int eq = l.indexOf('=');
		if (eq > 0) {
			QByteArray v = l.mid(eq + 1);
			if (v.startsWith('"'))
				v = v.mid(1, v.size() - 2);
			v.replace("\\n", "\n");
			texts.insert(l.left(eq), v);
		}
	}
	ql_dock_settings s = {};
	s.max_restarts = 3;
	s.wait_seconds = 2;
	ql_dock_callbacks cb = {};
	cb.text = text;
	QWidget *w = (QWidget *)ql_dock_create(QL_UI_ABI, "Qualitron 2.1.0 by DarthPoti", &s, &cb);
	w->resize(340, 640);
	w->show();
	QString out = argv[2];
	auto shot = [&](const char *name) {
		app.processEvents();
		app.processEvents();
		w->grab().save(out + name + ".png");
	};
	ql_dock_update(QL_UI_ABI, QL_LIGHT_GREEN, text("Estado.Verde"), "1080p60 (original) · 720p60 · 480p · 360p · 160p", 0, 0);
	ql_dock_set_account(QL_UI_ABI, QL_PLAT_TWITCH, QL_ACCOUNT_OFF, "", "", "", "");
	shot("1-desconectado");
	ql_dock_update(QL_UI_ABI, QL_LIGHT_RED, text("Estado.SoloOriginal"), "1080p60 (original)\nTus espectadores no pueden bajar la calidad. Pulsa «Reiniciar directo» o activa el reinicio automático en Ajustes.", 1, 0);
	ql_dock_set_account(QL_UI_ABI, QL_PLAT_TWITCH, QL_ACCOUNT_WAITING, "", "ABCD-EFGH", "", "");
	shot("2-codigo");
	ql_dock_update(QL_UI_ABI, QL_LIGHT_RESTART, text("Estado.Reinicio"), "Reinicio el directo en un segundo (intento 1 de 3). Pulsa «Cancelar reinicio» si no quieres.", 0, 1);
	ql_dock_set_account(QL_UI_ABI, QL_PLAT_TWITCH, QL_ACCOUNT_ON, "darthpoti", "", "", "");
	ql_stream_info in = {};
	strcpy(in.title, "Charlando con la comunidad | !discord !redes");
	strcpy(in.category, "Just Chatting");
	strcpy(in.category_id, "509658");
	strcpy(in.tags, "Español,Charla,Comunidad");
	strcpy(in.language, "es");
	in.live = 1;
	in.viewers = 37;
	strcpy(in.started_at, "2026-12-07T09:00:00Z");
	ql_dock_set_info(QL_UI_ABI, QL_PLAT_TWITCH, &in);
	shot("3-conectado");
	ql_dock_update(QL_UI_ABI, QL_LIGHT_GREEN, text("Estado.Verde"), "1080p60 (original) · 720p60 · 480p · 360p · 160p", 0, 0);
	shot("4-verde-conectado");
	ql_dock_update(QL_UI_ABI, QL_LIGHT_CHECKING, text("Estado.Comprobando"), "", 0, 0);
	shot("5-comprobando");

	/* Kick y YouTube */
	QTabBar *tabs = w->findChild<QTabBar *>();
	ql_dock_update(QL_UI_ABI, QL_LIGHT_GREEN, text("Estado.Verde"), "1080p60 (original) · 720p60 · 480p · 360p · 160p", 0, 0);
	tabs->setCurrentIndex(QL_PLAT_KICK);
	ql_dock_set_account(QL_UI_ABI, QL_PLAT_KICK, QL_ACCOUNT_OFF, "", "", "", "");
	shot("6-kick-desconectado");
	ql_dock_set_account(QL_UI_ABI, QL_PLAT_KICK, QL_ACCOUNT_WAITING, "", "", "", "");
	shot("7-kick-navegador");
	ql_dock_set_account(QL_UI_ABI, QL_PLAT_KICK, QL_ACCOUNT_ON, "darthpoti", "", "", "");
	ql_stream_info k = {};
	strcpy(k.title, "Charlando con la comunidad | !discord !redes");
	strcpy(k.category, "Just Chatting");
	strcpy(k.category_id, "15");
	strcpy(k.tags, "Español,Charla");
	ql_dock_set_info(QL_UI_ABI, QL_PLAT_KICK, &k);
	shot("8-kick-conectado");
	tabs->setCurrentIndex(QL_PLAT_YOUTUBE);
	ql_dock_set_account(QL_UI_ABI, QL_PLAT_YOUTUBE, QL_ACCOUNT_OFF, "", "", "", "");
	shot("9-youtube-desconectado");
	ql_dock_set_account(QL_UI_ABI, QL_PLAT_YOUTUBE, QL_ACCOUNT_WAITING, "", "QNB-TQJ-KXM", "", "");
	shot("10-youtube-codigo");
	ql_dock_set_account(QL_UI_ABI, QL_PLAT_YOUTUBE, QL_ACCOUNT_ON, "DarthPoti", "", "", "");
	ql_dock_set_categories(QL_UI_ABI, QL_PLAT_YOUTUBE, "", "Cine y animación\nMúsica\nVideojuegos\nGente y blogs\nEntretenimiento\nCiencia y tecnología\n", "1\n10\n20\n22\n24\n28\n");
	ql_stream_info y = {};
	strcpy(y.title, "Charlando con la comunidad | !discord !redes");
	strcpy(y.category_id, "22");
	strcpy(y.category, "Gente y blogs");
	y.live = 1;
	y.viewers = 12;
	strcpy(y.started_at, "2026-12-07T09:00:00Z");
	ql_dock_set_info(QL_UI_ABI, QL_PLAT_YOUTUBE, &y);
	shot("11-youtube-conectado");
	ql_stream_info none = {};
	none.no_target = 1;
	ql_dock_set_info(QL_UI_ABI, QL_PLAT_YOUTUBE, &none);
	shot("12-youtube-sin-directo");
	ql_dock_update(QL_UI_ABI, QL_LIGHT_RED, text("Estado.SoloOriginal"), "1080p60 (original)", 1, 0);
	ql_dock_set_tip(QL_UI_ABI, QL_TIP_OFFER, text("Consejo.Rojo"));
	shot("13-consejo");
	ql_dock_set_tip(QL_UI_ABI, QL_TIP_INFO, text("Consejo.Reinicia"));
	shot("14-consejo-reinicia");
	/* varias cuentas: segunda cuenta de Kick */
	ql_dock_set_tip(QL_UI_ABI, QL_TIP_NONE, "");
	ql_dock_update(QL_UI_ABI, QL_LIGHT_GREEN, text("Estado.Verde"), "1080p60 (original) · 720p60 · 480p · 360p · 160p", 0, 0);
	tabs->setCurrentIndex(QL_PLAT_KICK);
	shot("15-kick-cuentas");
	QComboBox *acc = nullptr;
	for (QComboBox *c : w->findChildren<QComboBox *>())
		if (c->isVisible() && c->itemData(c->count() - 1).toInt() == -1)
			acc = c;
	if (acc) {
		emit acc->activated(acc->count() - 1);
		shot("16-kick-anadir");
	}
	ql_dock_set_account(QL_UI_ABI, QL_SLOT(QL_PLAT_KICK, 1), QL_ACCOUNT_ON, "otrocanal", "", "", "");
	ql_stream_info k2 = {};
	strcpy(k2.title, "Segundo canal: torneo en directo");
	strcpy(k2.category, "Fortnite");
	strcpy(k2.category_id, "5");
	strcpy(k2.tags, "Torneo");
	ql_dock_set_info(QL_UI_ABI, QL_SLOT(QL_PLAT_KICK, 1), &k2);
	shot("17-kick-segunda");
	return 0;
}

/*
 * Qualitron by DarthPoti - panel de Qualitron (Qt)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Panel de OBS con el semaforo de calidades arriba (rojo, ambar, verde) y,
 * debajo, la informacion del directo en pestanas: Twitch (titulo, categoria,
 * etiquetas, idioma, contenido de marca y clasificacion), Kick (titulo,
 * categoria, etiquetas) y YouTube (titulo, categoria, hecho para ninos). Sin Q_OBJECT (no
 * hace falta moc).
 */
#include "ui-qt.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QCompleter>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QPixmap>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QAction>
#include <QMessageBox>
#include <QMetaObject>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QRadialGradient>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabBar>
#include <QStringListModel>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>
#include <cstring>

namespace {

QString u8(const char *s)
{
	return s ? QString::fromUtf8(s) : QString();
}

void copy_to(char *dst, size_t size, const QString &s)
{
	QByteArray b = s.toUtf8();
	std::strncpy(dst, b.constData(), size - 1);
	dst[size - 1] = 0;
}

/* clasificacion del contenido que se puede cambiar por la API de Twitch */
const char *const CCL_IDS[] = {"DebatedSocialIssuesAndPolitics", "DrugsIntoxication", "SexualThemes",
			       "ViolentGraphic", "Gambling", "ProfanityVulgarity"};
const int CCL_COUNT = 6;

/* idiomas del directo de Twitch (codigo, nombre en su idioma) */
const char *const LANGS[][2] = {
	{"es", "Español"},     {"en", "English"},     {"pt", "Português"},  {"fr", "Français"},
	{"de", "Deutsch"},     {"it", "Italiano"},    {"ca", "Català"},     {"eu", "Euskara"},
	{"gl", "Galego"},      {"ja", "日本語"},      {"ko", "한국어"},     {"zh", "中文"},
	{"zh-hk", "中文（香港）"}, {"ru", "Русский"},  {"uk", "Українська"}, {"pl", "Polski"},
	{"nl", "Nederlands"},  {"sv", "Svenska"},     {"no", "Norsk"},      {"da", "Dansk"},
	{"fi", "Suomi"},       {"cs", "Čeština"},     {"sk", "Slovenčina"}, {"hu", "Magyar"},
	{"ro", "Română"},      {"bg", "Български"},   {"el", "Ελληνικά"},   {"tr", "Türkçe"},
	{"ar", "العربية"},     {"he", "עברית"},       {"hi", "हिन्दी"},      {"th", "ไทย"},
	{"vi", "Tiếng Việt"},  {"id", "Bahasa Indonesia"}, {"ms", "Bahasa Melayu"}, {"tl", "Tagalog"},
	{"asl", "ASL"},        {"other", "Other / Otro"},
};

/* semaforo horizontal: rojo, ambar, verde */
class Lights : public QWidget {
public:
	explicit Lights(QWidget *parent) : QWidget(parent)
	{
		setFixedSize(108, 38);
		blink_ = new QTimer(this);
		blink_->setInterval(500);
		QObject::connect(blink_, &QTimer::timeout, this, [this]() {
			phase_ = !phase_;
			update();
		});
	}

	void setLight(int l)
	{
		light_ = l;
		phase_ = true;
		if (l == QL_LIGHT_RESTART)
			blink_->start();
		else
			blink_->stop();
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const qreal h = height();
		const qreal d = h - 12; /* diametro de cada luz */
		const qreal gap = (width() - 12 - 3 * d) / 2;
		QRectF box(1, 1, width() - 2, h - 2);
		p.setPen(QPen(QColor(0x3a, 0x44, 0x52), 1.5));
		p.setBrush(QColor(0x14, 0x19, 0x20));
		p.drawRoundedRect(box, h / 2, h / 2);

		const QColor on[3] = {QColor(0xe5, 0x3e, 0x4d), QColor(0xf2, 0xb1, 0x34), QColor(0x2e, 0xcc, 0x71)};
		bool lit[3] = {light_ == QL_LIGHT_RED, light_ == QL_LIGHT_CHECKING || (light_ == QL_LIGHT_RESTART && phase_),
			       light_ == QL_LIGHT_GREEN};
		for (int i = 0; i < 3; i++) {
			QPointF c(6 + d / 2 + i * (d + gap), h / 2);
			if (lit[i]) {
				QRadialGradient glow(c, d * 0.85);
				QColor g = on[i];
				g.setAlpha(120);
				glow.setColorAt(0.5, g);
				g.setAlpha(0);
				glow.setColorAt(1.0, g);
				p.setPen(Qt::NoPen);
				p.setBrush(glow);
				p.drawEllipse(c, d * 0.85, d * 0.85);
				QRadialGradient core(c - QPointF(d * 0.15, d * 0.18), d * 0.7);
				core.setColorAt(0, on[i].lighter(150));
				core.setColorAt(1, on[i]);
				p.setBrush(core);
			} else {
				p.setPen(QPen(QColor(0, 0, 0, 120), 1));
				p.setBrush(on[i].darker(420));
			}
			p.drawEllipse(c, d / 2, d / 2);
		}
	}

private:
	int light_ = QL_LIGHT_OFF;
	bool phase_ = true;
	QTimer *blink_;
};

QLabel *section_title(const QString &t, QWidget *parent)
{
	auto *l = new QLabel(t.toUpper(), parent);
	l->setStyleSheet(QStringLiteral("QLabel{color:#4a9be0;font-weight:bold;letter-spacing:1px;font-size:11px;}"));
	return l;
}

/* informacion del directo de una plataforma (Twitch, Kick o YouTube) */
class PlatformBox : public QWidget {
public:
	PlatformBox(int plat, const ql_dock_callbacks &cb, QWidget *parent) : QWidget(parent), plat_(plat), cb_(cb)
	{
		/* plat es el hueco (QL_SLOT): plataforma + cuenta */
		twitch_ = QL_SLOT_PLAT(plat) == QL_PLAT_TWITCH;
		kick_ = QL_SLOT_PLAT(plat) == QL_PLAT_KICK;
		youtube_ = QL_SLOT_PLAT(plat) == QL_PLAT_YOUTUBE;
		maxTitle_ = twitch_ ? 140 : youtube_ ? 100 : 0;

		auto *root = new QVBoxLayout(this);
		root->setContentsMargins(0, 4, 0, 0);
		root->setSpacing(6);
		buildOff(root);
		buildWait(root);
		buildOn(root);

		uptime_ = new QTimer(this);
		uptime_->setInterval(30000);
		QObject::connect(uptime_, &QTimer::timeout, this, [this]() { showLive(); });
		setAccount(QL_ACCOUNT_OFF, QString(), QString(), QString(), QString());
	}

	QString t(const char *key) const { return cb_.text ? u8(cb_.text(key)) : QString::fromUtf8(key); }

	/* textos propios de cada plataforma: Panel.X (Twitch), Panel.Kick.X, Panel.YouTube.X */
	QString tp(const char *key) const
	{
		QByteArray k("Panel.");
		if (kick_)
			k += "Kick.";
		else if (youtube_)
			k += "YouTube.";
		k += key;
		return t(k.constData());
	}

	void showPage(QWidget *page)
	{
		for (QWidget *w : {pageOff_, pageWait_, pageOn_})
			w->setVisible(w == page);
	}

	void setAccount(int state, const QString &login, const QString &code, const QString &url, const QString &msg)
	{
		if (state == QL_ACCOUNT_ON) {
			showPage(pageOn_);
			who_->setText(t("Panel.ConectadoComo").arg(login));
			setMessage(msg, false);
		} else if (state == QL_ACCOUNT_WAITING) {
			showPage(pageWait_);
			code_->setText(code);
			code_->setVisible(!code.isEmpty());
			copy_->setVisible(!code.isEmpty());
			url_ = url;
			waitHelp_->setText(tp("Codigo.Ayuda"));
		} else {
			showPage(pageOff_);
			connect_->setEnabled(state != QL_ACCOUNT_BUSY);
			offMsg_->setText(msg);
			offMsg_->setVisible(!msg.isEmpty());
		}
	}

	void openUrl()
	{
		if (!url_.isEmpty())
			QDesktopServices::openUrl(QUrl(url_));
	}

	void setInfo(const ql_stream_info &in)
	{
		title_edit_->setText(u8(in.title));
		categoryName_ = u8(in.category);
		categoryId_ = u8(in.category_id);
		if (youtube_) {
			int i = catCombo_->findData(categoryId_);
			if (i < 0 && !categoryId_.isEmpty()) {
				catCombo_->addItem(categoryName_, categoryId_);
				i = catCombo_->count() - 1;
			}
			catCombo_->setCurrentIndex(i);
			kids_->setChecked(in.kids != 0);
		} else {
			category_->setText(categoryName_);
		}
		if (tags_)
			tags_->setText(u8(in.tags).split(QLatin1Char(','), Qt::SkipEmptyParts).join(QStringLiteral(", ")));
		if (twitch_) {
			int li = lang_->findData(u8(in.language));
			if (li < 0 && in.language[0]) {
				lang_->addItem(u8(in.language), u8(in.language));
				li = lang_->count() - 1;
			}
			lang_->setCurrentIndex(li < 0 ? 0 : li);
			branded_->setChecked(in.branded != 0);
			QStringList on = u8(in.labels).split(QLatin1Char(','), Qt::SkipEmptyParts);
			for (int i = 0; i < CCL_COUNT; i++)
				ccl_[i]->setChecked(on.contains(QString::fromLatin1(CCL_IDS[i])));
		}
		noTarget_ = in.no_target != 0;
		form_->setEnabled(!noTarget_);
		save_->setEnabled(!noTarget_);
		live_ = in.live != 0;
		viewers_ = in.viewers;
		started_ = QDateTime::fromString(u8(in.started_at), Qt::ISODate);
		showLive();
		if (live_)
			uptime_->start();
		else
			uptime_->stop();
		updateCounter();
	}

	void setCategories(const QString &query, const QString &names, const QString &ids)
	{
		QStringList n = names.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
		QStringList i = ids.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
		if (youtube_) {
			/* lista fija de YouTube: se rellena el desplegable */
			QString keep = catCombo_->currentData().toString();
			catCombo_->clear();
			for (int k = 0; k < n.size() && k < i.size(); k++)
				catCombo_->addItem(n[k], i[k]);
			if (keep.isEmpty())
				keep = categoryId_;
			int idx = catCombo_->findData(keep);
			catCombo_->setCurrentIndex(idx);
			return;
		}
		for (int k = 0; k < n.size() && k < i.size(); k++)
			known_.insert(n[k].toLower(), qMakePair(n[k], i[k]));
		if (query.trimmed().compare(category_->text().trimmed(), Qt::CaseInsensitive) != 0)
			return; /* ha seguido escribiendo: llegara otra respuesta */
		model_->setStringList(n);
		if (category_->hasFocus() && !n.isEmpty())
			completer_->complete();
	}

	void setMessage(const QString &m, bool error)
	{
		msg_->setText(m);
		msg_->setVisible(!m.isEmpty());
		msg_->setStyleSheet(error ? QStringLiteral("QLabel{color:#e5534b;}") : QStringLiteral("QLabel{color:#2ecc71;}"));
		save_->setEnabled(!noTarget_);
	}

private:
	QString buttonStyle() const
	{
		const char *bg = twitch_ ? "#6441a5" : kick_ ? "#53fc18" : "#e62117";
		const char *fg = kick_ ? "#0b0e11" : "white";
		const char *dis = twitch_ ? "#3b2a5c" : kick_ ? "#2c6b15" : "#7a1c17";
		return QStringLiteral("QPushButton{background:%1;color:%2;font-weight:bold;padding:6px;border-radius:4px;}"
				      "QPushButton:disabled{background:%3;color:#bbb;}")
			.arg(QLatin1String(bg), QLatin1String(fg), QLatin1String(dis));
	}

	void buildOff(QVBoxLayout *root)
	{
		pageOff_ = new QWidget(this);
		auto *off = new QVBoxLayout(pageOff_);
		off->setContentsMargins(0, 0, 0, 0);
		auto *help = new QLabel(tp("Conectar.Ayuda"), pageOff_);
		help->setWordWrap(true);
		help->setStyleSheet(QStringLiteral("QLabel{color:#9aa6b4;}"));
		off->addWidget(help);
		if (QL_SLOT_ACC(plat_) > 0) {
			/* otra cuenta: el navegador autoriza con la cuenta que tenga abierta */
			auto *other = new QLabel(t("Panel.OtraCuenta.Ayuda"), pageOff_);
			other->setWordWrap(true);
			other->setStyleSheet(QStringLiteral("QLabel{color:#f2b134;}"));
			off->addWidget(other);
		}
		connect_ = new QPushButton(tp("Conectar"), pageOff_);
		connect_->setStyleSheet(buttonStyle());
		off->addWidget(connect_);
		offMsg_ = new QLabel(pageOff_);
		offMsg_->setWordWrap(true);
		offMsg_->setStyleSheet(QStringLiteral("QLabel{color:#e5534b;}"));
		off->addWidget(offMsg_);
		root->addWidget(pageOff_);
		QObject::connect(connect_, &QPushButton::clicked, this, [this]() {
			if (cb_.account_connect)
				cb_.account_connect(cb_.data, plat_);
		});
	}

	void buildWait(QVBoxLayout *root)
	{
		pageWait_ = new QWidget(this);
		auto *wait = new QVBoxLayout(pageWait_);
		wait->setContentsMargins(0, 0, 0, 0);
		waitHelp_ = new QLabel(pageWait_);
		waitHelp_->setWordWrap(true);
		wait->addWidget(waitHelp_);
		code_ = new QLabel(pageWait_);
		code_->setAlignment(Qt::AlignCenter);
		code_->setMinimumHeight(56);
		code_->setTextInteractionFlags(Qt::TextSelectableByMouse);
		code_->setStyleSheet(QStringLiteral(
			"QLabel{font-family:monospace;font-size:24px;font-weight:bold;letter-spacing:4px;"
			"color:#ffffff;background:#14191f;border:1px solid %1;border-radius:6px;padding:8px;}")
					     .arg(QLatin1String(twitch_ ? "#6441a5" : "#e62117")));
		wait->addWidget(code_);
		auto *wrow = new QHBoxLayout();
		auto *open = new QPushButton(tp("Abrir"), pageWait_);
		copy_ = new QPushButton(t("Panel.CopiarCodigo"), pageWait_);
		auto *wcancel = new QPushButton(t("Panel.CancelarConexion"), pageWait_);
		wrow->addWidget(open);
		wrow->addWidget(copy_);
		wrow->addWidget(wcancel);
		wait->addLayout(wrow);
		root->addWidget(pageWait_);
		QObject::connect(open, &QPushButton::clicked, this, [this]() { openUrl(); });
		QObject::connect(copy_, &QPushButton::clicked, this,
				 [this]() { QApplication::clipboard()->setText(code_->text()); });
		QObject::connect(wcancel, &QPushButton::clicked, this, [this]() {
			if (cb_.account_cancel)
				cb_.account_cancel(cb_.data, plat_);
		});
	}

	void buildOn(QVBoxLayout *root)
	{
		pageOn_ = new QWidget(this);
		auto *on = new QVBoxLayout(pageOn_);
		on->setContentsMargins(0, 0, 0, 0);
		auto *head = new QHBoxLayout();
		who_ = new QLabel(pageOn_);
		who_->setStyleSheet(QStringLiteral("QLabel{color:#9aa6b4;}"));
		auto *disc = new QToolButton(pageOn_);
		disc->setText(t("Panel.Desconectar"));
		disc->setAutoRaise(true);
		head->addWidget(who_, 1);
		head->addWidget(disc);
		on->addLayout(head);
		liveLabel_ = new QLabel(pageOn_);
		liveLabel_->setWordWrap(true);
		on->addWidget(liveLabel_);

		form_ = new QWidget(pageOn_);
		auto *fv = new QVBoxLayout(form_);
		fv->setContentsMargins(0, 0, 0, 0);
		auto *form = new QFormLayout();
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		form->setRowWrapPolicy(QFormLayout::WrapLongRows);
		title_edit_ = new QLineEdit(form_);
		title_edit_->setMaxLength(maxTitle_ ? maxTitle_ : 255);
		counter_ = new QLabel(form_);
		counter_->setStyleSheet(QStringLiteral("QLabel{color:#6b7684;font-size:10px;}"));
		counter_->setVisible(maxTitle_ > 0);
		auto *trow = new QVBoxLayout();
		trow->setSpacing(1);
		trow->addWidget(title_edit_);
		trow->addWidget(counter_, 0, Qt::AlignRight);
		form->addRow(t("Panel.Titulo"), trow);

		if (youtube_) {
			catCombo_ = new QComboBox(form_);
			form->addRow(t("Panel.Categoria"), catCombo_);
		} else {
			category_ = new QLineEdit(form_);
			category_->setPlaceholderText(t("Panel.Categoria.Ayuda"));
			model_ = new QStringListModel(this);
			completer_ = new QCompleter(model_, this);
			completer_->setCaseSensitivity(Qt::CaseInsensitive);
			completer_->setFilterMode(Qt::MatchContains);
			category_->setCompleter(completer_);
			form->addRow(t("Panel.Categoria"), category_);
		}

		if (!youtube_) {
			tags_ = new QLineEdit(form_);
			tags_->setPlaceholderText(t("Panel.Etiquetas.Ayuda"));
			form->addRow(t("Panel.Etiquetas"), tags_);
		}

		if (twitch_) {
			lang_ = new QComboBox(form_);
			for (const auto &l : LANGS)
				lang_->addItem(QString::fromUtf8(l[1]), QString::fromLatin1(l[0]));
			form->addRow(t("Panel.Idioma"), lang_);
		}
		if (youtube_) {
			auto *th = new QHBoxLayout();
			thumbPreview_ = new QLabel(form_);
			thumbPreview_->setVisible(false);
			auto *pick = new QPushButton(t("Panel.YouTube.Miniatura.Elegir"), form_);
			pick->setToolTip(t("Panel.YouTube.Miniatura.Ayuda"));
			th->addWidget(thumbPreview_);
			th->addWidget(pick, 1);
			form->addRow(t("Panel.YouTube.Miniatura"), th);
			QObject::connect(pick, &QPushButton::clicked, this, [this]() { pickThumbnail(); });
		}
		fv->addLayout(form);

		if (youtube_) {
			kids_ = new QCheckBox(t("Panel.YouTube.Ninos"), form_);
			kids_->setToolTip(t("Panel.YouTube.Ninos.Ayuda"));
			fv->addWidget(kids_);
		}

		if (twitch_) {
			branded_ = new QCheckBox(t("Panel.Marca"), form_);
			fv->addWidget(branded_);
			auto *cclToggle = new QToolButton(form_);
			cclToggle->setText(t("Panel.Clasificacion"));
			cclToggle->setCheckable(true);
			cclToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
			cclToggle->setArrowType(Qt::RightArrow);
			cclToggle->setAutoRaise(true);
			fv->addWidget(cclToggle);
			auto *cclBox = new QWidget(form_);
			auto *ccl = new QVBoxLayout(cclBox);
			ccl->setContentsMargins(14, 0, 0, 0);
			for (int i = 0; i < CCL_COUNT; i++) {
				QByteArray key = QByteArray("Panel.CCL.") + CCL_IDS[i];
				ccl_[i] = new QCheckBox(t(key.constData()), cclBox);
				ccl->addWidget(ccl_[i]);
			}
			cclBox->setVisible(false);
			fv->addWidget(cclBox);
			QObject::connect(cclToggle, &QToolButton::toggled, this, [cclToggle, cclBox](bool v) {
				cclBox->setVisible(v);
				cclToggle->setArrowType(v ? Qt::DownArrow : Qt::RightArrow);
			});
		}
		on->addWidget(form_);

		auto *brow = new QHBoxLayout();
		save_ = new QPushButton(tp("Guardar"), pageOn_);
		save_->setDefault(true);
		save_->setStyleSheet(QStringLiteral("QPushButton{font-weight:bold;}"));
		auto *reload = new QPushButton(t("Panel.Recargar"), pageOn_);
		brow->addWidget(save_, 1);
		brow->addWidget(reload);
		on->addLayout(brow);
		msg_ = new QLabel(pageOn_);
		msg_->setWordWrap(true);
		msg_->setVisible(false);
		on->addWidget(msg_);
		root->addWidget(pageOn_);

		if (category_) {
			search_ = new QTimer(this);
			search_->setSingleShot(true);
			search_->setInterval(300);
			QObject::connect(search_, &QTimer::timeout, this, [this]() {
				QString q = category_->text().trimmed();
				if (q.size() >= 2 && cb_.category_search) {
					QByteArray b = q.toUtf8();
					cb_.category_search(cb_.data, plat_, b.constData());
				}
			});
			QObject::connect(category_, &QLineEdit::textEdited, this,
					 [this](const QString &) { search_->start(); });
		}
		QObject::connect(title_edit_, &QLineEdit::textChanged, this, [this](const QString &) { updateCounter(); });
		QObject::connect(disc, &QToolButton::clicked, this, [this]() {
			if (cb_.account_disconnect)
				cb_.account_disconnect(cb_.data, plat_);
		});
		QObject::connect(reload, &QPushButton::clicked, this, [this]() {
			setMessage(QString(), false);
			if (cb_.info_reload)
				cb_.info_reload(cb_.data, plat_);
		});
		QObject::connect(save_, &QPushButton::clicked, this, [this]() { save(); });
		QObject::connect(title_edit_, &QLineEdit::returnPressed, this, [this]() { save(); });
	}

	void pickThumbnail()
	{
		QString f = QFileDialog::getOpenFileName(this, t("Panel.YouTube.Miniatura.Elegir"), QString(),
							 t("Panel.YouTube.Miniatura.Filtro") +
								 QStringLiteral(" (*.jpg *.jpeg *.png)"));
		if (f.isEmpty())
			return;
		if (QFileInfo(f).size() > 2 * 1024 * 1024) {
			setMessage(t("YouTube.Miniatura.Grande"), true);
			return;
		}
		QPixmap px(f);
		if (!px.isNull()) {
			thumbPreview_->setPixmap(px.scaled(64, 36, Qt::KeepAspectRatio, Qt::SmoothTransformation));
			thumbPreview_->setVisible(true);
		}
		if (cb_.thumbnail_set) {
			QByteArray b = f.toUtf8();
			cb_.thumbnail_set(cb_.data, plat_, b.constData());
		}
	}

	void updateCounter()
	{
		if (maxTitle_)
			counter_->setText(QStringLiteral("%1/%2").arg(title_edit_->text().size()).arg(maxTitle_));
	}

	void showLive()
	{
		if (noTarget_) {
			liveLabel_->setText(t("Panel.YouTube.SinDirecto"));
			liveLabel_->setStyleSheet(QStringLiteral("QLabel{color:#f2b134;}"));
			return;
		}
		if (!live_) {
			liveLabel_->setText(youtube_ ? t("Panel.YouTube.Programado") : t("Panel.SinDirecto"));
			liveLabel_->setStyleSheet(QStringLiteral("QLabel{color:#9aa6b4;}"));
			return;
		}
		QString up;
		if (started_.isValid()) {
			qint64 secs = started_.secsTo(QDateTime::currentDateTimeUtc());
			if (secs < 0)
				secs = 0;
			up = QStringLiteral("%1:%2").arg(secs / 3600).arg((secs / 60) % 60, 2, 10, QLatin1Char('0'));
		}
		liveLabel_->setText(t("Panel.EnDirecto").arg(viewers_).arg(up));
		liveLabel_->setStyleSheet(QStringLiteral("QLabel{color:#e5534b;font-weight:bold;}"));
	}

	void save()
	{
		if (noTarget_)
			return;
		ql_stream_info in = {};
		copy_to(in.title, sizeof(in.title), title_edit_->text().trimmed());
		if (youtube_) {
			copy_to(in.category, sizeof(in.category), catCombo_->currentText());
			copy_to(in.category_id, sizeof(in.category_id), catCombo_->currentData().toString());
			in.kids = kids_->isChecked() ? 1 : 0;
		} else {
			QString cat = category_->text().trimmed();
			copy_to(in.category, sizeof(in.category), cat);
			QString id;
			if (cat.compare(categoryName_, Qt::CaseInsensitive) == 0)
				id = categoryId_;
			else if (known_.contains(cat.toLower()))
				id = known_.value(cat.toLower()).second;
			copy_to(in.category_id, sizeof(in.category_id), id);
		}
		if (tags_) {
			QStringList tags;
			for (QString tg : tags_->text().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
				tg = tg.trimmed().remove(QLatin1Char('#'));
				if (twitch_)
					tg.remove(QLatin1Char(' '));
				if (!tg.isEmpty())
					tags << tg;
			}
			copy_to(in.tags, sizeof(in.tags), tags.join(QLatin1Char(',')));
		}
		if (twitch_) {
			copy_to(in.language, sizeof(in.language), lang_->currentData().toString());
			in.branded = branded_->isChecked() ? 1 : 0;
			QStringList on;
			for (int i = 0; i < CCL_COUNT; i++)
				if (ccl_[i]->isChecked())
					on << QString::fromLatin1(CCL_IDS[i]);
			copy_to(in.labels, sizeof(in.labels), on.join(QLatin1Char(',')));
		}
		save_->setEnabled(false);
		msg_->setText(t("Panel.Guardando"));
		msg_->setStyleSheet(QStringLiteral("QLabel{color:#9aa6b4;}"));
		msg_->setVisible(true);
		if (cb_.info_save)
			cb_.info_save(cb_.data, plat_, &in);
	}

	int plat_;
	ql_dock_callbacks cb_;
	bool twitch_ = false, kick_ = false, youtube_ = false;
	int maxTitle_ = 140;
	QString url_;
	QWidget *pageOff_ = nullptr, *pageWait_ = nullptr, *pageOn_ = nullptr, *form_ = nullptr;
	QPushButton *connect_ = nullptr, *copy_ = nullptr, *save_ = nullptr;
	QLabel *offMsg_ = nullptr, *waitHelp_ = nullptr, *code_ = nullptr, *who_ = nullptr, *liveLabel_ = nullptr;
	QLineEdit *title_edit_ = nullptr, *category_ = nullptr, *tags_ = nullptr;
	QComboBox *catCombo_ = nullptr, *lang_ = nullptr;
	QLabel *counter_ = nullptr, *msg_ = nullptr;
	QCheckBox *branded_ = nullptr, *kids_ = nullptr, *ccl_[CCL_COUNT] = {};
	QLabel *thumbPreview_ = nullptr;
	QStringListModel *model_ = nullptr;
	QCompleter *completer_ = nullptr;
	QTimer *search_ = nullptr, *uptime_ = nullptr;
	QHash<QString, QPair<QString, QString>> known_;
	QString categoryName_, categoryId_;
	bool live_ = false, noTarget_ = false;
	int viewers_ = 0;
	QDateTime started_;
};

class Dock : public QWidget {
public:
	Dock(const char *footer, const ql_dock_settings *s, const ql_dock_callbacks *cb)
		: QWidget(nullptr),
		  cb_(*cb)
	{
		setObjectName(QStringLiteral("QualitronDock"));
		auto *outer = new QVBoxLayout(this);
		outer->setContentsMargins(0, 0, 0, 0);
		auto *scroll = new QScrollArea(this);
		scroll->setWidgetResizable(true);
		scroll->setFrameShape(QFrame::NoFrame);
		scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		outer->addWidget(scroll);
		auto *content = new QWidget(scroll);
		scroll->setWidget(content);
		auto *root = new QVBoxLayout(content);
		root->setContentsMargins(10, 8, 10, 8);
		root->setSpacing(6);

		buildLights(root, content);
		buildInfo(root, content);
		buildSettings(root, content, s);

		root->addStretch(1);
		auto *foot = new QLabel(u8(footer), content);
		foot->setAlignment(Qt::AlignRight);
		foot->setStyleSheet(QStringLiteral("QLabel{color:#6b7684;font-size:10px;}"));
		root->addWidget(foot);

		setState(QL_LIGHT_OFF, t("Estado.Apagado"), t("Estado.Inicial.Detalle"), false, false);
	}

	QSize sizeHint() const override { return QSize(340, 600); }

	QString t(const char *key) const { return cb_.text ? u8(cb_.text(key)) : QString::fromUtf8(key); }

	PlatformBox *box(int slot) const { return slot >= 0 && slot < QL_SLOT_COUNT ? boxes_[slot] : nullptr; }

	void selectTab(int plat)
	{
		curPlat_ = plat;
		int show = QL_SLOT(plat, curAcc_[plat]);
		for (int i = 0; i < QL_SLOT_COUNT; i++)
			boxes_[i]->setVisible(i == show);
		for (int p = 0; p < QL_PLAT_COUNT; p++)
			accRow_[p]->setVisible(p == plat && rowWanted(p));
	}

	/* ---------- varias cuentas por plataforma ---------- */

	bool slotVisible(int plat, int acc) const
	{
		int s = QL_SLOT(plat, acc);
		return acc == 0 || state_[s] != QL_ACCOUNT_OFF || added_[s];
	}

	bool rowWanted(int plat) const
	{
		if (state_[QL_SLOT(plat, 0)] == QL_ACCOUNT_ON)
			return true;
		for (int a = 1; a < QL_MAX_ACCOUNTS; a++)
			if (slotVisible(plat, a))
				return true;
		return false;
	}

	void refreshAccounts(int plat)
	{
		QComboBox *c = accSel_[plat];
		QSignalBlocker block(c);
		c->clear();
		bool free = false;
		for (int a = 0; a < QL_MAX_ACCOUNTS; a++) {
			int s = QL_SLOT(plat, a);
			if (!slotVisible(plat, a)) {
				free = true;
				continue;
			}
			QString name = state_[s] == QL_ACCOUNT_ON && !login_[s].isEmpty()
					       ? login_[s]
					       : t("Panel.Cuenta.SinConectar").arg(a + 1);
			c->addItem(name, a);
		}
		if (free && state_[QL_SLOT(plat, 0)] == QL_ACCOUNT_ON)
			c->addItem(t("Panel.Cuenta.Anadir"), -1);
		int i = c->findData(curAcc_[plat]);
		c->setCurrentIndex(i < 0 ? 0 : i);
		if (i < 0)
			curAcc_[plat] = 0;
		if (plat == curPlat_)
			selectTab(plat);
	}

	void accountChanged(int slot, int state, const QString &login)
	{
		if (slot < 0 || slot >= QL_SLOT_COUNT)
			return;
		int plat = QL_SLOT_PLAT(slot), acc = QL_SLOT_ACC(slot);
		/* una cuenta extra que se desconecta desaparece de la lista */
		if (acc > 0 && state == QL_ACCOUNT_OFF && state_[slot] == QL_ACCOUNT_ON) {
			added_[slot] = false;
			if (curAcc_[plat] == acc)
				curAcc_[plat] = 0;
		}
		state_[slot] = state;
		if (!login.isEmpty())
			login_[slot] = login;
		refreshAccounts(plat);
	}

	void pickAccount(int plat, int index)
	{
		int acc = accSel_[plat]->itemData(index).toInt();
		if (acc < 0) {
			for (int a = 1; a < QL_MAX_ACCOUNTS; a++) {
				if (!slotVisible(plat, a)) {
					added_[QL_SLOT(plat, a)] = true;
					acc = a;
					break;
				}
			}
			if (acc < 0)
				acc = 0;
		}
		curAcc_[plat] = acc;
		refreshAccounts(plat);
	}

	/* ---------- semaforo ---------- */

	void setTip(int kind, const QString &text)
	{
		tipText_->setText(text);
		tipText_->setVisible(kind != QL_TIP_NONE && !text.isEmpty());
		tipRow_->setVisible(kind == QL_TIP_OFFER && !text.isEmpty());
	}

	void setState(int light, const QString &title, const QString &detail, bool canRestart, bool pending)
	{
		lights_->setLight(light);
		title_->setText(title);
		detail_->setText(detail);
		detail_->setVisible(!detail.isEmpty());
		restart_->setVisible(canRestart && !pending);
		cancel_->setVisible(pending);
		check_->setEnabled(light != QL_LIGHT_RESTART);
		QString col = light == QL_LIGHT_GREEN	? QStringLiteral("#2ecc71")
			      : light == QL_LIGHT_RED	? QStringLiteral("#e5534b")
			      : light == QL_LIGHT_OFF	? QString()
							: QStringLiteral("#f2b134");
		title_->setStyleSheet(col.isEmpty() ? QString() : QStringLiteral("QLabel{color:%1;}").arg(col));
	}

private:
	void buildLights(QVBoxLayout *root, QWidget *parent)
	{
		root->addWidget(section_title(t("Panel.Semaforo"), parent));
		auto *row = new QHBoxLayout();
		row->setSpacing(10);
		lights_ = new Lights(parent);
		row->addWidget(lights_, 0, Qt::AlignTop);
		auto *texts = new QVBoxLayout();
		texts->setSpacing(2);
		title_ = new QLabel(parent);
		QFont tf = title_->font();
		tf.setBold(true);
		tf.setPointSizeF(tf.pointSizeF() * 1.15);
		title_->setFont(tf);
		title_->setWordWrap(true);
		texts->addWidget(title_);
		detail_ = new QLabel(parent);
		detail_->setWordWrap(true);
		detail_->setTextInteractionFlags(Qt::TextSelectableByMouse);
		detail_->setStyleSheet(QStringLiteral("QLabel{color:#9aa6b4;}"));
		texts->addWidget(detail_);
		row->addLayout(texts, 1);
		root->addLayout(row);

		auto *buttons = new QHBoxLayout();
		check_ = new QPushButton(t("Panel.Comprobar"), parent);
		restart_ = new QPushButton(t("Panel.Reiniciar"), parent);
		cancel_ = new QPushButton(t("Panel.Cancelar"), parent);
		cancel_->setStyleSheet(QStringLiteral("QPushButton{font-weight:bold;}"));
		buttons->addWidget(check_);
		buttons->addWidget(restart_);
		buttons->addWidget(cancel_);
		root->addLayout(buttons);

		/* consejo: Retransmision mejorada (calidades desde el primer segundo) */
		tipText_ = new QLabel(parent);
		tipText_->setWordWrap(true);
		tipText_->setStyleSheet(
			QStringLiteral("QLabel{border:1px solid #3d8fe0;border-radius:4px;padding:6px;}"));
		root->addWidget(tipText_);
		tipRow_ = new QWidget(parent);
		auto *tb = new QHBoxLayout(tipRow_);
		tb->setContentsMargins(0, 0, 0, 0);
		tipOn_ = new QPushButton(t("Consejo.Activar"), tipRow_);
		tipOn_->setStyleSheet(QStringLiteral("QPushButton{font-weight:bold;}"));
		tipOff_ = new QPushButton(t("Consejo.Ocultar"), tipRow_);
		tb->addWidget(tipOn_);
		tb->addWidget(tipOff_);
		root->addWidget(tipRow_);
		tipText_->setVisible(false);
		tipRow_->setVisible(false);
		QObject::connect(tipOn_, &QPushButton::clicked, this, [this]() {
			if (cb_.tip_action)
				cb_.tip_action(cb_.data, QL_TIP_ACTIVATE);
		});
		QObject::connect(tipOff_, &QPushButton::clicked, this, [this]() {
			if (cb_.tip_action)
				cb_.tip_action(cb_.data, QL_TIP_HIDE);
		});

		QObject::connect(check_, &QPushButton::clicked, this, [this]() {
			if (cb_.check_now)
				cb_.check_now(cb_.data);
		});
		QObject::connect(restart_, &QPushButton::clicked, this, [this]() {
			auto r = QMessageBox::question(this, t("Panel.Confirmar.Titulo"), t("Panel.Confirmar.Texto"),
						       QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
			if (r == QMessageBox::Yes && cb_.restart_now)
				cb_.restart_now(cb_.data);
		});
		QObject::connect(cancel_, &QPushButton::clicked, this, [this]() {
			if (cb_.cancel_restart)
				cb_.cancel_restart(cb_.data);
		});
	}

	void buildInfo(QVBoxLayout *root, QWidget *parent)
	{
		auto *line = new QFrame(parent);
		line->setFrameShape(QFrame::HLine);
		line->setStyleSheet(QStringLiteral("QFrame{color:#2e3947;}"));
		root->addSpacing(4);
		root->addWidget(line);
		root->addWidget(section_title(t("Panel.Info"), parent));

		tabs_ = new QTabBar(parent);
		tabs_->setExpanding(true);
		tabs_->setDrawBase(true);
		tabs_->addTab(QStringLiteral("Twitch"));
		tabs_->addTab(QStringLiteral("Kick"));
		tabs_->addTab(QStringLiteral("YouTube"));
		tabs_->setTabToolTip(QL_PLAT_YOUTUBE, t("Panel.YouTube.Beta"));
		root->addWidget(tabs_);
		for (int p = 0; p < QL_PLAT_COUNT; p++) {
			accRow_[p] = new QWidget(parent);
			auto *row = new QHBoxLayout(accRow_[p]);
			row->setContentsMargins(0, 4, 0, 0);
			row->addWidget(new QLabel(t("Panel.Cuenta"), accRow_[p]));
			accSel_[p] = new QComboBox(accRow_[p]);
			accSel_[p]->setToolTip(t("Panel.Cuenta.Ayuda"));
			row->addWidget(accSel_[p], 1);
			root->addWidget(accRow_[p]);
			QObject::connect(accSel_[p], QOverload<int>::of(&QComboBox::activated), this,
					 [this, p](int i) { pickAccount(p, i); });
		}
		for (int i = 0; i < QL_SLOT_COUNT; i++) {
			boxes_[i] = new PlatformBox(i, cb_, parent);
			root->addWidget(boxes_[i]);
		}
		for (int p = 0; p < QL_PLAT_COUNT; p++)
			refreshAccounts(p);
		selectTab(QL_PLAT_TWITCH);
		QObject::connect(tabs_, &QTabBar::currentChanged, this, [this](int i) { selectTab(i); });
	}

	void buildSettings(QVBoxLayout *root, QWidget *parent, const ql_dock_settings *s)
	{
		auto *line = new QFrame(parent);
		line->setFrameShape(QFrame::HLine);
		line->setStyleSheet(QStringLiteral("QFrame{color:#2e3947;}"));
		root->addSpacing(4);
		root->addWidget(line);
		auto *toggle = new QToolButton(parent);
		toggle->setText(t("Panel.Ajustes"));
		toggle->setCheckable(true);
		toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		toggle->setArrowType(Qt::RightArrow);
		toggle->setAutoRaise(true);
		root->addWidget(toggle);

		auto *box = new QWidget(parent);
		auto *form = new QFormLayout(box);
		form->setContentsMargins(4, 0, 4, 0);
		form->setRowWrapPolicy(QFormLayout::WrapLongRows);
		channel_ = new QLineEdit(box);
		channel_->setPlaceholderText(t("Panel.Canal.Ayuda"));
		channel_->setText(u8(s->channel));
		channel_->setMaxLength(60);
		form->addRow(t("Panel.Canal"), channel_);
		auto_ = new QCheckBox(t("Panel.ReinicioAuto"), box);
		auto_->setChecked(s->auto_restart != 0);
		form->addRow(auto_);
		max_ = new QSpinBox(box);
		max_->setRange(1, 10);
		max_->setValue(s->max_restarts);
		max_->setEnabled(auto_->isChecked());
		form->addRow(t("Panel.ReiniciosMax"), max_);
		wait_ = new QSpinBox(box);
		wait_->setRange(0, 300);
		wait_->setSuffix(t("Panel.Segundos"));
		wait_->setValue(s->wait_seconds);
		form->addRow(t("Panel.Espera"), wait_);
		vod_ = new QCheckBox(t("Panel.Vods"), box);
		vod_->setChecked(s->vod_delete != 0);
		vod_->setToolTip(t("Panel.Vods.Ayuda"));
		form->addRow(vod_);
		vodMin_ = new QSpinBox(box);
		vodMin_->setRange(1, 600);
		vodMin_->setSuffix(t("Panel.Minutos"));
		vodMin_->setValue(s->vod_minutes > 0 ? s->vod_minutes : 5);
		vodMin_->setEnabled(vod_->isChecked());
		vodMin_->setToolTip(t("Panel.Vods.Ayuda"));
		form->addRow(t("Panel.Vods.Minutos"), vodMin_);
		box->setVisible(false);
		root->addWidget(box);

		QObject::connect(toggle, &QToolButton::toggled, this, [toggle, box](bool on) {
			box->setVisible(on);
			toggle->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
		});
		QObject::connect(channel_, &QLineEdit::editingFinished, this, [this]() { saveSettings(); });
		QObject::connect(auto_, &QCheckBox::toggled, this, [this](bool) { saveSettings(); });
		QObject::connect(max_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { saveSettings(); });
		QObject::connect(wait_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { saveSettings(); });
		QObject::connect(vod_, &QCheckBox::toggled, this, [this](bool) { saveSettings(); });
		QObject::connect(vodMin_, QOverload<int>::of(&QSpinBox::valueChanged), this,
				 [this](int) { saveSettings(); });
	}

	void saveSettings()
	{
		ql_dock_settings s = {};
		copy_to(s.channel, sizeof(s.channel), channel_->text().trimmed());
		s.auto_restart = auto_->isChecked() ? 1 : 0;
		s.max_restarts = max_->value();
		s.wait_seconds = wait_->value();
		s.vod_delete = vod_->isChecked() ? 1 : 0;
		s.vod_minutes = vodMin_->value();
		max_->setEnabled(auto_->isChecked());
		vodMin_->setEnabled(vod_->isChecked());
		if (cb_.settings_changed)
			cb_.settings_changed(cb_.data, &s);
	}

	ql_dock_callbacks cb_;
	/* semaforo */
	Lights *lights_;
	QLabel *title_, *detail_;
	QPushButton *check_, *restart_, *cancel_;
	QLabel *tipText_;
	QWidget *tipRow_;
	QPushButton *tipOn_, *tipOff_;
	/* informacion del directo */
	QTabBar *tabs_;
	PlatformBox *boxes_[QL_SLOT_COUNT];
	QWidget *accRow_[QL_PLAT_COUNT];
	QComboBox *accSel_[QL_PLAT_COUNT];
	int curAcc_[QL_PLAT_COUNT] = {};
	int curPlat_ = QL_PLAT_TWITCH;
	int state_[QL_SLOT_COUNT] = {};
	QString login_[QL_SLOT_COUNT];
	bool added_[QL_SLOT_COUNT] = {};
	/* ajustes del semaforo */
	QLineEdit *channel_;
	QCheckBox *auto_, *vod_;
	QSpinBox *max_, *wait_, *vodMin_;
};

QPointer<Dock> g_dock;

template<typename F> void on_ui(F f)
{
	if (qApp)
		QMetaObject::invokeMethod(qApp, f, Qt::QueuedConnection);
}

} // namespace

extern "C" void *ql_dock_create(int abi, const char *footer, const struct ql_dock_settings *initial,
				const struct ql_dock_callbacks *cb)
{
	if (abi != QL_UI_ABI || !initial || !cb)
		return nullptr;
	if (!g_dock)
		g_dock = new Dock(footer, initial, cb);
	return g_dock.data();
}

extern "C" void ql_dock_update(int abi, int light, const char *title, const char *detail, int can_restart,
			       int restart_pending)
{
	if (abi != QL_UI_ABI)
		return;
	QString t = u8(title), d = u8(detail);
	bool cr = can_restart != 0, rp = restart_pending != 0;
	on_ui([=]() {
		if (g_dock)
			g_dock->setState(light, t, d, cr, rp);
	});
}

extern "C" void ql_dock_set_account(int abi, int plat, int state, const char *login, const char *code,
				    const char *url, const char *message)
{
	if (abi != QL_UI_ABI)
		return;
	QString l = u8(login), c = u8(code), u = u8(url), m = u8(message);
	on_ui([=]() {
		PlatformBox *b = g_dock ? g_dock->box(plat) : nullptr;
		if (!b)
			return;
		b->setAccount(state, l, c, u, m);
		g_dock->accountChanged(plat, state, l);
		if (state == QL_ACCOUNT_WAITING)
			b->openUrl();
	});
}

extern "C" void ql_dock_set_info(int abi, int plat, const struct ql_stream_info *info)
{
	if (abi != QL_UI_ABI || !info)
		return;
	ql_stream_info copy = *info;
	on_ui([=]() {
		PlatformBox *b = g_dock ? g_dock->box(plat) : nullptr;
		if (b)
			b->setInfo(copy);
	});
}

extern "C" void ql_dock_set_categories(int abi, int plat, const char *query, const char *names, const char *ids)
{
	if (abi != QL_UI_ABI)
		return;
	QString q = u8(query), n = u8(names), i = u8(ids);
	on_ui([=]() {
		PlatformBox *b = g_dock ? g_dock->box(plat) : nullptr;
		if (b)
			b->setCategories(q, n, i);
	});
}

extern "C" void ql_dock_set_message(int abi, int plat, const char *message, int error)
{
	if (abi != QL_UI_ABI)
		return;
	QString m = u8(message);
	bool e = error != 0;
	on_ui([=]() {
		PlatformBox *b = g_dock ? g_dock->box(plat) : nullptr;
		if (b)
			b->setMessage(m, e);
	});
}

extern "C" void ql_dock_set_tip(int abi, int kind, const char *text)
{
	if (abi != QL_UI_ABI)
		return;
	QString m = u8(text);
	on_ui([=]() {
		if (g_dock)
			g_dock->setTip(kind, m);
	});
}

extern "C" void ql_dock_reveal(int abi)
{
	if (abi != QL_UI_ABI || !g_dock)
		return;
	/* el panel vive dentro de un QDockWidget de OBS */
	QWidget *dock = g_dock->parentWidget();
	if (dock) {
		dock->show();
		dock->raise();
	}
}

/* ---------- Herramientas > CodePoti > Qualitron ----------
 * Convencion comun de los plugins de DarthPoti (igual que Movetron y
 * Clipatron): QMenu "CodePotiMenu" (titulo "CodePoti") hijo directo de
 * "menuTools", al principio de Herramientas con un separador; dentro, un
 * submenu por plugin con objectName "CodePoti.<Plugin>" en orden alfabetico.
 * Al cerrar OBS cada plugin quita lo suyo (y CodePoti si queda vacio). */

namespace {
QPointer<QMenu> g_plugin_menu;
QList<QPointer<QAction>> g_actions;
} // namespace

extern "C" int ql_menu_add(int abi, void *main_window, const char *plugin, const char *label, void (*cb)(void *),
			   void *data)
{
	if (abi != QL_UI_ABI || !main_window || !plugin || !label || !cb)
		return 0;
	QWidget *mw = static_cast<QWidget *>(main_window);
	QMenu *tools = mw->findChild<QMenu *>(QStringLiteral("menuTools"));
	if (!tools)
		return 0;
	tools->setEnabled(true);
	QMenu *cp = tools->findChild<QMenu *>(QStringLiteral("CodePotiMenu"), Qt::FindDirectChildrenOnly);
	if (!cp) {
		cp = new QMenu(QStringLiteral("CodePoti"), tools);
		cp->setObjectName(QStringLiteral("CodePotiMenu"));
		QList<QAction *> acts = tools->actions();
		if (acts.isEmpty()) {
			tools->addMenu(cp);
		} else {
			tools->insertMenu(acts.first(), cp);
			tools->insertSeparator(acts.first());
		}
	}
	QString name = QString::fromUtf8(plugin);
	QString obj = QStringLiteral("CodePoti.") + name;
	QMenu *sub = cp->findChild<QMenu *>(obj, Qt::FindDirectChildrenOnly);
	if (!sub) {
		sub = new QMenu(name, cp);
		sub->setObjectName(obj);
		QAction *before = nullptr;
		for (QAction *a : cp->actions()) {
			if (a->menu() && a->menu()->title().compare(name, Qt::CaseInsensitive) > 0) {
				before = a;
				break;
			}
		}
		if (before)
			cp->insertMenu(before, sub);
		else
			cp->addMenu(sub);
	}
	g_plugin_menu = sub;
	QAction *act = sub->addAction(QString::fromUtf8(label));
	QObject::connect(act, &QAction::triggered, act, [cb, data]() { cb(data); });
	g_actions.push_back(act);
	return 1;
}

extern "C" void ql_menu_remove_all(int abi)
{
	if (abi != QL_UI_ABI)
		return;
	for (auto &a : g_actions)
		delete a.data();
	g_actions.clear();
	if (g_plugin_menu) {
		QMenu *cp = qobject_cast<QMenu *>(g_plugin_menu->parent());
		delete g_plugin_menu.data();
		if (cp && cp->actions().isEmpty())
			delete cp;
	}
}

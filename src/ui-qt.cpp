/*
 * Qualitron by DarthPoti - panel de Qualitron (Qt)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Panel de OBS con el semaforo de calidades arriba (rojo, ambar, verde) y,
 * debajo, la informacion del directo de Twitch: titulo, categoria,
 * etiquetas, idioma, contenido de marca y clasificacion. Sin Q_OBJECT (no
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
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QRadialGradient>
#include <QScrollArea>
#include <QSpinBox>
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

		uptime_ = new QTimer(this);
		uptime_->setInterval(30000);
		QObject::connect(uptime_, &QTimer::timeout, this, [this]() { showLive(); });

		setState(QL_LIGHT_OFF, t("Estado.Apagado"), t("Estado.Inicial.Detalle"), false, false);
		setAccount(QL_ACCOUNT_OFF, QString(), QString(), QString(), QString());
	}

	QSize sizeHint() const override { return QSize(340, 600); }

	QString t(const char *key) const { return cb_.text ? u8(cb_.text(key)) : QString::fromUtf8(key); }

	/* ---------- semaforo ---------- */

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

	/* ---------- cuenta ---------- */

	/* la pila solo ocupa lo que mide la pagina visible */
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
			url_ = url;
			waitHelp_->setText(t("Panel.Codigo.Ayuda"));
		} else {
			showPage(pageOff_);
			connect_->setEnabled(state != QL_ACCOUNT_BUSY);
			offMsg_->setText(msg);
			offMsg_->setVisible(!msg.isEmpty());
		}
	}

	void openActivation()
	{
		if (!url_.isEmpty())
			QDesktopServices::openUrl(QUrl(url_));
	}

	/* ---------- informacion del directo ---------- */

	void setInfo(const ql_stream_info &in)
	{
		title_edit_->setText(u8(in.title));
		category_->setText(u8(in.category));
		categoryName_ = u8(in.category);
		categoryId_ = u8(in.category_id);
		tags_->setText(u8(in.tags).split(QLatin1Char(','), Qt::SkipEmptyParts).join(QStringLiteral(", ")));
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
		save_->setEnabled(true);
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

		stack_ = new QVBoxLayout();
		stack_->setContentsMargins(0, 0, 0, 0);
		root->addLayout(stack_);

		/* sin conectar */
		pageOff_ = new QWidget(parent);
		auto *off = new QVBoxLayout(pageOff_);
		off->setContentsMargins(0, 0, 0, 0);
		auto *help = new QLabel(t("Panel.Conectar.Ayuda"), pageOff_);
		help->setWordWrap(true);
		help->setStyleSheet(QStringLiteral("QLabel{color:#9aa6b4;}"));
		off->addWidget(help);
		connect_ = new QPushButton(t("Panel.Conectar"), pageOff_);
		connect_->setStyleSheet(QStringLiteral(
			"QPushButton{background:#6441a5;color:white;font-weight:bold;padding:6px;border-radius:4px;}"
			"QPushButton:disabled{background:#3b2a5c;color:#bbb;}"));
		off->addWidget(connect_);
		offMsg_ = new QLabel(pageOff_);
		offMsg_->setWordWrap(true);
		offMsg_->setStyleSheet(QStringLiteral("QLabel{color:#e5534b;}"));
		off->addWidget(offMsg_);
		stack_->addWidget(pageOff_);
		QObject::connect(connect_, &QPushButton::clicked, this, [this]() {
			if (cb_.twitch_connect)
				cb_.twitch_connect(cb_.data);
		});

		/* esperando el codigo */
		pageWait_ = new QWidget(parent);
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
			"color:#ffffff;background:#14191f;border:1px solid #6441a5;border-radius:6px;padding:8px;}"));
		wait->addWidget(code_);
		auto *wrow = new QHBoxLayout();
		auto *open = new QPushButton(t("Panel.AbrirTwitch"), pageWait_);
		auto *copy = new QPushButton(t("Panel.CopiarCodigo"), pageWait_);
		auto *wcancel = new QPushButton(t("Panel.CancelarConexion"), pageWait_);
		wrow->addWidget(open);
		wrow->addWidget(copy);
		wrow->addWidget(wcancel);
		wait->addLayout(wrow);
		stack_->addWidget(pageWait_);
		QObject::connect(open, &QPushButton::clicked, this, [this]() { openActivation(); });
		QObject::connect(copy, &QPushButton::clicked, this,
				 [this]() { QApplication::clipboard()->setText(code_->text()); });
		QObject::connect(wcancel, &QPushButton::clicked, this, [this]() {
			if (cb_.twitch_cancel)
				cb_.twitch_cancel(cb_.data);
		});

		/* conectada: formulario */
		pageOn_ = new QWidget(parent);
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
		on->addWidget(liveLabel_);

		auto *form = new QFormLayout();
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		form->setRowWrapPolicy(QFormLayout::WrapLongRows);
		title_edit_ = new QLineEdit(pageOn_);
		title_edit_->setMaxLength(140);
		counter_ = new QLabel(pageOn_);
		counter_->setStyleSheet(QStringLiteral("QLabel{color:#6b7684;font-size:10px;}"));
		auto *trow = new QVBoxLayout();
		trow->setSpacing(1);
		trow->addWidget(title_edit_);
		trow->addWidget(counter_, 0, Qt::AlignRight);
		form->addRow(t("Panel.Titulo"), trow);

		category_ = new QLineEdit(pageOn_);
		category_->setPlaceholderText(t("Panel.Categoria.Ayuda"));
		model_ = new QStringListModel(this);
		completer_ = new QCompleter(model_, this);
		completer_->setCaseSensitivity(Qt::CaseInsensitive);
		completer_->setFilterMode(Qt::MatchContains);
		category_->setCompleter(completer_);
		form->addRow(t("Panel.Categoria"), category_);

		tags_ = new QLineEdit(pageOn_);
		tags_->setPlaceholderText(t("Panel.Etiquetas.Ayuda"));
		form->addRow(t("Panel.Etiquetas"), tags_);

		lang_ = new QComboBox(pageOn_);
		for (const auto &l : LANGS)
			lang_->addItem(QString::fromUtf8(l[1]), QString::fromLatin1(l[0]));
		form->addRow(t("Panel.Idioma"), lang_);
		on->addLayout(form);

		branded_ = new QCheckBox(t("Panel.Marca"), pageOn_);
		on->addWidget(branded_);

		auto *cclToggle = new QToolButton(pageOn_);
		cclToggle->setText(t("Panel.Clasificacion"));
		cclToggle->setCheckable(true);
		cclToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		cclToggle->setArrowType(Qt::RightArrow);
		cclToggle->setAutoRaise(true);
		on->addWidget(cclToggle);
		auto *cclBox = new QWidget(pageOn_);
		auto *ccl = new QVBoxLayout(cclBox);
		ccl->setContentsMargins(14, 0, 0, 0);
		for (int i = 0; i < CCL_COUNT; i++) {
			QByteArray key = QByteArray("Panel.CCL.") + CCL_IDS[i];
			ccl_[i] = new QCheckBox(t(key.constData()), cclBox);
			ccl->addWidget(ccl_[i]);
		}
		cclBox->setVisible(false);
		on->addWidget(cclBox);
		QObject::connect(cclToggle, &QToolButton::toggled, this, [cclToggle, cclBox](bool v) {
			cclBox->setVisible(v);
			cclToggle->setArrowType(v ? Qt::DownArrow : Qt::RightArrow);
		});

		auto *brow = new QHBoxLayout();
		save_ = new QPushButton(t("Panel.Guardar"), pageOn_);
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
		stack_->addWidget(pageOn_);

		search_ = new QTimer(this);
		search_->setSingleShot(true);
		search_->setInterval(300);
		QObject::connect(search_, &QTimer::timeout, this, [this]() {
			QString q = category_->text().trimmed();
			if (q.size() >= 2 && cb_.category_search) {
				QByteArray b = q.toUtf8();
				cb_.category_search(cb_.data, b.constData());
			}
		});
		QObject::connect(category_, &QLineEdit::textEdited, this, [this](const QString &) { search_->start(); });
		QObject::connect(title_edit_, &QLineEdit::textChanged, this, [this](const QString &) { updateCounter(); });
		QObject::connect(disc, &QToolButton::clicked, this, [this]() {
			if (cb_.twitch_disconnect)
				cb_.twitch_disconnect(cb_.data);
		});
		QObject::connect(reload, &QPushButton::clicked, this, [this]() {
			setMessage(QString(), false);
			if (cb_.info_reload)
				cb_.info_reload(cb_.data);
		});
		QObject::connect(save_, &QPushButton::clicked, this, [this]() { save(); });
		QObject::connect(title_edit_, &QLineEdit::returnPressed, this, [this]() { save(); });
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
	}

	void updateCounter() { counter_->setText(QStringLiteral("%1/140").arg(title_edit_->text().size())); }

	void showLive()
	{
		if (!live_) {
			liveLabel_->setText(t("Panel.SinDirecto"));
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
		ql_stream_info in = {};
		copy_to(in.title, sizeof(in.title), title_edit_->text().trimmed());
		QString cat = category_->text().trimmed();
		copy_to(in.category, sizeof(in.category), cat);
		QString id;
		if (cat.compare(categoryName_, Qt::CaseInsensitive) == 0)
			id = categoryId_;
		else if (known_.contains(cat.toLower()))
			id = known_.value(cat.toLower()).second;
		copy_to(in.category_id, sizeof(in.category_id), id);
		QStringList tags;
		for (QString tg : tags_->text().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
			tg = tg.trimmed().remove(QLatin1Char(' ')).remove(QLatin1Char('#'));
			if (!tg.isEmpty())
				tags << tg;
		}
		copy_to(in.tags, sizeof(in.tags), tags.join(QLatin1Char(',')));
		copy_to(in.language, sizeof(in.language), lang_->currentData().toString());
		in.branded = branded_->isChecked() ? 1 : 0;
		QStringList on;
		for (int i = 0; i < CCL_COUNT; i++)
			if (ccl_[i]->isChecked())
				on << QString::fromLatin1(CCL_IDS[i]);
		copy_to(in.labels, sizeof(in.labels), on.join(QLatin1Char(',')));
		save_->setEnabled(false);
		msg_->setText(t("Panel.Guardando"));
		msg_->setStyleSheet(QStringLiteral("QLabel{color:#9aa6b4;}"));
		msg_->setVisible(true);
		if (cb_.info_save)
			cb_.info_save(cb_.data, &in);
	}

	void saveSettings()
	{
		ql_dock_settings s = {};
		copy_to(s.channel, sizeof(s.channel), channel_->text().trimmed());
		s.auto_restart = auto_->isChecked() ? 1 : 0;
		s.max_restarts = max_->value();
		s.wait_seconds = wait_->value();
		max_->setEnabled(auto_->isChecked());
		if (cb_.settings_changed)
			cb_.settings_changed(cb_.data, &s);
	}

	ql_dock_callbacks cb_;
	/* semaforo */
	Lights *lights_;
	QLabel *title_, *detail_;
	QPushButton *check_, *restart_, *cancel_;
	/* cuenta */
	QString url_;
	QVBoxLayout *stack_;
	QWidget *pageOff_, *pageWait_, *pageOn_;
	QPushButton *connect_;
	QLabel *offMsg_, *waitHelp_, *code_, *who_, *liveLabel_;
	/* formulario */
	QLineEdit *title_edit_, *category_, *tags_;
	QLabel *counter_, *msg_;
	QComboBox *lang_;
	QCheckBox *branded_, *ccl_[CCL_COUNT];
	QPushButton *save_;
	QStringListModel *model_;
	QCompleter *completer_;
	QTimer *search_, *uptime_;
	QHash<QString, QPair<QString, QString>> known_;
	QString categoryName_, categoryId_;
	bool live_ = false;
	int viewers_ = 0;
	QDateTime started_;
	/* ajustes del semaforo */
	QLineEdit *channel_;
	QCheckBox *auto_;
	QSpinBox *max_, *wait_;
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

extern "C" void ql_dock_set_account(int abi, int state, const char *login, const char *code, const char *url,
				    const char *message)
{
	if (abi != QL_UI_ABI)
		return;
	QString l = u8(login), c = u8(code), u = u8(url), m = u8(message);
	on_ui([=]() {
		if (!g_dock)
			return;
		g_dock->setAccount(state, l, c, u, m);
		if (state == QL_ACCOUNT_WAITING)
			g_dock->openActivation();
	});
}

extern "C" void ql_dock_set_info(int abi, const struct ql_stream_info *info)
{
	if (abi != QL_UI_ABI || !info)
		return;
	ql_stream_info copy = *info;
	on_ui([=]() {
		if (g_dock)
			g_dock->setInfo(copy);
	});
}

extern "C" void ql_dock_set_categories(int abi, const char *query, const char *names, const char *ids)
{
	if (abi != QL_UI_ABI)
		return;
	QString q = u8(query), n = u8(names), i = u8(ids);
	on_ui([=]() {
		if (g_dock)
			g_dock->setCategories(q, n, i);
	});
}

extern "C" void ql_dock_set_message(int abi, const char *message, int error)
{
	if (abi != QL_UI_ABI)
		return;
	QString m = u8(message);
	bool e = error != 0;
	on_ui([=]() {
		if (g_dock)
			g_dock->setMessage(m, e);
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

/*
 * Qualitron by DarthPoti - panel del semaforo (Qt)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Panel de OBS con un semaforo grande (rojo, ambar, verde), el estado en
 * palabras, botones "Comprobar ahora" / "Reiniciar directo" / "Cancelar
 * reinicio" y los ajustes plegados. Sin Q_OBJECT (no hace falta moc).
 */
#include "ui-qt.h"

#include <QApplication>
#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QRadialGradient>
#include <QResizeEvent>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <cstring>

namespace {

QString u8(const char *s)
{
	return s ? QString::fromUtf8(s) : QString();
}

/* semaforo horizontal: rojo, ambar, verde */
class Lights : public QWidget {
public:
	explicit Lights(QWidget *parent) : QWidget(parent)
	{
		setCompact(false);
		blink_ = new QTimer(this);
		blink_->setInterval(500);
		QObject::connect(blink_, &QTimer::timeout, this, [this]() {
			phase_ = !phase_;
			update();
		});
	}

	void setCompact(bool c)
	{
		if (c) {
			setFixedSize(84, 28);
		} else {
			setMinimumSize(150, 54);
			setMaximumSize(QWIDGETSIZE_MAX, 54);
			setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		}
		update();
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
		const qreal d = h - 14;                   /* diametro de cada luz */
		const qreal gap = d * 0.35;
		const qreal w = 3 * d + 2 * gap + 24;     /* caja */
		const qreal x0 = (width() - w) / 2;
		QRectF box(x0, 1, w, h - 2);
		p.setPen(QPen(QColor(0x3a, 0x44, 0x52), 1.5));
		p.setBrush(QColor(0x14, 0x19, 0x20));
		p.drawRoundedRect(box, h / 2, h / 2);

		const QColor on[3] = {QColor(0xe5, 0x3e, 0x4d), QColor(0xf2, 0xb1, 0x34), QColor(0x2e, 0xcc, 0x71)};
		bool lit[3] = {light_ == QL_LIGHT_RED, light_ == QL_LIGHT_CHECKING || (light_ == QL_LIGHT_RESTART && phase_),
			       light_ == QL_LIGHT_GREEN};
		for (int i = 0; i < 3; i++) {
			QPointF c(x0 + 12 + d / 2 + i * (d + gap), h / 2);
			if (lit[i]) {
				/* brillo alrededor */
				QRadialGradient glow(c, d * 0.95);
				QColor g = on[i];
				g.setAlpha(110);
				glow.setColorAt(0.45, g);
				g.setAlpha(0);
				glow.setColorAt(1.0, g);
				p.setPen(Qt::NoPen);
				p.setBrush(glow);
				p.drawEllipse(c, d * 0.95, d * 0.95);
				QRadialGradient core(c - QPointF(d * 0.15, d * 0.18), d * 0.7);
				core.setColorAt(0, on[i].lighter(150));
				core.setColorAt(1, on[i]);
				p.setBrush(core);
			} else {
				QColor off = on[i].darker(420);
				p.setPen(QPen(QColor(0, 0, 0, 120), 1));
				p.setBrush(off);
			}
			p.drawEllipse(c, d / 2, d / 2);
		}
	}

private:
	int light_ = QL_LIGHT_OFF;
	bool phase_ = true;
	QTimer *blink_;
};

class Dock : public QWidget {
public:
	Dock(const ql_dock_labels *l, const ql_dock_settings *s, const ql_dock_callbacks *cb)
		: QWidget(nullptr),
		  cb_(*cb),
		  settings_(*s)
	{
		confirmTitle_ = u8(l->confirm_title);
		confirmText_ = u8(l->confirm_text);
		setObjectName(QStringLiteral("QualitronDock"));

		auto *root = new QVBoxLayout(this);
		root->setContentsMargins(10, 10, 10, 8);
		root->setSpacing(8);

		/* fila de arriba: semaforo (y, en modo franja, el estado al lado) */
		auto *top = new QHBoxLayout();
		top->setSpacing(8);
		lights_ = new Lights(this);
		top->addWidget(lights_);
		mini_ = new QLabel(this);
		QFont mf = mini_->font();
		mf.setBold(true);
		mini_->setFont(mf);
		mini_->setVisible(false);
		top->addWidget(mini_, 1);
		root->addLayout(top);

		title_ = new QLabel(this);
		QFont tf = title_->font();
		tf.setBold(true);
		tf.setPointSizeF(tf.pointSizeF() * 1.25);
		title_->setFont(tf);
		title_->setAlignment(Qt::AlignHCenter);
		title_->setWordWrap(true);
		root->addWidget(title_);

		detail_ = new QLabel(this);
		detail_->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
		detail_->setWordWrap(true);
		detail_->setTextInteractionFlags(Qt::TextSelectableByMouse);
		detail_->setStyleSheet(QStringLiteral("QLabel{color:#9aa6b4;}"));
		root->addWidget(detail_);

		auto *row = new QHBoxLayout();
		check_ = new QPushButton(u8(l->check_now), this);
		restart_ = new QPushButton(u8(l->restart_now), this);
		cancel_ = new QPushButton(u8(l->cancel), this);
		cancel_->setStyleSheet(QStringLiteral("QPushButton{font-weight:bold;}"));
		row->addWidget(check_);
		row->addWidget(restart_);
		row->addWidget(cancel_);
		root->addLayout(row);

		toggle_ = new QToolButton(this);
		toggle_->setText(u8(l->settings));
		toggle_->setCheckable(true);
		toggle_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		toggle_->setArrowType(Qt::RightArrow);
		toggle_->setAutoRaise(true);
		root->addWidget(toggle_);

		box_ = new QWidget(this);
		auto *form = new QFormLayout(box_);
		form->setContentsMargins(4, 0, 4, 0);
		channel_ = new QLineEdit(box_);
		channel_->setPlaceholderText(u8(l->channel_hint));
		channel_->setText(u8(settings_.channel));
		channel_->setMaxLength(60);
		form->addRow(u8(l->channel), channel_);
		auto_ = new QCheckBox(u8(l->auto_restart), box_);
		auto_->setChecked(settings_.auto_restart != 0);
		form->addRow(auto_);
		max_ = new QSpinBox(box_);
		max_->setRange(1, 10);
		max_->setValue(settings_.max_restarts);
		form->addRow(u8(l->max_restarts), max_);
		wait_ = new QSpinBox(box_);
		wait_->setRange(0, 300);
		wait_->setSuffix(u8(l->seconds));
		wait_->setValue(settings_.wait_seconds);
		form->addRow(u8(l->wait_seconds), wait_);
		max_->setEnabled(auto_->isChecked());
		box_->setVisible(false);
		root->addWidget(box_);

		root->addStretch(1);
		footer_ = new QLabel(u8(l->footer), this);
		footer_->setAlignment(Qt::AlignRight);
		footer_->setStyleSheet(QStringLiteral("QLabel{color:#6b7684;font-size:10px;}"));
		root->addWidget(footer_);
		root_ = root;
		setMinimumHeight(40);

		QObject::connect(toggle_, &QToolButton::toggled, this, [this](bool on) {
			box_->setVisible(on);
			toggle_->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
		});
		QObject::connect(check_, &QPushButton::clicked, this, [this]() {
			if (cb_.check_now)
				cb_.check_now(cb_.data);
		});
		QObject::connect(restart_, &QPushButton::clicked, this, [this]() {
			auto r = QMessageBox::question(this, confirmTitle_, confirmText_,
						       QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
			if (r == QMessageBox::Yes && cb_.restart_now)
				cb_.restart_now(cb_.data);
		});
		QObject::connect(cancel_, &QPushButton::clicked, this, [this]() {
			if (cb_.cancel_restart)
				cb_.cancel_restart(cb_.data);
		});
		QObject::connect(channel_, &QLineEdit::editingFinished, this, [this]() { save(); });
		QObject::connect(auto_, &QCheckBox::toggled, this, [this](bool) { save(); });
		QObject::connect(max_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { save(); });
		QObject::connect(wait_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { save(); });

		setState(QL_LIGHT_OFF, u8(l->title), u8(l->detail), false, false);
	}

	void setState(int light, const QString &title, const QString &detail, bool canRestart, bool pending)
	{
		lights_->setLight(light);
		title_->setText(title);
		detail_->setText(detail);
		check_->setEnabled(light != QL_LIGHT_RESTART);
		QString col = light == QL_LIGHT_GREEN	? QStringLiteral("#2ecc71")
			      : light == QL_LIGHT_RED	? QStringLiteral("#e5534b")
			      : light == QL_LIGHT_OFF	? QString()
							: QStringLiteral("#f2b134");
		title_->setStyleSheet(col.isEmpty() ? QString() : QStringLiteral("QLabel{color:%1;}").arg(col));
		mini_->setStyleSheet(title_->styleSheet());
		mini_->setText(title);
		setToolTip(detail.isEmpty() ? title : title + QStringLiteral("\n") + detail);
		canRestart_ = canRestart;
		pending_ = pending;
		applyLayout();
	}

protected:
	/* Modo franja: si el panel es bajito (p. ej. encima del panel de
	 * "Informacion del stream" de OBS), solo semaforo + estado en una linea
	 * y, si toca, el boton de cancelar el reinicio. */
	void resizeEvent(QResizeEvent *e) override
	{
		QWidget::resizeEvent(e);
		bool c = height() < 150;
		if (c != compact_) {
			compact_ = c;
			applyLayout();
		}
	}

	void applyLayout()
	{
		bool c = compact_;
		lights_->setCompact(c);
		mini_->setVisible(c);
		title_->setVisible(!c);
		detail_->setVisible(!c && !detail_->text().isEmpty());
		check_->setVisible(!c);
		restart_->setVisible(!c && canRestart_ && !pending_);
		cancel_->setVisible(pending_);
		toggle_->setVisible(!c);
		box_->setVisible(!c && toggle_->isChecked());
		footer_->setVisible(!c);
		root_->setContentsMargins(c ? 6 : 10, c ? 4 : 10, c ? 6 : 10, c ? 4 : 8);
	}

private:
	void save()
	{
		ql_dock_settings s = {};
		QByteArray ch = channel_->text().trimmed().toUtf8();
		std::strncpy(s.channel, ch.constData(), sizeof(s.channel) - 1);
		s.auto_restart = auto_->isChecked() ? 1 : 0;
		s.max_restarts = max_->value();
		s.wait_seconds = wait_->value();
		max_->setEnabled(auto_->isChecked());
		if (cb_.settings_changed)
			cb_.settings_changed(cb_.data, &s);
	}

	ql_dock_callbacks cb_;
	ql_dock_settings settings_;
	QString confirmTitle_, confirmText_;
	Lights *lights_;
	QLabel *title_, *detail_, *mini_, *footer_;
	QVBoxLayout *root_;
	bool compact_ = false, canRestart_ = false, pending_ = false;
	QPushButton *check_, *restart_, *cancel_;
	QToolButton *toggle_;
	QWidget *box_;
	QLineEdit *channel_;
	QCheckBox *auto_;
	QSpinBox *max_, *wait_;
};

QPointer<Dock> g_dock;

} // namespace

extern "C" void *ql_dock_create(int abi, const struct ql_dock_labels *labels, const struct ql_dock_settings *initial,
				const struct ql_dock_callbacks *cb)
{
	if (abi != QL_UI_ABI || !labels || !initial || !cb)
		return nullptr;
	if (g_dock)
		return g_dock.data();
	g_dock = new Dock(labels, initial, cb);
	return g_dock.data();
}

extern "C" void ql_dock_update(int abi, int light, const char *title, const char *detail, int can_restart,
			       int restart_pending)
{
	if (abi != QL_UI_ABI || !qApp)
		return;
	QString t = u8(title), d = u8(detail);
	bool cr = can_restart != 0, rp = restart_pending != 0;
	/* desde cualquier hilo: se aplica en el de la interfaz */
	QMetaObject::invokeMethod(
		qApp,
		[=]() {
			if (g_dock)
				g_dock->setState(light, t, d, cr, rp);
		},
		Qt::QueuedConnection);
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

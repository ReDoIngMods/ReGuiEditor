#include "ColorPickerDialog.hpp"

#include <UI/Widgets/SelectAllOnFocus.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtCore/QRegularExpression>
#include <QtCore/QSignalBlocker>
#include <QtGui/QLinearGradient>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QRegularExpressionValidator>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>

constexpr int BAR_HEIGHT = 16;
constexpr int KNOB_RADIUS = 6;
constexpr int CHECKER_SIZE = 6;

static void paintChecker(QPainter& painter, const QRect& rect) {
	painter.save();
	painter.setClipRect(rect);
	painter.fillRect(rect, QColor(0xFF, 0xFF, 0xFF));
	for (int y = rect.top(); y < rect.bottom(); y += CHECKER_SIZE) {
		for (int x = rect.left(); x < rect.right(); x += CHECKER_SIZE) {
			if (((x - rect.left()) / CHECKER_SIZE + (y - rect.top()) / CHECKER_SIZE) % 2 == 1)
				painter.fillRect(x, y, CHECKER_SIZE, CHECKER_SIZE, QColor(0xCC, 0xCC, 0xCC));
		}
	}

	painter.restore();
}

static void paintKnob(QPainter& painter, const QPointF& center) {
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(QColor(0, 0, 0), 3));
	painter.drawEllipse(center, KNOB_RADIUS, KNOB_RADIUS);
	painter.setPen(QPen(QColor(255, 255, 255), 1.5));
	painter.drawEllipse(center, KNOB_RADIUS, KNOB_RADIUS);
}

ui::ColorPlane::ColorPlane(QWidget* parent) : QWidget(parent) {
	this->setCursor(Qt::CrossCursor);
}

void ui::ColorPlane::setColor(double hue, double saturation, double value) {
	this->hue_ = hue;
	this->saturation_ = saturation;
	this->value_ = value;
	this->update();
}

void ui::ColorPlane::pick(const QPointF& position) {
	const double saturation = std::clamp(position.x() / std::max(1, this->width() - 1), 0.0, 1.0);
	const double value = 1.0 - std::clamp(position.y() / std::max(1, this->height() - 1), 0.0, 1.0);
	Q_EMIT this->onPicked(saturation, value);
}

void ui::ColorPlane::paintEvent(QPaintEvent*) {
	if (this->cache_.size() != this->size() || this->cachedHue_ != this->hue_) {
		this->cache_ = QImage(this->size(), QImage::Format_RGB32);
		const int width = std::max(1, this->width() - 1);
		const int height = std::max(1, this->height() - 1);
		for (int y = 0; y < this->height(); ++y) {
			QRgb* line = reinterpret_cast<QRgb*>(this->cache_.scanLine(y));
			const double value = 1.0 - static_cast<double>(y) / height;
			for (int x = 0; x < this->width(); ++x)
				line[x] = QColor::fromHsvF(this->hue_, static_cast<double>(x) / width, value).rgb();
		}

		this->cachedHue_ = this->hue_;
	}

	QPainter painter(this);
	painter.drawImage(0, 0, this->cache_);
	paintKnob(painter, QPointF(this->saturation_ * (this->width() - 1), (1.0 - this->value_) * (this->height() - 1)));
}

void ui::ColorPlane::mousePressEvent(QMouseEvent* event) {
	this->pick(event->position());
}

void ui::ColorPlane::mouseMoveEvent(QMouseEvent* event) {
	if (event->buttons() & Qt::LeftButton)
		this->pick(event->position());
}

ui::ColorBar::ColorBar(bool isHue, QWidget* parent) : QWidget(parent), isHue_(isHue) {
	this->setCursor(Qt::PointingHandCursor);
	fixHeight(this, BAR_HEIGHT);
}

void ui::ColorBar::setValue(double value) {
	this->value_ = value;
	this->update();
}

void ui::ColorBar::setColor(const QColor& color) {
	this->color_ = color;
	this->update();
}

void ui::ColorBar::pick(const QPointF& position) {
	Q_EMIT this->onPicked(std::clamp(position.x() / std::max(1, this->width() - 1), 0.0, 1.0));
}

void ui::ColorBar::paintEvent(QPaintEvent*) {
	QPainter painter(this);
	const QRect rect = this->rect();

	QLinearGradient gradient(rect.left(), 0, rect.right(), 0);
	if (this->isHue_) {
		for (int step = 0; step <= 6; ++step)
			gradient.setColorAt(step / 6.0, QColor::fromHsvF(std::min(step / 6.0, 0.9999), 1.0, 1.0));
	} else {
		paintChecker(painter, rect);

		QColor clear = this->color_;
		clear.setAlpha(0);
		QColor opaque = this->color_;
		opaque.setAlpha(255);
		gradient.setColorAt(0.0, clear);
		gradient.setColorAt(1.0, opaque);
	}

	painter.fillRect(rect, gradient);
	paintKnob(painter, QPointF(this->value_ * (this->width() - 1), this->height() / 2.0));
}

void ui::ColorBar::mousePressEvent(QMouseEvent* event) {
	this->pick(event->position());
}

void ui::ColorBar::mouseMoveEvent(QMouseEvent* event) {
	if (event->buttons() & Qt::LeftButton)
		this->pick(event->position());
}

// The swatches of the old and the new colour, over a checkerboard so that the opacity can be seen.
class ColorSwatch final : public QWidget {
	QColor color_;
public:
	explicit ColorSwatch(QWidget* parent) : QWidget(parent) {}

	void setColor(const QColor& color) {
		this->color_ = color;
		this->update();
	}
protected:
	void paintEvent(QPaintEvent*) override {
		QPainter painter(this);
		paintChecker(painter, this->rect());
		painter.fillRect(this->rect(), this->color_);
	}
};

ui::ColorPickerDialog::ColorPickerDialog(QWidget* parent, IconCache& icons, const QColor& color, const QString& title) : FramelessDialog(parent, icons), original_(color) {
	this->setWindowTitle(title);
	this->setModal(true);
	fixWidth(this, DIALOG_WIDTH);

	this->plane_ = new ColorPlane(this);
	fixHeight(this->plane_, PLANE_HEIGHT);
	this->hueBar_ = new ColorBar(true, this);
	this->alphaBar_ = new ColorBar(false, this);

	ColorSwatch* oldSwatch = new ColorSwatch(this);
	oldSwatch->setColor(color);
	oldSwatch->setToolTip("The colour before");
	fixSize(oldSwatch, 40, 32);
	this->newSwatch_ = new ColorSwatch(this);
	this->newSwatch_->setToolTip("The new colour");
	fixSize(this->newSwatch_, 40, 32);

	this->hex_ = new QLineEdit(this);
	this->hex_->setObjectName("PropertyInput");
	this->hex_->setValidator(new QRegularExpressionValidator(QRegularExpression("#?[0-9A-Fa-f]{0,8}"), this->hex_));
	this->hex_->setPlaceholderText("#RRGGBBAA");
	fixHeight(this->hex_, CONTROL_HEIGHT);
	SelectAllOnFocus::install(this->hex_);

	QHBoxLayout* top = new QHBoxLayout();
	top->setSpacing(0);
	top->addWidget(oldSwatch);
	top->addWidget(this->newSwatch_);
	top->addSpacing(SPACE_2);
	top->addWidget(this->hex_, 1);

	QHBoxLayout* numbers = new QHBoxLayout();
	numbers->setSpacing(SPACE_1);
	const char* names[4] = { "R", "G", "B", "A" };
	for (int index = 0; index < 4; ++index) {
		QLabel* label = new QLabel(names[index], this);
		label->setObjectName("PropertyAxis");
		this->channels_[index] = new QSpinBox(this);
		this->channels_[index]->setRange(0, 255);
		this->channels_[index]->setButtonSymbols(QAbstractSpinBox::NoButtons);
		fixHeight(this->channels_[index], CONTROL_HEIGHT);
		SelectAllOnFocus::install(this->channels_[index]->findChild<QLineEdit*>());
		numbers->addWidget(label);
		numbers->addWidget(this->channels_[index], 1);
	}

	QWidget* content = new QWidget(this);
	QVBoxLayout* contentLayout = new QVBoxLayout(content);
	contentLayout->setContentsMargins(SPACE_4, SPACE_4, SPACE_4, SPACE_4);
	contentLayout->setSpacing(SPACE_2);
	contentLayout->addWidget(this->plane_);
	contentLayout->addWidget(this->hueBar_);
	contentLayout->addWidget(this->alphaBar_);
	contentLayout->addLayout(top);
	contentLayout->addLayout(numbers);

	QWidget* footer = new QWidget(this);
	footer->setObjectName(QStringLiteral("ConfirmFooter"));
	footer->setAttribute(Qt::WA_StyledBackground, true);
	QHBoxLayout* footerLayout = new QHBoxLayout(footer);
	footerLayout->setContentsMargins(SPACE_2, SPACE_2, SPACE_2, SPACE_2);
	footerLayout->setSpacing(SPACE_2);
	footerLayout->addStretch(1);

	QPushButton* accept = new QPushButton(QStringLiteral("OK"), this);
	accept->setDefault(true);
	fixSize(accept, BUTTON_WIDTH, CONTROL_HEIGHT);
	QPushButton* cancel = new QPushButton(QStringLiteral("Cancel"), this);
	cancel->setAutoDefault(false);
	fixSize(cancel, BUTTON_WIDTH, CONTROL_HEIGHT);
	footerLayout->addWidget(accept);
	footerLayout->addWidget(cancel);

	QVBoxLayout* layout = new QVBoxLayout(this->body());
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(content, 1);
	layout->addWidget(footer);

	QObject::connect(this->plane_, &ColorPlane::onPicked, this, [this](double saturation, double value) -> void {
		this->saturation_ = saturation;
		this->value_ = value;
		this->sync();
	});
	QObject::connect(this->hueBar_, &ColorBar::onPicked, this, [this](double hue) -> void {
		this->hue_ = std::min(hue, 0.9999);
		this->sync();
	});
	QObject::connect(this->alphaBar_, &ColorBar::onPicked, this, [this](double alpha) -> void {
		this->alpha_ = alpha;
		this->sync();
	});
	QObject::connect(this->hex_, &QLineEdit::textEdited, this, [this](const QString& text) -> void {
		QString digits = text.startsWith('#') ? text.mid(1) : text;
		if (digits.size() != 6 && digits.size() != 8)
			return;

		bool isValid = false;
		const quint32 number = digits.toUInt(&isValid, 16);
		if (!isValid)
			return;

		const QColor color = digits.size() == 8 ? QColor::fromRgb((number >> 24) & 0xFF, (number >> 16) & 0xFF, (number >> 8) & 0xFF, number & 0xFF) : QColor::fromRgb((number >> 16) & 0xFF, (number >> 8) & 0xFF, number & 0xFF);
		this->setColor(color, true);
		this->isSyncing_ = true;
		this->hex_->setText(text);
		this->isSyncing_ = false;
	});
	for (QSpinBox* box : this->channels_) {
		QObject::connect(box, &QSpinBox::valueChanged, this, [this]() -> void {
			if (this->isSyncing_)
				return;

			this->setColor(QColor(this->channels_[0]->value(), this->channels_[1]->value(), this->channels_[2]->value(), this->channels_[3]->value()), true);
		});
	}

	QObject::connect(accept, &QPushButton::clicked, this, [this]() -> void {
		this->result_ = this->current();
		this->accept();
	});
	QObject::connect(cancel, &QPushButton::clicked, this, &QDialog::reject);

	this->setColor(color, false);
}

QColor ui::ColorPickerDialog::current() const {
	return QColor::fromHsvF(this->hue_, this->saturation_, this->value_, this->alpha_);
}

// A grey or a black has no hue of its own, so the hue the user chose is kept while the colour is typed in.
void ui::ColorPickerDialog::setColor(const QColor& color, bool keepHue) {
	const double hue = color.hsvHueF();
	this->hue_ = (keepHue && hue < 0.0) ? this->hue_ : std::max(0.0, hue);
	this->saturation_ = color.hsvSaturationF();
	this->value_ = color.valueF();
	this->alpha_ = color.alphaF();
	this->sync();
}

void ui::ColorPickerDialog::sync() {
	const QColor color = this->current();

	this->plane_->setColor(this->hue_, this->saturation_, this->value_);
	this->hueBar_->setValue(this->hue_);
	this->alphaBar_->setValue(this->alpha_);
	QColor opaque = color;
	opaque.setAlpha(255);
	this->alphaBar_->setColor(opaque);
	static_cast<ColorSwatch*>(this->newSwatch_)->setColor(color);

	this->isSyncing_ = true;
	const int values[4] = { color.red(), color.green(), color.blue(), color.alpha() };
	for (int index = 0; index < 4; ++index) {
		const QSignalBlocker blocker(this->channels_[index]);
		this->channels_[index]->setValue(values[index]);
	}

	if (!this->hex_->hasFocus())
		this->hex_->setText(QString("#%1%2%3%4").arg(color.red(), 2, 16, QChar('0')).arg(color.green(), 2, 16, QChar('0')).arg(color.blue(), 2, 16, QChar('0')).arg(color.alpha(), 2, 16, QChar('0')).toUpper());
	this->isSyncing_ = false;
}

std::optional<QColor> ui::ColorPickerDialog::pick(QWidget* parent, IconCache& icons, const QColor& color, const QString& title) {
	ColorPickerDialog dialog(parent, icons, color, title);
	(void)dialog.exec();
	return dialog.result_;
}

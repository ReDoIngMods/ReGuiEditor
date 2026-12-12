#include "DimmedDialog.hpp"

#include <UI/Widgets/DimOverlay.hpp>

#include <QtCore/QPropertyAnimation>
#include <QtWidgets/QWidget>

ui::DimmedDialog::DimmedDialog(QWidget* parent, Qt::WindowFlags flags, bool dimsParent) : QDialog(parent, flags), dimsParent_(dimsParent) {}

void ui::DimmedDialog::setVisible(bool visible) {
	if (visible && this->dimsParent_ && !this->overlay_ && this->parentWidget()) {
		this->overlay_ = new DimOverlay(*this->parentWidget()->window());
		this->overlay_->fadeIn();
	}

	if (visible && !this->isVisible()) {
		this->setWindowOpacity(0.0);
		QDialog::setVisible(true);
		DimOverlay::fade(this, 0.0, 1.0);
		return;
	}

	QDialog::setVisible(visible);

	if (!visible && this->overlay_) {
		this->overlay_->deleteLater();
		this->overlay_ = nullptr;
	}
}

void ui::DimmedDialog::done(int result) {
	if (this->isClosing_)
		return;

	// Never shown, so there is nothing to fade.
	if (!this->isVisible()) {
		QDialog::done(result);
		return;
	}

	this->isClosing_ = true;

	if (this->overlay_)
		this->overlay_->fadeOut();

	QPropertyAnimation* animation = new QPropertyAnimation(this, "windowOpacity", this);
	animation->setDuration(DimOverlay::FADE_MILLISECONDS);
	animation->setStartValue(this->windowOpacity());
	animation->setEndValue(0.0);
	QObject::connect(animation, &QPropertyAnimation::finished, this, [this, result]() -> void {
		this->isClosing_ = false;
		QDialog::done(result);
		this->setWindowOpacity(1.0);
	});
	animation->start(QAbstractAnimation::DeleteWhenStopped);
}

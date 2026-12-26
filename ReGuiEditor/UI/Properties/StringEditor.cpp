#include "StringEditor.hpp"

#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/SelectAllOnFocus.hpp>

#include <QtCore/QEvent>
#include <QtCore/QMimeData>
#include <QtCore/QUrl>
#include <QtGui/QDragEnterEvent>
#include <QtGui/QDragMoveEvent>
#include <QtGui/QDropEvent>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QToolButton>

ui::StringEditor::StringEditor(const std::string& picker, QWidget* parent) : PropertyEditor(parent), hasPicker_(!picker.empty()) {
	this->edit_ = new QLineEdit(this);
	fixHeight(this->edit_, LINE_HEIGHT);
	this->edit_->setObjectName("PropertyInput");
	SelectAllOnFocus::install(this->edit_, SelectAllOnFocus::Click::PlaceCaret);

	auto* layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setAlignment(Qt::AlignVCenter);
	layout->addWidget(this->edit_);

	if (this->hasPicker_) {
		auto* button = new QToolButton(this);
		button->setObjectName("PropertyPicker");
		button->setText("...");
		fixSize(button, CONTROL_HEIGHT, CONTROL_HEIGHT);
		layout->addWidget(button);

		if (picker == "video") {
			button->setToolTip("Choose a video (or drop a file here)");
			button->setPopupMode(QToolButton::InstantPopup);

			auto* menu = new QMenu(button);
			QObject::connect(menu->addAction("Choose a converted video (.revideo)..."), &QAction::triggered, this, [this] { Q_EMIT this->onPickRequested(0); });
			QObject::connect(menu->addAction("Convert a video file..."), &QAction::triggered, this, [this] { Q_EMIT this->onPickRequested(1); });
			button->setMenu(menu);

			this->setAcceptDrops(true);
			this->edit_->setAcceptDrops(false);
			this->edit_->installEventFilter(this);
			this->installEventFilter(this);
		} else {
			// A list of what is there: the field stays editable for a name that is not in it.
			button->setToolTip(picker == "font" ? "Choose a font from the list" : "Choose a skin from the list");
			QObject::connect(button, &QToolButton::clicked, this, [this] { Q_EMIT this->onPickRequested(0); });
		}
	}

	QObject::connect(this->edit_, &QLineEdit::textEdited, this, [this] { this->edited_ = true; });
	QObject::connect(this->edit_, &QLineEdit::editingFinished, this, [this] {
		if (!this->edited_)
			return;

		this->edited_ = false;

		editor::PropertyValue value;
		value.hasValue = true;
		value.text = this->edit_->text().toStdString();
		Q_EMIT this->onCommitted(value);
	});
}

bool ui::StringEditor::eventFilter(QObject* watched, QEvent* event) {
	switch (event->type()) {
	case QEvent::DragEnter:
	case QEvent::DragMove: {
		auto* drag = static_cast<QDragMoveEvent*>(event);
		if (drag->mimeData()->hasUrls() && !drag->mimeData()->urls().isEmpty() && drag->mimeData()->urls().front().isLocalFile()) {
			drag->acceptProposedAction();
			return true;
		}

		break;
	}
	case QEvent::Drop: {
		auto* drop = static_cast<QDropEvent*>(event);
		if (drop->mimeData()->hasUrls() && !drop->mimeData()->urls().isEmpty() && drop->mimeData()->urls().front().isLocalFile()) {
			drop->acceptProposedAction();
			Q_EMIT this->onFileDropped(drop->mimeData()->urls().front().toLocalFile());
			return true;
		}

		break;
	}
	default:
		break;
	}

	return PropertyEditor::eventFilter(watched, event);
}

void ui::StringEditor::setValue(const editor::PropertyValue& value) {
	this->edited_ = false;

	const QString text = QString::fromStdString(value.text);
	if (this->edit_->text() != text)
		this->edit_->setText(text);
}

#include "VideoConverterDialog.hpp"

#include <Base/Json/JSONValue.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Editor/Content/ContentBrowser.hpp>

#include <Platform/Config/Config.hpp>
#include <Platform/FileSystem/FileSystem.hpp>

#include <UI/FilePicker/FilePickerDialog.hpp>
#include <UI/Widgets/CollapsibleSection.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <Video/AudioStage.hpp>
#include <Video/Decoder.hpp>

#include <QtCore/QFileInfo>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <string>

using base::JSONObject;
using base::JSONValue;

const std::vector<ui::VideoConverterDialog::Field>& ui::VideoConverterDialog::getFields() {
	static const std::vector<Field> fields = {
		{ "startSeconds", "Start (s)", FieldKind::Number, 0, 100000, {}, "Video" },
		{ "endSeconds", "End (s, 0 = end)", FieldKind::Number, 0, 100000, {}, "Video" },
		{ "maxHeight", "Max height", FieldKind::Integer, 2, 4320, {}, "Video" },
		{ "maxWidth", "Max width (0 = auto)", FieldKind::Integer, 0, 7680, {}, "Video" },
		{ "fps", "Frames per second", FieldKind::Number, 1, 120, {}, "Video" },
		{ "targetSsim", "Target SSIM", FieldKind::Number, 0.5, 1, {}, "Quality" },
		{ "mergeSsim", "Merge SSIM", FieldKind::Number, 0.5, 1, {}, "Quality" },
		{ "holdSsim", "Still-picture SSIM", FieldKind::Number, 0.5, 1, {}, "Quality" },
		{ "maxHoldTicks", "Longest hold of slow motion (ticks, 0 = no limit)", FieldKind::Integer, 0, 1000, {}, "Quality" },
		{ "framesPerSheet", "Frames per sheet", FieldKind::Integer, 1, 64, {}, "Video" },
		{ "maxSheetSize", "Max sheet size", FieldKind::Integer, 256, 8192, {}, "Video" },
		{ "webpLossy", "Try lossy WebP", FieldKind::Check, 0, 0, {}, "Quality" },
		{ "webpLossless", "Try lossless WebP", FieldKind::Check, 0, 0, {}, "Quality" },
		{ "png8", "Try 8-bit PNG", FieldKind::Check, 0, 0, {}, "Quality" },
		{ "jpeg", "Try JPEG", FieldKind::Check, 0, 0, {}, "Quality" },
		{ "jxr", "Try JPEG XR", FieldKind::Check, 0, 0, {}, "Quality" },
		{ "losslessMaxColors", "Lossless up to colours", FieldKind::Integer, 2, 32768, {}, "Quality" },
		{ "webpEffort", "WebP effort", FieldKind::Integer, 0, 6, {}, "Quality" },
		{ "webpPreset", "WebP tuning", FieldKind::Choice, 0, 0, { "picture", "default", "photo", "drawing", "icon", "text" }, "Quality" },
		{ "webpSharpYuv", "WebP sharp YUV", FieldKind::Check, 0, 0, {}, "Quality" },
		{ "webpQualityMin", "WebP quality min", FieldKind::Integer, 1, 100, {}, "Quality" },
		{ "webpQualityMax", "WebP quality max", FieldKind::Integer, 1, 100, {}, "Quality" },
		{ "jpegQualityMin", "JPEG quality min", FieldKind::Integer, 1, 100, {}, "Quality" },
		{ "jpegQualityMax", "JPEG quality max", FieldKind::Integer, 1, 100, {}, "Quality" },
		{ "jpegSubsampling", "JPEG chroma", FieldKind::Choice, 0, 0, { "420", "444" }, "Quality" },
		{ "maxSearchSteps", "Quality search steps", FieldKind::Integer, 1, 12, {}, "Quality" },
		{ "ssimTolerance", "SSIM tolerance", FieldKind::Number, 0, 0.1, {}, "Quality" },
		{ "diffFrames", "P-frames", FieldKind::Check, 0, 0, {}, "P-frames" },
		{ "diffBlock", "Cell size (px, x16)", FieldKind::Integer, 16, 256, {}, "P-frames" },
		{ "keyInterval", "Most frames between I-frames", FieldKind::Integer, 1, 100000, {}, "P-frames" },
		{ "diffThreshold", "Unchanged up to (0-255)", FieldKind::Integer, 0, 255, {}, "P-frames" },
		{ "diffMaxArea", "Most changed since I-frame (picture)", FieldKind::Number, 0.01, 1, {}, "P-frames" },
		{ "diffMaxCost", "Most changed in a frame (detail)", FieldKind::Number, 0.01, 1, {}, "P-frames" },
		{ "threads", "Threads (0 = auto)", FieldKind::Integer, 0, 64, {}, "Performance" },
		{ "vramBudgetMiB", "VRAM budget (MiB, 0 = 90% of the GPU)", FieldKind::Integer, 0, 262144, {}, "Performance" },
		{ "audio", "Soundtrack", FieldKind::Choice, 0, 0, { "auto", "wav", "off" }, "Audio" },
		{ "audioSampleRate", "Sample rate", FieldKind::Choice, 0, 0, { "22050", "24000", "32000", "44100", "48000" }, "Audio" },
		{ "audioChannels", "Channels", FieldKind::Choice, 0, 0, { "source", "mono" }, "Audio" },
		{ "audioCodec", "Audio codec", FieldKind::Choice, 0, 0, { "pcm16", "ima" }, "Audio" },
		{ "bankName", "Bank name", FieldKind::Text, 0, 0, {}, "Audio" },
		{ "eventName", "Event name", FieldKind::Text, 0, 0, {}, "Audio" },
	};

	return fields;
}

ui::VideoConverterDialog::VideoConverterDialog(QWidget* parent, IconCache& icons, ThumbnailLoader& thumbnails, FileIcons& fileIcons, editor::ContentBrowser& browser, platform::FileSystem& fileSystem, base::ICache& cache, platform::Config& config) :
	ui::FramelessDialog(parent, icons),
	icons_(icons),
	thumbnails_(thumbnails),
	fileIcons_(fileIcons),
	browser_(browser),
	fileSystem_(fileSystem),
	config_(config),
	converter_(fileSystem, cache) {

	this->setObjectName("VideoConverterDialog");
	this->setWindowTitle("Convert Video");
	this->setMinimumSize(px(MIN_WIDTH), px(MIN_HEIGHT));
	this->resize(px(DIALOG_WIDTH), px(DIALOG_HEIGHT));

	this->build();
	this->load(video::getPreset(this->config_.get().videoPreset));
	this->preset_->setCurrentText(QString::fromStdString(this->config_.get().videoPreset));
}

ui::VideoConverterDialog::~VideoConverterDialog() {
	this->converter_.cancel();
}

void ui::VideoConverterDialog::build() {
	QVBoxLayout* root = new QVBoxLayout(this->body());
	root->setContentsMargins(px(SPACE_4), px(SPACE_4), px(SPACE_4), px(SPACE_4));
	root->setSpacing(px(SPACE_3));

	// What to convert, and where to put it.
	QGridLayout* files = new QGridLayout();
	files->setHorizontalSpacing(px(SPACE_2));
	files->setVerticalSpacing(px(SPACE_2));
	files->setColumnStretch(1, 1);

	this->input_ = new QLineEdit(this->body());
	this->input_->setPlaceholderText("A video file (mp4, mov, mkv, webm, avi)");
	QPushButton* browseInput = new QPushButton("Browse...", this->body());
	files->addWidget(new QLabel("Video", this->body()), 0, 0);
	files->addWidget(this->input_, 0, 1);
	files->addWidget(browseInput, 0, 2);

	this->output_ = new QLineEdit(this->body());
	this->output_->setPlaceholderText("$CONTENT_<mod id>/Videos/intro.revideo");
	QPushButton* browseOutput = new QPushButton("Browse...", this->body());
	files->addWidget(new QLabel("Output folder", this->body()), 1, 0);
	files->addWidget(this->output_, 1, 1);
	files->addWidget(browseOutput, 1, 2);

	this->preset_ = new QComboBox(this->body());
	this->preset_->addItems({ "small", "balanced", "high" });
	files->addWidget(new QLabel("Preset", this->body()), 2, 0);
	files->addWidget(this->preset_, 2, 1);
	root->addLayout(files);

	// What the video is, and what the settings make of it.
	this->source_ = new QLabel(this->body());
	this->estimate_ = new QLabel(this->body());
	this->source_->setWordWrap(true);
	this->estimate_->setWordWrap(true);
	QVBoxLayout* info = new QVBoxLayout();
	info->setSpacing(px(SPACE_1));
	info->addWidget(this->source_);
	info->addWidget(this->estimate_);
	root->addLayout(info);

	// The settings, a tab for each part of the conversion with its fields in two columns, so nothing needs a scroll bar.
	QTabWidget* tabs = new QTabWidget(this->body());
	tabs->setStyleSheet("QTabWidget::pane { border: 1px solid #141517; background: #25272B; top: -1px; }");
	std::map<std::string, std::vector<const Field*>> groups;
	for (const Field& field : getFields())
		groups[field.group].push_back(&field);

	for (const char* groupName : { "Video", "Quality", "P-frames", "Audio", "Performance" }) {
		QWidget* page = new QWidget(tabs);
		QHBoxLayout* columns = new QHBoxLayout(page);
		columns->setContentsMargins(px(SPACE_3), px(SPACE_3), px(SPACE_3), px(SPACE_3));
		columns->setSpacing(px(SPACE_4 * 2));

		const std::vector<const Field*>& members = groups[groupName];
		const size_t half = (members.size() + 1) / 2;
		for (size_t column = 0; column < 2; ++column) {
			QFormLayout* form = new QFormLayout();
			form->setLabelAlignment(Qt::AlignLeft);
			form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
			form->setVerticalSpacing(px(SPACE_2));

			for (size_t index = column * half; index < std::min(members.size(), (column + 1) * half); ++index) {
				const Field& field = *members[index];
				QWidget* editor = nullptr;
				switch (field.kind) {
				case FieldKind::Integer: {
					QSpinBox* box = new QSpinBox(page);
					box->setRange(static_cast<int>(field.minimum), static_cast<int>(field.maximum));
					QObject::connect(box, &QSpinBox::valueChanged, this, [this]() -> void { if (!this->isLoading_) this->updateEstimate(); });
					editor = box;
					break;
				}
				case FieldKind::Number: {
					QDoubleSpinBox* box = new QDoubleSpinBox(page);
					box->setRange(field.minimum, field.maximum);
					box->setDecimals(4);
					box->setSingleStep(field.maximum <= 1.0 ? 0.005 : 1.0);
					QObject::connect(box, &QDoubleSpinBox::valueChanged, this, [this]() -> void { if (!this->isLoading_) this->updateEstimate(); });
					editor = box;
					break;
				}
				case FieldKind::Check:
					editor = new QCheckBox(page);
					break;
				case FieldKind::Text:
					editor = new QLineEdit(page);
					break;
				case FieldKind::Choice: {
					QComboBox* box = new QComboBox(page);
					for (const char* choice : field.choices)
						box->addItem(choice);

					editor = box;
					break;
				}
				}

				form->addRow(field.label, editor);
				this->editors_[field.key] = editor;
			}

			columns->addLayout(form, 1);
		}

		tabs->addTab(page, groupName);
	}

	root->addWidget(tabs);

	this->progress_ = new QProgressBar(this->body());
	this->progress_->setRange(0, 100);
	this->status_ = new QLabel(this->body());
	root->addWidget(this->progress_);
	root->addWidget(this->status_);

	this->results_ = new QTableWidget(0, 2, this->body());
	this->results_->setHorizontalHeaderLabels({ "Result", "Value" });
	this->results_->horizontalHeader()->setStretchLastSection(true);
	this->results_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	this->results_->verticalHeader()->setVisible(false);
	this->results_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	this->results_->setSelectionMode(QAbstractItemView::NoSelection);
	root->addWidget(this->results_, 1);

	QHBoxLayout* buttons = new QHBoxLayout();
	buttons->setSpacing(px(SPACE_2));
	this->play_ = new QPushButton("Play soundtrack", this->body());
	this->play_->setEnabled(false);
	this->convert_ = new QPushButton("Convert", this->body());
	this->cancel_ = new QPushButton("Cancel conversion", this->body());
	this->cancel_->setEnabled(false);
	this->close_ = new QPushButton("Close", this->body());
	buttons->addWidget(this->play_);
	buttons->addStretch(1);
	buttons->addWidget(this->convert_);
	buttons->addWidget(this->cancel_);
	buttons->addWidget(this->close_);
	root->addLayout(buttons);

	this->timer_ = new QTimer(this);
	this->timer_->setInterval(POLL_MILLISECONDS);
	this->previewTimer_ = new QTimer(this);
	this->previewTimer_->setInterval(PREVIEW_MILLISECONDS);

	QObject::connect(browseInput, &QPushButton::clicked, this, [this]() -> void { this->browseInput(); });
	QObject::connect(browseOutput, &QPushButton::clicked, this, [this]() -> void { this->browseOutput(); });
	QObject::connect(this->input_, &QLineEdit::editingFinished, this, [this]() -> void { this->readSource(); });
	QObject::connect(this->preset_, &QComboBox::activated, this, [this]() -> void { this->applyPreset(); });
	QObject::connect(this->convert_, &QPushButton::clicked, this, [this]() -> void { this->start(); });
	QObject::connect(this->cancel_, &QPushButton::clicked, this, [this]() -> void { this->converter_.cancel(); });
	QObject::connect(this->play_, &QPushButton::clicked, this, [this]() -> void { this->togglePreview(); });
	QObject::connect(this->previewTimer_, &QTimer::timeout, this, [this]() -> void {
		this->fmod_->update();
		if (!this->fmod_->isPreviewPlaying()) {
			this->previewTimer_->stop();
			this->play_->setText("Play soundtrack");
		}
	});
	QObject::connect(this->close_, &QPushButton::clicked, this, [this]() -> void { this->reject(); });
	QObject::connect(this->timer_, &QTimer::timeout, this, [this]() -> void { this->poll(); });
}

void ui::VideoConverterDialog::load(const video::ConvertSettings& settings) {
	this->isLoading_ = true;

	const JSONValue serialized = settings.serialize();
	for (const Field& field : getFields()) {
		const JSONValue& value = serialized[field.key];
		QWidget* editor = this->editors_[field.key];
		switch (field.kind) {
		case FieldKind::Integer: {
			double number = 0.0;
			if (value.get(number))
				static_cast<QSpinBox*>(editor)->setValue(static_cast<int>(number));

			break;
		}
		case FieldKind::Number: {
			double number = 0.0;
			if (value.get(number))
				static_cast<QDoubleSpinBox*>(editor)->setValue(number);

			break;
		}
		case FieldKind::Check: {
			bool flag = false;
			if (value.get(flag))
				static_cast<QCheckBox*>(editor)->setChecked(flag);

			break;
		}
		case FieldKind::Text: {
			std::string text;
			if (value.get(text))
				static_cast<QLineEdit*>(editor)->setText(QString::fromStdString(text));

			break;
		}
		case FieldKind::Choice: {
			std::string text;
			if (!value.get(text)) {
				double number = 0.0;
				if (value.get(number))
					text = std::to_string(static_cast<int>(number));
			}

			static_cast<QComboBox*>(editor)->setCurrentText(QString::fromStdString(text));
			break;
		}
		}
	}

	this->isLoading_ = false;
	this->updateEstimate();
}

video::ConvertSettings ui::VideoConverterDialog::collect() const {
	video::ConvertSettings base = video::getPreset(this->preset_->currentText().toStdString());
	JSONValue serialized = base.serialize();
	JSONObject object = *serialized.get<JSONObject>();

	for (const Field& field : getFields()) {
		QWidget* editor = this->editors_.at(field.key);
		switch (field.kind) {
		case FieldKind::Integer: object[field.key] = JSONValue(static_cast<QSpinBox*>(editor)->value()); break;
		case FieldKind::Number: object[field.key] = JSONValue(static_cast<QDoubleSpinBox*>(editor)->value()); break;
		case FieldKind::Check: object[field.key] = JSONValue(static_cast<QCheckBox*>(editor)->isChecked()); break;
		case FieldKind::Text: object[field.key] = JSONValue(static_cast<QLineEdit*>(editor)->text().toStdString()); break;
		case FieldKind::Choice: {
			const std::string text = static_cast<QComboBox*>(editor)->currentText().toStdString();
			if (std::string(field.key) == "audioSampleRate")
				object[field.key] = JSONValue(std::stoi(text));
			else
				object[field.key] = JSONValue(text);

			break;
		}
		}
	}

	object["inputPath"] = JSONValue(this->input_->text().toStdString());
	object["outputDir"] = JSONValue(this->output_->text().toStdString());

	video::ConvertSettings settings;
	(void)settings.deserialize(JSONValue::fromObject(std::move(object)));
	return settings;
}

void ui::VideoConverterDialog::applyPreset() {
	const std::string name = this->preset_->currentText().toStdString();
	video::ConvertSettings settings = video::getPreset(name);
	this->load(settings);

	this->config_.edit().videoPreset = name;
	(void)this->config_.save();
}

void ui::VideoConverterDialog::browseInput() {
	editor::FilePickerRequest request;
	request.title = "Choose a video";
	request.confirmText = "Choose";
	request.allowComputer = true;
	request.extensions = { ".mp4", ".mov", ".mkv", ".webm", ".avi" };

	// It starts where the last video was, on the disk: a video is rarely in a mod.
	const QFileInfo last(this->input_->text());
	request.defaultContentPath = editor::COMPUTER_ROOT;
	if (last.isFile())
		request.defaultPath = std::filesystem::path(last.absolutePath().toStdWString());
	else if (!this->lastInputFolder_.empty())
		request.defaultPath = this->lastInputFolder_;

	const std::optional<editor::FilePickerResult> result = FilePickerDialog::pick(this, this->browser_, request, this->icons_, this->thumbnails_, this->fileIcons_);
	if (!result || !result->isValid() || !result->isComputer())
		return;

	this->lastInputFolder_ = result->selectedPath.parent_path();
	this->input_->setText(QString::fromStdString(result->getFullPath()));
	this->readSource();
}

void ui::VideoConverterDialog::setInput(const QString& path) {
	this->input_->setText(path);
	this->readSource();
}

void ui::VideoConverterDialog::browseOutput() {
	editor::FilePickerRequest request;
	request.title = "Choose the output folder";
	request.confirmText = "Choose";
	request.defaultPath = this->lastOutputPath_.string();
	request.defaultContentPath = this->lastOutputContentPath_;
	request.allowDirectorySelection = true;
	request.isSaving = true;
	request.defaultExtension = ".revideo";
	const QString name = QFileInfo(this->input_->text()).completeBaseName();
	request.defaultFileName = (name.isEmpty() ? std::string("video") : name.toStdString()) + ".revideo";

	const std::optional<editor::FilePickerResult> result = FilePickerDialog::pick(this, this->browser_, request, this->icons_, this->thumbnails_, this->fileIcons_);
	if (!result || !result->isValid())
		return;

	this->lastOutputPath_ = result->selectedPath.parent_path();
	this->lastOutputContentPath_ = result->contentPath;
	this->output_->setText(QString::fromStdString(result->getFullPath()));
}

void ui::VideoConverterDialog::readSource() {
	video::ProbeInfo info;
	std::string error;
	if (this->input_->text().isEmpty() || !video::probe(this->input_->text().toStdString(), info, error)) {
		this->source_->setText(this->input_->text().isEmpty() ? QString() : QString::fromStdString(error));
		this->sourceDuration_ = this->sourceFps_ = 0.0;
		this->sourceWidth_ = this->sourceHeight_ = 0;
		this->updateEstimate();
		return;
	}

	this->sourceDuration_ = info.duration;
	this->sourceFps_ = info.fps;
	this->sourceWidth_ = info.width;
	this->sourceHeight_ = info.height;
	this->source_->setText(QString("%1 x %2, %3 fps, %4 s, %5%6, decode on the %7").arg(info.width).arg(info.height).arg(info.fps, 0, 'f', 2).arg(info.duration, 0, 'f', 1).arg(QString::fromStdString(info.codec)).arg(info.hasAudio ? ", with sound" : ", no sound").arg(info.hardwareDecode ? "GPU" : "CPU"));
	this->updateEstimate();
}

void ui::VideoConverterDialog::updateEstimate() {
	if (this->sourceWidth_ <= 0 || this->sourceHeight_ <= 0) {
		this->estimate_->setText("");
		return;
	}

	const video::ConvertSettings settings = this->collect();
	double scale = std::min(1.0, static_cast<double>(settings.maxHeight) / this->sourceHeight_);
	if (settings.maxWidth > 0)
		scale = std::min(scale, static_cast<double>(settings.maxWidth) / this->sourceWidth_);

	const double width = std::round(this->sourceWidth_ * scale);
	const double height = std::round(this->sourceHeight_ * scale);
	const double fps = this->sourceFps_ > 0.0 ? std::min(settings.fps, this->sourceFps_) : settings.fps;
	const double end = settings.endSeconds > settings.startSeconds ? settings.endSeconds : this->sourceDuration_;
	const double frames = std::max(0.0, (end - settings.startSeconds) * fps);
	const double mib = frames * width * height * 4.0 / 1048576.0;

	this->estimate_->setText(QString("Output %1 x %2, up to %3 frames, at most %4 MiB of VRAM in game (less after merging similar frames)").arg(width).arg(height).arg(static_cast<int>(frames)).arg(mib, 0, 'f', 0));
}

void ui::VideoConverterDialog::togglePreview() {
	if (!this->fmod_) {
		const auto gameDirectory = video::findGameDirectory(this->fileSystem_);
		if (!gameDirectory) {
			this->status_->setText("Could not find the game's FMOD");
			return;
		}

		this->fmod_ = std::make_unique<video::FmodRuntime>(*gameDirectory);
	}

	if (this->fmod_->isPreviewPlaying()) {
		this->fmod_->stopPreview();
		this->previewTimer_->stop();
		this->play_->setText("Play soundtrack");
		return;
	}

	const auto real = this->fileSystem_.resolve(this->wavPath_);
	std::string error;
	if (!real || !this->fmod_->previewWav(*real, error)) {
		this->status_->setText(QString::fromStdString(error.empty() ? "Could not find the soundtrack" : error));
		return;
	}

	this->play_->setText("Stop");
	this->previewTimer_->start();
}

void ui::VideoConverterDialog::setRunning(bool running) {
	this->convert_->setEnabled(!running);
	this->cancel_->setEnabled(running);
	this->input_->setEnabled(!running);
	this->output_->setEnabled(!running);
}

void ui::VideoConverterDialog::start() {
	this->results_->setRowCount(0);
	this->play_->setEnabled(false);
	if (this->fmod_)
		this->fmod_->stopPreview();

	this->convertedPath_.clear();
	const video::ConvertSettings settings = this->collect();
	std::string error;
	if (!this->converter_.start(settings, error)) {
		this->status_->setText(QString::fromStdString(error));
		return;
	}

	this->progress_->setValue(0);
	this->status_->setText("Starting...");
	this->setRunning(true);
	this->timer_->start();
}

void ui::VideoConverterDialog::poll() {
	const video::ConvertProgress progress = this->converter_.getProgress();
	if (progress.framesTotal > 0)
		this->progress_->setValue(progress.framesDone * 100 / progress.framesTotal);

	if (progress.state == "running") {
		this->status_->setText(QString("%1: %2 / %3 frames, %4 unique, %5 KiB, about %6 s left").arg(QString::fromStdString(progress.stage)).arg(progress.framesDone).arg(progress.framesTotal).arg(progress.uniqueFrames).arg(progress.bytesWritten / 1024).arg(static_cast<int>(progress.etaSeconds)));
		return;
	}

	this->timer_->stop();
	this->setRunning(false);
	if (progress.state == "done") {
		this->progress_->setValue(100);
		this->status_->setText("Done");
		this->convertedPath_ = this->output_->text().toStdString();
		this->showResult(progress.result);
		return;
	}

	this->status_->setText(progress.state == "cancelled" ? QString("Cancelled") : QString("Failed: %1").arg(QString::fromStdString(progress.error)));
}

void ui::VideoConverterDialog::showResult(const video::ConvertResult& result) {
	std::vector<std::pair<QString, QString>> rows = {
		{ "Size", QString("%1 x %2").arg(result.width).arg(result.height) },
		{ "Frames", QString("%1 (%2 unique: %3 I-frames, %4 P-frames)").arg(result.frames).arg(result.uniqueFrames).arg(result.keyFrames).arg(result.patchFrames) },
		{ "Files", QString::number(result.sheets) },
		{ "Total size", QString("%1 KiB").arg(result.totalBytes / 1024) },
		{ "Estimated VRAM", QString("%1 MiB").arg(result.estimatedVramMiB, 0, 'f', 0) },
		{ "SSIM", QString("min %1, mean %2, %3 below target").arg(static_cast<double>(result.ssimMin), 0, 'f', 4).arg(static_cast<double>(result.ssimMean), 0, 'f', 4).arg(result.misses) },
		{ "Decoded on", result.hardwareDecode ? "GPU (D3D11VA)" : "CPU" },
		{ "Time", QString("%1 s").arg(result.seconds, 0, 'f', 1) },
	};

	for (const auto& [family, count] : result.formatCounts)
		rows.emplace_back(QString("Format %1").arg(QString::fromStdString(family)), QString::number(count));

	if (!result.audio.wav.empty()) {
		rows.emplace_back("Soundtrack", QString::fromStdString(result.audio.wav));
		this->wavPath_ = result.audio.wav;
		this->play_->setEnabled(true);
	}

	if (result.audio.banksBuilt)
		rows.emplace_back("FMOD bank", QString::fromStdString(result.audio.bankPath));

	for (const std::string& warning : result.warnings)
		rows.emplace_back("Warning", QString::fromStdString(warning));

	this->results_->setRowCount(static_cast<int>(rows.size()));
	for (int row = 0; row < static_cast<int>(rows.size()); ++row) {
		this->results_->setItem(row, 0, new QTableWidgetItem(rows[static_cast<size_t>(row)].first));
		this->results_->setItem(row, 1, new QTableWidgetItem(rows[static_cast<size_t>(row)].second));
	}
}

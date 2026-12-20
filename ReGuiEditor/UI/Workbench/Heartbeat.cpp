#include "Heartbeat.hpp"

#include <QtCore/QObject>

#include <algorithm>
#include <functional>
#include <utility>

ui::Heartbeat::Heartbeat(std::function<void(float)> onFixedStep, std::function<void()> onPulse) : onFixedStep_(std::move(onFixedStep)), onPulse_(std::move(onPulse)) {
	this->timer_.setInterval(TICK_MILLISECONDS);
	this->timer_.setTimerType(Qt::PreciseTimer);

	QObject::connect(&this->timer_, &QTimer::timeout, &this->timer_, [this]() -> void {
		this->tick();
	});

	this->elapsed_.start();
	this->timer_.start();
}

void ui::Heartbeat::tick() {
	// Nanoseconds: restart() returns whole milliseconds and drops the rest each time, so the clock ran slow.
	const double seconds = std::min(static_cast<double>(this->elapsed_.nsecsElapsed()) / 1.0e9, MAX_ELAPSED_SECONDS);
	this->elapsed_.restart();

	this->accumulator_ += seconds;
	while (this->accumulator_ >= FIXED_UPDATE_STEP_SECONDS) {
		this->onFixedStep_(static_cast<float>(FIXED_UPDATE_STEP_SECONDS));
		this->accumulator_ -= FIXED_UPDATE_STEP_SECONDS;
	}

	this->onPulse_();
}

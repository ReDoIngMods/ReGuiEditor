#pragma once
#include <QtCore/QElapsedTimer>
#include <QtCore/QTimer>

#include <functional>

namespace ui {
	// Drives everything that must advance without drawing: fixed-step updates, then one pulse per tick.
	class Heartbeat {
		static constexpr int TICK_MILLISECONDS = 25;
		static constexpr double FIXED_UPDATE_STEP_SECONDS = 1.0 / 40.0;
		static constexpr double MAX_ELAPSED_SECONDS = 1.0 / 10.0;

		std::function<void(float)> onFixedStep_;
		std::function<void()> onPulse_;

		QTimer timer_;
		QElapsedTimer elapsed_;
		double accumulator_ = 0.0;

		void tick();
	public:
		Heartbeat(std::function<void(float)> onFixedStep, std::function<void()> onPulse);

		Heartbeat(const Heartbeat&) = delete;
		Heartbeat& operator=(const Heartbeat&) = delete;
	};
}

#pragma once
#include "EffectLibrary.hpp"

#include <MyGui/MyGUI_ImageBox.h>
#include <MyGui/MyGUI_Widget.h>

#include <array>
#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace gamegui {
	// One effect of an EffectBox, played with sprites: every particle of the effect is an image on the box.
	// What of the game's particle systems is kept: when emitters start, how many particles they make, how long these live, and how their size, colour and picture change over that time.
	// What is not: movement, shapes, rotation, cutoff and lighting.
	class EffectInstance final {
		struct EmitterState {
			const ParticleEmitter* emitter = nullptr;
			std::array<float, 3> offset = { 0.0f, 0.0f, 0.0f }; // Of the effect part
			float startTime = 0.0f;
			float age = 0.0f;
			bool hasEmitted = false;
			float emissionDebt = 0.0f; // Particles of a loop that are owed
		};

		// The position and the velocity are in units of the effect, with x going right and z going up.
		struct Sprite {
			MyGUI::ImageBox* image = nullptr;
			const ParticleEmitter* emitter = nullptr;
			float x = 0.0f;
			float z = 0.0f;
			float velocityX = 0.0f;
			float velocityZ = 0.0f;
			float width = 1.0f;
			float height = 1.0f;
			float age = 0.0f;
			float timeToLive = 1.0f;
			float rotation = 0.0f; // In degrees
			float rotationSpeed = 0.0f;
			bool turns = false;
		};

		EffectLibrary& library_;
		MyGUI::Widget* widget_;
		std::string effectName_;

		std::vector<std::shared_ptr<ParticleSystem>> systems_;
		std::vector<EmitterState> emitters_;
		std::vector<Sprite> sprites_;
		std::vector<uint64_t> audioHandles_;

		std::array<float, 3> offset_ = { 0.0f, 0.0f, 0.0f };
		float time_ = 0.0f;
		bool isEmitting_ = false;

		std::mt19937 random_{ std::random_device{}() };

		[[nodiscard]] float pickAround(const Range& range);
		[[nodiscard]] float pickBetween(float first, float second);
		void spawn(const EmitterState& state);
		void emit(EmitterState& state, float deltaTime);
		void place(Sprite& sprite) const;
		void colorWithCutoff(Sprite& sprite, const std::array<float, 4>& color, float life) const;
		void clearSprites();
		void stopAudio(bool immediate);
	public:
		EffectInstance(EffectLibrary& library, MyGUI::Widget* widget, std::string effectName) : library_(library), widget_(widget), effectName_(std::move(effectName)) {}
		~EffectInstance() {
			this->clearSprites();
			this->stopAudio(true);
		}

		EffectInstance(const EffectInstance&) = delete;
		EffectInstance& operator=(const EffectInstance&) = delete;
		EffectInstance(EffectInstance&&) = delete;
		EffectInstance& operator=(EffectInstance&&) = delete;

		// False if the game has no such effect, or it has nothing to show.
		bool start();

		// Lets what was made finish; `immediate` removes it at once.
		void stop(bool immediate);

		void update(float deltaTime);

		void setOffset(float x, float y, float z) { this->offset_ = { x, y, z }; }

		[[nodiscard]] bool isPlaying() const;
		[[nodiscard]] const std::string& getName() const { return this->effectName_; }
	};
}

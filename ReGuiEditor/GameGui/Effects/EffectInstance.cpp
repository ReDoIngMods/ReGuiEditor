#include "EffectInstance.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/Audio/AudioEngine.hpp>

#include <MyGui/MyGUI_Align.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_RotatingSkin.h>
#include <MyGui/MyGUI_Widget.h>
#include <MyGui/MyGUI_Types.h>

#include <algorithm>
#include <cmath>
#include <numbers>

bool gamegui::EffectInstance::start() {
	this->clearSprites();
	this->systems_.clear();
	this->emitters_.clear();
	this->isEmitting_ = false;
	this->stopAudio(true);

	const EffectDefinition* definition = this->library_.findEffect(this->effectName_);
	if (!definition)
		return false;

	for (const AudioPart& part : definition->audio) {
		if (const uint64_t handle = this->library_.getAudio().play(part.eventPath, part.parameters, part.delay); handle != 0)
			this->audioHandles_.push_back(handle);
	}

	for (const EffectPart& part : definition->parts) {
		std::shared_ptr<ParticleSystem> system = this->library_.findParticleSystem(part.particle);
		if (!system)
			continue;

		this->systems_.push_back(system);

		for (const ParticleEmitter& emitter : system->emitters) {
			EmitterState state;
			state.emitter = &emitter;
			state.offset = part.offset;

			// A system of the effect starts after its delay, and then its emitters after their own.
			state.startTime = part.delay;
			this->emitters_.push_back(state);
		}
	}

	this->isEmitting_ = !this->emitters_.empty();
	this->time_ = 0.0f;
	return this->isEmitting_ || !this->audioHandles_.empty();
}

void gamegui::EffectInstance::stop(bool immediate) {
	this->isEmitting_ = false;
	this->stopAudio(immediate);

	if (immediate)
		this->clearSprites();
}

void gamegui::EffectInstance::stopAudio(bool immediate) {
	for (const uint64_t handle : this->audioHandles_)
		this->library_.getAudio().stop(handle, immediate);

	this->audioHandles_.clear();
}

void gamegui::EffectInstance::clearSprites() {
	for (const Sprite& sprite : this->sprites_) {
		if (sprite.image)
			MyGUI::Gui::getInstance().destroyWidget(sprite.image);
	}

	this->sprites_.clear();
}

// Like the game's, an effect is playing while an emitter has still to emit or a particle is alive.
bool gamegui::EffectInstance::isPlaying() const {
	if (!this->sprites_.empty())
		return true;

	for (const uint64_t handle : this->audioHandles_) {
		if (this->library_.getAudio().isPlaying(handle))
			return true;
	}

	if (!this->isEmitting_)
		return false;

	return std::any_of(this->emitters_.begin(), this->emitters_.end(), [](const EmitterState& state) -> bool {
		return (state.emitter->mode == ParticleEmitter::Mode::Loop && state.emitter->duration <= 0.0f) || !state.hasEmitted;
	});
}

float gamegui::EffectInstance::pickAround(const Range& range) {
	return range.base + this->pickBetween(-range.variance, range.variance);
}

float gamegui::EffectInstance::pickBetween(float first, float second) {
	if (first >= second)
		return first;

	return std::uniform_real_distribution<float>(first, second)(this->random_);
}

void gamegui::EffectInstance::spawn(const EmitterState& state) {
	const ParticleEmitter& emitter = *state.emitter;

	const auto pickInSphere = [this]() -> std::array<float, 3> {
		for (;;) {
			const std::array<float, 3> point = { this->pickBetween(-1.0f, 1.0f), this->pickBetween(-1.0f, 1.0f), this->pickBetween(-1.0f, 1.0f) };
			if (point[0] * point[0] + point[1] * point[1] + point[2] * point[2] <= 1.0f)
				return point;
		}
	};

	// Where the particle is born, and where it goes.
	std::array<float, 3> offset = { 0.0f, 0.0f, 0.0f };
	std::array<float, 3> direction = emitter.direction;
	float spread = emitter.spread;

	switch (emitter.shape) {
	case ParticleEmitter::Shape::Sphere:
	case ParticleEmitter::Shape::Hemisphere: {
		std::array<float, 3> point = pickInSphere();
		if (emitter.shape == ParticleEmitter::Shape::Hemisphere)
			point[2] = std::abs(point[2]);

		for (size_t axis = 0; axis < 3; ++axis)
			offset[axis] = point[axis] * emitter.shapeSize[axis];

		if (emitter.isDirectionFromShape) {
			direction = point;
			spread = 0.0f;
		}

		break;
	}
	case ParticleEmitter::Shape::Box:
		for (size_t axis = 0; axis < 3; ++axis)
			offset[axis] = this->pickBetween(-1.0f, 1.0f) * emitter.shapeSize[axis];

		break;
	case ParticleEmitter::Shape::Cone: {
		const std::array<float, 3> point = pickInSphere();
		offset = { point[0] * emitter.shapeSize[0], point[1] * emitter.shapeSize[1], 0.0f };

		if (emitter.isDirectionFromShape) {
			direction = { 0.0f, 0.0f, 1.0f };
			spread = emitter.coneAngle;
		}

		break;
	}
	case ParticleEmitter::Shape::Circle: {
		const float turn = this->pickBetween(0.0f, 2.0f * std::numbers::pi_v<float>);
		const std::array<float, 3> radial = { std::cos(turn), std::sin(turn), 0.0f };
		offset = { radial[0] * emitter.shapeSize[0], radial[1] * emitter.shapeSize[1], 0.0f };

		if (emitter.isDirectionFromShape) {
			direction = radial;
			spread = 0.0f;
		}

		break;
	}
	case ParticleEmitter::Shape::Point:
		break;
	}

	// The direction is turned by up to `spread` degrees: a point on the cap of a cone around it.
	const float length = std::sqrt(direction[0] * direction[0] + direction[1] * direction[1] + direction[2] * direction[2]);
	if (length > 0.0f) {
		for (float& component : direction)
			component /= length;
	} else {
		direction = { 0.0f, 0.0f, 1.0f };
	}

	if (spread > 0.0f) {
		const float cosine = std::cos(std::clamp(spread, 0.0f, 180.0f) * std::numbers::pi_v<float> / 180.0f);
		const float height = this->pickBetween(cosine, 1.0f);
		const float turn = this->pickBetween(0.0f, 2.0f * std::numbers::pi_v<float>);
		const float radius = std::sqrt(std::max(0.0f, 1.0f - height * height));

		const std::array<float, 3> helper = std::abs(direction[0]) < 0.99f ? std::array<float, 3>{ 1.0f, 0.0f, 0.0f } : std::array<float, 3>{ 0.0f, 1.0f, 0.0f };
		std::array<float, 3> across = {
			direction[1] * helper[2] - direction[2] * helper[1],
			direction[2] * helper[0] - direction[0] * helper[2],
			direction[0] * helper[1] - direction[1] * helper[0]
		};

		const float acrossLength = std::sqrt(across[0] * across[0] + across[1] * across[1] + across[2] * across[2]);
		for (float& component : across)
			component /= acrossLength;

		const std::array<float, 3> other = {
			direction[1] * across[2] - direction[2] * across[1],
			direction[2] * across[0] - direction[0] * across[2],
			direction[0] * across[1] - direction[1] * across[0]
		};

		for (size_t axis = 0; axis < 3; ++axis)
			direction[axis] = direction[axis] * height + across[axis] * (radius * std::cos(turn)) + other[axis] * (radius * std::sin(turn));
	}

	if (emitter.texture.empty())
		return;

	// A picture that turns is on a skin that can.
	const bool turns = !emitter.isAxial && (emitter.rotation[0] != 0.0f || emitter.rotation[1] != 0.0f || emitter.rotationSpeed[0] != 0.0f || emitter.rotationSpeed[1] != 0.0f);
	MyGUI::Widget* image = this->widget_->createWidgetT("ImageBox", turns ? "RotatingSkin" : "ImageBox", MyGUI::IntCoord(0, 0, 1, 1), MyGUI::Align::Default);
	image->setNeedMouseFocus(false);
	image->setNeedKeyFocus(false);

	Sprite sprite;
	sprite.image = image->castType<MyGUI::ImageBox>();
	sprite.emitter = &emitter;

	// The depth (y) of the effect is not on the screen.
	sprite.x = emitter.position[0] + offset[0];
	sprite.z = emitter.position[2] + offset[2];

	const float speed = this->pickAround(emitter.velocity);
	sprite.velocityX = direction[0] * speed;
	sprite.velocityZ = direction[2] * speed;

	sprite.timeToLive = std::max(0.001f, this->pickAround(emitter.timeToLive));
	sprite.width = std::max(0.0f, this->pickAround(emitter.width));
	sprite.height = std::max(0.0f, this->pickAround(emitter.height));

	sprite.turns = turns;
	sprite.rotation = this->pickBetween(emitter.rotation[0], emitter.rotation[1]);
	sprite.rotationSpeed = this->pickBetween(emitter.rotationSpeed[0], emitter.rotationSpeed[1]);

	sprite.image->setImageTexture(emitter.texture);
	if (!emitter.cutoffCurve.isEmpty())
		this->library_.useCutoffShader(emitter.texture);
	if (emitter.tileRows * emitter.tileColumns > 1) {
		const MyGUI::IntSize size = sprite.image->getImageSize();
		sprite.image->setImageTile(MyGUI::IntSize(size.width / emitter.tileColumns, size.height / emitter.tileRows));
		sprite.image->setImageIndex(0);
	}

	this->place(sprite);
	this->sprites_.push_back(sprite);
}

void gamegui::EffectInstance::emit(EmitterState& state, float deltaTime) {
	const ParticleEmitter& emitter = *state.emitter;
	if (state.age < emitter.delay)
		return;

	const int limit = emitter.maxParticles;
	const auto aliveCount = [this, &emitter]() -> int {
		return static_cast<int>(std::count_if(this->sprites_.begin(), this->sprites_.end(), [&emitter](const Sprite& sprite) -> bool { return sprite.emitter == &emitter; }));
	};

	switch (emitter.mode) {
	case ParticleEmitter::Mode::Burst: {
		if (state.hasEmitted)
			return;

		state.hasEmitted = true;

		const int wanted = static_cast<int>(std::lround(emitter.emissionRate * std::max(emitter.duration, 0.0001f)));
		for (int count = 0; count < std::clamp(wanted, 1, limit); ++count)
			this->spawn(state);

		break;
	}
	case ParticleEmitter::Mode::Single:
		if (!state.hasEmitted) {
			state.hasEmitted = true;
			this->spawn(state);
		}

		break;
	case ParticleEmitter::Mode::Loop:
		if (emitter.duration > 0.0f && state.age - emitter.delay > emitter.duration) {
			state.hasEmitted = true;
			return;
		}

		state.emissionDebt += emitter.emissionRate * deltaTime;
		while (state.emissionDebt >= 1.0f) {
			state.emissionDebt -= 1.0f;

			if (aliveCount() < limit)
				this->spawn(state);
		}

		break;
	}
}

// The colour and the alpha of a particle with a cutoff are made as the shader of the cutoff reads them: see gui_particle_cutoff.hlsl.
void gamegui::EffectInstance::colorWithCutoff(Sprite& sprite, const std::array<float, 4>& color, float life) const {
	const ParticleEmitter& emitter = *sprite.emitter;
	const auto toByte = [](float value) -> uint32_t { return static_cast<uint32_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f); };

	const float alpha = std::clamp(color[3], 0.0f, 1.0f);
	uint32_t red = toByte(color[0] * alpha);
	uint32_t green = toByte(color[1] * alpha);
	uint32_t blue = toByte(color[2] * alpha);

	const uint32_t length = toByte(emitter.cutoffLength) * 15 / 255;
	const uint32_t softness = toByte(emitter.cutoffFade) * 15 / 255;
	const uint32_t flags = 1 | (length << 1) | (softness << 5);

	red = (red & ~7u) | (flags & 7);
	green = (green & ~7u) | ((flags >> 3) & 7);
	blue = (blue & ~7u) | ((flags >> 6) & 7);

	// A quarter of a step on top, so that the byte comes out the same whether the colour is cut or rounded.
	const auto toChannel = [](uint32_t byte) -> float { return (static_cast<float>(byte) + 0.25f) / 255.0f; };
	sprite.image->setColour(MyGUI::Colour(toChannel(red), toChannel(green), toChannel(blue)));
	sprite.image->setAlpha(toChannel(toByte(emitter.cutoffCurve.evaluate(life)[0])));
}

// What a sprite looks like at its age.
void gamegui::EffectInstance::place(Sprite& sprite) const {
	const ParticleEmitter& emitter = *sprite.emitter;
	const float life = std::clamp(sprite.age / sprite.timeToLive, 0.0f, 1.0f);

	const float uniformScale = emitter.scaleCurve.isEmpty() ? 1.0f : emitter.scaleCurve.evaluate(life)[0];
	const float scaleX = emitter.scaleXCurve.isEmpty() ? 1.0f : emitter.scaleXCurve.evaluate(life)[0];
	const float scaleY = emitter.scaleYCurve.isEmpty() ? 1.0f : emitter.scaleYCurve.evaluate(life)[0];

	// One unit of the effect is the shorter side of the box.
	const MyGUI::IntSize box = this->widget_->getSize();
	const float unit = static_cast<float>(std::max(std::min(box.width, box.height), 1));

	const float width = sprite.width * scaleX * uniformScale * unit;
	const float height = sprite.height * scaleY * uniformScale * unit;

	// x goes right, z goes up, and the picture is moved by where it hangs from its point.
	const float x = sprite.x + this->offset_[0] + emitter.origin[0] * sprite.width * scaleX * uniformScale;
	const float z = sprite.z + this->offset_[2] + emitter.origin[1] * sprite.height * scaleY * uniformScale;
	const int centerX = box.width / 2 + static_cast<int>(x * unit);
	const int centerY = box.height / 2 - static_cast<int>(z * unit);

	const int pixelWidth = std::max(static_cast<int>(width), 1);
	const int pixelHeight = std::max(static_cast<int>(height), 1);
	sprite.image->setCoord(centerX - pixelWidth / 2, centerY - pixelHeight / 2, pixelWidth, pixelHeight);

	std::array<float, 4> color = emitter.color;
	if (!emitter.colorCurve.isEmpty()) {
		const std::array<float, 4> curve = emitter.colorCurve.evaluate(life);
		for (size_t channel = 0; channel < 4; ++channel)
			color[channel] *= curve[channel];
	}

	if (emitter.cutoffCurve.isEmpty()) {
		// The flag of the cutoff shader is the lowest bit of the red, which a texture that is shared with an emitter with a cutoff must not have.
		const float red = std::floor(std::clamp(color[0], 0.0f, 1.0f) * 127.0f) * 2.0f / 255.0f;
		sprite.image->setColour(MyGUI::Colour(red + 0.25f / 255.0f, std::clamp(color[1], 0.0f, 1.0f), std::clamp(color[2], 0.0f, 1.0f)));
		sprite.image->setAlpha(std::clamp(color[3], 0.0f, 1.0f));
	} else {
		this->colorWithCutoff(sprite, color, life);
	}

	if (sprite.turns) {
		if (MyGUI::RotatingSkin* skin = sprite.image->getSubWidgetMain()->castType<MyGUI::RotatingSkin>(false))
			skin->setAngle(-sprite.rotation * std::numbers::pi_v<float> / 180.0f);
	}

	const int frameCount = emitter.tileRows * emitter.tileColumns;
	if (emitter.isAnimated && frameCount > 1) {
		const int animationFrames = emitter.lastFrame >= emitter.firstFrame ? emitter.lastFrame - emitter.firstFrame + 1 : 1;
		const int played = static_cast<int>(sprite.age * emitter.framesPerSecond);
		const int frame = emitter.firstFrame + (emitter.isRepeating ? played % animationFrames : std::min(played, animationFrames - 1));

		sprite.image->setImageIndex(static_cast<size_t>(std::clamp(frame, 0, frameCount - 1)));
	}
}

void gamegui::EffectInstance::update(float deltaTime) {
	if (this->emitters_.empty() && this->sprites_.empty())
		return;

	this->time_ += deltaTime;

	for (EmitterState& state : this->emitters_) {
		// The effect holds an emitter back until its part has started.
		if (this->time_ < state.startTime)
			continue;

		state.age += deltaTime;
		if (this->isEmitting_)
			this->emit(state, deltaTime);
	}

	for (Sprite& sprite : this->sprites_) {
		const ParticleEmitter& emitter = *sprite.emitter;
		sprite.age += deltaTime;

		sprite.velocityX += emitter.force[0] * deltaTime;
		sprite.velocityZ += emitter.force[2] * deltaTime;

		const float keep = std::max(0.0f, 1.0f - emitter.friction * deltaTime);
		sprite.velocityX *= keep;
		sprite.velocityZ *= keep;

		sprite.rotation += sprite.rotationSpeed * deltaTime;

		sprite.x += sprite.velocityX * deltaTime;
		sprite.z += sprite.velocityZ * deltaTime;
	}

	std::erase_if(this->sprites_, [](const Sprite& sprite) -> bool {
		if (sprite.age < sprite.timeToLive)
			return false;

		MyGUI::Gui::getInstance().destroyWidget(sprite.image);
		return true;
	});

	for (Sprite& sprite : this->sprites_)
		this->place(sprite);
}

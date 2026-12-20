#pragma once
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace platform {
	class AudioEngine;
	class FileSystem;
}

namespace effects {
	// A value that changes over the life of a particle: the points are (time from 0 to 1, value).
	struct Curve {
		std::vector<std::pair<float, std::array<float, 4>>> points;

		[[nodiscard]] bool isEmpty() const { return this->points.empty(); }
		[[nodiscard]] std::array<float, 4> evaluate(float time) const;
	};

	// A number that is picked around a base value, which it strays from by at most `variance`.
	struct Range {
		float base = 0.0f;
		float variance = 0.0f;
	};

	struct ParticleEmitter {
		enum class Mode { Burst, Loop, Single };
		enum class Shape { Point, Sphere, Hemisphere, Box, Cone, Circle };

		std::string name;
		std::string texture;
		Mode mode = Mode::Burst;

		float delay = 0.0f;
		float duration = 0.0f;
		float emissionRate = 1.0f;
		int maxParticles = 1;

		// Where the particles are born: the sizes are in units of the effect, as are all the lengths below.
		Shape shape = Shape::Point;
		std::array<float, 3> position = { 0.0f, 0.0f, 0.0f };
		std::array<float, 3> shapeSize = { 0.0f, 0.0f, 0.0f };
		float coneAngle = 0.0f;

		// The particles fly away from where they were born in the shape, or along `direction` within `spread` degrees of it.
		bool isDirectionFromShape = false;
		std::array<float, 3> direction = { 0.0f, 0.0f, 1.0f };
		float spread = 0.0f;

		Range timeToLive = { 1.0f, 0.0f };
		Range velocity;
		Range width = { 1.0f, 0.0f };
		Range height = { 1.0f, 0.0f };

		std::array<float, 3> force = { 0.0f, 0.0f, 0.0f };
		float friction = 0.0f;

		std::array<float, 4> color = { 1.0f, 1.0f, 1.0f, 1.0f };

		// Where the picture hangs from its point, in sizes of the picture. The middle is (0, 0).
		std::array<float, 2> origin = { 0.0f, 0.0f };

		// In degrees: the rotation is picked between the two numbers, and turns at a speed picked between the others, in degrees per second.
		std::array<float, 2> rotation = { 0.0f, 0.0f };
		std::array<float, 2> rotationSpeed = { 0.0f, 0.0f };

		// A picture that stands along an axis does not turn.
		bool isAxial = false;

		// Only the band of the alpha of the picture that is `cutoffLength` wide around the value of the curve is kept, with an edge that is `cutoffFade` soft.
		Curve cutoffCurve;
		float cutoffLength = 0.0f;
		float cutoffFade = 0.0001f;

		int tileRows = 1;
		int tileColumns = 1;
		bool isAnimated = false;
		int firstFrame = 0;
		int lastFrame = 0;
		float framesPerSecond = 30.0f;
		bool isRepeating = false;

		Curve colorCurve;
		Curve scaleCurve;  // Both axes
		Curve scaleXCurve;
		Curve scaleYCurve;
	};

	struct ParticleSystem {
		std::vector<ParticleEmitter> emitters;
	};

	struct EffectPart {
		std::string particle; // Empty for a part that is not a particle
		float delay = 0.0f;
		std::array<float, 3> offset = { 0.0f, 0.0f, 0.0f };
	};

	// A sound of an effect: an FMOD event, as `event:/ui/click`.
	struct AudioPart {
		std::string eventPath;
		float delay = 0.0f; // Seconds
		std::vector<std::string> parameterNames;           // The parameters of the effect that go to the event ("parameters" of the part)
		std::unordered_map<std::string, float> parameters; // What they are when the sound starts ("parameterList" of the effect)
	};

	// A sound that an effect started: its handle in the audio engine and the parameters of the effect that reach it.
	struct PlayedSound {
		uint64_t handle = 0;
		std::vector<std::string> parameterNames;
	};

	struct EffectDefinition {
		std::string name;
		std::vector<EffectPart> parts;
		std::vector<AudioPart> audio;
	};

	// The effects of the GUI that the game keeps in its effect sets and the particle systems they use. The pictures and the sounds are read: shapes and customization renderables are left out.
	class EffectSystem final {
		platform::FileSystem& fileSystem_;
		platform::AudioEngine& audio_;
		std::function<void(const std::string&)> markAdditive_;
		bool hasRegisteredCutoffShader_ = false;

		bool hasLoadedEffects_ = false;
		bool hasLoadedParticleIndex_ = false;
		std::unordered_map<std::string, EffectDefinition> effects_;
		std::unordered_set<std::string> modContentPaths_;
		std::unordered_map<std::string, std::string> particlePaths_; // Name of a particle system, path of its file
		std::unordered_map<std::string, std::shared_ptr<ParticleSystem>> particles_;

		void loadEffects();
		void loadEffectSet(const std::string& path);
		void loadParticleIndex();
	public:
		EffectSystem(platform::FileSystem& fileSystem, platform::AudioEngine& audio, std::function<void(const std::string&)> markAdditive) : fileSystem_(fileSystem), audio_(audio), markAdditive_(std::move(markAdditive)) {}

		[[nodiscard]] platform::AudioEngine& getAudio() const { return this->audio_; }

		// Adds the effect sets a mod lists in Effects/Database/effectsets.effectdb. An effect the library already has keeps its definition; each mod is read once, unless `reload` is set (for effects a mod got after that).
		void loadModEffects(const std::string& contentPath, bool reload = false);

		// The names of the effects that have a sound, sorted: what `sm.audio.play` can play.
		[[nodiscard]] std::vector<std::string> getSoundNames();

		// Plays the sounds of an effect and nothing else. False if there is no such effect or no sound started. The audio engine only plays while a Test Mode is open unless `force`.
		bool playSound(const std::string& name, bool force = false);

		// Like playSound, for a sound that is stopped later: the audio handles of what started (empty when nothing did, or when there is no such effect).
		// `startSeconds` starts every part that far into its timeline; a part with a delay waits for the rest of it.
		// Loads the samples of the sounds of an effect, so that playing it starts at once.
		void preloadSound(const std::string& name);

		// `parameters` are values that scripts set on the effect: the ones a part lists replace its start values.
		[[nodiscard]] std::vector<PlayedSound> playSoundHandles(const std::string& name, bool force, float startSeconds, bool& exists, const std::unordered_map<std::string, float>& parameters);

		// Draws the texture with the shader that keeps a band of its alpha, which the particles of an emitter with a cutoff need.
		void useCutoffShader(const std::string& texture);

		// Null if there is no such effect.
		[[nodiscard]] const EffectDefinition* findEffect(const std::string& name);

		// Null if there is no such particle system or it cannot be read.
		[[nodiscard]] std::shared_ptr<ParticleSystem> findParticleSystem(const std::string& name);
	};
}

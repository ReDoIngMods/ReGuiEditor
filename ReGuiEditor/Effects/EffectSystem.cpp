#include "EffectSystem.hpp"

#include <Base/Json/JSONValue.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Platform/Audio/AudioEngine.hpp>
#include <Platform/FileSystem/FileSystem.hpp>

#include <MyGui/MyGUI_ITexture.h>
#include <MyGui/MyGUI_RenderManager.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string_view>
#include <utility>

constexpr const char* EFFECT_SET_FILES[] = {
	"$GAME_DATA/Effects/Database/EffectSets/gui_2d.effectset",
	"$SURVIVAL_DATA/Effects/Database/EffectSets/gui_2d.effectset",
	"$CHALLENGE_DATA/Effects/Database/EffectSets/gui_2d.effectset"
};

constexpr const char* CUTOFF_SHADER = "ParticleCutoff";
constexpr const char* CUTOFF_SHADER_FILE = "$RGE_DATA/Shaders/gui_particle_cutoff.hlsl";
constexpr const char* PARTICLE_INDEX_FILE = "$GAME_DATA/Particles/particles_2d.json";
constexpr const char* PARTICLE_ROOT = "$GAME_DATA/Particles/";

[[nodiscard]] static float readFloat(const base::JSONValue& value, float fallback) {
	double number = 0.0;
	if (value.get<double>(number))
		return static_cast<float>(number);

	return fallback;
}

constexpr int MAX_PARTICLES = 256;

static void readVector(const base::JSONValue& value, std::array<float, 3>& output) {
	if (!value.isType(base::JSONType::Array) || value.as<base::JSONArray>().size() != 3)
		return;

	for (size_t axis = 0; axis < 3; ++axis)
		output[axis] = readFloat(value.as<base::JSONArray>()[axis], output[axis]);
}

// A single number is both ends of the pair.
[[nodiscard]] static std::array<float, 2> readPair(const base::JSONValue& value) {
	if (value.isType(base::JSONType::Array) && value.as<base::JSONArray>().size() == 2)
		return { readFloat(value.as<base::JSONArray>()[0], 0.0f), readFloat(value.as<base::JSONArray>()[1], 0.0f) };

	const float number = readFloat(value, 0.0f);
	return { number, number };
}

// A single number is the base of the range, two numbers are the base and how far it strays.
[[nodiscard]] static effects::Range readRange(const base::JSONValue& value, effects::Range fallback) {
	if (value.isType(base::JSONType::Array) && value.as<base::JSONArray>().size() == 2)
		return { readFloat(value.as<base::JSONArray>()[0], fallback.base), readFloat(value.as<base::JSONArray>()[1], fallback.variance) };

	double number = 0.0;
	if (value.get<double>(number))
		return { static_cast<float>(number), 0.0f };

	return fallback;
}

[[nodiscard]] static const base::JSONValue& member(const base::JSONValue& object, const char* key) {
	static const base::JSONValue none;
	if (!object.isType(base::JSONType::Object))
		return none;

	const std::unordered_map<std::string, base::JSONValue>& values = object.as<base::JSONObject>().getValues();
	const auto found = values.find(key);
	return found == values.end() ? none : found->second;
}

std::array<float, 4> effects::Curve::evaluate(float time) const {
	if (this->points.empty())
		return { 1.0f, 1.0f, 1.0f, 1.0f };

	if (time <= this->points.front().first)
		return this->points.front().second;

	for (size_t index = 1; index < this->points.size(); ++index) {
		const auto& [nextTime, nextValue] = this->points[index];
		if (time > nextTime)
			continue;

		const auto& [previousTime, previousValue] = this->points[index - 1];
		const float span = nextTime - previousTime;
		const float amount = span > 0.0f ? (time - previousTime) / span : 1.0f;

		std::array<float, 4> result{};
		for (size_t channel = 0; channel < 4; ++channel)
			result[channel] = previousValue[channel] + (nextValue[channel] - previousValue[channel]) * amount;

		return result;
	}

	return this->points.back().second;
}

// A control point is (time, number) or (time, [r, g, b, a]).
[[nodiscard]] static effects::Curve readCurve(const base::JSONValue& points) {
	effects::Curve curve;
	if (!points.isType(base::JSONType::Array))
		return curve;

	for (const base::JSONValue& point : points.as<base::JSONArray>()) {
		if (!point.isType(base::JSONType::Array) || point.as<base::JSONArray>().size() < 2)
			continue;

		const base::JSONArray& pair = point.as<base::JSONArray>();
		std::array<float, 4> value = { 1.0f, 1.0f, 1.0f, 1.0f };

		if (pair[1].isType(base::JSONType::Array)) {
			const base::JSONArray& channels = pair[1].as<base::JSONArray>();
			for (size_t channel = 0; channel < std::min<size_t>(4, channels.size()); ++channel)
				value[channel] = readFloat(channels[channel], 1.0f);
		} else {
			value.fill(readFloat(pair[1], 1.0f));
		}

		curve.points.emplace_back(readFloat(pair[0], 0.0f), value);
	}

	return curve;
}

void effects::EffectSystem::loadEffectSet(const std::string& path) {
	base::JSONValue document;
	if (!this->fileSystem_.readJsonFile(path, document) || !document.isType(base::JSONType::Object))
		return;

	for (const auto& [name, effect] : document.as<base::JSONObject>().getValues()) {
		const base::JSONValue& list = member(effect, "effectList");
		if (!list.isType(base::JSONType::Array))
			continue;

		EffectDefinition definition;
		definition.name = name;

		for (const base::JSONValue& part : list.as<base::JSONArray>()) {
			const base::JSONValue& type = member(part, "type");
			if (!type.isType(base::JSONType::String))
				continue;

			if (type.as<std::string>() == "audio") {
				const base::JSONValue& events = member(part, "audio");
				if (!events.isType(base::JSONType::Array))
					continue;

				const float delay = readFloat(member(part, "delay"), 0.0f);

				std::vector<std::string> parameterNames;
				if (const base::JSONValue& names = member(part, "parameters"); names.isType(base::JSONType::Array)) {
					for (const base::JSONValue& parameter : names.as<base::JSONArray>()) {
						if (parameter.isType(base::JSONType::String))
							parameterNames.push_back(parameter.as<std::string>());
					}
				}

				std::unordered_map<std::string, float> parameters;
				const base::JSONValue& startValues = member(effect, "parameterList");
				for (const std::string& parameter : parameterNames)
					parameters[parameter] = readFloat(member(startValues, parameter.c_str()), 0.0f);

				for (const base::JSONValue& event : events.as<base::JSONArray>()) {
					if (event.isType(base::JSONType::String))
						definition.audio.push_back(AudioPart{ event.as<std::string>(), delay, parameterNames, parameters });
				}

				continue;
			}

			if (type.as<std::string>() != "particle")
				continue;

			EffectPart result;
			if (const base::JSONValue& particle = member(part, "name"); particle.isType(base::JSONType::String))
				result.particle = particle.as<std::string>();

			result.delay = readFloat(member(part, "delay"), 0.0f);

			if (const base::JSONValue& offset = member(part, "offset"); offset.isType(base::JSONType::Array)) {
				const base::JSONArray& values = offset.as<base::JSONArray>();
				for (size_t axis = 0; axis < std::min<size_t>(3, values.size()); ++axis)
					result.offset[axis] = readFloat(values[axis], 0.0f);
			}

			definition.parts.push_back(std::move(result));
		}

		// The first set that has an effect wins, as the game's own files come before the mods'.
		this->effects_.emplace(name, std::move(definition));
	}
}

void effects::EffectSystem::loadEffects() {
	this->hasLoadedEffects_ = true;

	for (const char* path : EFFECT_SET_FILES)
		this->loadEffectSet(path);
}

void effects::EffectSystem::loadModEffects(const std::string& contentPath, bool reload) {
	if (!this->hasLoadedEffects_)
		this->loadEffects();

	if (reload)
		this->modContentPaths_.erase(contentPath);

	if (!this->modContentPaths_.insert(contentPath).second)
		return;

	base::JSONValue database;
	if (!this->fileSystem_.readJsonFile(contentPath + "/Effects/Database/effectsets.effectdb", database))
		return;

	const base::JSONValue& list = member(database, "effectSetList");
	if (!list.isType(base::JSONType::Array))
		return;

	constexpr std::string_view CONTENT_DATA = "$CONTENT_DATA";
	for (const base::JSONValue& entry : list.as<base::JSONArray>()) {
		const base::JSONValue& path = member(entry, "path");
		if (!path.isType(base::JSONType::String))
			continue;

		std::string file = path.as<std::string>();
		if (file.starts_with(CONTENT_DATA))
			file = contentPath + file.substr(CONTENT_DATA.size());

		this->loadEffectSet(file);
	}
}

std::vector<std::string> effects::EffectSystem::getSoundNames() {
	if (!this->hasLoadedEffects_)
		this->loadEffects();

	std::vector<std::string> names;
	for (const auto& [name, definition] : this->effects_) {
		if (!definition.audio.empty())
			names.push_back(name);
	}

	std::ranges::sort(names);
	return names;
}

bool effects::EffectSystem::playSound(const std::string& name, bool force) {
	const EffectDefinition* definition = this->findEffect(name);
	if (!definition)
		return false;

	bool hasStarted = false;
	for (const AudioPart& part : definition->audio)
		hasStarted = this->audio_.play(part.eventPath, part.parameters, part.delay, force) != 0 || hasStarted;

	return hasStarted;
}

void effects::EffectSystem::preloadSound(const std::string& name) {
	if (const EffectDefinition* definition = this->findEffect(name)) {
		for (const AudioPart& part : definition->audio)
			this->audio_.preloadEvent(part.eventPath);
	}
}

std::vector<effects::PlayedSound> effects::EffectSystem::playSoundHandles(const std::string& name, bool force, float startSeconds, bool& exists, const std::unordered_map<std::string, float>& parameters) {
	std::vector<PlayedSound> sounds;
	const EffectDefinition* definition = this->findEffect(name);
	exists = definition != nullptr;
	if (!definition)
		return sounds;

	for (const AudioPart& part : definition->audio) {
		std::unordered_map<std::string, float> values = part.parameters;
		for (const std::string& parameter : part.parameterNames) {
			if (const auto set = parameters.find(parameter); set != parameters.end())
				values[parameter] = set->second;
		}

		const float delay = std::max(0.0f, part.delay - startSeconds);
		const float offset = std::max(0.0f, startSeconds - part.delay);
		if (const uint64_t handle = this->audio_.play(part.eventPath, values, delay, force, offset))
			sounds.push_back(PlayedSound{ handle, part.parameterNames });
	}

	return sounds;
}

void effects::EffectSystem::loadParticleIndex() {
	this->hasLoadedParticleIndex_ = true;

	base::JSONValue document;
	if (!this->fileSystem_.readJsonFile(PARTICLE_INDEX_FILE, document))
		return;

	const base::JSONValue& list = member(document, "particleSystemList");
	if (!list.isType(base::JSONType::Array))
		return;

	for (const base::JSONValue& path : list.as<base::JSONArray>()) {
		if (!path.isType(base::JSONType::String))
			continue;

		const std::string& file = path.as<std::string>();
		this->particlePaths_[std::filesystem::path(file).stem().string()] = std::string(PARTICLE_ROOT) + file;
	}
}

void effects::EffectSystem::useCutoffShader(const std::string& texture) {
	MyGUI::RenderManager& renderManager = MyGUI::RenderManager::getInstance();

	if (!this->hasRegisteredCutoffShader_) {
		this->hasRegisteredCutoffShader_ = true;
		renderManager.registerShader(CUTOFF_SHADER, CUTOFF_SHADER_FILE, CUTOFF_SHADER_FILE);
	}

	if (MyGUI::ITexture* loaded = renderManager.getTexture(texture))
		loaded->setShader(CUTOFF_SHADER);
}

const effects::EffectDefinition* effects::EffectSystem::findEffect(const std::string& name) {
	if (!this->hasLoadedEffects_)
		this->loadEffects();

	const auto found = this->effects_.find(name);
	return found == this->effects_.end() ? nullptr : &found->second;
}

std::shared_ptr<effects::ParticleSystem> effects::EffectSystem::findParticleSystem(const std::string& name) {
	if (const auto cached = this->particles_.find(name); cached != this->particles_.end())
		return cached->second;

	if (!this->hasLoadedParticleIndex_)
		this->loadParticleIndex();

	std::shared_ptr<ParticleSystem> system;
	const auto path = this->particlePaths_.find(name);

	base::JSONValue document;
	if (path != this->particlePaths_.end() && this->fileSystem_.readJsonFile(path->second, document)) {
		const base::JSONValue& emitters = member(member(document, "system"), "emitters");
		if (emitters.isType(base::JSONType::Array)) {
			system = std::make_shared<ParticleSystem>();

			for (const base::JSONValue& source : emitters.as<base::JSONArray>()) {
				ParticleEmitter emitter;
				emitter.name = member(source, "name").isType(base::JSONType::String) ? member(source, "name").as<std::string>() : std::string();

				if (const base::JSONValue& diffuse = member(source, "diffuse"); diffuse.isType(base::JSONType::String)) {
					const std::string& texture = diffuse.as<std::string>();
					emitter.texture = texture.starts_with("$") ? texture : std::string(PARTICLE_ROOT) + texture;
				}

				// "addative" adds the picture to what is behind it, "blend_add" does both: it is blended where the picture is opaque and added where it is clear. The editor adds for both.
				const base::JSONValue& blend = member(source, "scene_blend");
				const bool isAdditive = !blend.isType(base::JSONType::String) || blend.as<std::string>() != "alpha_blend";
				if (isAdditive && !emitter.texture.empty())
					this->markAdditive_(emitter.texture);

				if (const base::JSONValue& mode = member(source, "emission_mode"); mode.isType(base::JSONType::String)) {
					if (mode.as<std::string>() == "loop")
						emitter.mode = ParticleEmitter::Mode::Loop;
					else if (mode.as<std::string>() == "single")
						emitter.mode = ParticleEmitter::Mode::Single;
				}

				emitter.delay = readFloat(member(source, "delay"), 0.0f);
				emitter.duration = readFloat(member(source, "duration"), 0.0f);
				emitter.emissionRate = readFloat(member(source, "emission_rate"), 1.0f);
				emitter.maxParticles = std::clamp(static_cast<int>(readFloat(member(source, "max_particles"), 1.0f)), 1, MAX_PARTICLES);

				readVector(member(source, "position"), emitter.position);
				emitter.coneAngle = readFloat(member(source, "cone_angle"), 0.0f);

				if (const base::JSONValue& shape = member(source, "type"); shape.isType(base::JSONType::String)) {
					const std::string& name = shape.as<std::string>();
					if (name == "sphere")
						emitter.shape = ParticleEmitter::Shape::Sphere;
					else if (name == "hemisphere")
						emitter.shape = ParticleEmitter::Shape::Hemisphere;
					else if (name == "box")
						emitter.shape = ParticleEmitter::Shape::Box;
					else if (name == "cone")
						emitter.shape = ParticleEmitter::Shape::Cone;
					else if (name == "circle")
						emitter.shape = ParticleEmitter::Shape::Circle;
				}

				// Every shape names its size in its own way.
				switch (emitter.shape) {
				case ParticleEmitter::Shape::Box:
					readVector(member(source, "box"), emitter.shapeSize);
					break;
				case ParticleEmitter::Shape::Cone: {
					const float radius = readFloat(member(source, "cone_radius"), 0.0f);
					emitter.shapeSize = { radius, radius, 0.0f };
					break;
				}
				case ParticleEmitter::Shape::Circle: {
					const float radius = readFloat(member(source, "radius"), 0.0f);
					emitter.shapeSize = { radius, radius, 0.0f };
					break;
				}
				default: {
					const float radius = readFloat(member(source, "sphere_radius"), 0.0f);
					emitter.shapeSize = { radius, radius, radius };
					break;
				}
				}

				const base::JSONValue& directionType = member(source, "direction_type");
				emitter.isDirectionFromShape = directionType.isType(base::JSONType::String) && directionType.as<std::string>() == "shape";
				readVector(member(source, "direction"), emitter.direction);
				emitter.spread = readFloat(member(source, "angle"), 0.0f);

				emitter.timeToLive = readRange(member(source, "time_to_live"), emitter.timeToLive);
				emitter.velocity = readRange(member(source, "velocity"), emitter.velocity);
				emitter.width = readRange(member(source, "width"), emitter.width);
				emitter.height = readRange(member(source, "height"), emitter.height);

				emitter.rotation = readPair(member(source, "rotation"));
				emitter.rotationSpeed = readPair(member(source, "rotation_speed"));

				const base::JSONValue& billboard = member(source, "billboard_type");
				emitter.isAxial = billboard.isType(base::JSONType::String) && billboard.as<std::string>() == "axial_self";

				readVector(member(source, "force_vector"), emitter.force);
				emitter.friction = readFloat(member(source, "friction"), 0.0f);

				if (const base::JSONValue& color = member(source, "color"); color.isType(base::JSONType::Array)) {
					const base::JSONArray& values = color.as<base::JSONArray>();
					for (size_t channel = 0; channel < std::min<size_t>(4, values.size()); ++channel)
						emitter.color[channel] = readFloat(values[channel], 1.0f);
				}

				// The picture hangs from its point at the top and stands on it at the bottom, so its middle moves by half its size the other way.
				if (const base::JSONValue& origin = member(source, "billboard_origin"); origin.isType(base::JSONType::String)) {
					const std::string& name = origin.as<std::string>();
					emitter.origin[0] = (name == "left_center" || name.ends_with("_left")) ? 0.5f : (name == "right_center" || name.ends_with("_right")) ? -0.5f : 0.0f;
					emitter.origin[1] = name.starts_with("top_") ? -0.5f : name.starts_with("bottom_") ? 0.5f : 0.0f;
				}

				// The game writes the tiles of the sheet as the rows and then the columns.
				if (const base::JSONValue& tiles = member(source, "tiles"); tiles.isType(base::JSONType::Array) && tiles.as<base::JSONArray>().size() == 2) {
					emitter.tileRows = std::max(static_cast<int>(readFloat(tiles.as<base::JSONArray>()[0], 1.0f)), 1);
					emitter.tileColumns = std::max(static_cast<int>(readFloat(tiles.as<base::JSONArray>()[1], 1.0f)), 1);
				}

				if (const base::JSONValue& effects = member(source, "effects"); effects.isType(base::JSONType::Array)) {
					for (const base::JSONValue& effect : effects.as<base::JSONArray>()) {
						const base::JSONValue& type = member(effect, "name");
						if (!type.isType(base::JSONType::String))
							continue;

						// Effects that are switched off are not played.
						if (const base::JSONValue& enabled = member(effect, "enabled"); enabled.isType(base::JSONType::Boolean) && !enabled.as<bool>())
							continue;

						const std::string& effectName = type.as<std::string>();
						if (effectName == "Color") {
							emitter.colorCurve = readCurve(member(effect, "control_point"));
						} else if (effectName == "Scale") {
							const base::JSONValue& axis = member(effect, "axis");
							const std::string axisName = axis.isType(base::JSONType::String) ? axis.as<std::string>() : std::string();
							Curve curve = readCurve(member(effect, "control_point"));

							if (axisName == "x-scale")
								emitter.scaleXCurve = std::move(curve);
							else if (axisName == "y-scale")
								emitter.scaleYCurve = std::move(curve);
							else if (axisName.empty())
								emitter.scaleCurve = std::move(curve);
						} else if (effectName == "Cutoff") {
							emitter.cutoffCurve = readCurve(member(effect, "control_point"));
							emitter.cutoffLength = readFloat(member(effect, "length"), 0.0f);
							emitter.cutoffFade = std::max(readFloat(member(effect, "fade"), 0.0f), 0.0001f);
						} else if (effectName == "TextureAnimator") {
							emitter.isAnimated = true;
							emitter.firstFrame = static_cast<int>(readFloat(member(effect, "start_texture_coords_range"), 0.0f));
							emitter.lastFrame = static_cast<int>(readFloat(member(effect, "end_texture_coords_range"), 0.0f));
							emitter.framesPerSecond = readFloat(member(effect, "fps"), 30.0f);

							const base::JSONValue& repeat = member(effect, "repeat");
							emitter.isRepeating = repeat.isType(base::JSONType::Boolean) && repeat.as<bool>();
						}
					}
				}

				system->emitters.push_back(std::move(emitter));
			}
		}
	}

	if (!system)
		LOG_WARNING(CATEGORY_GUI, "The particle system '{}' could not be loaded.", name);

	this->particles_.emplace(name, system);
	return system;
}

#include "WrapEffect.hpp"

#include <Base/Math/Vector3.hpp>

#include <Effects/EffectInstance.hpp>
#include <Effects/EffectSystem.hpp>
#include <GameGui/GameGui.hpp>
#include <Platform/Audio/AudioEngine.hpp>
#include <Scripting/LuaUtil.hpp>

#include <GameGui/JsonGui/Behaviors/EffectBoxBehavior.hpp>
#include <GameGui/JsonGui/JsonGuiInstance.hpp>
#include <Scripting/LuaUserdata.hpp>

#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

// The soundtrack of an effect made by `sm.effect.createEffect2D`: only the audio of the effect plays in the editor.
struct AudioEffectHandle {
	std::string name;
	std::vector<effects::PlayedSound> sounds;
	std::unordered_map<std::string, float> parameters; // What scripts set; every start plays with them
};

struct EffectHandle {
	std::shared_ptr<gamegui::JsonGuiInstance> gui;
	std::string widget;
	std::string name;
};

[[nodiscard]] static effects::EffectInstance* checkEffect(lua_State* L) {
	const EffectHandle& handle = scripting::LuaUserdata::check<EffectHandle>(L, 1);

	const MyGUI::Widget* widget = handle.gui->findWidget(handle.widget);
	const gamegui::EffectBoxBehavior* box = widget ? dynamic_cast<gamegui::EffectBoxBehavior*>(handle.gui->findBehavior(widget)) : nullptr;
	effects::EffectInstance* effect = box ? box->find(handle.name) : nullptr;
	if (!effect)
		luaL_error(L, "Effect does not exist");

	return effect;
}

int scripting::WrapEffect::effect_start(lua_State* L) {
	(void)checkEffect(L)->start();
	return 0;
}

int scripting::WrapEffect::effect_stop(lua_State* L) {
	checkEffect(L)->stop(false);
	return 0;
}

int scripting::WrapEffect::effect_stopImmediate(lua_State* L) {
	checkEffect(L)->stop(true);
	return 0;
}

int scripting::WrapEffect::effect_destroy(lua_State* L) {
	checkEffect(L)->stop(true);
	return 0;
}

int scripting::WrapEffect::effect_isPlaying(lua_State* L) {
	lua_pushboolean(L, checkEffect(L)->isPlaying());
	return 1;
}

int scripting::WrapEffect::effect_isDone(lua_State* L) {
	lua_pushboolean(L, !checkEffect(L)->isPlaying());
	return 1;
}

int scripting::WrapEffect::effect_exists(lua_State* L) {
	const EffectHandle& handle = LuaUserdata::check<EffectHandle>(L, 1);
	const MyGUI::Widget* widget = handle.gui->findWidget(handle.widget);
	const gamegui::EffectBoxBehavior* box = widget ? dynamic_cast<gamegui::EffectBoxBehavior*>(handle.gui->findBehavior(widget)) : nullptr;

	lua_pushboolean(L, box && box->find(handle.name));
	return 1;
}

// Parameters change the look of the game's particles, which are not reproduced.
int scripting::WrapEffect::effect_setParameter(lua_State* L) {
	(void)checkEffect(L);
	return 0;
}

// The offset from the center of the box in view units: x goes right, z goes up.
int scripting::WrapEffect::effect_setOffsetPosition(lua_State* L) {
	effects::EffectInstance* effect = checkEffect(L);
	const base::Vector3& offset = LuaUserdata::check<base::Vector3>(L, 2);

	const EffectHandle& handle = LuaUserdata::check<EffectHandle>(L, 1);
	const MyGUI::Widget* widget = handle.gui->findWidget(handle.widget);
	const MyGUI::IntSize box = widget->getSize();
	const float unit = static_cast<float>(std::max(std::min(box.width, box.height), 1));

	effect->setOffset(static_cast<float>(handle.gui->toPixels(offset.x)) / unit, 0.0f, static_cast<float>(handle.gui->toPixels(offset.z)) / unit);
	return 0;
}

void scripting::WrapEffect::push(lua_State* L, std::shared_ptr<gamegui::JsonGuiInstance> gui, std::string widget, std::string effectName) {
	EffectHandle effect;
	effect.gui = std::move(gui);
	effect.widget = std::move(widget);
	effect.name = std::move(effectName);
	LuaUserdata::create<EffectHandle>(L, std::move(effect));
}

static void stopSounds(lua_State* L, bool immediate) {
	AudioEffectHandle& handle = scripting::LuaUserdata::check<AudioEffectHandle>(L, 1);
	platform::AudioEngine& audio = scripting::getEnvironment(L).gameGui.getAudio();
	for (const effects::PlayedSound& sound : handle.sounds)
		audio.stop(sound.handle, immediate);

	handle.sounds.clear();
}

static int audioEffect_start(lua_State* L) {
	stopSounds(L, true);

	AudioEffectHandle& handle = scripting::LuaUserdata::check<AudioEffectHandle>(L, 1);
	const float startTime = lua_isnoneornil(L, 2) ? 0.0f : static_cast<float>(luaL_checknumber(L, 2));

	bool exists = false;
	handle.sounds = scripting::getEnvironment(L).gameGui.getEffects().playSoundHandles(handle.name, true, startTime, exists, handle.parameters);
	return 0;
}

static int audioEffect_stop(lua_State* L) {
	stopSounds(L, false);
	return 0;
}

static int audioEffect_stopImmediate(lua_State* L) {
	stopSounds(L, true);
	return 0;
}

static int audioEffect_isPlaying(lua_State* L) {
	const AudioEffectHandle& handle = scripting::LuaUserdata::check<AudioEffectHandle>(L, 1);
	const platform::AudioEngine& audio = scripting::getEnvironment(L).gameGui.getAudio();
	lua_pushboolean(L, std::ranges::any_of(handle.sounds, [&](const effects::PlayedSound& sound) -> bool { return audio.isPlaying(sound.handle); }));
	return 1;
}

static int audioEffect_isDone(lua_State* L) {
	audioEffect_isPlaying(L);
	lua_pushboolean(L, !lua_toboolean(L, -1));
	return 1;
}

static int audioEffect_exists(lua_State* L) {
	lua_pushboolean(L, 1);
	return 1;
}

// A parameter of the effect: it reaches the sounds whose part lists it (as in the game), and every later start plays with it.
static int audioEffect_setParameter(lua_State* L) {
	AudioEffectHandle& handle = scripting::LuaUserdata::check<AudioEffectHandle>(L, 1);
	const std::string name = luaL_checkstring(L, 2);
	const float value = static_cast<float>(luaL_checknumber(L, 3));

	handle.parameters[name] = value;

	platform::AudioEngine& audio = scripting::getEnvironment(L).gameGui.getAudio();
	for (const effects::PlayedSound& sound : handle.sounds) {
		if (std::ranges::find(sound.parameterNames, name) != sound.parameterNames.end())
			audio.setParameter(sound.handle, name, value);
	}

	return 0;
}

// In the game a mod's effect is named after its mod: "<mod id><effect name>", and a plain name is looked up in the mod the script runs in.
// The editor has one list of effects, so the mod id is cut off when there is one.
static std::string withoutModId(const std::string& name) {
	constexpr size_t ID_LENGTH = 36;
	if (name.size() <= ID_LENGTH)
		return name;

	for (size_t i = 0; i < ID_LENGTH; ++i) {
		const char c = name[i];
		const bool dash = i == 8 || i == 13 || i == 18 || i == 23;
		if (dash ? c != '-' : !std::isxdigit(static_cast<unsigned char>(c)))
			return name;
	}

	return name.substr(ID_LENGTH);
}

// `sm.effect.createEffect2D(name)`: the effect, not started. Only its sound plays in the editor.
static int effect_createEffect2D(lua_State* L) {
	const std::string name = withoutModId(luaL_checkstring(L, 1));

	if (!scripting::getEnvironment(L).gameGui.getEffects().findEffect(name))
		return luaL_error(L, "Effect '%s' does not exist", name.c_str());

	scripting::getEnvironment(L).gameGui.getEffects().preloadSound(name);
	scripting::LuaUserdata::create<AudioEffectHandle>(L, AudioEffectHandle{ name, {} });
	return 1;
}

void scripting::WrapEffect::wrapNamespace(lua_State* L) {
	lua_newtable(L);
	lua_pushcfunction(L, effect_createEffect2D);
	lua_setfield(L, -2, "createEffect2D");
	lua_setfield(L, -2, "effect");
}

void scripting::WrapEffect::wrap(UserdataRegistry& registry) {
	UserdataDefinition* audioDefinition = registry.createDefinition("AudioEffect", 1023);
	audioDefinition->bind<AudioEffectHandle>();
	audioDefinition->addMethod("start", audioEffect_start);
	audioDefinition->addMethod("stop", audioEffect_stop);
	audioDefinition->addMethod("stopBreakSustain", audioEffect_stop);
	audioDefinition->addMethod("stopImmediate", audioEffect_stopImmediate);
	audioDefinition->addMethod("destroy", audioEffect_stopImmediate);
	audioDefinition->addMethod("isPlaying", audioEffect_isPlaying);
	audioDefinition->addMethod("isDone", audioEffect_isDone);
	audioDefinition->addMethod("exists", audioEffect_exists);
	audioDefinition->addMethod("setParameter", audioEffect_setParameter);

	UserdataDefinition* definition = registry.createDefinition("Effect", 1022);
	definition->bind<EffectHandle>();

	definition->addMethod("start", effect_start);
	definition->addMethod("stop", effect_stop);
	definition->addMethod("stopImmediate", effect_stopImmediate);
	definition->addMethod("destroy", effect_destroy);
	definition->addMethod("isPlaying", effect_isPlaying);
	definition->addMethod("isDone", effect_isDone);
	definition->addMethod("exists", effect_exists);
	definition->addMethod("setParameter", effect_setParameter);
	definition->addMethod("setOffsetPosition", effect_setOffsetPosition);
}

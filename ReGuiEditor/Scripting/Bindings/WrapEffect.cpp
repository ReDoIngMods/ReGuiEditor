#include "WrapEffect.hpp"

#include <Base/Math/Vector3.hpp>

#include <Effects/EffectInstance.hpp>

#include <GameGui/JsonGui/Behaviors/EffectBoxBehavior.hpp>
#include <GameGui/JsonGui/JsonGuiInstance.hpp>
#include <Scripting/LuaUserdata.hpp>

#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <algorithm>
#include <utility>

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

void scripting::WrapEffect::wrap(UserdataRegistry& registry) {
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

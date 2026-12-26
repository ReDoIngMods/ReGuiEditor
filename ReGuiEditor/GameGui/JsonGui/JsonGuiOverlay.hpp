#pragma once
#include <MyGui/MyGUI_Widget.h>

#include <string_view>

namespace gamegui::JsonGui {
	// The dashed overlay texture and its shader. The overlay itself is made by sm.regui, which adds a child to each widget with a blank skin.
	void registerOverlayShader();
}

#include "DocumentApi.hpp"

#include "ApiHelpers.hpp"

#include <Editor/Commands/CommandRegistry.hpp>
#include <Editor/Content/ContentBrowser.hpp>
#include <Editor/Document/Document.hpp>
#include <Editor/Document/LayoutCodec.hpp>
#include <Editor/Files/LayoutFiles.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <Scripting/Api/ApiRegistry.hpp>
#include <Scripting/LuaClassInstance.hpp>

#include <LuaJIT/lua.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using base::JSONArray;
using base::JSONObject;
using base::JSONValue;
using editor::ApiHelpers;
using scripting::ApiOperation;
using scripting::ApiResult;

constexpr size_t MAX_TEXT_FILE_BYTES = 1024 * 1024;

[[nodiscard]] static JSONValue makeUDim(double scale, double offset) {
	JSONObject object;
	object["scale"] = JSONValue(scale);
	object["offset"] = JSONValue(offset);
	return JSONValue(std::move(object));
}

// A property value in the shape of the Lua tables: UDim { scale, offset }, Vector2 { x, y }, Vector3 { x, y, z }, Color { r, g, b, a } and UDim2 { x = UDim, y = UDim }.
[[nodiscard]] static JSONValue propertyToJson(const std::string& type, const editor::PropertyValue& value) {
	if (!value.hasValue)
		return JSONValue(nullptr);

	const auto number = [&value](size_t index) -> double { return index < value.numbers.size() ? value.numbers[index] : 0.0; };

	if (type == "String" || type == "Enum")
		return JSONValue(value.text);
	if (type == "Boolean")
		return JSONValue(value.boolean);
	if (type == "Float" || type == "Integer")
		return JSONValue(number(0));
	if (type == "UDim")
		return makeUDim(number(0), number(1));

	JSONObject object;
	if (type == "Vector2") {
		object["x"] = JSONValue(number(0));
		object["y"] = JSONValue(number(1));
	} else if (type == "Vector3") {
		object["x"] = JSONValue(number(0));
		object["y"] = JSONValue(number(1));
		object["z"] = JSONValue(number(2));
	} else if (type == "Color") {
		object["r"] = JSONValue(number(0));
		object["g"] = JSONValue(number(1));
		object["b"] = JSONValue(number(2));
		object["a"] = JSONValue(number(3));
	} else if (type == "UDim2") {
		object["x"] = makeUDim(number(0), number(1));
		object["y"] = makeUDim(number(2), number(3));
	} else {
		return JSONValue(nullptr);
	}

	return JSONValue(std::move(object));
}

[[nodiscard]] static bool readComponents(const JSONValue& value, const std::vector<const char*>& fields, std::vector<double>& numbers) {
	if (!value.isType(base::JSONType::Object))
		return false;

	for (const char* field : fields) {
		double number = 0.0;
		if (!value[field].get(number))
			return false;

		numbers.push_back(number);
	}

	return true;
}

[[nodiscard]] static bool propertyFromJson(const editor::PropertyDescriptor& descriptor, const JSONValue& json, editor::PropertyValue& value, std::string& error) {
	value = editor::PropertyValue();
	value.hasValue = true;

	const std::string& type = descriptor.type;
	bool isValid = false;
	std::string expected;
	if (type == "String" || type == "Enum") {
		const std::string* text = json.get<std::string>();
		isValid = text != nullptr;
		if (text)
			value.text = *text;

		expected = "a string";

		if (isValid && type == "Enum" && std::ranges::find(descriptor.options, value.text) == descriptor.options.end()) {
			std::string list;
			for (const std::string& option : descriptor.options)
				list += (list.empty() ? "" : ", ") + option;

			error = std::format("{} must be one of: {}.", descriptor.name, list);
			return false;
		}
	} else if (type == "Boolean") {
		const bool* flag = json.get<bool>();
		isValid = flag != nullptr;
		value.boolean = flag && *flag;
		expected = "true or false";
	} else if (type == "Float" || type == "Integer") {
		double number = 0.0;
		isValid = json.get(number);
		value.numbers.push_back(number);
		expected = "a number";
	} else if (type == "UDim") {
		isValid = readComponents(json, { "scale", "offset" }, value.numbers);
		expected = "{ scale = number, offset = number }";
	} else if (type == "Vector2") {
		isValid = readComponents(json, { "x", "y" }, value.numbers);
		expected = "{ x = number, y = number }";
	} else if (type == "Vector3") {
		isValid = readComponents(json, { "x", "y", "z" }, value.numbers);
		expected = "{ x = number, y = number, z = number }";
	} else if (type == "Color") {
		isValid = readComponents(json, { "r", "g", "b", "a" }, value.numbers);
		expected = "{ r = number, g = number, b = number, a = number }";
	} else if (type == "UDim2") {
		isValid = readComponents(json["x"], { "scale", "offset" }, value.numbers) && readComponents(json["y"], { "scale", "offset" }, value.numbers);
		expected = "{ x = { scale = number, offset = number }, y = { scale = number, offset = number } }";
	} else {
		error = std::format("Properties of the type '{}' cannot be set.", type);
		return false;
	}

	if (!isValid)
		error = std::format("A {} value must be {}.", type, expected);

	return isValid;
}

[[nodiscard]] static JSONValue describeNode(const editor::LayoutTreeNode& node, const std::string& parentPath, int depth) {
	const std::string path = parentPath.empty() ? node.name : parentPath + "/" + node.name;

	JSONObject object;
	object["id"] = JSONValue(node.uniqueId.toString());
	object["type"] = JSONValue(node.type);
	object["name"] = JSONValue(node.name);
	object["path"] = JSONValue(path);

	if (depth == 0) {
		object["childCount"] = JSONValue(static_cast<int>(node.children.size()));
	} else {
		JSONArray children;
		for (const editor::LayoutTreeNode& child : node.children)
			children.push_back(describeNode(child, path, depth - 1));

		object["children"] = JSONValue(std::move(children));
	}

	return JSONValue(std::move(object));
}

static void collectNodes(const editor::LayoutTreeNode& node, const std::string& parentPath, const std::string& name, const std::string& type, JSONArray& output) {
	const std::string path = parentPath.empty() ? node.name : parentPath + "/" + node.name;

	if ((name.empty() || node.name == name) && (type.empty() || node.type == type)) {
		JSONObject object;
		object["id"] = JSONValue(node.uniqueId.toString());
		object["type"] = JSONValue(node.type);
		object["name"] = JSONValue(node.name);
		object["path"] = JSONValue(path);
		output.push_back(JSONValue(std::move(object)));
	}

	for (const editor::LayoutTreeNode& child : node.children)
		collectNodes(child, path, name, type, output);
}

[[nodiscard]] static const editor::LayoutTreeNode* requireNode(editor::Document& document, const JSONValue& value, std::string& error) {
	const std::optional<base::Uuid> id = ApiHelpers::readId(value);
	if (!id) {
		error = "The widget id must be the text of a unique id, as the widget operations return them.";
		return nullptr;
	}

	if (!document.getLayoutTree()) {
		error = "No layout is loaded.";
		return nullptr;
	}

	const editor::LayoutTreeNode* node = editor::Document::findLayoutNode(*document.getLayoutTree(), *id);
	if (!node)
		error = std::format("No widget has the id {}.", id->toString());

	return node;
}

[[nodiscard]] static bool readIds(editor::Document& document, const JSONValue& value, std::vector<base::Uuid>& ids, std::string& error) {
	const JSONArray* array = value.get<JSONArray>();
	if (!array) {
		error = "The ids must be an array of widget ids.";
		return false;
	}

	for (const JSONValue& entry : *array) {
		const editor::LayoutTreeNode* node = requireNode(document, entry, error);
		if (!node)
			return false;

		ids.push_back(node->uniqueId);
	}

	return true;
}

[[nodiscard]] static const editor::PropertyDescriptor* findDescriptor(const editor::PropertySchema& schema, const std::string& name) {
	for (const editor::PropertyGroupSchema& group : schema.groups) {
		for (const editor::PropertyDescriptor& descriptor : group.properties) {
			if (descriptor.name == name)
				return &descriptor;
		}
	}

	return nullptr;
}

[[nodiscard]] static std::string listPropertyNames(const editor::PropertySchema& schema) {
	std::string names;
	for (const editor::PropertyGroupSchema& group : schema.groups) {
		for (const editor::PropertyDescriptor& descriptor : group.properties)
			names += (names.empty() ? "" : ", ") + descriptor.name;
	}

	return names;
}

// Sets properties of one widget as one undo step. Stops at the first one that does not work.
[[nodiscard]] static bool setProperties(editor::Document& document, const editor::LayoutTreeNode& node, const JSONObject& properties, std::string& error) {
	scripting::LuaClassInstance* loader = document.getLoader();
	const std::shared_ptr<const editor::PropertySchema> schema = document.getWidgetInfo(node.type);
	if (!loader || !schema) {
		error = "No Lua Loader class is loaded.";
		return false;
	}

	const bool isGrouped = properties.size() > 1 && loader->callVoid("beginChangeGroup");

	bool success = true;
	for (const auto& [name, json] : properties) {
		const editor::PropertyDescriptor* descriptor = findDescriptor(*schema, name);
		if (!descriptor) {
			error = std::format("A {} has no property '{}'. Its properties: {}.", node.type, name, listPropertyNames(*schema));
			success = false;
			break;
		}

		editor::PropertyValue value;
		if (!propertyFromJson(*descriptor, json, value, error)) {
			error = std::format("'{}': {}", name, error);
			success = false;
			break;
		}

		const bool applied = loader->callBoolean("setWidgetProperty", node.uniqueId, descriptor->name, [&](lua_State* L) -> void {
			editor::LayoutCodec::pushPropertyValue(L, *descriptor, value);
		});

		if (!applied) {
			error = std::format("The editor did not accept {} for '{}'.", json.dump(), name);
			success = false;
			break;
		}
	}

	if (isGrouped)
		(void)loader->callVoid("endChangeGroup");

	document.refreshNow();
	return success;
}

[[nodiscard]] static ApiResult describeWidget(editor::Document& document, const editor::LayoutTreeNode& node) {
	scripting::LuaClassInstance* loader = document.getLoader();
	const std::shared_ptr<const editor::PropertySchema> schema = document.getWidgetInfo(node.type);
	if (!loader || !schema)
		return ApiResult::fail("No Lua Loader class is loaded.");

	std::vector<editor::PropertyValue> values;
	(void)loader->call("getWidgetProperties", [&](lua_State* L, int index) -> void {
		if (lua_istable(L, index))
			editor::LayoutCodec::readPropertyValues(L, index, *schema, values);
	}, node.uniqueId);

	JSONObject properties;
	size_t valueIndex = 0;
	for (const editor::PropertyGroupSchema& group : schema->groups) {
		for (const editor::PropertyDescriptor& descriptor : group.properties) {
			if (valueIndex < values.size())
				properties[descriptor.name] = propertyToJson(descriptor.type, values[valueIndex]);

			++valueIndex;
		}
	}

	bool supportsCustom = false;
	std::vector<editor::CustomProperty> custom;
	(void)loader->call("getCustomProperties", [&](lua_State* L, int index) -> void {
		supportsCustom = lua_istable(L, index);
		editor::LayoutCodec::readCustomProperties(L, index, custom);
	}, node.uniqueId);

	JSONObject customProperties;
	for (const editor::CustomProperty& property : custom) {
		JSONObject entry;
		entry["type"] = JSONValue(property.type);
		if (property.type == "Float")
			entry["value"] = JSONValue(property.value.numbers.empty() ? 0.0 : property.value.numbers.front());
		else if (property.type == "Boolean")
			entry["value"] = JSONValue(property.value.boolean);
		else if (property.type == "Object") {
			JSONValue parsed;
			entry["value"] = base::JSONValue::parse(property.value.text, parsed) ? std::move(parsed) : JSONValue(property.value.text);
		} else
			entry["value"] = JSONValue(property.value.text);

		customProperties[property.name] = JSONValue(std::move(entry));
	}

	JSONObject result;
	result["id"] = JSONValue(node.uniqueId.toString());
	result["type"] = JSONValue(node.type);
	result["name"] = JSONValue(node.name);
	result["properties"] = JSONValue(std::move(properties));
	result["supportsCustomProperties"] = JSONValue(supportsCustom);
	result["customProperties"] = JSONValue(std::move(customProperties));

	(void)loader->call("getWidgetBounds", [&](lua_State* L, int index) -> void {
		if (!lua_istable(L, index))
			return;

		const editor::WidgetBounds bounds = editor::LayoutCodec::readBounds(L, index);
		JSONObject box;
		box["x"] = JSONValue(static_cast<double>(bounds.x));
		box["y"] = JSONValue(static_cast<double>(bounds.y));
		box["width"] = JSONValue(static_cast<double>(bounds.width));
		box["height"] = JSONValue(static_cast<double>(bounds.height));
		result["bounds"] = JSONValue(std::move(box));
	}, node.uniqueId);

	return ApiResult::ok(JSONValue(std::move(result)));
}

[[nodiscard]] static JSONValue describeState(editor::Document& document) {
	JSONObject state;
	state["hasLayout"] = JSONValue(document.hasLayout());
	state["path"] = JSONValue(document.getLayoutPath().generic_string());
	state["isDirty"] = JSONValue(document.isDirty());
	state["canUndo"] = JSONValue(document.canUndo());
	state["canRedo"] = JSONValue(document.canRedo());
	state["canPaste"] = JSONValue(document.canPaste());

	const std::optional<editor::LayoutFormat> format = editor::LayoutFiles::getFormat(document.getLayoutPath());
	state["format"] = JSONValue(format ? std::string(editor::LayoutFiles::getName(*format)) : std::string());
	return JSONValue(std::move(state));
}

[[nodiscard]] static JSONValue describeSelection(editor::Document& document) {
	JSONObject selection;
	selection["ids"] = ApiHelpers::toJsonIds(document.getSelection().getIds());
	selection["count"] = JSONValue(static_cast<int>(document.getSelection().getCount()));
	return JSONValue(std::move(selection));
}

// The commands that wait on a modal dialog, which would keep the answer from coming. The settings and the shortcut list are windows of their own.
[[nodiscard]] static const char* getCommandBlockReason(const std::string& id) {
	constexpr std::array BLOCKING = { "file.open", "file.save", "file.saveAs", "file.exportJsonGui", "file.exportGuiInterface", "file.convertVideo", "file.runScript", "file.exit" };
	if (std::ranges::find(BLOCKING, id) != BLOCKING.end())
		return "opens a dialog, so use the document operations instead";

	return nullptr;
}

void editor::registerDocumentApi(scripting::ApiRegistry& api, const DocumentApiDeps& deps) {
	Document& document = deps.document;
	CommandRegistry& commands = deps.commands;
	ContentBrowser& browser = deps.browser;
	platform::FileSystem& fileSystem = deps.fileSystem;

	const std::string stateType = "{ hasLayout: boolean, path: string, isDirty: boolean, canUndo: boolean, canRedo: boolean, canPaste: boolean, format: string }";

	// document

	ApiHelpers::add(api, "document.state", "Which layout is open, and whether it has unsaved changes.", {}, stateType, "", true, false,
		[&document](const JSONValue&) -> ApiResult { return ApiResult::ok(describeState(document)); });

	ApiHelpers::add(api, "document.open", "Opens a layout: a .regui, a JsonGui .gui or a GuiInterface .layout. Paths may start with $GAME_DATA, $SURVIVAL_DATA, $CHALLENGE_DATA or $CONTENT_<mod id>.",
		{ ApiHelpers::param("path", "string", "The file to open."), ApiHelpers::param("discard", "boolean", "Throw away unsaved changes of the layout that is open. Without it an unsaved layout makes this fail.", false) },
		stateType, "The state after opening.", false, true,
		[&document](const JSONValue& arguments) -> ApiResult {
			if (document.isDirty() && !ApiHelpers::getBool(arguments, "discard", false))
				return ApiResult::fail("The open layout has unsaved changes. Save it first, or pass discard = true to throw them away.");

			std::string error;
			editor::LayoutFiles files(document);
			if (!files.open(ApiHelpers::getString(arguments, "path"), error))
				return ApiResult::fail(error.empty() ? "The layout could not be opened. The Output has the reason." : error);

			return ApiResult::ok(describeState(document));
		});

	ApiHelpers::add(api, "document.save", "Saves the layout. A layout from the game's files, or one that has no known file ending, needs a path.",
		{ ApiHelpers::param("path", "string", "Where to save it (.regui, .gui or .layout choose the format); the open file when left out.", false) },
		stateType, "The state after saving.", false, true,
		[&document](const JSONValue& arguments) -> ApiResult {
			if (!document.hasLayout())
				return ApiResult::fail("No layout is loaded.");

			std::filesystem::path target = ApiHelpers::getString(arguments, "path");
			if (target.empty())
				target = document.getLayoutPath();

			if (!editor::LayoutFiles::canWrite(target))
				return ApiResult::fail("The game's own files are read-only. Pass a path inside a mod.");

			if (!editor::LayoutFiles::getFormat(target))
				return ApiResult::fail("The file needs the ending .regui, .gui or .layout.");

			std::string error;
			editor::LayoutFiles files(document);
			if (!files.save(target, error))
				return ApiResult::fail(error.empty() ? "The layout could not be saved." : error);

			return ApiResult::ok(describeState(document));
		});

	ApiHelpers::add(api, "document.export", "Writes the layout in another format without changing which file the layout belongs to.",
		{ ApiHelpers::param("path", "string", "Where to write it."), ApiHelpers::param("format", "string", "The format.", true, { "jsongui", "guiinterface" }) },
		"", "", false, true,
		[&document](const JSONValue& arguments) -> ApiResult {
			if (!document.hasLayout())
				return ApiResult::fail("No layout is loaded.");

			const std::filesystem::path target = ApiHelpers::getString(arguments, "path");
			if (!editor::LayoutFiles::canWrite(target))
				return ApiResult::fail("The game's own files are read-only. Pass a path inside a mod.");

			const editor::LayoutFormat format = ApiHelpers::getString(arguments, "format") == "jsongui" ? editor::LayoutFormat::JsonGui : editor::LayoutFormat::GuiInterface;

			std::string error;
			editor::LayoutFiles files(document);
			if (!files.exportLayout(format, target, error))
				return ApiResult::fail(error.empty() ? "The layout could not be exported." : error);

			return ApiResult::ok();
		});

	ApiHelpers::add(api, "document.tree", "The widgets of the layout as a tree: id, type, name and the path of names from the root.",
		{ ApiHelpers::param("depth", "integer", "How many levels below the root to list; all of them when left out.", false) },
		"table", "The root node; every node has id, type, name, path and children (or childCount where the depth stopped).", true, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			if (!document.getLayoutTree())
				return ApiResult::fail("No layout is loaded.");

			return ApiResult::ok(describeNode(*document.getLayoutTree(), {}, static_cast<int>(ApiHelpers::getNumber(arguments, "depth", -1))));
		});

	ApiHelpers::add(api, "document.undo", "Undoes the last change.", {}, "boolean", "Whether there was something to undo.", false, false,
		[&document](const JSONValue&) -> ApiResult { return ApiResult::ok(JSONValue(document.undo())); });

	ApiHelpers::add(api, "document.redo", "Redoes the last undone change.", {}, "boolean", "Whether there was something to redo.", false, false,
		[&document](const JSONValue&) -> ApiResult { return ApiResult::ok(JSONValue(document.redo())); });

	ApiHelpers::add(api, "document.widget_types", "The widget types a widget can be created as. With a parent, only the types that widget accepts as a child (a UI component of a kind it already has is left out; a UI component takes no children).",
		{ ApiHelpers::param("parent", "string", "The id of the widget that gets the new one.", false) }, "{ type: string, displayName: string, category: string, isComponent: boolean }[]", "", true, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			std::optional<base::Uuid> parentId;
			if (!arguments["parent"].isType(base::JSONType::Null)) {
				std::string error;
				const editor::LayoutTreeNode* parent = requireNode(document, arguments["parent"], error);
				if (!parent)
					return ApiResult::fail(error);

				parentId = parent->uniqueId;
			}

			JSONArray types;
			for (const editor::WidgetTypeInfo& info : document.getCreatableWidgetTypes(parentId)) {
				JSONObject entry;
				entry["type"] = JSONValue(info.type);
				entry["displayName"] = JSONValue(info.displayName);
				entry["category"] = JSONValue(info.category);
				entry["isComponent"] = JSONValue(info.isComponent);
				types.push_back(JSONValue(std::move(entry)));
			}

			return ApiResult::ok(JSONValue(std::move(types)));
		});

	// widget

	ApiHelpers::add(api, "widget.describe_type", "The properties a widget type has: their groups, names, types and descriptions. Property values are given as text, numbers or booleans; UDim is { scale, offset }, Vector2 { x, y }, Vector3 { x, y, z }, Color { r, g, b, a } with each part from 0 to 1, and UDim2 { x = UDim, y = UDim }.",
		{ ApiHelpers::param("type", "string", "The widget type, e.g. \"Button\".") },
		"table", "{ groups: { name, displayName, properties: { name, displayName, type, description }[] }[] }", true, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			const std::string type = ApiHelpers::getString(arguments, "type");
			const std::shared_ptr<const editor::PropertySchema> schema = document.getWidgetInfo(type);
			if (!schema)
				return ApiResult::fail(std::format("There is no widget type '{}'.", type));

			JSONArray groups;
			for (const editor::PropertyGroupSchema& group : schema->groups) {
				JSONArray properties;
				for (const editor::PropertyDescriptor& descriptor : group.properties) {
					JSONObject entry;
					entry["name"] = JSONValue(descriptor.name);
					entry["displayName"] = JSONValue(descriptor.displayName);
					entry["type"] = JSONValue(descriptor.type);
					entry["description"] = JSONValue(descriptor.description);
					if (!descriptor.options.empty()) {
						JSONArray options;
						for (const std::string& option : descriptor.options)
							options.push_back(JSONValue(option));

						entry["options"] = JSONValue(std::move(options));
					}

					properties.push_back(JSONValue(std::move(entry)));
				}

				JSONObject entry;
				entry["name"] = JSONValue(group.name);
				entry["displayName"] = JSONValue(group.displayName);
				entry["properties"] = JSONValue(std::move(properties));
				groups.push_back(JSONValue(std::move(entry)));
			}

			JSONObject result;
			result["type"] = JSONValue(type);
			result["groups"] = JSONValue(std::move(groups));
			return ApiResult::ok(JSONValue(std::move(result)));
		});

	ApiHelpers::add(api, "widget.get", "A widget's type, name, every property value, custom properties and its bounds.",
		{ ApiHelpers::param("id", "string", "The widget id.") },
		"table", "{ id, type, name, properties: table<string, any>, supportsCustomProperties, customProperties: table<string, { type: String|Float|Boolean|Object, value }> (an Object's value is its JSON), bounds: { x, y, width, height } }", true, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			std::string error;
			const editor::LayoutTreeNode* node = requireNode(document, arguments["id"], error);
			return node ? describeWidget(document, *node) : ApiResult::fail(error);
		});

	ApiHelpers::add(api, "widget.find", "Finds widgets by name and/or type.",
		{ ApiHelpers::param("name", "string", "The widget's name.", false), ApiHelpers::param("type", "string", "The widget's type.", false) },
		"{ id: string, type: string, name: string, path: string }[]", "", true, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			if (!document.getLayoutTree())
				return ApiResult::fail("No layout is loaded.");

			JSONArray found;
			collectNodes(*document.getLayoutTree(), {}, ApiHelpers::getString(arguments, "name"), ApiHelpers::getString(arguments, "type"), found);
			return ApiResult::ok(JSONValue(std::move(found)));
		});

	ApiHelpers::add(api, "widget.at", "The widget at a point of the canvas, as the viewport picks it.",
		{ ApiHelpers::param("x", "number", "X on the canvas, in layout units."), ApiHelpers::param("y", "number", "Y on the canvas, in layout units.") },
		"string?", "The widget id, or nil when there is none.", true, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			const std::optional<base::Uuid> id = document.getWidgetUnderMouse(static_cast<float>(ApiHelpers::getNumber(arguments, "x", 0.0)), static_cast<float>(ApiHelpers::getNumber(arguments, "y", 0.0)));
			return ApiResult::ok(id ? JSONValue(id->toString()) : JSONValue(nullptr));
		});

	ApiHelpers::add(api, "widget.create", "Creates a widget and selects it. Everything it does is one undo step.",
		{ ApiHelpers::param("type", "string", "The widget type, see document.widget_types."),
		  ApiHelpers::param("parent", "string", "The parent's id; the root when left out.", false),
		  ApiHelpers::param("properties", "object", "Properties to set on the new widget, by name.", false) },
		"string", "The new widget's id.", false, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			if (!document.getLayoutTree())
				return ApiResult::fail("No layout is loaded.");

			std::string error;
			base::Uuid parentId = document.getLayoutTree()->uniqueId;
			if (arguments["parent"].isType(base::JSONType::String)) {
				const editor::LayoutTreeNode* parent = requireNode(document, arguments["parent"], error);
				if (!parent)
					return ApiResult::fail(error);

				parentId = parent->uniqueId;
			}

			scripting::LuaClassInstance* loader = document.getLoader();
			const JSONObject* properties = arguments["properties"].get<JSONObject>();
			const bool isGrouped = loader && properties && loader->callVoid("beginChangeGroup");

			ApiResult result;
			if (!document.createWidget(parentId, ApiHelpers::getString(arguments, "type"))) {
				result = ApiResult::fail("The widget could not be created. Check the type with document.widget_types.");
			} else {
				const std::optional<base::Uuid>& created = document.getSelection().getId();
				if (!created) {
					result = ApiResult::fail("The widget was created, but the editor does not say which one it is.");
				} else {
					if (properties) {
						const editor::LayoutTreeNode* node = editor::Document::findLayoutNode(*document.getLayoutTree(), *created);
						if (node && !setProperties(document, *node, *properties, error))
							result = ApiResult::fail(std::format("The widget {} was created, but: {}", created->toString(), error));
					}

					if (result.isOk())
						result = ApiResult::ok(JSONValue(created->toString()));
				}
			}

			if (isGrouped)
				(void)loader->callVoid("endChangeGroup");

			return result;
		});

	ApiHelpers::add(api, "widget.delete", "Deletes widgets, with everything below them, as one undo step.",
		{ ApiHelpers::param("ids", "array", "The widget ids. A widget must not be listed together with one inside it.") },
		"", "", false, true,
		[&document](const JSONValue& arguments) -> ApiResult {
			std::string error;
			std::vector<base::Uuid> ids;
			if (!readIds(document, arguments["ids"], ids, error))
				return ApiResult::fail(error);

			return document.deleteWidgets(ids) ? ApiResult::ok() : ApiResult::fail("A widget could not be deleted.");
		});

	ApiHelpers::add(api, "widget.move", "Moves a widget under another parent.",
		{ ApiHelpers::param("id", "string", "The widget to move."), ApiHelpers::param("parent", "string", "The new parent's id."), ApiHelpers::param("index", "integer", "The position among the parent's children, from 0; the end when left out.", false) },
		"", "", false, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			std::string error;
			const editor::LayoutTreeNode* node = requireNode(document, arguments["id"], error);
			if (!node)
				return ApiResult::fail(error);

			const base::Uuid id = node->uniqueId;
			const editor::LayoutTreeNode* parent = requireNode(document, arguments["parent"], error);
			if (!parent)
				return ApiResult::fail(error);

			const int index = static_cast<int>(ApiHelpers::getNumber(arguments, "index", static_cast<double>(parent->children.size())));
			return document.moveWidget(id, parent->uniqueId, index) ? ApiResult::ok() : ApiResult::fail("The widget could not be moved there.");
		});

	ApiHelpers::add(api, "widget.set_properties", "Sets properties of a widget, by name, as one undo step. Values: strings, numbers, booleans; UDim { scale, offset }, Vector2 { x, y }, Vector3 { x, y, z }, Color { r, g, b, a } (each part from 0 to 1), UDim2 { x = UDim, y = UDim }. See widget.describe_type.",
		{ ApiHelpers::param("id", "string", "The widget id."), ApiHelpers::param("properties", "object", "The values by property name.") },
		"table", "The widget as widget.get gives it.", false, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			std::string error;
			const editor::LayoutTreeNode* node = requireNode(document, arguments["id"], error);
			if (!node)
				return ApiResult::fail(error);

			const JSONObject* properties = arguments["properties"].get<JSONObject>();
			if (!properties || !setProperties(document, *node, *properties, error))
				return ApiResult::fail(error.empty() ? "The properties must be an object." : error);

			const editor::LayoutTreeNode* refreshed = editor::Document::findLayoutNode(*document.getLayoutTree(), node->uniqueId);
			return refreshed ? describeWidget(document, *refreshed) : ApiResult::ok();
		});

	ApiHelpers::add(api, "widget.set_custom_property", "Adds or changes a value that no property of the widget's type covers (it is saved in a JsonGui file as it is).",
		{ ApiHelpers::param("id", "string", "The widget id."), ApiHelpers::param("name", "string", "The key."), ApiHelpers::param("type", "string", "How the value is stored. An Object is a JSON object or array, like ContainerData.", true, { "String", "Float", "Boolean", "Object" }), ApiHelpers::param("value", "any", "The value.") },
		"", "", false, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			std::string error;
			const editor::LayoutTreeNode* node = requireNode(document, arguments["id"], error);
			if (!node)
				return ApiResult::fail(error);

			const std::string type = ApiHelpers::getString(arguments, "type");
			editor::PropertyValue value;
			if (type == "Object") {
				const JSONValue& json = arguments["value"];
				if (!json.isType(base::JSONType::Object) && !json.isType(base::JSONType::Array))
					return ApiResult::fail("An Object value must be a JSON object or array.");

				value.hasValue = true;
				value.text = json.dump();
			} else {
				editor::PropertyDescriptor descriptor;
				descriptor.type = type == "Float" ? "Float" : type == "Boolean" ? "Boolean" : "String";
				if (!propertyFromJson(descriptor, arguments["value"], value, error))
					return ApiResult::fail(error);
			}

			scripting::LuaClassInstance* loader = document.getLoader();
			const bool applied = loader && loader->callBoolean("setCustomProperty", node->uniqueId, ApiHelpers::getString(arguments, "name"), [&](lua_State* L) -> void {
				editor::LayoutCodec::pushCustomValue(L, type, value);
			});

			document.refreshNow();
			return applied ? ApiResult::ok() : ApiResult::fail("This widget type takes no custom properties.");
		});

	ApiHelpers::add(api, "widget.remove_custom_property", "Removes a custom property.",
		{ ApiHelpers::param("id", "string", "The widget id."), ApiHelpers::param("name", "string", "The key.") }, "", "", false, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			std::string error;
			const editor::LayoutTreeNode* node = requireNode(document, arguments["id"], error);
			if (!node)
				return ApiResult::fail(error);

			scripting::LuaClassInstance* loader = document.getLoader();
			const bool removed = loader && loader->callBoolean("removeCustomProperty", node->uniqueId, ApiHelpers::getString(arguments, "name"));
			document.refreshNow();
			return removed ? ApiResult::ok() : ApiResult::fail("The widget has no such custom property.");
		});

	ApiHelpers::add(api, "widget.copy", "Copies widgets to the editor's clipboard.", { ApiHelpers::param("ids", "array", "The widget ids.") }, "", "", false, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			std::string error;
			std::vector<base::Uuid> ids;
			if (!readIds(document, arguments["ids"], ids, error))
				return ApiResult::fail(error);

			return document.copy(ids) ? ApiResult::ok() : ApiResult::fail("Nothing was copied.");
		});

	ApiHelpers::add(api, "widget.cut", "Copies widgets to the clipboard and deletes them.", { ApiHelpers::param("ids", "array", "The widget ids.") }, "", "", false, true,
		[&document](const JSONValue& arguments) -> ApiResult {
			std::string error;
			std::vector<base::Uuid> ids;
			if (!readIds(document, arguments["ids"], ids, error))
				return ApiResult::fail(error);

			return document.cut(ids) ? ApiResult::ok() : ApiResult::fail("Nothing was cut.");
		});

	ApiHelpers::add(api, "widget.paste", "Pastes the clipboard under a parent and selects the copies.", { ApiHelpers::param("parent", "string", "The parent's id; the root when left out.", false) },
		"string[]", "The ids of the pasted widgets.", false, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			if (!document.getLayoutTree())
				return ApiResult::fail("No layout is loaded.");

			std::string error;
			base::Uuid parentId = document.getLayoutTree()->uniqueId;
			if (arguments["parent"].isType(base::JSONType::String)) {
				const editor::LayoutTreeNode* parent = requireNode(document, arguments["parent"], error);
				if (!parent)
					return ApiResult::fail(error);

				parentId = parent->uniqueId;
			}

			if (!document.paste(parentId))
				return ApiResult::fail("Nothing was pasted. Is something copied?");

			return ApiResult::ok(ApiHelpers::toJsonIds(document.getSelection().getIds()));
		});

	// selection

	ApiHelpers::add(api, "selection.get", "The widgets the user has selected, the one that was picked last first.", {}, "{ ids: string[], count: integer }", "", true, false,
		[&document](const JSONValue&) -> ApiResult { return ApiResult::ok(describeSelection(document)); });

	ApiHelpers::add(api, "selection.set", "Selects widgets. An empty list clears the selection.", { ApiHelpers::param("ids", "array", "The widget ids.") }, "{ ids: string[], count: integer }", "", false, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			std::string error;
			std::vector<base::Uuid> ids;
			if (!readIds(document, arguments["ids"], ids, error))
				return ApiResult::fail(error);

			if (ids.empty())
				document.getSelection().set(std::nullopt);
			else
				document.getSelection().setMany(ids);

			return ApiResult::ok(describeSelection(document));
		});

	ApiHelpers::add(api, "selection.at", "Selects the widget at a point of the canvas, like a click in the viewport.",
		{ ApiHelpers::param("x", "number", "X on the canvas, in layout units."), ApiHelpers::param("y", "number", "Y on the canvas, in layout units.") },
		"{ ids: string[], count: integer }", "", false, false,
		[&document](const JSONValue& arguments) -> ApiResult {
			(void)document.getSelection().selectAt(static_cast<float>(ApiHelpers::getNumber(arguments, "x", 0.0)), static_cast<float>(ApiHelpers::getNumber(arguments, "y", 0.0)));
			return ApiResult::ok(describeSelection(document));
		});

	// commands

	ApiHelpers::add(api, "commands.list", "Every command of the editor's menus and toolbars: id, text, shortcuts, and whether it is enabled and checked.", {},
		"{ id: string, text: string, shortcuts: string[], enabled: boolean, checked: boolean?, runnable: boolean }[]", "A command that opens a dialog is not runnable here.", true, false,
		[&commands](const JSONValue&) -> ApiResult {
			JSONArray list;
			for (const editor::Command& command : commands.getAll()) {
				JSONObject entry;
				entry["id"] = JSONValue(command.id);
				entry["text"] = JSONValue(command.text);

				JSONArray shortcuts;
				for (const std::string& shortcut : commands.getShortcuts(command.id))
					shortcuts.push_back(JSONValue(shortcut));

				entry["shortcuts"] = JSONValue(std::move(shortcuts));
				entry["enabled"] = JSONValue(!command.isEnabled || command.isEnabled());
				if (command.isChecked)
					entry["checked"] = JSONValue(command.isChecked());

				entry["runnable"] = JSONValue(getCommandBlockReason(command.id) == nullptr);
				list.push_back(JSONValue(std::move(entry)));
			}

			return ApiResult::ok(JSONValue(std::move(list)));
		});

	ApiHelpers::add(api, "commands.execute", "Runs a command as if it was picked in a menu. A checkable command toggles. See commands.list.",
		{ ApiHelpers::param("id", "string", "The command id, e.g. \"view.fit\".") }, "boolean", "The checked state afterwards for a checkable command; true otherwise.", false, false,
		[&commands](const JSONValue& arguments) -> ApiResult {
			const std::string id = ApiHelpers::getString(arguments, "id");
			const editor::Command* command = commands.find(id);
			if (!command)
				return ApiResult::fail(std::format("There is no command '{}'.", id));

			if (const char* reason = getCommandBlockReason(id))
				return ApiResult::fail(std::format("'{}' {}.", id, reason));

			if (command->isEnabled && !command->isEnabled())
				return ApiResult::fail(std::format("'{}' is disabled right now.", id));

			command->execute();
			return ApiResult::ok(JSONValue(command->isChecked ? command->isChecked() : true));
		});

	// content

	ApiHelpers::add(api, "content.roots", "The places layouts and scripts live in: the game's data folders and the local and workshop mods. A path inside one starts with its content path.", {},
		"{ name: string, contentPath: string, kind: string, type: string? }[]", "", true, false,
		[&browser](const JSONValue&) -> ApiResult {
			JSONArray roots;
			const auto addRoot = [&roots](const std::string& name, const std::string& contentPath, const char* kind, const char* type) -> void {
				JSONObject entry;
				entry["name"] = JSONValue(name);
				entry["contentPath"] = JSONValue(contentPath);
				entry["kind"] = JSONValue(kind);
				if (type)
					entry["type"] = JSONValue(type);

				roots.push_back(JSONValue(std::move(entry)));
			};

			for (const editor::GameDirectory* directory : browser.getVisibleGameDirectories({}))
				addRoot(directory->name, directory->contentPath, "game", nullptr);

			for (const bool isLocal : { true, false }) {
				for (const std::shared_ptr<platform::UgcMod>& mod : browser.getVisibleMods(isLocal, {}))
					addRoot(mod->getName(), mod->getContentPath().generic_string(), isLocal ? "local mod" : "workshop mod", platform::ugcModTypeToString(mod->getType()));
			}

			return ApiResult::ok(JSONValue(std::move(roots)));
		});

	ApiHelpers::add(api, "content.list", "Lists a folder.", { ApiHelpers::param("path", "string", "A folder such as $CONTENT_<mod id>/Gui or $GAME_DATA/Gui.") },
		"{ name: string, isDirectory: boolean, size: integer }[]", "", true, false,
		[&fileSystem](const JSONValue& arguments) -> ApiResult {
			std::vector<platform::DirectoryEntry> entries;
			const std::string path = ApiHelpers::getString(arguments, "path");
			if (!fileSystem.listDirectory(path, entries))
				return ApiResult::fail(std::format("'{}' is not a folder that can be listed.", path));

			JSONArray list;
			for (const platform::DirectoryEntry& entry : entries) {
				JSONObject item;
				item["name"] = JSONValue(entry.name);
				item["isDirectory"] = JSONValue(entry.isDirectory);
				item["size"] = JSONValue(static_cast<double>(entry.fileSize));
				list.push_back(JSONValue(std::move(item)));
			}

			return ApiResult::ok(JSONValue(std::move(list)));
		});

	ApiHelpers::add(api, "content.read", "Reads a text file of at most 1 MB.", { ApiHelpers::param("path", "string", "The file.") }, "string", "The text.", true, false,
		[&fileSystem](const JSONValue& arguments) -> ApiResult {
			const std::string path = ApiHelpers::getString(arguments, "path");

			std::string text;
			if (!fileSystem.readTextFile(path, text))
				return ApiResult::fail(std::format("'{}' could not be read.", path));

			if (text.size() > MAX_TEXT_FILE_BYTES)
				return ApiResult::fail(std::format("'{}' is larger than 1 MB.", path));

			return ApiResult::ok(JSONValue(std::move(text)));
		});

	ApiHelpers::add(api, "content.write", "Writes a text file, replacing it. The game's own files are read-only.", { ApiHelpers::param("path", "string", "The file."), ApiHelpers::param("text", "string", "The new content.") }, "", "", false, true,
		[&fileSystem](const JSONValue& arguments) -> ApiResult {
			const std::string path = ApiHelpers::getString(arguments, "path");
			if (platform::FileSystem::isGameDirectory(path))
				return ApiResult::fail("The game's own files are read-only. Choose a mod folder.");

			const std::string text = ApiHelpers::getString(arguments, "text");
			if (!fileSystem.writeFile(path, text.data(), text.size()))
				return ApiResult::fail(std::format("'{}' could not be written.", path));

			return ApiResult::ok();
		});
}

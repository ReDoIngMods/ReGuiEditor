<img src="https://placehold.co/1920x1080" alt="ReGui Editor Banner" width="100%" height="auto">

<img align="left" src=".github/regui-icon.png" alt="ReGui Editor Icon" width="100" height="100">

<img src=".github/regui-title.svg" alt="ReGui Editor">

<p>ReGui is an advanced GUI library built on top of <a href="https://store.steampowered.com/app/387990/">Scrap Mechanic</a>'s JsonGui feature, providing Quality-of-life features aswel as making complex UI a lot easier to create and manage.</p>

<br clear="left">

> [!WARNING]
> ReGui is **still in development** and its unrecommended to use it in production. Expect bugs and missing features!

## Features
 
The ReGui Editor has a lot more features unlike the MyGui Layout Editor and the built-in JsonGui Editior in the game. Such as:
- **Copy & Paste**: Copy and paste widgets, including their children and properties.
- **Custom Widgets**: Make your own custom widgets and use them in the editor, allowing you to quickly make detailed layouts in a fraction of the time.
- **Addon Support**: ReGui Editor loads `sm.regui` addons by emulating the game's Lua environment. Their widgets get a section of their own in the Toolbox, and an addon can be turned on or off while the editor runs. See [Addons](#addons).
- **Easy to use**: The editor is designed to be easy to use, with a simple and intuitive interface that allows you to quickly create and edit your GUI layouts.
- **JsonGui Support**: The editor supports both ReGui and JsonGui, allowing you to create layouts incase you don't want to use ReGui.
- **Near 1:1 accurate rendering**: The editor uses MyGui to render the layouts and copies the same structure that the game uses, so what you see in the editor is what you see in the game.
- **Scriptable editor**: Scripts can drive the whole editor through the `reguieditor` table (`reguieditor.document`, `.widget`, `.selection`, `.view`, `.input`, ...). Call `reguieditor.meta.generate()` to write a meta file for the Lua language server (`Data/Scripts/reguieditor.meta.lua`) with every function and its parameters.
- **Start screen**: When the editor starts, a start screen offers New Layout, New from Template, Open Layout, Settings and the layouts you had open lately, like Blender's. It is always under `Help > Start Screen`, and `File > Settings > General` or its own checkbox turns the start-up screen off. `File > New Layout` (`Ctrl+N`) starts an empty layout.
- **MCP server**: The editor runs a [Model Context Protocol](https://modelcontextprotocol.io) server, so an AI assistant can work in it while you do something else: open and edit layouts, read properties, take screenshots, click through the GUI and run Lua. It is off until you turn it on under `File > Settings > General`; then it listens on `http://127.0.0.1:8765/mcp` (streamable HTTP, this computer only, port changeable). The editor shows a notification when an assistant connects or disconnects. `ui.windows`, `ui.widgets`, `ui.click`, `ui.drag`, `ui.key` and `ui.type` work the editor's own windows (menus, dialogs, panels) with events sent inside the program, so the real mouse and keyboard are not touched, and a window that opens because of them does not take the focus from what you are doing.

## Installation
 
1. Download the latest [release](../../releases/latest).
2. Extract the archive to any folder.
3. Run `bin/ReGuiEditor.exe`. The editor keeps its `Data`, `Cache` and `Logs` folders next to `bin`.
> [!TIP]
> Pin a shortcut to your desktop or taskbar for quick access.
 
## Addons

An addon is a mod that adds widgets, types or functions to `sm.regui`. The editor finds it on its own: every mod in your mod list that has a `reguieditor.config.json` in its root is an addon.

```json
{
    "version": 1,
    "type": "Addon",
    "script": {
        "filename": "$CONTENT_DATA/Scripts/Editor/Addon.lua",
        "classname": "AddonClass"
    }
}
```

When the editor starts, it loads `sm.regui` first. Then it gives every addon that is on a Lua VM of its own, loads the widget database of the addon (see below), runs the script and makes one instance of the class. In that VM `$CONTENT_DATA` is the addon. `sm.regui` is shared, so everything the addon defines, such as widget classes made with `sm.regui.instances.defineInstanceClass`, is available to the editor and to layouts.

### The widget database

Like the game with `Tools/Database/toolsets.tooldb`, `sm.regui` reads one fixed file of a mod: `ReGui/Widgets/Database/widgets.widgetdb`. It lists widget sets. Each `.widgetset` has a name and the scripts of its types and widget classes. `sm.regui` itself is made the same way.

```json
// ReGui/Widgets/Database/widgets.widgetdb
{
    "widgetSetList": [
        "$CONTENT_DATA/ReGui/Widgets/Database/Sets/Types.widgetset",
        "$CONTENT_DATA/ReGui/Widgets/Database/Sets/Indicators.widgetset"
    ]
}

// ReGui/Widgets/Database/Sets/Indicators.widgetset
{
    "name": "Indicators",
    "typeList": [],
    "widgetList": [ "$CONTENT_DATA/Scripts/Widgets/Badge.lua" ]
}
```

- **`typeList`:** scripts with types and namespaces, loaded first (`sm.regui.meta.defineType`). It is optional.
- **`widgetList`:** scripts that define widget classes. A script has to come after the script of its base class; sets load in the order of the list. It is optional.
- **Descriptions:** a mod that has `ReGui/Language/English/Descriptions.json` gets it read by itself, see below.
- **Name:** it is the category of the classes of the set in the Toolbox and the Explorer, unless a class sets its own with `setCategory`.

The editor loads the database of every addon by itself. In the game nothing does, so a script of the addon loads `sm.regui` if needed and then calls `sm.regui.loadWidgetDatabase()` once; later calls do nothing:

```lua
if sm.regui == nil or sm.regui.createGui == nil then
    dofile("$CONTENT_<id of sm.regui>/Scripts/Library/LibraryLoader.lua")
end

sm.regui.loadWidgetDatabase()
```

### The addon class

Every method is optional. An addon that only defines widgets needs `AddonClass = class()` and nothing else.

| Method | Called |
|---|---|
| `init()` | once, when the instance is made |
| `refresh()` | after a script of the addon changed on disk and ran again; the instance is kept |
| `update(deltaTime)` | 40 times a second, after the update of `sm.regui` |
| `tick()` | once per rendered frame, after the tick of `sm.regui` |
| `shutdown()` | when the addon is turned off, before its widget classes are forgotten |

### Turning addons on and off

New addons are on. Turn one off or on again in **Settings → Addons**, or with the **Addons** button next to the Toolbox search box. The choice is saved (`disabledAddons` in `config.json`).

Turning an addon off runs its `shutdown`, forgets its widget classes, its types in the meta and its descriptions, and ends its VM. It is refused, with the reason, while:

- the layout that is open has widgets of the addon; delete them first, or
- a class of another mod inherits from a widget of the addon.

Turning it on again runs its scripts again. Anything an addon puts in `sm.regui` with `sm.regui.meta.defineType` is taken out of `sm.regui` when it is turned off. Anything else it sets up, it has to undo in `shutdown`.

The mod list is read when the editor starts, so an addon that was added later needs a restart to show up. Changes to the scripts of a running addon reload on their own.

### The Toolbox

The Toolbox is one list. The widgets and UI components of `sm.regui` come first, as always. Each addon that is on follows under a heading with its name (the `name` in the `description.json` of the mod), and its UI components under `<name> (UI Components)`. Search covers all of them.

The widgets of a set are sorted into the category with the name of the set. The Toolbox shows an addon's widget of the set `Indicators` under `<name> - Indicators`, and the create menu of the Explorer under `Indicators`. Sets with the same name share a section. A set named `Widgets` or `UI Components` is shown as `<name>` or `<name> (UI Components)`.

A class can pick its own category with `setCategory` on the instance class, which wins over its set. A derived class does not inherit the category of its base class. Whether a class is a component, and so goes into the selected widget instead of onto the canvas, does not depend on its category.

### Descriptions and the meta

Descriptions are doc comments above the definitions, and a generated JSON file is read by the game and by the editor. An addon makes its own file with `sm.regui.docs.generate(sources, output)`, where `sm.regui.widgetDatabase.getSourceFiles("$CONTENT_<id>")` returns the sources and the output path from its widget database; the file is read by itself from `ReGui/Language/English/Descriptions.json`. The editor can then make the meta for the Lua language server with the types of `sm.regui` and of every addon that is on.

### Templates

The start screen's **Templates** tab (`Help > Start Screen`) starts a new layout from a template: a layout to build on, such as a main menu, a dialog, a HUD or an inventory grid. The new layout has no file, so saving asks where to put it. The editor's own templates are in `Data/Templates`.

An addon brings its own templates by putting `.regui` files in `ReGui/Templates` of its mod. A template is an ordinary layout with a name and a description in its metadata:

```json
{
    "version": 3,
    "metadata": { "name": "Notification Card", "description": "A card with a badge for messages, warnings and errors." },
    "data": [ ... ]
}
```

Make it in the editor, save it, and add the `name` and `description`. A picture next to it, `Name.jpg` for `Name.regui` (a 16:9 screenshot of the canvas, about 480 px wide), is what the start screen shows for the template; `view.screenshot` makes one. The layouts you open or save get such a picture on their own, kept in `Cache/Previews`. A template is listed while its addon is on, under the name of the addon. `templates.list` and `templates.create` do the same from scripts and the MCP server.

### Scripting

The editor's scripts and the MCP server can list the addons and turn them on or off:

```lua
local addons = reguieditor.addon.list()  -- { id, name, enabled, loaded, error }[]
reguieditor.addon.set_enabled({ id = addons[1].id, enabled = false })
```

> [!NOTE]
> A script of an addon that fails to load is logged and the addon stays out; the editor keeps running. In a debug build the VM of such an addon is kept so that fixing the script reloads it.

## FAQ
 
### Why a dedicated GUI editor?
 
MyGui Layout Editor is a fine tool, but it only supports GuiInterface, not the newer JsonGui, which is far more flexible. It also lacks ReGui's quality-of-life features (custom widgets, copy & paste, ...) and can't render ReGui-only widgets.
 
Near-100% rendering accuracy additionally requires emulating `sm.regui` inside the editor, which MyGui Layout Editor can't do. So ReGui got its own editor.
 
### Can I use the editor for plain JsonGui, without ReGui?
 
Yes. The editor supports both. Some custom widgets, such as **UIPadding**, also work in plain JsonGui.
 
The catch: widgets that rely on ReGui-specific behavior or rendering are ReGui-only. If you stick to standard JsonGui widgets, your layouts stay fully JsonGui-compatible.
 
## Contributing
 
Contributions of all kinds are welcome: bug fixes, new features and documentation improvements. To contribute:
 
1. Fork the repository and create a branch for your change.
2. Make your changes and test them in the editor.
3. Open a pull request describing what you changed and why.
Found a bug or have an idea? [Open an issue](../../issues).
 
## Thanks
 
Thanks to everyone who helped shape ReGui:
 
- **Uch/Comeone**: helped with the structures for ReGui **V3**.
- **Fagiano**: suggestions and recommendations.
- **Donut05**: suggestions, recommendations, and the ReGui icon.
- **The Red Builder**: invented the technology ReGui is built on. Without it, ReGui wouldn't exist.

## License
 
Licensed under the [MPL-2.0](LICENSE) license.

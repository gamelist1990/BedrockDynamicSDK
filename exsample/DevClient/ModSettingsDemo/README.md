# OreUI Mod Settings — 1.26.70.3 Windows x64

Build from the SDK root:

```sh
./build-linux.sh --oreui-settings
```

The build stages `dist/1.26.70.3/ModSettingsDemo.dll`. The sample links
only `bedrock::sdk`; all seven controls, the preview and the change callback
are declared in [demoPage()](src/mod.cpp). Committed changes are written to
`ModSettingsDemo.log` beside the DLL.

For a fresh session, open **Play**, return to the title without joining a
world, then open **Settings → Mod Menu → Settings Demo**. This lets OreUI
start before its Settings screen subscribes and caches command bindings.
Opening Settings first can miss the new sidebar on that visit or leave its
controls bound to vanilla commands, even after reopening. Restart and use the
**Play** path if that happens.

| ID | Control | Initial state |
| --- | --- | --- |
| `enabled` | Boolean toggle | On |
| `intensity` | Number slider | 50; range 0–100; step 5 |
| `mode` | Option selector | Safe; also Fast / Precise |
| `message` | String input | `Hello OreUI`; committed when editing ends |
| `ping` | Action button | Logs a ping; not saved |
| `about` | Text | `SDK Settings Demo` |
| `preview` | Image | 240×135 crystal PNG |

The SDK persists values in `%LOCALAPPDATA%\BedrockDynamicSDK\ModSettings\mod-settings-demo.json`.
The demo reads the persisted values on registration; text and image are read-only.

## Public settings API

```cpp
using namespace bedrock::sdk;
SettingsPage page{"demo", "Demo"};
page.add(Setting::input("message", "Message", "Hello OreUI"))
    .add(Setting::image("preview", "Preview", demo_preview_png));
```

`Setting::text` displays a read-only label. `Setting::input` accepts up to
2048 UTF-8 bytes and commits when editing ends. `Setting::image` copies a PNG
(up to 1 MiB, dimensions up to 2048 × 2048) so the original bytes need not
survive until registration. Keep IDs and choice keys stable across versions;
the IDs, defaults, two locales and persistence key used here are unchanged.

This process-lifetime UI example registers its page outside `DllMain`.
In a reloadable `Mod`, use `registerSettings(page)` inside `onEnable()` so
cleanup follows the Mod lifetime. In either case, check the returned result.
Settings callbacks run on the UI request thread, not the game thread; do not
use game-thread-only APIs there.

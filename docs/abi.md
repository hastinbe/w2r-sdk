# Plugin ABI (version 1)

The plugin interface is a C ABI so plugin authors can use any language. The header is
[`crates/w2r-abi/include/w2r_abi.h`](../crates/w2r-abi/include/w2r_abi.h); this document gives the
rules and limits the header cannot express. The ABI is **add-only**.

Capabilities are a consent prompt and a guardrail, **not a sandbox**. A native plugin runs inside
the game process and can do anything that process can. The host enforces the limits below on the
functions it provides; it cannot stop a plugin from using the operating system directly.

## Conventions

- Calling convention `__cdecl` on 32-bit Windows (`W2R_CALL`). Only fixed-width C types cross the
  boundary; no C++ or Rust types.
- **Threading:** every host function and every plugin callback runs on the game's main thread. A
  host function called from any other thread returns `W2R_E_STATE`.
- Status codes (`W2rStatus`, `int32_t`): `0` is success, every failure is negative.

| Code | Meaning |
|---|---|
| `W2R_OK` 0 | success |
| `W2R_E_DENIED` -1 | the capability was not approved |
| `W2R_E_INVALID` -2 | bad argument, or a game-memory access failed |
| `W2R_E_LIMIT` -3 | a size or count limit was exceeded |
| `W2R_E_STATE` -4 | not allowed right now (wrong thread, not in a lobby, ...) |
| `W2R_E_UNSUPPORTED` -5 | the host knows the function but cannot do it |
| `W2R_E_NOT_FOUND` -6 | no such symbol, handle or event |
| `W2R_E_RATE` -7 | rate limit hit; the call had no effect |
| `W2R_E_CONFLICT` -8 | the hook overlaps part of an existing patch or of a hook that starts at another address |
| `W2R_E_BUSY` -9 | not ready yet, ask again on a later frame |

## Loading and versioning

1. The host loads the DLL (after the checks in [load-policy.md](load-policy.md)) and calls its one
   export, `w2r_plugin_main(const W2rHost *host)`.
2. The plugin returns a pointer to a static `W2rPlugin` table. Null means "refuse to load".
3. The host calls `on_load(host)`. A non-zero return fails the load (`E_LOAD`).

`W2rHost`, `W2rPlugin`, `W2rUi` and `W2rEvent` begin with `struct_size`. Fields are only ever
appended; nothing is removed, reordered or resized.

- A plugin must check that `host->struct_size` covers a field before using it (and that the
  function pointer is non-null). A newer plugin on an older host sees a smaller `struct_size`.
- The host calls a plugin callback only if the plugin's `struct_size` covers it and it is non-null.
- A function the host provides but whose capability was not approved returns `W2R_E_DENIED`; the
  host logs this once per function per plugin.
- `W2R_ABI_VERSION` increases only for a change that cannot be made by appending. The manifest `abi`
  field is the minimum ABI the plugin needs; the host refuses a greater value (`E_ABI`).
- Each plugin receives its own `W2rHost` instance. Pass `host->token` back as the first argument of
  every call; it tells the host which plugin is calling.

## Host functions

Implicit capabilities need no approval: `log`, `settings`, `ui`, `fs.data`.

| Function | Capability | Rules |
|---|---|---|
| `log` | implicit | message at most 512 bytes; throttled to 20 lines/s per plugin with a burst of 40; excess lines are dropped and one summary line per second is logged |
| `settings_get_i64`, `settings_set_i64`, `settings_get_str`, `settings_set_str` | implicit | the plugin's own settings only; key 1-64 bytes of `[a-z0-9_.]`; at most 128 keys; string value at most 1,024 bytes; stored in `config\<plugin-id>.json`, at most 256 KiB. Statuses: a missing key is `W2R_E_NOT_FOUND`, a key holding the other type is `W2R_E_INVALID`, a bad key `W2R_E_INVALID` (too long `W2R_E_LIMIT`), the 129th key or an oversized value `W2R_E_LIMIT`, a failed save `W2R_E_STATE` (and the old value stays). `settings_get_str` copies the value with no terminator and always sets `len_out` to the full length; a value longer than `cap` leaves `buf` untouched and returns `W2R_E_LIMIT`. Changes are written to disk immediately |
| `data_open`, `data_read`, `data_write`, `data_close` | implicit (`fs.data`) | flat files in the plugin's own `data\` folder; name 1-64 bytes of `[A-Za-z0-9_.-]`, not starting with `.`, not a device name; at most 64 files, 16 MiB in total, 8 open handles; at most 65,536 bytes per read or write call; the plugin never sees a path. `flags` is exactly `W2R_FILE_READ` (the file must exist, `W2R_E_NOT_FOUND` otherwise; read from the start) or `W2R_FILE_WRITE` (create or truncate; writes append from there); a handle cannot do the other (`W2R_E_STATE`), anything else is `W2R_E_INVALID`. Names ending in `.` are refused too (Windows drops the dot). A link or non-regular file in the folder is never followed. `data_read` sets `read_out` to 0 at end of file. Without a host root (tests) all of these report `W2R_E_STATE` |
| `subscribe`, `unsubscribe` | per event | see Events; unknown ids return `W2R_E_NOT_FOUND` |
| `symbol_lookup`, `symbol_read` | `game.read` | symbol name at most 64 bytes; the handle is valid for the session; at most 4,096 bytes per read; a read that faults returns `W2R_E_INVALID` and never crashes the game |
| `chat_send` | `chat.write` | at most 200 bytes of printable ASCII; at most 4 per 5 s per plugin; only when the game's chat is available: in a lobby it goes through the lobby's chat box, in a match as a public line to every other player (recorded in replays like a typed line). Not while only watching or in a replay |
| `http_request` | `net.http` | HTTPS to the servers the manifest's `net_hosts` names; the answer arrives as `W2R_EVT_HTTP_RESPONSE` (see HTTP) |
| `units_query` | `game.read` | the units the local player may know about (see Units and orders); at most 256 per call |
| `order_issue` | `game.control` | an order for up to 12 of the local player's own units, through the game's command queue (see Units and orders) |
| `peer_send` | `net.send` | payload 1 to 960 bytes (`W2R_E_INVALID` empty, `W2R_E_LIMIT` over); at most 32 messages/s per plugin and 128/s overall (`W2R_E_RATE`); lobby only, with the session connected (`W2R_E_STATE`); the target slot (0-7, else `W2R_E_INVALID`) must have announced the handshake, or `W2R_SLOT_ALL` for every such peer; no announced peer is `W2R_E_STATE` |
| `symbol_address` | `hooks.raw` (shown as **dangerous**) | the runtime address (image base plus the symbol's RVA) of any symbol, function or global, always inside the game module; `W2R_E_NOT_FOUND` for a bad handle; the handle still comes from `symbol_lookup`, which needs `game.read`, so a plugin that calls game functions or writes game memory declares both. The address makes every later access the plugin's own, outside the host's guard |
| `hook_install`, `hook_remove` | `hooks.raw` (shown as **dangerous**) | `target` is a `symbol_lookup` handle of a function symbol (`W2R_E_NOT_FOUND` for a bad handle, `W2R_E_INVALID` for a global), so a hook is always inside the game module's code; `original_out` receives the function to call to continue before the hook goes live; a hook on a function other hooks already sit on joins their **chain** (below); no partial overlap with any host patch or hook at another address (`W2R_E_CONFLICT`); at most 64 hooks per plugin |

The UI (`W2rUi`) is passed to `on_ui` and is valid only inside that call. It offers `label`,
`button`, `checkbox` and `slider_int`; each call draws one row in the plugin's card in the plugin
manager (opened from the title screen). A plugin's settings belong in its declarations instead (next section), so
they appear in the options screen's categories with everyone else's; `on_ui` remains for what a
declaration cannot express. Strings are at most 128 bytes of UTF-8;
a longer or invalid string, a null value pointer or `min >= max` makes the call a no-op that
reports 0. `button` returns 1 when pressed this frame; `checkbox` and `slider_int` return 1 when
they changed the value this frame (the slider clamps it to the range first). `ctx` is opaque.

Two calls were appended after the first release (`struct_size` grew; a plugin checks
`ui->struct_size >= W2R_UI_TEXT_EDIT_SIZE` before using them, so it still runs on an older host):

- `text_edit(ctx, text, buf, cap)`: a label and an edit box over the plugin's own NUL-terminated
  buffer of `cap` bytes (1 to 256; otherwise a no-op that reports 0). The game's edit widget
  changes the buffer in place while the player types; the call returns 1 on a frame where the text
  changed. The plugin keeps the buffer between frames and passes it again. A buffer with no NUL is
  terminated at its last byte before the game sees it. The text is whatever the player types (the
  game's edit filter applies); the plugin must validate it.
- `set_active(ctx, active)`: 0 greys out and disables the rows that follow, 1 restores them. A
  grey-out left open at the end of `on_ui` is closed by the host.

One more was appended after those (`ui->struct_size >= W2R_UI_COLOR_EDIT_SIZE`; on an older host a
plugin falls back to `text_edit`):

- `color_edit(ctx, text, hex)`: a color row like the options screen's: the caption, a swatch, and
  the value on a `#rrggbb` button that opens the host's color editor (the same one the options
  screen uses: saturation / brightness square, hue strip, the new and the current color, a hex box,
  OK / Cancel; no Reset to Default, since a plugin card has no declared default). `hex` is the
  plugin's own buffer of `W2R_COLOR_HEX_BYTES` (7) bytes, six hex digits and a NUL; anything else
  shows as black. The call returns 1 on the frame after the player pressed OK on a different color,
  with `hex` rewritten as six lowercase digits and a NUL; Cancel changes nothing. The row is known
  by the plugin and its caption, so captions of color rows should differ. While the editor is open
  the plugin manager behind it is read-only; opening the manager again closes an editor left open.

And one after `color_edit` (`ui->struct_size >= W2R_UI_COMBO_SIZE`):

- `combo(ctx, text, choices, count, selected)`: a dropdown row like the options screen's: the
  caption, then a dropdown showing `choices[*selected]`, the game's own dropdown widget. `count` is
  2 to `W2R_MAX_SETTING_CHOICE_COUNT` (16) and each choice at most `W2R_MAX_SETTING_CHOICE` (64)
  bytes; otherwise, or with a null pointer, a no-op that reports 0. Unlike a declared dropdown the
  list is the plugin's to change every frame. A `*selected` out of range shows the last entry. The
  call returns 1 on the frame the player picked a different entry, with `*selected` set to it.
  The open dropdown's rows shrink to fit, as on the options screen.

## Declared settings

Appended after `create_map_folder` (`host->struct_size >= W2R_HOST_SETTINGS_DECLARE_SIZE`; an
older host has a smaller table). Implicit, no capability. The options screen
(settings-screen.md) shows every setting the game, the host and the plugins
have in one place: categories down the left, the selected category's settings on the right grouped
under subcategory headings, a search page, and the description on hover. A plugin puts its own
settings there by declaring them.

`settings_declare(token, def)` declares one setting. It is accepted only while the plugin's
`on_load` runs (`W2R_E_STATE` after), and every string in `def` is copied during the call.

| Field | Rule |
|---|---|
| `struct_size` | at least `W2R_SETTING_DEF_V1_SIZE` (`W2R_E_INVALID` otherwise) |
| `reserved` | 0 (`W2R_E_INVALID` otherwise) |
| `kind` | `W2R_SETTING_BOOL` (a checkbox, stored with `settings_set_i64` as 0 or 1), `_INT` (a slider when `min < max`, a read-only row otherwise), `_CHOICE` (a dropdown, stored as the chosen index), `_STRING` (a text box, `settings_set_str`), `_COLOR` (a color picker, stored with `settings_set_str` as six lowercase hex digits, `rrggbb`) or `_ACTION` (a button: pressing it sets the value to 1 and applies the screen at once, so the plugin gets `W2R_EVT_SETTINGS_CHANGED`; it does its action and sets the key back to 0); anything else `W2R_E_INVALID` |
| `flags` | 0, or any of `W2R_SETTING_HIDDEN` (stored and readable as usual, never shown) and `W2R_SETTING_LIVE` (the screen applies as soon as the setting changes, as for a button: on a checkbox, dropdown, choice or slider, with no Apply click; checkboxes and sliders honor it from core 2.125.2; a host without it refuses the flag, so declare again without it); other bits `W2R_E_INVALID` |
| `key` | the settings-key rule above; declared once per plugin (`W2R_E_CONFLICT` the second time); at most 128 declarations, the same cap as stored keys |
| `label` | 1 to 64 bytes. Title Case, like the rest of the screen |
| `description` | at most 256 bytes; may be empty. The hover text. The tooltip's last line names the plugin (its manifest `name`) |
| `category`, `subcategory` | at most 32 bytes each. Several plugins may name the same category, which is the point: related settings end up together. An empty category is the plugin's name; an empty subcategory is "General" |
| `default_int` | 64-bit, like the stored value. 0 or 1 for a bool, a value in `[min, max]` for a slider, an index into `choices` for a choice (`W2R_E_INVALID` otherwise) |
| `min`, `max` | 64-bit; `_INT` only; `min > max` is `W2R_E_INVALID` |
| `default_str` | `_STRING`: at most 1,024 bytes. `_COLOR`: six hex digits without `#` (`W2R_E_INVALID` otherwise) |
| `choices`, `choice_count` | `_CHOICE` only: 2 to 16 labels of 1 to 64 bytes (`W2R_E_LIMIT` above 16, `W2R_E_INVALID` below 2) |
| `active_when` | empty, or the key of a `_BOOL` this plugin declared earlier, or `host:<key>` for one of the host's own bools (for example `host:enhanced_create_screen`). The row is greyed while that checkbox is off. An unknown key is `W2R_E_NOT_FOUND`, a non-bool `W2R_E_INVALID` |

The host reads only the fields the kind uses, so the others may be left uninitialised; the
field order keeps every offset the same under any 32-bit compiler. Every text field is printable
ASCII (the screen draws through the game's font atlas, which has no other glyphs): anything else
is `W2R_E_INVALID`, and an over-long field `W2R_E_LIMIT`. A refused declaration is logged with
its key and status.

Values stay where they always were, in `config\<plugin-id>.json`, and the plugin reads them with
`settings_get_i64` / `settings_get_str` as before. A declared key that was never stored reads as
its declared default (instead of `W2R_E_NOT_FOUND`). The screen writes a plugin's values only
when the player presses Apply or Save and Exit, so a plugin never sees a half-made edit; then it
sends the plugin `W2R_EVT_SETTINGS_CHANGED`, once per apply, after all of that plugin's changed
values are stored. A plugin that subscribed to it re-reads its settings there. Values the plugin
stores itself with `settings_set_*` are what the screen shows the next time it opens.

A button (`W2R_SETTING_ACTION`) applies the screen when pressed, so its handler is the same
`W2R_EVT_SETTINGS_CHANGED`: the plugin finds its key at 1, acts, and sets it back to 0.

`settings_set_choices(token, key, choices, count)` (host `struct_size` at least
`W2R_HOST_SET_CHOICES_SIZE`) replaces the entries of one of the plugin's declared
`W2R_SETTING_CHOICE` settings, any time on the main thread: 2 to 16 labels of 1 to 64 bytes
(`W2R_E_LIMIT` above 16 or 64, `W2R_E_INVALID` for fewer than 2 or an empty label), copied during
the call; `W2R_E_NOT_FOUND` for a key that is not a declared choice. The options screen shows the new
entries as soon as the apply that triggered the call ends. The stored value is still an index, so
a plugin that shortens or reorders the list sets the key again.

## Overlay

Appended after `settings_declare` (`host->struct_size >= W2R_HOST_OVERLAY_SIZE`). Implicit, no
capability: the host draws, the plugin only describes.

`overlay_set(token, items, count)` replaces what the plugin has up on the map view. During a
match, every frame, the host paints each plugin's items over the map (under the minimap pings,
over the units) until the plugin calls again; `count` 0 clears. At most `W2R_MAX_OVERLAY_ITEMS`
(1024) items (`W2R_E_LIMIT` above). Main thread only, like every host call. Nothing is drawn
outside a match, and a plugin should clear its overlay in `on_unload`.

A `W2rOverlayItem` is `kind`, `x0`, `y0`, `x1`, `y1` and `rgba`. Coordinates are world pixels
(tile * 32; a tile's centre is +16); `rgba` is `0xRRGGBBAA`. `W2R_OVERLAY_LINE` is a dotted line
from (x0, y0) to (x1, y1); `W2R_OVERLAY_ARROWS` a solid line from (x0, y0) to (x1, y1) with small
arrows along it pointing at the second point; `W2R_OVERLAY_MARKER` a filled circle with an outline
centred on (x0, y0), radius `x1` world pixels (0: a small solid dot), `rgba` the fill and the
outline the same colour, more opaque; `W2R_OVERLAY_RECT` a rectangle with its top-left corner at
(x0, y0), `x1` by `y1` world pixels, `rgba` the translucent fill and the outline the same colour,
opaque (core 1.149.0; the waypoint assist's footprints of queued buildings). Parts off the view are not drawn. First user: the waypoint assist's shift-queue lines (core 1.61.0).

### Drawing every frame (`W2rOverlay`)

For what changes every frame or needs text (bars and numbers over units, say), a plugin draws
itself instead of describing items. Appended after `create_map_favorite_set`
(`host->struct_size >= W2R_HOST_OVERLAY_DRAW_SIZE`, core 2.7.0). Implicit, no capability.

`overlay_draw_register(token, callback)` registers the plugin's one drawing callback (null removes
it; registering again replaces it). Every frame of a match or a replay the host calls it with a
`W2rOverlay`, under the same guard as `on_ui`: a fault disables the plugin. The table is valid only
inside the call. What it draws lies over the plugin's `overlay_set` items and the units, and under
the minimap pings and the HUD.

Everything is in world pixels, like the items: the host follows the scrolling and cuts off what
leaves the map view. `view` is the part of the map on screen, so a plugin can skip what lies
outside it. Colours are `r | g << 8 | b << 16 | a << 24`, as on `W2rScreen` (not the items'
`0xRRGGBBAA`), drawn with the alpha as given. Strings are at most 128 bytes; a longer or invalid
one draws nothing.

| Call | Draws |
|---|---|
| `fill(ctx, r, colour, round)` | a filled rectangle, corners rounded by `round` pixels (0: square) |
| `outline(ctx, r, colour, thickness)` | a rectangle's outline, `thickness` pixels wide, inside `r` |
| `line(ctx, x0, y0, x1, y1, colour, thickness)` | a solid line |
| `circle(ctx, x, y, radius, colour, thickness)` | a ring `thickness` pixels wide centred on (x, y); filled when `thickness` is 0 |
| `label(ctx, r, text, align, colour)` | one line of text in the HUD's font, placed in `r` by `W2R_ALIGN_*`; colour 0 is the HUD's text colour |
| `measure(ctx, text, flags)` | the width `label` gives `text`; `flags` is 0, or `W2R_TEXT_SMALL` when the label is drawn with it |

A plugin checks `overlay->struct_size >= W2R_OVERLAY_V1_SIZE` before using the table; later calls
are appended. The callback only draws: host calls that change state belong in the event handler.
A plugin that hooks the game's own unit drawing to collect what to draw may see its callback run
before the units of the same frame, so it draws what it collected last. `examples/overlay-draw`
uses every call once. First user: Buff Icons
(countdown numbers and see-through health bars).

## Command card badges and game settings

Appended after `overlay_draw_register` (`host->struct_size >= W2R_HOST_CARD_BADGE_SIZE`, core 2.145.0).
Implicit, no capability: a badge is a label on a button and the setting call can change one setting
the player can change in Options.

`card_badges_set(token, badges, count)` replaces the plugin's badges on the command card: `count`
`W2rCardBadge` entries, at most `W2R_MAX_CARD_BADGES` (512), `count` 0 clears them. Each names a
button by `card` (the game's button set index) and `icon` (the button's icon number), with `slot`
(0 to 8, column `slot % 3`, row `slot / 3`) as its place, and carries a short UTF-8 `text` (at most
`W2R_CARD_BADGE_TEXT_MAX`, 16 bytes) and a colour (`r | g << 8 | b << 16 | a << 24`). The host draws
it in the bottom-right corner of the button, after the game has drawn the card, in a see-through box
like the one the game draws behind the button's own key in the top-left. The font, the box, the
spacing and the dimming of a button that cannot be used yet are the game's own, as the host reads them,
so a plugin does not depend on how a game build lays a button out. A bad entry (text too long or not
UTF-8, slot above 8) is refused with `W2R_E_INVALID` and nothing changes. A badge shows only while
a button with its `icon` is on its `card`. Several plugins' badges all show. First user: Hotkeys
(alternate keys).

`game_setting_get(token, key, value_out)` reads one of the game's own settings (the `Warcraft2.ini`
keys, such as `show_button_hotkeys`): a flag as 0 or 1, a number as it is. `W2R_E_NOT_FOUND` for a key
the host does not name, `W2R_E_STATE` when the game's settings are not available.
`game_setting_set(token, key, value)` writes and saves one, as the game's Options screen does, and
applies it at once where the game applies it at once. Only `show_button_hotkeys`
(`W2R_GAME_SETTING_SHOW_BUTTON_HOTKEYS`) may be written for now: `W2R_E_DENIED` for any other key the
game has. A plugin that only wants its own on/off switch uses `settings_declare` instead.

## Map extensions in force

Appended after `game_setting_set` (`host->struct_size >= W2R_HOST_EXTENSION_SIZE`, ABI 1.7.0). Implicit,
no capability: it only reads which extensions the match plays with.

`extension_active(token, id, active_out)` sets `*active_out` to 1 when the map extension whose manifest
`id` this is (at most 64 bytes) is in force for the match that is starting or running, else 0. In a
networked match the answer is the lobby's, the same on every machine; in a recording it is the set the
recording was made with; in single player it is the installed conversion's extension. `W2R_E_INVALID`
for a null `active_out` or an id that is not UTF-8.

`W2R_EVT_EXTENSIONS` (17, `W2rEvtExtensions`: `count` and `ids`, an array of `count` `W2rStr`) is sent
when that set changes (the host's choice, the host's message arriving, a recording starting or ending, a
match ending), and once at the start of a match. A plugin whose art or sound work belongs to one
extension switches it on when its id is in the list and off when it is not. The list is valid only
during the callback. A plugin loaded late asks with `extension_active` instead of waiting for an event.

## Map sections

**Draft (ABI 1.11.0, core 2.314.0, not released).** The shapes below work in the game today and may still
change until the first plugin ships with them. The wider plan they belong to is the sketch
`docs/sim-services-draft.md` on the branch of the same name.

A plugin can keep its own data in a map file, in a PUD section of its own, and have the game load such a map.
It declares the section in its manifest and replaces nothing in the game:

```json
"capabilities": ["game.sim"],
"affects_simulation": true,
"map_sections": [{"tag": "TRIG", "ver": 20, "max_bytes": 1048588}]
```

- **The `VER` turns it on.** The game by itself refuses a map whose `VER` is not 17 or 19. While a plugin
  that declares `ver` is loaded, a map with that `VER` passes the game's map check and loads; the game is
  told the map's version is 19. With no such plugin loaded the game runs its own code untouched and refuses
  the map as it always has.
- **The section is required.** A map with a declared `VER` must hold each tag declared for that `VER`
  exactly once, at most `max_bytes` long, anywhere in the file. The host refuses the map otherwise (missing,
  there twice, too large), both in the map check that the map lists and the lobby use and at the load,
  without asking the plugin.
- **A stray section is ignored.** A declared tag in a map with an ordinary `VER` is not read and the plugin
  is not told: the map plays as a plain map.
- **One owner.** Two plugins may not declare the same tag, nor the same `ver`. The first to load keeps it;
  the second gets an error line in the log and none of its sections.

```c
typedef struct W2rEvtMapSection {
    uint32_t struct_size;
    uint32_t flags;         /* reserved, 0 */
    char tag[4];
    uint32_t ver;           /* the file's VER value */
    const uint8_t *data;    /* the section's body, without its 8-byte tag and length */
    uint32_t len;
    const uint8_t *map;     /* the whole map file, as the game read it */
    uint32_t map_len;
} W2rEvtMapSection;

W2rStatus map_load_fail(void *token, W2rStr code, W2rStr detail);
```

`W2R_EVT_MAP_SECTION` (20, needs `game.sim`) is sent to the plugin that declared the tag, once for each of
its sections, when the game loads the map: on the main thread, after the host's own checks and before the
game reads the file. `data` and `map` are valid only during the callback. `map` is there for a section
that refers to the game's own sections (a unit by its index in `UNIT`); the plugin reads it and changes
nothing in it. The plugin checks its data there and, for a
map it cannot run, calls `map_load_fail` (appended after `music_files`:
`host->struct_size >= W2R_HOST_MAP_SECTIONS_SIZE`):

- `code` is 1 to 32 bytes of `a-z`, `0-9` and `_` (`bad_version`); `detail` is at most 256 bytes of text (a
  JSON pointer, a sentence). Both go to the log; the player sees them on the title screen, where the game
  returns to, as "Map not loaded: <plugin id> refused it (<code>: <detail>)".
- It works only from the handler: `W2R_E_STATE` elsewhere, `W2R_E_DENIED` without `game.sim`,
  `W2R_E_INVALID` for a bad code, `W2R_E_LIMIT` for a long one. The first call of a handler stands.
- Returning without calling it accepts the map.

A plugin that declared a section and is not subscribed, is disabled, or faults in the handler has not taken
the map: the load is refused ("the plugin that runs it is not running"). So subscribe in `on_load`.

### Briefing and next scenario

```c
W2rStatus briefing_show(void *token, W2rStr title, W2rStr text, uint32_t background);
W2rStatus next_scenario_set(void *token, W2rStr file);
W2rStatus briefing_objectives_set(void *token, W2rStr objectives);
```

All three are appended after `map_load_fail` (`host->struct_size >= W2R_HOST_BRIEFING_SIZE`), need `game.sim`.
`briefing_show` works in single player and (as a panel) in networked matches; `next_scenario_set` is for single
player only.

`briefing_show` puts the host's own briefing screen over the match: the title across the top, the text
in a scrolling panel (printable ASCII and newlines, wrapped by the host), and a Continue button. The
game is paused until the player continues (Enter, Space, Escape or a click). Called while a map loads
(from the `W2R_EVT_MAP_SECTION` handler) the briefing is shown before the match's first step; called
during a match it pauses the match. `background` picks the panel's colours: `W2R_BRIEFING_HUMAN`,
`_ORC`, `_HUMAN_EXPANSION`, `_ORC_EXPANSION`. While a recording plays nothing is shown and the call returns
`W2R_OK`. In a networked match the game is never paused (every machine must keep stepping together): the host
shows a smaller panel at the top of the screen over the running match, with a Close button; it closes by itself
after 8 s plus 60 ms per character of text (at most 45 s), and clicks land on the map except over the panel. The
call is local: a plugin calls it only on the machine whose player the briefing is for (compare `local_player`). Up to four briefings wait their turn; `W2R_E_LIMIT` for a fifth.
Limits: title 0 to 64 bytes, text 1 to 2000, `W2R_E_INVALID` outside them. A briefing waiting when the
player leaves the match is dropped. The campaign's own briefing screen is not used: it ends in the next
campaign mission and campaign progress.

`briefing_objectives_set` gives this plugin's next `briefing_show` an objectives list: 0 to 8 lines separated by `\n`, each 1 to 120 bytes of printable ASCII (`W2R_E_INVALID` outside that). The full-screen briefing lists them under an "Objectives" header beside the text; the networked panel adds them under the text. The list belongs to the one briefing that follows and is then forgotten; an empty string takes it back. The call is local, like `briefing_show`.

The full-screen briefing (single player) also plays the game's war room song, the human one or the orc one by the picture, through the music rules (`music_set_context` with `W2R_MUSIC_CTX_BRIEFING` changes it), and gives the match's song back on Continue. The networked panel leaves the music alone.

`next_scenario_set` names the map to start after the match in progress is won: a file name of at most 64
bytes, no path separators, ending in `.pud`, in the folder of the current map. The last call before the
victory stands; an empty name takes it back. After the victory screen the host starts that map as a
new match with the same setup (races, opponents, options). A file that is not there, or a defeat, returns
to the menu as usual. In a networked match it does nothing and returns `W2R_OK`.

Treat an accepted section as pending until `W2R_EVT_MATCH_START`: another section of the same map may still
be refused after yours was accepted, and the game's own load may fail.

Not built yet: a check-only call when a host picks a map (today the plugin is asked only at the load), the
flags that tell a networked match or a recording, the map's name, the lobby rule that every player has the
same plugin, and map sharing for tags other than `TRIG`. See `examples/map-section`.

### Minimap ping and sound for the local player

```c
W2rStatus minimap_ping(void *token, uint32_t x, uint32_t y);
W2rStatus sound_play(void *token, W2rStr name);
```

Both are appended after `briefing_objectives_set` (`host->struct_size >= W2R_HOST_CUES_SIZE`) and need
`game.sim`. They act on this player's copy only and send nothing, so a plugin that runs in step on every copy
(a trigger engine) calls them on the copies that should show the cue.

`minimap_ping` marks tile `x`,`y` (0 to 127) on the minimap and on the map, the same mark and chime a
teammate's ping makes. It does nothing, returning `W2R_OK`, outside a match, for an observer or with pings
switched off; a tile off the map is `W2R_E_INVALID`.

`sound_play` plays `alert`, `chime` or `blip` (the mod's own tones) or a `.wav` file under the game's `Data`
folder, named by a relative path of at most 64 bytes with no `..`, drive letter or leading slash. A missing
file is `W2R_E_NOT_FOUND`, a bad name `W2R_E_INVALID`. The sound plays once, in the background.

### The developer inspector

**Draft (ABI 1.13.0, not released).**

```c
W2rStatus inspector_set(void *token, W2rStr lines);
W2rStatus inspector_click(void *token, uint32_t *line, uint32_t *back);
```

Shows a plugin's state to someone making a map: lines separated by `\n`, at most 32768 bytes,
replacing the ones given before. `W2R_E_NOT_FOUND` while nobody is
looking (developer mode off or the inspector closed). Needs
`game.sim`. It draws on this player's copy only and changes nothing in the game.

A line that begins with `> ` can be clicked. `inspector_click` takes the latest click: the line's number
from 0 among the non-empty lines, and 1 in `back` with Shift held; `W2R_E_NOT_FOUND` with none waiting.

### The match's objectives

**Draft (ABI 1.12.0, not released).**

```c
W2rStatus objectives_set(void *token, W2rStr objectives);
```

Appended after `sound_play` (`host->struct_size >= W2R_HOST_OBJECTIVES_SIZE`); needs `game.sim`.

`objectives_set` sets the objectives list of the match: 0 to 8 lines separated by `\n`, each 1 to 120 bytes of printable ASCII (`W2R_E_INVALID` outside that). The game's Objectives dialog (Menu, Objectives) and the list at the top left of the screen show these lines in place of "Destroy your enemies". The game builds the list every time it draws it, so a new call changes it on the next frame, and an empty string gives the game's own text back. The call acts on this player's copy only and sends nothing, so a plugin that runs in step on every copy (a trigger engine) calls it on every copy. In a campaign mission the mission's own objectives stay. The list is forgotten when the match ends.

## The game step

**Draft (ABI 1.11.0, core 2.315.0, not released).** May change until the first plugin ships with it.

```c
typedef struct W2rEvtSimStep {
    uint32_t struct_size;
    uint32_t step;          /* steps of this match so far, this one included: 1 for the first */
    uint32_t cycle;         /* the game's own cycle counter after this step */
    uint32_t flags;         /* reserved, 0 */
    uint8_t local_player;   /* 0 to 7; for display only */
    uint8_t reserved[3];
} W2rEvtSimStep;
```

`W2R_EVT_SIM_STEP` (21, needs `game.sim`) is sent after each step of the simulation: once each time the game
has run its own unit update, on the main thread, in a match and in a recording. It is not sent while the game
is paused, because the game runs no step then. A step has no fixed length: how many run in a second depends on
the game speed.

- `step` starts at 1 for the first step of a match and goes up by one an event. `cycle` is the game's own
  counter, for comparing with what other game functions report.
- Subscribers are called in the order their plugins loaded.
- The host installs the step hook only when a plugin with `game.sim` is loaded.
- Inside the handler the plugin may read and change game state through game functions and values found by
  symbol name (`symbol_lookup`, with `hooks.raw`). `local_player` is for display: a decision about game state
  that depends on it differs between machines and breaks sync.
- Do not use `units_query`, `order_issue`, `peer_send` or `chat_send` to decide or change game state from the
  handler: they are filtered by fog, go through the network, or differ between machines. The host does not
  stop you yet.
- If the host cannot deliver a step (it is in the middle of another plugin call), the step is lost and the
  host logs an error once. This has not been seen to happen.

Not built yet: the flags for a networked match and a recording, a step count that is kept across a saved
game, and the state digest that catches two machines going apart.

## Game music

Appended after `extension_active` (`host->struct_size >= W2R_HOST_MUSIC_SIZE`, ABI 1.8.0). Implicit, no
capability: it only changes what the local player hears. Nothing is sent to other players or written to a
recording, and a replay or a live watch uses the viewer's own settings.

A song is named by a stable id, never by a track number: `human1` to `human6`, `orc1` to `orc6`,
`human_war_room`, `orc_war_room`, `human_victory`, `orc_victory`, `human_defeat`, `orc_defeat`, `disco` (at
most `W2R_MUSIC_SONG_MAX` bytes). `music_songs(token, out, cap, count_out)` lists them.

- `music_set_context(token, context, side, songs, count)`: the songs for one context and side
  (`W2R_MUSIC_SIDE_OWN` for both races, `_HUMAN` or `_ORC` for when the local player is that race; a race's
  own list beats `_OWN`). `W2R_MUSIC_CTX_MENU` (the
  front-end screens), `_BRIEFING` (the mission briefing screen, for campaign and custom scenarios),
  `_DEBRIEFING` (the win song of a campaign mission), `_VICTORY` (the win song of any other game) and
  `_DEFEAT`. With several songs one is picked at random each time the context starts; `count` 0 gives the
  context back to the game. The id `"silence"` plays nothing for that context. `W2R_E_NOT_FOUND` for an unknown song id, `W2R_E_INVALID` for a bad context or
  a count above `W2R_MUSIC_PLAYLIST_MAX` (64; 12 before ABI 1.10.0), `W2R_E_UNSUPPORTED` when the host has no music support for this
  game build.
- `music_set_playlist(token, side, songs, count, flags)`: the songs played during a match, in order and round
  again (`humanN` and `orcN` and your own songs, in any mix, 1 to `W2R_MUSIC_PLAYLIST_MAX`), for `W2R_MUSIC_SIDE_OWN` (whichever
  race the local player is), `_HUMAN` or `_ORC`. A side-specific list beats `_OWN`. `flags`: `W2R_MUSIC_PLAYLIST_SHUFFLE` shuffles the order at each
  match start (so no song repeats until all have played), `W2R_MUSIC_PLAYLIST_FIRST` starts with the first
  song instead of a random one. `count` 0 gives it back.
- `music_now(token, context_out, song_out)`: the context the game is in (`W2R_MUSIC_CTX_MATCH` while a
  match plays, 0 if unknown) and the song id playing.

- `music_register_song(token, song, file, loop_start)` (appended after `music_now`,
  `host->struct_size >= W2R_HOST_MUSIC_FILES_SIZE`, ABI 1.9.0): makes one of the game's songs play your own
  WAV file instead, wherever that song is used (a match playlist, a context, the game's own picks). `file` is a
  flat name in the plugin's data folder (the `fs.data` rules; nothing outside it is read) of an
  WAV (uncompressed 16-bit PCM), MP3 or OGG Vorbis file, mono or stereo, 8000 to 48000 Hz; MP3 and OGG are decoded once into a cache the host keeps, so they are far smaller to ship than WAVs. `loop_start` is the sample frame the song
  loops back to, 0 for the whole song. An empty `file` gives the game's own song back. The song keeps its
  slot, so you choose where it plays with `music_set_context` and `music_set_playlist`; a
  song id used by a menu or briefing plays your file there too. `W2R_E_NOT_FOUND` for an unknown song or a
  missing file, `W2R_E_INVALID` for a bad name, an unsupported file or a `loop_start` past the end.
  The file is opened when the song starts, so a change waits for the next song.
- **Songs of your own (ABI 1.10.0).** `music_register_song` also takes an id that is not one of the game's:
  1 to `W2R_MUSIC_SONG_MAX` bytes of `a-z 0-9 _ . -`, not a game song id or `silence`. That registers a new
  song that exists only for your plugin, which `music_set_context` and `music_set_playlist` then accept by
  that id (register first; `W2R_E_NOT_FOUND` otherwise). You may register up to 64, so a playlist is not bound
  to the game's twelve match songs, and your own and the game's songs can be mixed in one playlist. An empty
  `file` removes the song. `loop_start` applies where a song loops in place (a screen's song such as the menu
  or a briefing); in a match playlist every song plays through. A host older than ABI 1.10.0 answers
  `W2R_E_NOT_FOUND` to an unknown id, so a plugin that needs this sets `min_core` to the first core that has it.
- `music_files(token, buf, cap, len_out)`: the `.wav`, `.mp3` and `.ogg` names in the plugin's data folder, sorted, separated by
  `\n`, so a plugin can offer whatever the player put there.

When two plugins set the same context, or register the same song, the later one wins. A plugin's settings go away when it unloads.

`W2R_EVT_MUSIC_ASK` (19, `W2rEvtMusic`) is sent each time the game is about to pick a song for a new
context, with the context, the local player's `side`, the campaign `mission` index (0 to 27, 28 to 51 for
Beyond the Dark Portal, `W2R_MUSIC_MISSION_NONE` elsewhere) and `song`, the game's own choice. Calling
`music_set_context` or `music_set_playlist` from the handler applies to that very pick, so a plugin can
choose a song per mission or per map. `W2R_EVT_MUSIC` (18, same payload) is sent after the pick, with
`song` the song now playing, and again each time the song of a match changes (the game moves on to its
next song, or the next one of your playlist starts). The ask is sent once per context start, so once per
match, and its `song` is what the game will really play: in the Tides of Darkness campaign (missions 0 to
27) the game itself skips the first song of each race, so `human1` and `orc1` never play there, and a
mission starts at a fixed place in the ring that depends on the mission number. Beyond the Dark Portal,
custom and networked games play all six. Song ids always match the game's file numbers (`orcN` is
`ORCN`).

## Create screen

Appended after the first release (`host->struct_size >= W2R_HOST_CREATE_UI_SIZE`, `W2R_HOST_CREATE_UI_SIZE` in the header; an older host has a smaller table). Implicit, no capability: the plugin
can only change which map the local player is about to host, the same as picking one in the map
browser, and `affects_simulation` stays the plugin's own declaration.

- `create_ui_register(token, callback)` registers the plugin's one create-screen callback (null
  removes it; registering again replaces it). While the enhanced Create Multiplayer Game screen
  draws, the host calls it every frame with a `W2rUi`, under the same guard as `on_ui`. The rows
  appear under the map preview and the Change map button, in a strip reserved for them (room for a
  slider with its caption and one button; rows that do not fit are not drawn). `label`, `button`
  and `slider_int` work; `checkbox` shows its text and never changes; `text_edit` does nothing.
  Nothing is called, and no room is reserved, when no plugin registered one or when the stock
  create screen is in use.
- `create_map_count(token, players, count_out)` and `create_map_select(token, players, nth)` work
  only inside that callback (`W2R_E_STATE` elsewhere). They see the host's map index, the one the
  map browser's search uses: every map under the maps folder, up to the browser's caps. `players`
  is the map's maximum player count, 1 to 8, or 0 for any (`W2R_E_INVALID` above 8). The index is
  read from its cache or built a slice per frame the first time a plugin calls `create_map_count`;
  until it is ready the call returns `W2R_E_BUSY` and the plugin asks again next frame. Maps keep
  their index order while the index is not rebuilt (reload in the browser rebuilds it). `nth` is
  0-based and below the last count (`W2R_E_NOT_FOUND` otherwise, also for a map that vanished since
  indexing). A selection is exactly what Confirm in the map browser does: the game's map list is
  pointed at the map's folder and the map is selected for the game being created.
- `create_map_folder(token, folder)` (appended again; `host->struct_size >=
  W2R_HOST_MAP_FOLDER_SIZE`) limits `create_map_count` and `create_map_select` to the maps in
  `folder` and its subfolders. `folder` is relative to the maps folder (`\` or `/`, case-insensitive,
  whole folder names; empty removes the limit). The limit ends when the callback returns, so call it
  first, every frame. `W2R_E_STATE` outside the callback; `W2R_E_INVALID` for `..`, a drive colon or
  more than 200 bytes. A folder with no maps gives a count of 0.
- `create_map_path(token, players, nth, buf, cap, len_out)`, `create_map_select_path(token, path)`
  and `create_map_current(token, buf, cap, len_out)` (appended; `host->struct_size >=
  W2R_HOST_MAP_PATH_SIZE`) name maps instead of counting them, so a plugin can remember or exclude
  particular maps. A path is the host's own name for an indexed map: opaque, stable between
  launches while the file stays put, at most `W2R_MAX_MAP_PATH` (512) bytes, no NUL. `create_map_path`
  gives the path of the `nth` map of the same filtered list `create_map_select` counts
  (`W2R_E_LIMIT` with `len_out` set when `cap` is too small, `W2R_E_NOT_FOUND` past the count,
  `W2R_E_BUSY` while the index builds). `create_map_select_path` selects the indexed map with that
  path exactly as `create_map_select` does (`W2R_E_NOT_FOUND` for none). `create_map_current` gives
  the path of the selected map (`W2R_E_NOT_FOUND` when it is not an indexed map). All work only
  inside the create-screen callback (`W2R_E_STATE` elsewhere).
- `create_map_favorites(token, buf, cap, len_out)` and `create_map_favorite_set(token, path, favorite)`
  (same group, same `struct_size` rule) read and change the player's favorite maps: the list the map
  browser's star keeps, so a map starred in either place is a favorite in both. `create_map_favorites`
  writes the paths separated by `\n` (`W2R_E_LIMIT` with `len_out` set when `cap` is too small; paths
  compare without regard to case); `create_map_favorite_set` stars or unstars the indexed map at a
  path (`W2R_E_NOT_FOUND` for none, `W2R_E_LIMIT` when the list is full). Callback only.
- `W2rUi.button_row(ctx, labels, count)` (appended; `ui->struct_size >= W2R_UI_BUTTON_ROW_SIZE`): 2 to
  `W2R_MAX_BUTTON_ROW` (4) buttons in one row (three or more equally wide; two are two thirds and one
  third, so a row of two lines up with a row of three), returning the index pressed this frame or
  -1.  On the create screen they sit side by side across the map column; a screen that cannot do
  that stacks them one under another.

## Hotkey service (rebinding)

The hotkey service lets plugins offer actions to one **hotkey manager** plugin, which rebinds them,
remaps the game's own keys and draws a page in the game's Options screen (the Hotkeys plugin,
`w2r-hotkeys`, is the manager). These functions were appended to `W2rHost` after
`settings_declare`: a plugin checks `host->struct_size >= W2R_HOST_HOTKEY_SERVICE_SIZE` before using them,
so it still loads on an older host.

Keys are `W2rKey`: an SDL scancode in the low 16 bits, with `W2R_KEY_SHIFT`, `W2R_KEY_CTRL` and
`W2R_KEY_ALT` for the modifiers; 0 is no key. The service sees every key the match gets (a hook on
the game's SDL key step, `SdlKeyEvent`), never keys typed in a menu text box, and passes everything
while the chat line is open.

| Function | Who | Notes |
|---|---|---|
| `hotkey_offer(def, out)` | any plugin, only inside `on_load` | offers one action (`W2rHotkeyDef`: id `[a-z0-9_]`, label, category, default key and alternate, flags); at most `W2R_MAX_HOTKEYS` (64) per plugin; the handle comes back in `W2R_EVT_HOTKEY_ACTION` |
| `hotkeys_managed()` | any plugin | 1 while a manager is active: a plugin that polls its own key stops and leaves it to the service |
| `hotkey_manage()` | `hooks.raw`, only inside `on_load` | becomes the manager (one per session; `W2R_E_CONFLICT` for a second) |
| `hotkey_count`, `hotkey_info(index, out)` | the manager | every offered action (`W2rHotkeyInfo`: plugin, id, label, category, flags, current and default keys) |
| `hotkey_bind(index, key, alt)` | the manager | rebinds an action |
| `key_remap_set(entries, count)` | the manager | replaces the table of game-key remaps (`W2rRemap`: `from` gives the game `to`, 0 swallows it; `card` limits it to one command card, `W2R_ANY_CARD` always; at most `W2R_MAX_REMAPS`) |
| `key_capture(on)` | the manager | the next key goes to the manager as `W2R_EVT_KEY_CAPTURED`, not to the game |
| `screen_set(callback)` | the manager | its page, drawn by `callback` inside the Options screen (below) |
| `screen_open(code)` | the manager | see the codes below |
| `hotkey_label(combo, label, category)` | any plugin, for a combination it registered | (appended after `hotkey_get`: `struct_size >= W2R_HOST_HOTKEY_LABEL_SIZE`) names a `hotkey_register` combination for the manager's screen (label 1 to 64 printable bytes, category empty for "Plugins"); `W2R_E_NOT_FOUND` if the caller did not register it |
| `hotkey_get(action, key_out, alt_out)` | any plugin, for its own action | (appended after `screen_open`: `struct_size >= W2R_HOST_HOTKEY_GET_SIZE`) the key and alternate the action is bound to now, for a key the plugin polls itself |

Action flags: `W2R_HOTKEY_POLL` marks a key the plugin reads itself (from its own hook or by polling, where
the service would not see it): the service only keeps its binding, never fires an event for it or keeps it
from the game, and the plugin reads it with `hotkey_get` (Chat's channel keys and Map Preview's key
work this way). `W2R_HOTKEY_FIXED` lists a key that cannot be rebound, because the plugin sets it
from a setting of its own or the game fixes it: the manager shows the key `hotkey_info` reports
(the current key, not the default), `hotkey_bind` refuses it (`W2R_E_INVALID`), and the service
treats it as `W2R_HOTKEY_POLL`. The loader lists its comms wheel key (a Chat setting) and the
Alt+number control groups this way. `W2R_HOTKEY_PASS` lets the game see the key too; `W2R_HOTKEY_SAFE_CAST` skips the
action while a command waits for its target click, and for 700 ms after a plain key (so a spell
key followed by a letter never fires a menu). `W2R_REMAP_SAFE_CAST` does the same for a remap. A
remap for the card that is up wins over one for any card. Remapping onto a key with Ctrl or Alt
does not work for the game's own Ctrl/Alt shortcuts (the game reads the modifiers itself); the
manager uses actions that call the game's openers for those instead.

Events (only while a manager is active): `W2R_EVT_HOTKEY_ACTION` (15, `W2rEvtHotkeyAction`: the action's
handle, `down` 1 on press, 0 on release) goes to the action's plugin; `W2R_EVT_KEY_CAPTURED` (16,
`W2rEvtKey`) goes to the manager. While the manager's page is on screen every key is captured for
it.

`screen_open` codes:

| Code | Does |
|---|---|
| 1 | opens Options on the manager's page (in a match or on the menus) |
| 0 | leaves the page (back to the Options categories) |
| `W2R_SCREEN_CLOSE` 2 | closes the Options screen (in a match, the Game Menu too) |
| `W2R_SCREEN_QUERY` 3 | `W2R_OK` while Options is up, else `W2R_E_STATE` |
| `W2R_SCREEN_GRAPHICS` 4 | switches Classic / HD graphics: in a match as F5 does (and saves the choice); on the menus, which the game always draws HD, it flips the Classic Graphics setting the next match starts in |
| `W2R_SCREEN_ART_CACHE_ON` 5, `_OFF` 6 | keeps the page's prepared art in `w2r\cache\pageart` for faster later launches, or not (off also deletes it); off until a manager turns it on |
| `W2R_SCREEN_OPTIONS` 0x100, `_SOUND` 0x101, `_SPEED` 0x102, `_PREFERENCES` 0x103, `_GAMEPLAY` 0x104, `_MULTIPLAYER` 0x105 | opens Options on that category |

The loader offers its own keys the same way (`feat/hotkeys-mod-keys`): the replay viewer and observer
keys, the Connection Table, the Host Kick Panel and the Minimap Ping are entries from the plugin
"W2R Mod Loader" in `hotkey_info`, which the manager rebinds with `hotkey_bind`. The loader keeps
polling them itself, now by their bound key; the service never consumes them or sends events for
them. Not yet tested in the game.


A declared setting with `W2R_SETTING_HOTKEY` is hidden while a manager is active (the manager
shows it on its page instead).

### The manager's page (`W2rScreen`)

The callback gets a `W2rScreen` each frame the page is up: the page size, the mouse (`mouse_x`,
`mouse_y` and `W2R_MOUSE_*` bits: left down, left clicked this frame, wheel up, wheel down) and the
drawing calls below. Rects are in the page's own space, (0, 0) its top left. Colours are
`r | g << 8 | b << 16 | a << 24`; 0 is the skin's colour. Strings are at most 128 bytes.

| Call | Draws |
|---|---|
| `fill(r, colour, round)` | a filled rect |
| `frame(r, style)` | `W2R_FRAME_WINDOW` (the mod's "War Table" window: dark surface, bevelled gold frame, darkened edges; Classic graphics: the Classic HUD's marble or cracked earth), `_PANEL` (a War Table card; Classic: the game's content panel skin), `_TITLE` (a title band: dark strip with a gold rule and diamond under it; none in Classic), `_BANNER` (the title scroll; none in Classic), `_CHECK` / `_CHECK_ON` (the game's checkbox), `_SCROLL` / `_SCROLL_THUMB` (the game's scroll bar; `W2R_FRAME_ACTIVE` while dragged); `W2R_FRAME_ORC` for the Orc art |
| `label(r, text, align, colour)` | one line; `W2R_ALIGN_LEFT` / `_CENTRE` / `_RIGHT`, and `W2R_TEXT_TITLE` for the heading font. The body text is the menus' font (BLQ55) at the row font's size; in Classic graphics the game's bitmap font (`font12x.fnt`), shrunk to fit its rect |
| `wrapped(r, text, colour)` | text wrapped to the rect |
| `button(r, text, flags)` | a button, 1 when clicked: the Game Menu's Human button, `W2R_BUTTON_ORC` for the Orc one, `W2R_BUTTON_GREYED`; Classic graphics: the classic HUD buttons |
| `icon(r, icon, flags)` | a command icon, 1 when clicked; `W2R_ICON_SELECTED`, `W2R_ICON_ORC`. In a match from the game (the local player's team colour); on the menus from the game's icon files with the team colour painted in |
| `hit(r)`, `hover(r)` | 1 when the rect was clicked this frame, or is under the mouse |
| `list_begin`, `list_end` | reserved (no-ops) |
| `measure(text, flags)` | (V2, `struct_size >= W2R_SCREEN_V2_SIZE`) the width `text` takes as `label` draws it with `flags`, in either look's font |
| `set_look(look)` | (V3, `struct_size >= W2R_SCREEN_V3_SIZE`) how the window is drawn for the `frame` calls that follow, reset to `W2R_LOOK_AUTO` at the start of every draw: `W2R_LOOK_AUTO` (the race's art in the menus and in Classic, the War Table window in an HD match, where that art does not draw) or `W2R_LOOK_SHELL` (the War Table window and cards everywhere, menus and matches, HD and Classic). On a core without it the page stays on `W2R_LOOK_AUTO`; declare the minimum core in the manifest if the look matters |

`icons` is 1 when command icon art is ready, with the `W2R_SCREEN_CLASSIC` bit while the page is in
Classic graphics (in a match the graphics the game shows; on the menus the Classic Graphics
setting). A manager lays its page out for that look: the loader draws the Classic art and fonts,
and the manager fits its layout to the 4:3 Classic view.

The page's art (window, widgets, Classic pieces, icon sheets) is read from the game's own files the
first time it is drawn, off the main thread; until then a call draws a plain stand-in.

`text_edit(rect, buf, cap, flags)` (V4, `struct_size >= W2R_SCREEN_V4_SIZE`; **draft, ABI 1.14.0, not
released**) draws a one-line text box over the plugin's own NUL-terminated UTF-8 buffer of `cap` bytes
(2 to `W2R_MAX_EDIT_BYTES`, 256) and edits it in place. The buffer must stay the same one from frame to
frame while the box is shown. Flags: `W2R_EDIT_PASSWORD` (what is typed shows as stars), `W2R_EDIT_FOCUS`
(put the caret in it this frame; pass it for one frame, not every frame), `W2R_EDIT_SMALL` (the smaller
body font). The result is a set of bits: `W2R_EDIT_FOCUSED` (the caret is in it), `W2R_EDIT_CHANGED` (the
text changed this frame), `W2R_EDIT_ENTER` (Enter was pressed in it; the text is left as it is, clear the
buffer yourself after taking the line). A bad buffer size or an unknown flag draws nothing and returns 0.
The host never keeps or logs the text.

## Community tabs

**Draft (ABI 1.14.0, not released).** May change until the first plugin ships with it.

A plugin with the `ui.tabs` capability can add tabs to the Community screen. The host draws the screen,
the bars and the tab's title; the plugin draws the content area with the `W2rScreen` calls above. All
three calls need `struct_size >= W2R_HOST_TABS_SIZE`.

| Call | What it does |
|---|---|
| `tab_register(token, const W2rTabDef*)` | Adds a tab, or replaces this plugin's tab of the same `id` (its place and dot stay). `W2R_E_INVALID` for a bad id, title, flags or a missing `draw`; `W2R_E_CONFLICT` when another tab already has the title; `W2R_E_LIMIT` past `W2R_MAX_TABS` (4) for the plugin or 16 in all |
| `tab_unregister(token, id)` | Removes it. `W2R_E_NOT_FOUND` when the plugin has no tab of that id |
| `tab_mark(token, id, mark)` | The dot beside the title: `W2R_TAB_MARK_NONE`, `W2R_TAB_MARK_NEW` (something new) or `W2R_TAB_MARK_MENTION` (the player was named). The host clears it when the tab is shown, and the tab that is showing takes none. This is the one host call that may also be made from a thread of the plugin's own (a connection has a new line); end such threads in `on_unload` |

`W2rTabDef`: `struct_size` (`W2R_TAB_DEF_V1_SIZE`), `id` (1 to 32 of `a-z 0-9 _ -`, the plugin's own
name for the tab), `title` (1 to 24 bytes, no control characters or outer spaces; a title that is a
built-in tab's or button's name is refused), `section`, `flags` (0), `draw`, `user`.

| Section | Where the tab goes |
|---|---|
| `W2R_TAB_SECTION_PLUGINS` (0) | Under a **Plugins** button on the top bar, which is there only while a tab is registered |
| `W2R_TAB_SECTION_CHAT` (1) | On the Chat button's second bar, after the built-in tabs |

A section this core does not know goes under Plugins. Tabs are ordered by plugin id, then as registered.
The plugin a tab comes from is shown when the mouse is over its title.

`draw(const W2rTab*)` is called on the main thread every frame the tab is showing, under the same fault
guard as an event: a fault disables the plugin, removes its tabs and puts the player back on Global chat.
`W2rTab` holds `user`, the tab's `id`, `screen` (a `W2rScreen` valid for this call only, `struct_size` at
least `W2R_SCREEN_V4_SIZE`) and `flags`: `W2R_TAB_FIRST_FRAME` on the first frame since the tab was shown,
`W2R_TAB_BLOCKED` while a window of the host's is over the tab (draw as usual; clicks and keys are not
yours). It also holds `row_height`, the height of the screen's own text boxes, buttons and rows of text, and
`gap`, the space the screen leaves between two parts. Size your rows from these and not from fixed
numbers: a text box shorter than `row_height` cuts its text off.

What is different from the manager's page:

- (0, 0) is the top left of the content area and `width` by `height` is its size. Anything drawn outside
  is cut off at the edge.
- The look is the Community screen's: `W2R_FRAME_PANEL` is the screen's own panel, the window, banner and
  title frames and `set_look` do nothing, and the body font is the screen's.
- `wrapped` takes up to 512 bytes here.
- `list_begin` returns 0, as on the manager's page: page a long list yourself with the wheel bits in
  `mouse`.
- Escape, Back and the bars are the host's. A plugin cannot open the Community screen or switch tabs.

`W2R_EVT_TAB` (22, needs `ui.tabs`) tells the plugin when one of its tabs is shown or left
(`W2rEvtTab`: `id`, `shown` 1 or 0), so it can start and stop work that only matters while the player is
looking, such as a connection. A tab is left when the player picks another tab, leaves the screen or a
match begins. Do not block in `draw`: do network work on a thread of your own and draw what you have.

### Testing status (2026-11-04)

Checked in the game (build 1.0.2.2818, single player): the service, actions, remaps and capture;
the page in a match and on the menus, in Remastered and Classic graphics; F5 on the page; Esc
closing the Warcraft Tips window; icons and team colours; the art and fonts. Not yet checked:
multiplayer (two players with the loader, and against players without it), observers and replays
with the page, rebinding the loader's own keys and Chat's and Map Preview's keys, `measure` and the art cache after this build, and other screen sizes than
1920 x 1200.

## Strings and untrusted data

- `W2rStr` is UTF-8 and length-delimited, not NUL-terminated.
- Player names and chat text from other players are reduced to printable ASCII before the plugin
  sees them (anything else becomes `?`), as in wc2r-plus.
- Plugins never receive raw peer buffers except the bounded payload of `W2rEvtPeerMessage`, and
  never receive filesystem paths.
- Lifetime: pointers the host passes in an event or UI call are valid only during that call. The
  host copies plugin-provided data that it keeps.

## Events

Delivered to `on_event` on the main thread, only to plugins that subscribed. Peer messages are
delivered only while the local player is in a lobby, and a net slot that sends more than 128 W2R
messages per second has the excess dropped before any plugin sees them.

| Event | Payload | Capability | Fires |
|---|---|---|---|
| `W2R_EVT_LOBBY_ENTER` 1 | none | none | the local player enters a lobby |
| `W2R_EVT_LOBBY_LEAVE` 2 | none | none | the local player leaves a lobby |
| `W2R_EVT_LOBBY_PLAYER_JOIN` 3 | `W2rEvtPlayer` | none; `name` is empty without `chat.read` | a human appears in a lobby seat. The first look after the lobby opens reports everyone already there, the local player included. Looked at 4 times a second |
| `W2R_EVT_LOBBY_PLAYER_LEAVE` 4 | `W2rEvtPlayer` | same | a human's seat empties or its name changes |
| `W2R_EVT_CHAT_RECEIVED` 5 | `W2rEvtChat` | `chat.read` | a public line a lobby member or a match player said (whispers never reach plugins). Raised after the host's own ignore list; `net_slot` is the sender's net slot and `name` the sender. Lines are printable ASCII, at most 200 bytes |
| `W2R_EVT_PEER_MESSAGE` 6 | `W2rEvtPeerMessage` | `net.send` | a plugin message with this plugin's tag arrives |
| `W2R_EVT_MATCH_START` 7 | none | none | a match begins (the game resets its map-message slots, as wc2r-plus detects it); delivered before the game's own reset runs |
| `W2R_EVT_MATCH_END` 8 | `W2rEvtMatchEnd` | none; player names are empty without `chat.read` | the local player's `PlayerMatchResult` became non-zero (victory, defeat or leaving), once per match; fired from a host hook on `CheckMatchEnd` after the game's own function ran |
| `W2R_EVT_SETTINGS_CHANGED` 9 | none | none | the options screen stored new values for this plugin's declared settings (Apply or Save and Exit), once per apply |
| `W2R_EVT_SHUTDOWN` 10 | none | none | the game is exiting |
| `W2R_EVT_GAME_MODE` 11 | `W2rEvtGameMode` | none | the lobby's game modes changed (host choice, everyone's settings, or the host's message arrived), a recording is about to play, or playback or a match ended; `flags` bit 0 is Classic Balance, bit 2 is A* pathing, bit 1 says it is for a recording being played (replay, live watch), which is not a networked game (sent at every recording's start, with the recorded modes, and again without it when playback ends). Hosts only turn a mode on when every player has the mod and the plugin that declares it (for A* pathing the same build of it), so a plugin that gets the flag can rely on every machine having it |
| `W2R_EVT_EXTENSIONS` 17 | `W2rEvtExtensions` | none | the map extensions in force for the next match changed (see "Map extensions in force"); `ids` are the manifests' ids |

| `W2R_EVT_MAP_SECTION` 20 | `W2rEvtMapSection` | `game.sim` | draft: the game is loading a map that holds a section this plugin declared (see "Map sections") |
| `W2R_EVT_SIM_STEP` 21 | `W2rEvtSimStep` | `game.sim` | draft: the game ran one step of the simulation (see "The game step") |
| `W2R_EVT_TAB` 22 | `W2rEvtTab` | `ui.tabs` | draft: one of the plugin's Community tabs was shown or left (see "Community tabs") |

`subscribe` for an event whose capability is not approved returns `W2R_E_DENIED`. New events are
only added, with new ids.

## Peer messages

Plugins send through `peer_send`; the host builds the envelope:

```
[0]      0xE7            message type (unused by the base game)
[1..3]   'W' '2' 'R'     magic
[4]      'P'             subsystem: plugin message
[5..8]   tag             first 4 bytes of SHA-256 of the plugin id (UTF-8)
[9..]    payload         at most 960 bytes
```

- The tag is the same on every machine, so peers agree without negotiating. The host drops a
  message whose tag matches no loaded plugin. Two plugins with the same tag cannot both load
  (`E_TAG`).
- A plugin receives only messages carrying its own tag, only from peers that announced the
  handshake, and only while in a lobby. The sender slot is the one the transport reports, never one
  named inside a message.
- Subsystems `'H'`, `'M'` and `'L'` belong to the first-party handshake, map-sharing and
  lobby-settings features, which are compiled into the host rather than shipped as plugins: the
  handshake's roster is the host's own policy input and its fingerprint covers what the host
  loaded, so no plugin could provide it (peer-protocol.md). `'P'` is the only
  subsystem third-party plugins use.
- A whole message is at most 969 bytes, below the game's 989-byte limit for its reliable channel.
  Messages are removed from the stream before the game sees them, and the host never sends
  outside a lobby.

## Crash and unload contract

- Every call into a plugin runs under a host guard that contains panics and access violations. A
  plugin that faults is disabled for the rest of the session, and the reason is logged. The
  mechanism (settled by the Phase 2 spike, `crates/w2r-core/src/guard.rs`): a structured
  exception handling frame (`__try`/`__except` via `microseh`) outermost, with
  `std::panic::catch_unwind` inside it. A caught fault abandons the Rust frames between the
  handler and the faulting instruction without running destructors, so the guard owns no state
  that needs cleanup. Stack overflow is not recoverable.
- **Hooks on the same function chain.** Any number of hooks, the host's and plugins', may sit on one
  game function. The newest is outermost: the game calls its detour first, and its `original_out` leads
  to the next older detour (through a stub with the real function's calling convention), and the oldest
  one's leads to the game's code. Every detour must call its `original` to let the others, and the game,
  run; a detour that does not, cuts off every hook older than itself. A plugin that is disabled or
  unloaded leaves the chain without affecting the others. Patches that are not hooks (byte patches the
  host reserves) still conflict, and so do hooks that start at different addresses within 19 bytes.
- **Hook detours are outside this guard.** A detour installed with `hook_install` is called by the
  game, on whatever thread the game uses, not by the host. The host cannot wrap it, and the
  main-thread rule does not apply to it: a detour must be thread-safe and must not call host
  functions from a thread other than the main thread. A fault inside a detour can crash the game.
  This is part of why `hooks.raw` is shown as dangerous.
- When a plugin is disabled after a fault in one of its callbacks, the host also removes all of
  its hooks, cancels its event subscriptions and stops calling `on_ui`.
- A plugin must not unwind across the boundary. The Rust SDK catches panics; other languages must
  do the equivalent.
- `on_unload` is best effort and may be skipped after a fault. The host never relies on it to keep
  its own state consistent.
- The host cannot preempt a slow callback. It logs callbacks over 50 ms, and after 10 in a row the
  plugin manager shows the plugin's status as slow.

## Minimal plugin

```c
#include "w2r_abi.h"

static W2rStatus W2R_CALL on_load(const W2rHost *host) {
    W2rStr msg = {"hello", 5};
    return host->log(host->token, W2R_LOG_INFO, msg);
}
static const W2rPlugin kPlugin = {sizeof(W2rPlugin), on_load, 0, 0, 0};

W2R_EXPORT const W2rPlugin *W2R_CALL w2r_plugin_main(const W2rHost *host) {
    return host->abi_version >= 1 ? &kPlugin : 0;
}
```

This is compiled as part of `crates/w2r-abi/tests/abi_layout.c` by `bash tools/check_abi.sh`, which
also checks struct layout as C11, C++17 and, when a 32-bit toolchain is installed, 32-bit.

## Match end payload

`W2R_EVT_MATCH_END` carries a `W2rEvtMatchEnd` (a host that predates it sends NULL, so check). It
gives the local player's index, the number of game turns, whether the game flagged any turn as out
of sync (`W2R_MATCH_DESYNC`), the lobby's map name, and one `W2rMatchPlayer` per player who played
(humans and computers; step through the array by `player_size`, not `sizeof`). Per player:

- `flags`: `W2R_PLAYER_HUMAN`, `W2R_PLAYER_COMPUTER`, `W2R_PLAYER_LOCAL`.
- `result`: the game's own code, `W2R_RESULT_VICTORY` (3), `W2R_RESULT_DEFEAT` (2),
  `W2R_RESULT_NONE` (0, for a player whose result was never written, such as one who left or
  surrendered) or `W2R_RESULT_DRAW` (5); any other code is passed through.
- the tallies the game's results screen shows: units killed, buildings razed, units lost,
  buildings lost, and gold, lumber and oil mined.
- `name`: printable ASCII, empty without `chat.read`.

Every machine in the match sees the same simulation, so the tallies agree between players, but a
player who closed the game early may never raise the event. The event is raised once per match,
for the local player's own match end, not for a replay being watched.

## Game snapshot

`game_snapshot(token, W2rGameSnapshot *out)` (needs `game.read`; appended to the host table, check
`struct_size >= W2R_HOST_SNAPSHOT_SIZE`) fills in the match as the local player may know it. Set
`out->struct_size = sizeof(W2rGameSnapshot)` first. It returns `W2R_E_STATE` outside a match.

- `flags`: `W2R_SNAPSHOT_IN_MATCH`, `_PAUSED`, `_REPLAY` (a recording is playing), `_OBSERVER` (the
  local player is only watching).
- `game_ms` is the match clock, which stops while the game is paused; `turn` counts network turns.
- `local_player` is the player whose view is on screen (`W2R_NONE` if unknown).
- `players[0..player_count]` lists the humans and computers playing: index, `W2R_PLAYER_*` flags
  (human, computer, local, and `W2R_PLAYER_ALLY` for the local player's team), race (0 human,
  1 orc), lobby team, colour index, the result code (`W2R_RESULT_*`, non-zero once decided) and
  the resources.
- **Hidden values.** `gold`, `lumber`, `oil`, `food_used` and `food_cap` are -1 for a player who is
  not the local player or on the local player's team, unless the local player is only watching
  or a recording is playing. A plugin therefore learns nothing the game itself hides.
- `name` is empty without `chat.read` and is valid until the next `game_snapshot` call.

It costs a handful of memory reads; calling it once per second is fine, once per frame is not
needed. There is no event for changes.

## Hotkeys and commands

Two host functions, appended to the table (check `struct_size >= W2R_HOST_HOTKEY_SIZE` and
`W2R_HOST_COMMAND_SIZE`). Neither needs a capability, because the host decides what a plugin may
claim and the plugin only learns about the one key or command it asked for.

**`hotkey_register(token, combo, id)`** registers a key combination such as `"Ctrl+Alt+K"`,
`"Alt+F5"` or `"Ctrl+Shift+Insert"` (modifiers `Ctrl`, `Shift`, `Alt`; keys A to Z, 0 to 9, F1 to
F12, `Insert`, `Delete`, `Home`, `End`, `PageUp`, `PageDown`, the arrows, `Space`, `Tab`,
`Backtick`, `Minus`, `Equals`, `Comma`, `Period`, `Slash`; any case). When the game window has focus
and exactly those modifiers are down and the key goes down, the plugin gets `W2R_EVT_HOTKEY` with
`W2rEvtHotkey.id`, once per press, without subscribing.

- It must include Ctrl or Alt, or be an F key, so a hotkey never fires while someone types text.
- `W2R_E_INVALID`: not a combination, or no Ctrl/Alt and not an F key.
- `W2R_E_CONFLICT`: the host or the game uses it, or another plugin holds it. Reserved:
  `Alt+F`, `Alt+G`, `Alt+C`, `Ctrl+Shift+N`, `Ctrl+Shift+K`, `Ctrl+A/C/V/X/Z/Y`, `Alt+F4`,
  `Alt+Tab`, `Alt+0` to `Alt+9`, `F1`, `F10`, `F11`, `F12`.
- `W2R_E_LIMIT`: more than 8 hotkeys. A disabled plugin gives its keys up.
- The combination is also an entry of the hotkey service (below), under the plugin with the id
  `ctrl_alt_k` (the combination, lower case, `_` for `+`), the label `<plugin id>: Ctrl+Alt+K` and
  the category `Plugins`, flagged `W2R_HOTKEY_POLL`: the Hotkeys screen lists it, checks it for
  clashes and may rebind it, and then `W2R_EVT_HOTKEY` fires on the bound key (and alternate)
  instead. The plugin changes nothing. A plugin that wants its own label or category offers the
  action with `hotkey_offer` instead.

**`command_register(token, name, id)`** registers the chat command `/name`: 1 to 16 of `a-z`,
`0-9` and `-`, starting with a letter. When the player types it in the lobby or in a match chat
box, the line is taken from the box and not sent, and the plugin gets `W2R_EVT_COMMAND` with
`W2rEvtCommand.id` and `args`, the text after the name, trimmed, printable ASCII, at most 200
bytes. The name is matched case-insensitively.

- `W2R_E_INVALID`: not a valid name.
- `W2R_E_CONFLICT`: the host or the game uses it (`plugins`, `share`, `ignore`, `unignore`,
  `squelch`, `unsquelch`, `obs`, `g`, `w`, `r`, `reply`, `whisper`, `invite`, `report`, `away`,
  `dnd`, `me`, `mute`, `unmute`, `friend`, `unfriend`, `kick`, `ban`, `unban`, `help`, `motd`,
  `mod`, `gift`, `email`, `all`, `allies`, `team`) or another plugin holds it.
- `W2R_E_LIMIT`: more than 8 commands. Commands do not work in the Community chat tabs.

Registering the same combination or name with the same id twice is not an error.

## HUD text

`hud_text_set(token, key, text, place)` (appended; check `struct_size >= W2R_HOST_HUD_TEXT_SIZE`; no
capability) shows one line of text in the in-match HUD. `key` names the line (1 to 32 bytes) so the
plugin can change or remove it later; `text` is printable ASCII, at most 64 bytes, and an empty
`text` removes the line. `place` is one of:

| `place` | Where |
|---|---|
| `W2R_HUD_BOTTOM_RIGHT` (0) | above the APM counter and the clock, right aligned (the original place) |
| `W2R_HUD_TOP_LEFT` (1) | below the resource bar, left aligned |
| `W2R_HUD_TOP_RIGHT` (2) | below the resource bar, right aligned |
| `W2R_HUD_TOP_CENTER` (3) | below the resource bar, centred |

A plugin has at most 4 lines in all places together (`W2R_E_LIMIT` for a fifth); lines of different
plugins at one place are stacked in the order they were first set. Nothing is drawn outside a match
or while a recording plays, and a disabled plugin's lines are removed. Lua plugins use the same
store through `w2r.hud.text` (see the mod loader's `lua-plugins.md`).

## Units and orders

`units_query` and `order_issue` are appended to the host table (check `struct_size >=
W2R_HOST_UNITS_SIZE` and `W2R_HOST_ORDER_SIZE`). `game.control` is a new capability, shown in the
install prompt as giving orders to your units as if you had clicked, because a plugin that holds it
can automate play.

**`units_query(token, query, out, cap, total)`** (needs `game.read`) fills `out[0..cap]` with units
matching `W2rUnitQuery` and stores in `*total` how many matched (at most 256 are ever returned).
`owners` is a bit mask of players (bit 15 is neutral: gold mines, critters); 0 means any. `type` is
the game's unit type id or `W2R_NONE`. `flags_all` and `flags_none` select by `W2R_UNIT_BUILDING`,
`_WORKER`, `_SELECTED` (in the local player's selection), `_FINISHED` (a completed building) and
`_IDLE` (a unit whose order is stop or stand ground). Each `W2rUnit` has the slot `id`, the creation
`serial`, type, owner, current order, position in tiles, hit points and the mana byte (a building
under construction keeps its progress there).

- **What is listed.** Only units the local player may know about: its own, and those the game does
  not hide from it (the fog), so a plugin sees what the minimap would. When the local player only
  watches, or a recording plays, everything is listed. `W2R_E_STATE` outside a match.
- **Naming a unit.** Slots are reused at once when a unit dies, so `(id, serial)` together name
  one unit for ever; keep both.

**`order_issue(token, request)`** (needs `game.control`) gives an order to up to 12 of the local
player's own living units, exactly as if the player had selected them and clicked: it goes through
the game's command queue, so every machine in a networked game and the replay see it. The player's
selection is put back afterwards. The orders are `W2R_ORDER_STOP` (2), `_MOVE` (3), `_PATROL` (5),
`_FOLLOW` (6), `_ATTACK` (8; with a target unit attacks it, else attack-move to the tile), `_STAND`
(13, stand ground), `_HARVEST` (23), `_RETURN` (24) and `_REPAIR` (27). Follow, harvest and repair
need a target unit. Spells, building and producing are not available.

- `W2R_E_INVALID`: an order not in the list; a unit that is not named correctly (wrong serial), not
  alive, not the local player's, or named twice; a target that is not seen; no units or more than 12.
- `W2R_E_DENIED`: `game.control` was not approved, or the lobby's host switched plugin orders off
  (lobby capability "Plugin-given orders", `plugin_orders`).
- `W2R_E_STATE`: not in a match, or the local player only watches, or a recording plays.
- `W2R_E_RATE`: more than 8 orders in a second from this plugin; the call had no effect.

A plugin that gives orders changes what its player does, so the lobby host may want to forbid it
for fair games. The host's cog popup on the lobby screen switches it off for everyone in the lobby,
like the mod's other player aids. Orders given in a recording playback are refused.

## HTTP

`http_request(token, request)` (appended; check `struct_size >= W2R_HOST_HTTP_SIZE`; needs the
`net.http` capability) lets a plugin talk to a web service. It exists so that plugins can fetch
data, post results or reach their own server, and it is deliberately narrow:

- **Only the servers the manifest names.** `plugin.json` lists them in `net_hosts` (see
  manifest.md). The install prompt shows them ("Connects to"), so the player knows where the plugin
  can send anything, and a plugin that wants another server needs a new version and a new approval.
  The URL's host must be written exactly as one of those names; an IP address, `localhost`, a
  subdomain that is not listed, a user name (`user@host`) or a fragment is refused.
- **https on port 443 only**, no redirects (a redirect could lead to a server the player did not
  approve; a redirected request reports `W2R_HTTP_FAILED`), no cookies, no headers except a POST's
  content type (printable ASCII, at most 64 bytes; empty means `application/json`).
- **Sizes and rates.** URL at most 512 bytes, request body at most 16 KiB, answer at most 256 KiB
  (`W2R_HTTP_TOO_LARGE` past that). At most 4 requests in flight per plugin (`W2R_E_LIMIT`) and
  8 in all, and 30 a minute per plugin (`W2R_E_RATE`).
- **Asynchronous.** The call returns at once. The answer is delivered on the main thread as
  `W2R_EVT_HTTP_RESPONSE` with the `id` the plugin chose, without subscribing: `status` is the HTTP
  status (any status, including 404 and 500, is an answer) or 0 with `error` set when there was
  none. The body is valid only during the callback, so copy it.
- `W2R_E_INVALID` is returned for a bad URL, a host not in `net_hosts`, a bad method, a body on a
  GET, an oversized body, or an `id` that is already in flight.

The host never adds anything about the player to a request. What a plugin sends is up to the
plugin, so install only plugins you trust with the servers they name.

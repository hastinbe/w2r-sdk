# Services for plugins that change the simulation (draft)

**Draft for discussion.** Names, numbers and shapes can all change. Sections 1, 2 and 4 (the manifest entry,
map sections and the step) are built as a draft and seen working in the game: they are on the branch `map-sections`
(ABI 1.11.0), documented in `docs/abi.md` ("Map sections", "The game step") and `docs/manifest.md` there, with an example
plugin in `examples/map-section`. Sections 3 and 5 to 7 are not built. It follows the
conventions of [abi.md](abi.md): `__cdecl`, fixed-width C types, `host->token` first, status codes, fields only
appended and guarded by `struct_size`.

The first user is the map triggers engine ([map-triggers.md](map-triggers.md)), but nothing here is about
triggers. The aim: a plugin that changes the simulation needs no game internals of its own for loading its map
data, running each step, staying in sync, saving and replays.

## 1. What a plugin declares (manifest)

```json
{
  "affects_simulation": true,
  "capabilities": ["game.read", "game.sim", "hooks.raw"],
  "map_sections": [{"tag": "TRIG", "ver": 20, "max_bytes": 1048588}]
}
```

- SIM-01 `game.sim` is a new capability, shown as **dangerous**, valid only with `affects_simulation: true`.
  Every function in this document needs it. *(Built; the manager does not mark it dangerous yet.)*
- SIM-02 `map_sections` (optional, 1 to 4 entries) names the PUD section tags the plugin reads and the `VER`
  value that marks a map as needing it. `tag` is 4 bytes of `A-Z0-9 `, not a tag the game reads itself. `ver` is
  20 to 255. Two plugins may not claim the same `ver` or `tag`: the first to load keeps it, and the second is
  told in the log and gets none of its sections (as built; the first draft said neither loads). `max_bytes` is
  the largest section the host hands over (at most 4 MiB). *(Built.)*
- SIM-03 It is in the manifest, not a call, so the manager, the map browser and the lobby know which maps need
  which plugin without loading its DLL.
- `hooks.raw` stays for the game functions the plugin calls by symbol name (section 4).

## 2. Map sections

The host owns the game's section tables. The plugin replaces nothing.

```c
typedef struct W2rEvtMapSection {
    uint32_t struct_size;
    uint32_t flags;        /* reserved, 0; later W2R_MAP_* below */
    char     tag[4];
    uint32_t ver;          /* the file's VER value */
    const uint8_t *data;   /* the section's bytes; valid only during the event */
    uint32_t len;
} W2rEvtMapSection;

#define W2R_MAP_CHECK    1u  /* not built: check only, no match is starting (lobby pick, map browser) */
#define W2R_MAP_NETWORK  2u  /* not built: a networked match */
#define W2R_MAP_REPLAY   4u  /* not built: a recording is about to play */

/* event W2R_EVT_MAP_SECTION (20), payload W2rEvtMapSection, needs game.sim */
W2rStatus map_load_fail(void *token, W2rStr code, W2rStr detail);
```

**Changed from the first draft:** the section arrives as an **event**, not through a registered handler, and
the plugin refuses the map with a call made during the event instead of a return value. That is how the rest
of the ABI works (`W2R_EVT_MUSIC_ASK` is the same pattern: an event the plugin answers with a host call), it
reuses the host's guarded event delivery, and it needs one new host function instead of two.

- MAP-01 *(Built.)* The host accepts a `VER` that a loaded plugin declares, and stores the game's own newest
  value as the map version. A `VER` no plugin declares is refused as today. With no declaring plugin loaded the
  host changes nothing in the game.
- MAP-02 *(Built.)* When the game reads a map in full, the host finds each declared tag anywhere in the file
  and sends `W2R_EVT_MAP_SECTION` to the plugin that declared it, once a section, on the main thread, before
  the game reads the file. The data is the section body without the 8-byte tag and length.
- MAP-03 *(Built.)* Returning from the handler accepts. To refuse, the plugin calls `map_load_fail` from the
  handler with a short code (`bad_version`, 1 to 32 bytes of `a-z0-9_`) and a detail of at most 256 bytes (a
  JSON pointer, a sentence), which the host logs and shows to the player. A plugin that is not subscribed, is
  disabled or faults in the handler has not taken the map: the load is refused.
- MAP-04 *(Built.)* The host itself fails the load, without asking the plugin, when: the `VER` is declared but
  the section is missing; a declared tag is there twice; the section is over `max_bytes`. The game's own map
  check (map lists, lobby) fails such a map too.
- MAP-05 *(Built.)* A declared tag in a map with an ordinary `VER` is ignored and the plugin is not told: the
  map plays as a plain map. Only the `VER` turns the plugin on.
- MAP-06 *(Not built.)* `W2R_MAP_CHECK`: the host also sends the event when a host picks a map in a lobby and
  when the map browser opens a map's details, so a bad document is refused before a match starts. The plugin
  must keep no state from a check. Today the plugin is asked only at the load.
- MAP-07 *(Not built.)* A map whose `VER` no installed plugin declares shows in the map browser as "needs
  <plugin name>" when the catalog knows a plugin for it, and cannot be picked. The map list never hides it
  silently.
- MAP-08 *(Built for `TRIG` only.)* The map validator and lobby map transfer accept a `VER` 20 map with one
  framed `TRIG` section, and the transfer limit is 2 MiB (was 256 KiB). Other declared tags are not shared yet.
- MAP-09 *(Built.)* An accepted section is pending until `W2R_EVT_MATCH_START`: another section of the same map
  may still be refused, and the game's own load may fail.

## 3. Same plugin for everyone (lobby gate)

No plugin function; the host does this from the manifest.

- GATE-01 A map that needs a plugin makes the lobby require it. Each player's host reports the plugin id,
  version and the SHA-256 of the DLL **it loaded**. The game cannot start until all match.
- GATE-02 A player without it, or with another build, sees which plugin and version the lobby needs, with the
  manager's install offer. The host of the game sees who is not ready.
- GATE-03 Single player: no gate. The map runs when the plugin is installed and enabled.
- GATE-04 The gate stops accidental mismatches. It is not the security (a changed host can lie): that is the
  state digest (section 5), and for ranked games a list of official build hashes signed by the service.

## 4. The step

```c
typedef struct W2rEvtSimStep {
    uint32_t struct_size;
    uint32_t step;         /* steps of this match so far, this one included: 1 for the first */
    uint32_t cycle;        /* the game's own cycle counter after this step */
    uint32_t flags;        /* reserved, 0; later W2R_MAP_NETWORK, W2R_MAP_REPLAY */
    uint8_t  local_player; /* 0-7; for display only */
    uint8_t  reserved[3];
} W2rEvtSimStep;

/* event W2R_EVT_SIM_STEP (21), payload W2rEvtSimStep, needs game.sim */
```

**Changed from the first draft,** the same way as section 2: an event instead of a registered handler, and no
new host function at all. `cycle` is new.

- STEP-01 *(Built; seen in a single-player match only.)* The host sends the event once after each simulation
  step, after the game's own unit update. It should arrive on every machine for the same steps, and in a
  recording exactly as in the match; neither has been tried. Not while the game is paused, because the game
  runs no step then.
- STEP-07 *(Built.)* The handler runs on the main thread, like every other callback: the game runs its step
  there (seen in the game, build 3117: the same thread for plugin load, menu drawing and the steps, and a host
  call from the step succeeded). The plugin queues nothing and checks no thread.
- STEP-02 *(Seen.)* A step has no fixed length: one event is one step, and the rate depends on the game speed.
  At the default speed about 77 steps run in a second, far more often than StarCraft checks its triggers, so
  an engine picks its own trigger period by counting steps.
- STEP-03 *(Partly built.)* `step` starts at 1 with each match. It does not restart or resume when a save is
  loaded yet; a plugin that needs elapsed time will keep its own count in its saved state (section 6).
- STEP-08 *(Seen.)* `step` runs a few ahead of `cycle` (3 in the test): the first updates of a match leave the
  game's counter at 0. Count with `step`; use `cycle` only to compare with what game functions report.
- STEP-04 *(Built, changed.)* Subscribers are called in the order their plugins loaded (the first draft said
  plugin id order).
- STEP-05 Inside the handler the plugin may read and change synced game state through game functions and
  values found by symbol name (`symbol_lookup`, `symbol_address`). The names an engine needs (unit array,
  create, kill, remove, give, order, match result and so on) are listed with the answers to map-triggers.md §13.
  `local_player` is for display only: using it to decide game state breaks sync.
- STEP-06 *(Not enforced yet.)* `units_query`, `order_issue`, `peer_send` and `chat_send` must not be used from
  the handler (they are filtered by fog, go through the network, or differ between machines).
- STEP-09 *(Built.)* The host hooks the game's step only when a plugin with `game.sim` is loaded. If it cannot
  deliver a step (it is in the middle of another plugin call), the step is lost and an error is logged once;
  this has not been seen to happen.

## 5. State digest

```c
W2rStatus sim_digest(void *token, uint32_t step, uint32_t digest);
```

- DIG-01 The game's own sync check does not see a plugin's state. The plugin calls `sim_digest` from its step
  handler with a 32-bit digest of all its synced state, at least every 64 steps and at most once a step.
- DIG-02 The host compares digests for the same step across the players of a networked match. A difference ends
  the match as out of sync (`W2R_EVT_MATCH_END` with `W2R_MATCH_DESYNC`), naming the plugin and the step in the
  log.
- DIG-03 In a recording the host compares against the digests stored with it and warns on the first difference.

## 6. Saving

```c
typedef struct W2rSaveWriter W2rSaveWriter;   /* opaque, valid during the save callback */

typedef int32_t (W2R_CALL *W2rSaveFn)(void *user, W2rSaveWriter *out);
typedef int32_t (W2R_CALL *W2rLoadFn)(void *user, const uint8_t *data, uint32_t len);

W2rStatus save_handler(void *token, W2rSaveFn save, W2rLoadFn load, void *user);
W2rStatus save_write(void *token, W2rSaveWriter *out, const uint8_t *data, uint32_t len);
W2rStatus saving_allow(void *token, int32_t allow);
```

- SAVE-01 When the game writes a save (the player's or the autosave), the host calls `save`; the plugin writes
  its state with `save_write` (at most 4 MiB in total). The host stores it with the save, keyed by plugin id,
  with the SHA-256 of the game's save data.
- SAVE-02 When the game loads a save, the host calls `load` with that state after the game's own load and
  before the first step. A non-zero return fails the load with a message.
- SAVE-03 The host fails the load itself when the save was made with a plugin that is not installed, when the
  plugin's state is missing, or when the hash does not match. A match is never resumed without its plugin state.
- SAVE-04 `saving_allow(token, 0)` turns saving off for the current match, quietly: the save option is
  unavailable and the autosave writes nothing. It resets when the match ends. A plugin that registers no
  `save_handler` and runs on a map of its own gets this by default.
- SAVE-05 Facts for plugins: a load keeps every unit in its array slot; a unit's creation serial is not kept
  (after a load it is the slot plus 1). Save slots, not serials.

## 7. Recordings

No plugin function.

- REC-01 A recording stores, for each plugin with a map of its own in the match: id, version, DLL hash, and the
  map file's hash. Playback is refused without the plugin, and warns when the build differs.
- REC-02 The map section event and the step event both carry `W2R_MAP_REPLAY`. The plugin runs the
  same code as in the match and skips local display.

## 8. Open questions

| # | Question |
|---|---|
| 1 | (answered: the step runs on the main thread, STEP-07; checked in a single-player match, not yet in a networked one) |
| 2 | How the host carries digests between players during a match (its own channel, or with the game's turns), and how late a mismatch is found. |
| 3 | Where plugin save state lives: inside the game's save file if the game tolerates trailing data, else a file beside it. |
| 4 | Whether typed host functions (create unit, set match result) should replace symbol access for the common calls, so most engines need no `hooks.raw`. |
| 5 | One plugin, several `ver` values (format generations): allowed as built, and several tags may share one `ver`. Is one `ver` and a version inside the section the better habit? |
| 6 | Multiplayer saves: not covered. |
| 7 | Order of work: sections 1, 2 and 4 are done as a draft (single player); next a first engine on top of them, then 3 and 5 (multiplayer), then 6 and 7. |

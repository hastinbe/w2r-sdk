# Map section (example)

A native plugin that reads its own section from a map. **Draft:** the calls it uses (ABI 1.11.0,
core 2.315.0) are not released yet and may change.

What it shows:

- The manifest declares the section: `"map_sections": [{"tag": "TRIG", "ver": 20, "max_bytes": 1048588}]`,
  with the `game.sim` capability and `affects_simulation: true`. That is all it takes for the game to
  load a map whose `VER` is 20; without such a plugin the game refuses the map, as it always has.
- `on_load` checks `host->struct_size >= W2R_HOST_MAP_SECTIONS_SIZE` and subscribes to
  `W2R_EVT_MAP_SECTION`.
- When a `VER` 20 map loads, the handler gets the section's bytes, checks the 12-byte header
  ([map-triggers.md](../../docs/map-triggers.md)) and calls `map_load_fail(code, detail)` for a map it
  cannot run. The game then goes back to the title screen and shows the reason.

- It also subscribes to `W2R_EVT_SIM_STEP` and counts the steps of a match on a map it accepted, with a log
  line for the first step and every 500th. That event is where an engine checks its triggers.

The host has already refused a map whose section is missing, there twice or over `max_bytes`, so the
handler never sees those.

It runs nothing. A real engine would parse the document in the handler and keep the result.

## Build

```sh
cargo build --release --target i686-pc-windows-msvc
cargo test
```

Copy `target/i686-pc-windows-msvc/release/example_map_section.dll` and `plugin.json` into
`Saved Games\Warcraft2Remastered\w2r\plugins\example-map-section\` and enable it in the manager.

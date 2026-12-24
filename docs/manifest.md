# Plugin manifest (`plugin.json`)

Every plugin ships a `plugin.json` next to its entry, a DLL or, for a script plugin
(lua-plugins.md), a `.lua` file (see [layout.md](layout.md)). The manager
validates it at install and the host validates it again at load ([load-policy.md](load-policy.md)).
The rules below are normative; `tools/w2r_spec/manifest.py` is the executable reference and
`docs/vectors/manifest.json` holds the test vectors.

## Encoding and size

- UTF-8, no byte order mark, at most 65,536 bytes.
- Strict JSON: duplicate keys, `NaN`/`Infinity`, a BOM, invalid UTF-8, lone surrogates (`\ud800`
  without its pair, in a string or a key) and nesting deeper than **32** containers (the root object
  is depth 1) are all refused as `not_json` (`duplicate_key` for repeated keys). While parsing, the
  first problem met in document order wins; the surrogate and depth checks run after a successful
  parse. Every implementation must use these exact limits so results match.
- Every pattern below must match the **whole** string. A trailing newline is not accepted (use
  full-match semantics, not an end-of-line anchor).

## Example

```json
{
  "schema": 1,
  "id": "example-plugin",
  "name": "Example Plugin",
  "version": "1.2.0",
  "author": "someone",
  "description": "One sentence.",
  "entry": "example_plugin.dll",
  "abi": 1,
  "game_builds": ["1.0.2.2818"],
  "capabilities": ["game.read", "chat.read"],
  "affects_simulation": false,
  "dependencies": []
}
```

## Fields

Twelve fields are required and four are optional (`replaces`, `net_hosts`, `min_core` and `map_sections`, below). No other fields are allowed.

| Field | Type | Rule | Reason code |
|---|---|---|---|
| `schema` | integer | exactly `1`; any other value, type or a boolean is refused | `bad_schema` |
| `id` | string | `[a-z0-9][a-z0-9-]{1,62}[a-z0-9]` (3 to 64 characters) and not a Windows device name (`con`, `prn`, `aux`, `nul`, `com1`-`com9`, `lpt1`-`lpt9`) | `bad_id` |
| `name` | string | 1 to 64 bytes UTF-8, no control characters (U+0000-U+001F, U+007F) | `bad_string`, `too_long`, `bad_type` |
| `author` | string | same as `name` | same |
| `description` | string | 1 to 256 bytes, same character rule | same |
| `version` | string | SemVer 2.0.0 without build metadata (`1.2.0`, `2.0.0-beta.1`); no leading zeros; at most 64 bytes; major, minor and patch at most 4,294,967,295 | `bad_version` |
| `entry` | string | `[A-Za-z0-9_][A-Za-z0-9_.-]{0,59}\.(dll\|lua)`, no `..`, stem not a Windows device name; a `.lua` entry makes the plugin a script plugin, with the extra rules below | `bad_entry` |
| `abi` | integer | 1 to 4,294,967,295; the minimum ABI version the plugin needs | `bad_abi` |
| `game_builds` | array | 1 to 16 entries, each `a.b.c.d` or an inclusive range `a.b.c.d-w.x.y.z` | `bad_build`, `bad_type` |
| `capabilities` | array | duplicate-free subset of `game.read`, `chat.read`, `chat.write`, `net.send`, `hooks.raw`, `game.control`, `net.http`, `game.sim`, `ui.tabs` | `bad_capability`, `bad_type` |
| `affects_simulation` | boolean | must be a JSON boolean (`1` is refused) | `bad_type` |
| `dependencies` | array | at most 16 objects, see below | `bad_dependency`, `bad_type` |
| `replaces` | array | optional; same entries as `dependencies`, see below | `bad_replaces`, `bad_type` |
| `net_hosts` | array | optional; 1 to 4 distinct host names, present exactly when `capabilities` holds `net.http`, see below | `bad_net_hosts`, `bad_type` |
| `min_core` | string | optional; the oldest W2R Mod Loader core the plugin runs on, a plain `MAJOR.MINOR.PATCH` (no pre-release), see below | `bad_min_core`, `bad_type` |
| `map_sections` | array | optional, **draft**; 1 to 4 objects `{tag, ver, max_bytes}`, only with `game.sim`, see below | `bad_map_sections`, `bad_type` |
| (simulation) | | `game.sim` in `capabilities` with `affects_simulation: false` is refused; checked after the script rule | `bad_sim` |
| (script) | | a `.lua` entry with `affects_simulation: true`, or with a capability other than `chat.read`, `chat.write`, `game.read`, `game.control` or `net.http`, is refused; checked after `affects_simulation` | `bad_script` |

Notes:

- **`id`** is used to name folders and settings files (`plugins\<id>\`, `config\<id>.json`), so it
  is restricted to a path-safe set and may not be a Windows device name.
  It never reaches a path unchecked.
- **`entry`** is a plain file name inside the plugin's own folder. Separators, drive letters, UNC
  forms, a leading dot, `..` and Windows device names (`CON`, `PRN`, `AUX`, `NUL`, `COM1`-`COM9`,
  `LPT1`-`LPT9`, case-insensitive, with any extension) are refused. The suffix is exact and
  lowercase: `main.LUA`, `main.luac` and `main.lua.txt` are `bad_entry`.
- **Script plugins** (lua-plugins.md): for a `.lua` entry, `abi` is the script
  API version rather than the C ABI version, `capabilities` may hold only `chat.read`, `game.read`, `game.control` and
  `chat.write`, and `affects_simulation` must be `false`; a manifest that breaks either of the
  last two is `bad_script`. An unknown capability on a script is still `bad_capability`, and a
  non-boolean `affects_simulation` still `bad_type` (those checks come first).
- **`game_builds`**: each part is 1 to 5 digits. A range has min <= max, compared numerically
  component by component. Matching a running build against the list is defined in
  [load-policy.md](load-policy.md).
- **`capabilities`** lists only capabilities that need approval. The implicit capabilities
  (`log`, `settings`, `ui`, `fs.data`) are not listed; listing one is refused as unknown.
- **`dependencies`** entries are exactly `{"id": ..., "version_req": ...}`. `id` follows the id
  rule (device names included), is not the plugin's own id and does not repeat. `version_req` is 1
  to 4 comparators `(>=|<=|>|<|=)MAJOR.MINOR.PATCH` joined by `,` with no spaces, for example
  `>=1.0.0,<2.0.0`; numbers have no leading zeros and are at most 4,294,967,295.
- **`net_hosts`** (optional) names the servers a plugin with `net.http` may contact (abi.md,
  "HTTP"). It must be present, as an array of 1 to 4 distinct names, exactly when `capabilities`
  holds `net.http`: a plugin that asks to reach the internet must say where, and a list without the
  capability is a mistake; either mismatch, a bad name or a duplicate is `bad_net_hosts` (`bad_type`
  if it is not an array). A name is lowercase DNS labels of `a-z`, `0-9` and `-` (not starting or
  ending with `-`), at least two labels, each 1 to 63 bytes, at most 253 bytes in all, with a letter
  in the last label so an IP address never qualifies; no scheme, port, path or wildcard. The install
  prompt shows the names. It is checked last, after `replaces`.
- **`min_core`** (optional, absent means any core) is the oldest core of the mod that has what the
  plugin needs. A manager hides, and refuses to install or update to, a version whose `min_core` is
  above the installed core, and says which core it needs; the in-game host does not load such a
  plugin. A manager or core that predates the field sees an unknown field and skips the version, so
  the version is simply not offered to it. It is checked after `net_hosts`.
- **`map_sections`** (optional, **draft**: may change until the first plugin ships with it) names the map
  sections a plugin reads (abi.md, "Map sections"). Each entry is exactly `{"tag": ..., "ver": ...,
  "max_bytes": ...}`. `tag` is 4 characters of `A-Z`, `0-9` and space, not starting with a space, not one
  of the 21 tags the game reads itself (`TYPE`, `VER `, `DESC`, `OWNR`, `ERA `, `ERAX`, `DIM `, `UDTA`,
  `ALOW`, `UGRD`, `SIDE`, `SGLD`, `SLBR`, `SOIL`, `AIPL`, `SIGN`, `MTXM`, `SQM `, `OILM`, `REGM`, `UNIT`)
  and not repeated in the list. `ver` is the map `VER` value that asks for the section, an integer 20 to
  255 (several entries may share it). `max_bytes` is the largest section the host hands over, 1 to
  4,194,304. The list needs `game.sim` in `capabilities`; any mismatch is `bad_map_sections` (`bad_type`
  if it is not an array). It is checked last, after `min_core`. A core that predates the field sees an
  unknown field, so give such a plugin a `min_core`.
- **`game.sim`** (capability, **draft**) is for a plugin that changes the simulation through the host's
  services. It is valid only with `affects_simulation: true` (`bad_sim` otherwise) and never in a script
  plugin (`bad_script`).
- **`ui.tabs`** (capability, **draft**) lets a plugin add tabs to the Community screen (abi.md,
  "Community tabs"). Not for a script plugin (`bad_script`).
- **`replaces`** (optional, absent means none) lists plugins this one supersedes, for a rename, a
  merge or a successor. Entries have the same shape and rules as `dependencies` (`id`,
  `version_req`, at most 16, no repeats, not the plugin's own id), and an id may not appear in both
  lists. `version_req` says which versions of the old plugin are replaced, so a cap such as
  `<1.0.0` is written here, on the new plugin: a published plugin version never changes, so the
  old one cannot carry it. Any problem is `bad_replaces` (`bad_type` if it is not an array). The
  host skips a replaced plugin once its replacer has loaded (`E_REPLACED`,
  [load-policy.md](load-policy.md)), and the manager disables it when the replacer is installed
  enabled. A loader older than this field refuses the manifest as `unknown_field`.

## Reason codes

The first failing check wins, in this order: size, JSON syntax (`too_large`, `not_json`,
`duplicate_key`), top-level type (`not_object`), field set (`unknown_field`, `missing_field`),
then each field in the order of the table above (`bad_script` after `affects_simulation`, before
`dependencies`).

| Code | Meaning |
|---|---|
| `too_large` | more than 65,536 bytes |
| `not_json` | invalid UTF-8 or JSON, BOM, `NaN`, runaway nesting |
| `duplicate_key` | an object repeats a key |
| `not_object` | top level is not an object |
| `unknown_field` / `missing_field` | a required field is missing or one outside the sixteen is present |
| `bad_schema`, `bad_id`, `bad_version`, `bad_entry`, `bad_abi`, `bad_build`, `bad_capability`, `bad_dependency`, `bad_replaces`, `bad_net_hosts`, `bad_min_core`, `bad_map_sections` | that field violates its rule |
| `bad_sim` | `game.sim` without `affects_simulation: true` |
| `bad_script` | a `.lua` entry asks for a capability a script cannot use, or `affects_simulation: true` |
| `bad_type` | wrong JSON type for a container or boolean field |
| `bad_string` | empty, or contains a control character |
| `too_long` | string over its byte limit |

## Not checked here

- Whether dependencies exist, are enabled or form a cycle: load policy (`E_DEP`).
- Whether the running game build matches `game_builds`: load policy (`E_BUILD`).
- Entry hashes (the DLL's or the script's). The manifest carries none, so it cannot vouch for
  itself. The pin lives in `state.json` and the package hash in the [index](index.md).

## Test vectors

`docs/vectors/manifest.json` is a list of cases `{name, expect, manifest | raw[, pad]}`. Regenerate
with `python3 tools/gen_manifest_vectors.py`; run everything with `bash tools/run_all.sh`. Every
non-ok reason code has at least one vector. A Rust parser in Phase 4 must produce the same result
for every case.

# Setting up your PC to build and test plugins

This guide takes a Windows PC with nothing installed to the point where you can build a plugin
from this repository's public examples, install your build into Warcraft II Remastered and read
its log. It covers the machine only. The interface plugins talk to is in [abi.md](abi.md), and
[sharing-plugins.md](sharing-plugins.md) says what a plugin installed from a file may do.

The source of the plugins that W2R Mod Loader publishes is not public, so this guide does not use
it: everything here needs only this repository. How a finished plugin gets into the published
list is not settled yet; until it is, you can build, run and share your own plugin as a file.

## 1. Install the tools

### Git

Install [Git for Windows](https://git-scm.com/download/win). The defaults are fine. It also gives
you Git Bash, which the repository's shell scripts expect.

### Visual Studio Build Tools (the C++ linker)

Rust on Windows links with Microsoft's linker, which comes with the Build Tools. You do not need the
full Visual Studio IDE.

1. Download **Build Tools for Visual Studio** from <https://visualstudio.microsoft.com/downloads/>
   (under "Tools for Visual Studio").
2. In the installer tick the workload **Desktop development with C++** and install it.

If `C:` is short on space, the installer lets you pick another drive for the install location.

### Rust

Install Rust with `rustup` from <https://rustup.rs> (download `rustup-init.exe`, accept the defaults),
then open a **new** terminal so the new `PATH` is picked up, and check:

```
rustc --version
cargo --version
```

The plugin repository needs Rust 1.85 or newer (edition 2024). `rustup update` brings an older
install up to date.

### The 32-bit target

The game is a 32-bit program, so a plugin must be a 32-bit DLL. Your normal Rust host is 64-bit; add
the 32-bit target once:

```
rustup target add i686-pc-windows-msvc
```

Every plugin build below passes `--target i686-pc-windows-msvc`. A 64-bit DLL will not load: the
host reports a load error in its log.

### An editor

Anything works. [VS Code](https://code.visualstudio.com/) with the `rust-analyzer` extension is the
usual choice.

## 2. Get the code

Clone this repository:

```
git clone https://github.com/hastinbe/w2r-sdk
cd w2r-sdk
```

It holds the ABI header and crate (`crates/w2r-abi`), the format parsers, these docs and the
examples in `examples/`. Each example is a small plugin that builds on its own (it is not part of a
workspace) and depends on `crates/w2r-abi` by path, so keep the whole clone. To start your own
plugin, copy an example folder, rename the crate and the `id` in `plugin.json`, and adjust the
`path = "../../crates/w2r-abi"` line if you move it.

## 3. Build and test

From an example's folder (here `examples/overlay-draw`):

```
cargo build --release --target i686-pc-windows-msvc
cargo test
```

The first build compiles the dependencies and takes a few minutes; later builds are quick. The DLL
ends up in `target\i686-pc-windows-msvc\release\`, named after the crate's `[lib] name`
(`example_overlay.dll`).

`cargo test` runs on your normal 64-bit host, so it works without the game. Put your plugin's
decisions in plain Rust functions and test those; the `extern "C"` callbacks should be thin glue.

## 4. Try it in the game

Install the mod itself first: run the **W2R Mod Loader** app from the
[releases page](https://github.com/hastinbe/w2r-mod-loader-releases/releases) and click **Install the mod**.
Start the game once so the `w2r` folder exists.

Install your own build with the manager. The host only loads a plugin whose DLL hash and capabilities
are recorded by the manager, so copying a DLL into the plugins folder by hand does not work; going
through the manager records them for you.

1. **Close the game.** Plugins cannot be changed while it runs.
2. Put `plugin.json` and your DLL (`target\i686-pc-windows-msvc\release\<name>.dll`) in one folder.
3. Install that folder from a file. In the Mod Loader app, use **Install from file...** on the
   Installed tab and pick the folder. A native plugin needs
   **Allow native plugins (DLLs) from files** switched on in Settings first. On the command line:

   ```
   w2r-loader allow-native-files on
   w2r-loader install-file <that folder>
   ```

   It shows the plugin's capabilities and asks you to approve them, as for any plugin. A plugin that
   asks for `hooks.raw` also needs `--allow-hooks-raw` (and `--yes` to skip the questions). See
   [sharing-plugins.md](sharing-plugins.md) for what a plugin installed from a file may and may not do.

4. Start the game. The plugin is enabled after install. Switch it off and on in the Mod Loader's
   **Installed** tab, or with `w2r-loader disable <id>` and `w2r-loader enable <id>`.

To try a change: bump nothing, just rebuild and install again the same way. The
manager treats it as a reinstall of the same version and replaces the files. (A *published* version
is immutable, but your local installs are your own.)

To go back to the real thing, remove your build and install the published one:

```
w2r-loader remove <your-plugin-id>
```

### Reading the log

The host writes everything to `w2r.log` in the `w2r` folder, which is
`%USERPROFILE%\Saved Games\Warcraft2Remastered\w2r\logs\` by default (Windows may have moved Saved
Games; open it from the folder's properties if you are unsure). Open it while the game runs. Your
plugin's `log` calls appear with its id, and a plugin that fails to load, fails a check or faults is
named with the reason. A plugin that crashes inside the game is disabled by the host for the rest of
the session; the log says where.

Use the in-game plugin list (reached from the options screen) for plugins that draw settings with
the `W2rUi` calls. Plugin settings are stored in `config\<id>.json` and its own files in
`plugins\<id>\data\`.

### Multiplayer testing

Most features can be tried on your own in a custom game against the computer, but anything about
the lobby or other players needs a second machine, or a friend with the mod. A plugin that sets
`affects_simulation` is part of the session fingerprint, so everyone in the game must have the same
build of it; the lobby warns when they do not. Set it if your hooks change what the game simulates
(units, orders, rules); leave it off for screens, sounds, keys and other local changes.

## 5. Sharing your plugin

A plugin you built can be shared as a file: zip `plugin.json` and the DLL and send it. The person
installing it needs **Allow native plugins (DLLs) from files** switched on and approves the
capabilities as in step 4. Listing a plugin in the Mod Loader's Browse tab is a separate step whose
process is still to be decided.

## Troubleshooting

| Symptom | Likely cause and fix |
|---|---|
| `linker 'link.exe' not found` | The C++ build tools are not installed, or the terminal was opened before they were. Install the **Desktop development with C++** workload and open a new terminal. |
| `can't find crate for 'core'` / `target may not be installed` | Run `rustup target add i686-pc-windows-msvc`. |
| `rustup could not choose a version of cargo` | `rustup` is installed but has no toolchain: run `rustup default stable`. If you installed Rust to a non-default drive, make sure the `RUSTUP_HOME` and `CARGO_HOME` environment variables are set for every terminal you use, not only one. |
| `cargo` or `rustc` not found right after installing | Open a new terminal; `PATH` is only read at start. |
| `edition 2024 is unstable` / `requires rustc 1.85` | `rustup update`. |
| Install says `approval_needed` | Pass `--allow-hooks-raw` for a plugin that asks for `hooks.raw`. |
| Plugin does not appear in the game | It is disabled (check **Installed** or `w2r-loader list`), the game build is not in its manifest `game_builds`, or the log names the failure. |
| `E_HASH` in the log | The DLL on disk is not the one the manager recorded. Install again through the manager rather than copying files. |
| Plugin loads but a 64-bit DLL error appears | You built without `--target i686-pc-windows-msvc`. |
| The game or Battle.net refuses to start | Remove the mod (`Uninstall` in the app, or delete `version.dll` from the game's `x86` folder, restoring `version.dll.bak` if one is there) and check the log. |
| Antivirus quarantines the DLL | Unsigned native DLLs sometimes trip heuristics. Add an exclusion for your `target` folder and the `w2r` folder. |

## Keeping up to date

```
rustup update
git pull
```

now and then. When the mod loader's ABI changes, `crates/w2r-abi` changes with it; pull before you
start new work.

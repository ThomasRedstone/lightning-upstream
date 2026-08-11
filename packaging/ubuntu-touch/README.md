# Ubuntu Touch packaging spike

**Status: untested scaffold.** Nothing in this directory has been built or run.
It exists to remove the setup work from the first Clickable build so the spike
starts at "run one command and see what breaks" instead of "work out how click
packaging fits a Qt 6 CMake project".

## What this spike is for

Answering three questions, cheaply, before any porting work starts:

1. **Does the Rust staticlib cross-compile to arm64?** `matrix-sdk` pulls in
   `rustls`, `ring`/`aws-lc`, and SQLite. All should build for
   `aarch64-unknown-linux-gnu`; none of it has been tried.
2. **How big is the click with Qt 6 bundled?** Morph's Qt 6 click is ~300 MB,
   but that includes QtWebEngine. Lightning needs qtbase, qtdeclarative,
   qtmultimedia (+FFmpeg), qtsvg and qtwayland. If the answer is >250 MB this
   changes the plan — UBports have noted some devices lack room for both Qt 5
   and Qt 6 in the image.
3. **Does it launch under Lomiri at all?** Wayland QPA, OSK, and whether the
   window appears. Everything else (touch, layout, confinement) is downstream
   of this working once.

Explicitly **not** in scope: the app being fully usable on a phone. Expect
missing touch affordances and desktop-shaped popovers.

## Testing the convergent layout without a device

The layout work does not need a phone, and should be checked on desktop
first — a fault found by dragging a window is a fault you did not spend a
cross-compile cycle on.

```sh
nix develop -c ctest --test-dir build-rust -R form-factor-qml --output-on-failure
nix develop -c ./build-rust/matrix-client --backend=rust
```

Then drag the window narrower than 600 px. Expected:

- below 600 px the timeline is replaced by the room list; selecting a room
  swaps to the timeline; the room header grows a back arrow that returns
- every icon control grows from 34 to 44 px, and the message action bar's
  buttons from 28 to 44
- long-pressing a message opens the context menu (right-click still does too)
- the emoji and GIF pickers open as full-width bottom sheets with no resize
  grip, instead of popovers pinned to the composer
- Threads and Room Information take the whole pane as pages
- at 600 px and above nothing changes at all — that is the contract, and it
  is the thing most worth checking

Known-unverified in that list: whether `SplitView` hides a pane cleanly or
leaves a stray handle or gap. If something looks wrong at narrow width, that
is the first suspect. Second suspect: if icon buttons do not resize *live*
while dragging, QML is not capturing the dependency through the
`FormFactor.touch()` call, and the fix is to inline the conditional.

## State of the port

Done, all of it unbuilt and unrun:

- packaging scaffold (this directory) and Rust cross-compile plumbing
- `FormFactor` size classes; single-column shell with back navigation
- touch: long-press context menu, 44px targets, bottom sheets
- on-screen-keyboard inset on both content roots
- right-hand panels as pages on a narrow pane
- bridge-network labelling in the room list (`bridge-network-test` covers
  the logic properly — it is pure strings)

Not done, and why — none of these are avoidable by writing more code here:

- **Content Hub.** Seven files use `QtQuick.Dialogs.FileDialog`; a confined
  click app cannot browse the filesystem and must import/export through
  Content Hub peers instead. Whether a **Qt 6** Content Hub QML plugin
  exists on 24.04-2.x is unknown, and guessing at the API would produce
  something that compiles nowhere. Establish that first, on device.
- **Secret storage.** No Secret Service on Ubuntu Touch, so `SecretStore`
  falls back to plaintext QSettings. Per-app AppArmor isolation plus
  24.04-2.0 user-data encryption may make that acceptable, but it is a
  decision to take deliberately and document, not to inherit by fallback.
- **Notifications.** Requires either a push helper plus a Matrix push
  gateway, or an unconfined device-side daemon holding a sync. Which one
  depends on infrastructure that is not in this repository.
- **SMS.** No AppArmor policy group grants a click app telephony or ofono
  access, and `history` is vetted-only. Anything here runs outside the click
  system.
- **Flick scrolling.** Turned out to need nothing: the timeline's
  `WheelHandler` sets `acceptedDevices` to mouse and touchpad only, so
  `ListView`'s built-in touch flicking was never suppressed. Recorded here
  because it looks like an obvious gap and is not one.

## Running it

```sh
pip install --user 'clickable-ut>=8.9.0'   # 8.9.0 added ubuntu-touch-24.04-2.x
clickable build --arch arm64
```

Then, with a device on the same network / attached:

```sh
clickable install --arch arm64
clickable logs
```

## Things that will break, roughly in order

Work down this list; each one is expected.

1. **`cargo --offline` fails.** There are no vendored crates in `rust/` and the
   container's registry cache is empty. Configure with
   `-DLIGHTNING_CARGO_OFFLINE=OFF` (already set in `clickable.yaml`) so cargo
   may fetch, or run `cargo vendor` and commit a `.cargo/config.toml`.
2. **Rust cross-compile target missing.** `clickable.yaml` passes
   `-DLIGHTNING_RUST_TARGET=aarch64-unknown-linux-gnu`; the container needs
   `rustup target add aarch64-unknown-linux-gnu` and a linker
   (`CARGO_TARGET_AARCH64_UNKNOWN_LINUX_GNU_LINKER`). See `image_setup`.
3. **Qt 6 packages absent from the container.** `dependencies_target` lists
   the noble qt6 dev packages; names may be wrong. Fix them here.
4. **`install_lib` globs miss things.** The listed globs are a first guess.
   The reliable way to correct them is `ldd` on the built binary inside the
   container and add whatever resolves outside the click.
5. **QML modules and Qt plugins are not libraries.** They are copied by
   `install_data` and located at runtime by `launch.sh`. Expect
   "module MatrixClient is not installed" or a missing platform plugin on the
   first launch attempt and adjust the paths in `launch.sh`.
6. **`policy_version` may be wrong.** Set to 24.04 on the assumption it tracks
   the framework's Ubuntu release. Clickable will complain if not.
7. **App id.** `manifest.json` uses `lightning.thomasredstone` as a
   placeholder. Change it to the real OpenStore developer name before any
   attempt to publish; the id also determines the confined data directory, so
   changing it later orphans on-device data.

## What to record

For the spike to have been worth running, note:

- final `.click` size, and the size of the bundled Qt tree within it
- whether the binary starts, and the first fatal error if not
- `ldd` output for anything still resolving to the system
- battery/thermal behaviour if it does run (Rust SDK sync on a phone SoC is
  unmeasured)

## Not addressed here

Confinement work (Content Hub instead of `FileDialog`, secret storage),
notifications, and the convergent layout are all separate and larger. This
directory only proves the thing can be built and started.

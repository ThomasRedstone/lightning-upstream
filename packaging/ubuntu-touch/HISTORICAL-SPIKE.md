> Historical notes from the 2026-08-30 first-device spike and earlier predictions. This is not the current installation/support contract; see [README.md](README.md). Claims below are preserved as historical observations, not current validation.

# Ubuntu Touch packaging spike

**Status: RUNS ON A REAL FP4** (Ubuntu Touch 24.04-2.x, 2026-08-30). The spike
below was executed and all three questions are answered. The original
scaffold text is kept under it because its predictions were largely right
about *where* things would break, and wrong in instructive ways about *how*.

## Spike results (first device run, 2026-08-30)

1. **Does the Rust staticlib cross-compile to arm64?** YES — matrix-sdk
   0.18 with rustls and SQLite built for `aarch64-unknown-linux-gnu` inside
   the clickable container with no patches. The container's `/opt/rust` is
   root-owned and the build runs as the user, so `CARGO_HOME` must point
   into the build directory (see clickable.yaml).
2. **How big is the click with Qt 6 bundled?** **56 MB.** Not 250+. The
   **24.04-2.x** framework ships Qt **6.10.2** — the same version as a
   current desktop. The distinction matters and is the whole reason this
   is viable: plain 24.04 (the 1.x framework) is a Qt **5** platform, and
   Qt 6 arrived with 24.04-2.x. Targeting 1.x would not have worked at all — so `dependencies_target` resolved on the first guess
   (plus `qt6-base-private-dev`, which the optional GuiPrivate target hard-
   requires at CMake generate time once it is found at all).
3. **Does it launch under Lomiri?** YES — window, correct theming, correct
   layout, Maliit opens on field focus. The login form rendered pixel-right
   on first launch.

What the first run actually taught, in the order it bit:

- `install_data` values are destination **directories**. A value of
  `manifest.json` creates a *directory* named manifest.json; everything the
  manifest's hooks name by path installs to `.`.
- The apparmor `policy_version` must match the manifest's framework:
  `ubuntu-touch-24.04-2.x` -> **2404.2** (24.04-1.x -> 2404.1). A mismatch
  is reported only as "Invalid policy version" at install, and the app then
  dies at exec with `aa-exec: profile does not exist`.
- Confinement denies exec of host coreutils: `launch.sh` must be pure
  shell builtins (`readlink`/`dirname` died with Permission denied, exit
  126). `lomiri-app-launch` starts the app at the click root with
  `APP_DIR` set, which is all the path resolution needed.
- Lomiri RESIZES the window when Maliit opens, so an inset computed from
  `keyboardRectangle.height` shifts the whole UI off the top of the
  window. The inset must be the keyboard/window OVERLAP (see Main.qml),
  which is zero under a resizing compositor and the covered band under an
  overlaying one.
- The click-review lint bundled with clickable is stale (rejects Qt 6.10
  and the 24.04-2.x framework as unknown) and fails `clickable build` with
  exit 1 EVEN WHEN the click was written. Automation must test for the
  .click file, not the exit code.
- **Confinement scopes writes to the PACKAGE's directories, and
  lomiri-app-launch does NOT scope the XDG variables to match.** Measured
  on device: `XDG_DATA_HOME=/home/phablet/.local/share`, so Qt resolved
  AppDataLocation to `~/.local/share/MatrixClient/...`, AppArmor denied
  it, and the app reported "Rust SDK backend could not be initialised —
  Lightning could not create its local store". launch.sh now scopes
  XDG_DATA_HOME/CACHE_HOME/CONFIG_HOME to `$APP_ID`'s package, which
  fixes every writable path at once because they all resolve through
  QStandardPaths.
- The bundled click-review lint is stale in two ways: it rejects Qt 6.10
  and the 24.04-2.x framework, AND it raises `KeyError: '2404.2'` on the
  very policy version this framework REQUIRES. Build with
  `clickable build --skip-review`.
- Launching over ssh with `lomiri-app-launch` inherits a systemd user
  environment carrying no display variables (`systemctl --user
  show-environment` lists no QT_QPA/MIR/WAYLAND), so Qt loads the Mir
  client plugin and dies with "Failed to connect to server socket". That
  is an artefact of remote launching, NOT a packaging fault — launching
  from the app grid works. Worth knowing before chasing it as a bug.

## Turning on telemetry for a capture

The sender is compiled into device builds (`-DLIGHTNING_ENABLE_TELEMETRY=ON`
in clickable.yaml) and does nothing until it is switched on AND given an
endpoint. An app launched from the grid has no shell to export those from,
so `launch.sh` reads them from a file inside the app's own confined
config directory:

```sh
ssh phablet@<device> "mkdir -p ~/.config/lightning.thomasredstone && \
  printf 'LIGHTNING_TELEMETRY=1\nLIGHTNING_OTEL_ENDPOINT=http://127.0.0.1:4318\n' \
  > ~/.config/lightning.thomasredstone/telemetry.env"
```

Restart the app to pick it up; delete the file to stop. No file means no
telemetry, and so does a file this parser does not understand.

The launcher PARSES that file rather than sourcing it — `.` would execute
whatever it contains, and a diagnostic switch is not worth an
arbitrary-code path. Only the two keys above are honoured, the endpoint
must begin `http://` or `https://`, and everything else is ignored;
`read` is a builtin, which matters because the profile denies exec of
host coreutils. Verified against a fixture including a missing trailing
newline, a `file://` endpoint, and a line attempting to clobber `PATH`.

## Verified working on device (2026-08-30)

Signed in to a real Beeper account and syncing, with the store written to
`~/.local/share/lightning.thomasredstone/MatrixClient/matrix-client/<slug>/matrix-rust-sdk-store`.
The convergent layout, touch targets and bottom sheets all render; the
login form needed one runtime fix beyond the inset rule (see
qml/LoginScreen.qml): the keyboard has no close affordance on this
platform, so Enter now walks the form field to field and a drag dismisses
it, and the focused field scrolls clear of the keyboard.

What is still open is listed under "State of the port" below.

---

The original scaffold notes follow.

**Original status: untested scaffold.** Nothing in this directory has been built or run.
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
nix develop -c ./build-rust/lightning-matrix --backend=rust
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

Rebased onto upstream 0.10.1 (2026-10-13). Everything below was last seen
working on the Fairphone 4 BEFORE that rebase; the rebased tree has been
built, not yet run on the device.

Working on a real device (FP4, Ubuntu Touch 24.04-2.x):

- the click builds (Rust staticlib cross-compiled, Qt 6 from the framework)
  and launches from the app grid under Lomiri
- sign-in and sync against a live account (commits "Lightning signs in to
  Matrix on a Fairphone 4", 65676172, and the spike before it, 4ff62e97)
- secrets in signond (AccountsSSO), the one secure store a confined click
  can reach (e465cd7a); the libsecret probe fix that made the fallback
  visible is upstream
- the convergent shell: `FormFactor` size classes, single-column rooms /
  timeline with back navigation, two-page Settings, touch targets, long-press
  context menu, bottom sheets, keyboard overlap inset
- opt-in telemetry, switched on per device by a file, not a rebuild
  (83c6dbc1; see "Turning on telemetry" above)

Not done:

- **Content Hub.** A confined click cannot browse the filesystem; import and
  export must go through Content Hub peers. Upstream has since routed every
  chooser through one seam: 19 `NativeFileDialog` instances in 10 QML files,
  all backed by the C++ `FileChooser` (`app.files`). That is the one place a
  Content Hub backend would plug in, so the call sites need not change.
  Whether a **Qt 6** Content Hub binding exists on 24.04-2.x is still
  unknown; establish that on the device before writing it.
- **Notifications.** Needs either a push helper plus a Matrix push gateway,
  or an unconfined device-side daemon holding a sync. Depends on
  infrastructure that is not in this repository.
- **SMS.** No AppArmor policy group grants a click app telephony or ofono
  access, and `history` is vetted-only. Anything here runs outside the click
  system.
- **OAuth sign-in** without a browser the confined app can hand off to, and
  **calls** (no GStreamer in `dependencies_target`; the build takes the
  honest no-media refusal).
- **Flick scrolling** turned out to need nothing: the timeline's
  `WheelHandler` accepts only mouse and touchpad, so touch flicking was never
  suppressed. Recorded because it looks like a gap and is not one.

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

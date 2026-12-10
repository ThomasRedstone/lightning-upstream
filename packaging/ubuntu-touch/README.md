# Ubuntu Touch port

Unofficial UT packaging branch of Lightning. Upstream ownership, GPL licensing, canonical repository and release policies are unchanged; see [CONTRIBUTING.md](../../CONTRIBUTING.md). The public fork is a port proposal, not authority to publish upstream releases. The first FP4 run on Ubuntu Touch 24.04-2.x (2026-08-30) demonstrated a window, touch layout, keyboard and a real account syncing. That observation does not establish a current clean build, every-device support, secure-store operation, all media or Matrix interoperability. Original experiments are preserved in [HISTORICAL-SPIKE.md](HISTORICAL-SPIKE.md).

## Public build

From the exact port source revision, install Clickable >=8.9.0 and Docker on Linux; use the repository's `clickable.yaml`, `rust/Cargo.lock` and CMake files:

```sh
python3 -m pip install --user 'clickable-ut==8.9.0'
python3 tests/test-ubuntu-touch-launcher.py
clickable build --arch arm64
```

Public Qt/Ubuntu package archives, the Rust target and locked public crates are required; no personal fleet or private package credential is configured. Do not pass `--skip-review` or `--accept-review-errors` for a store click: current click-reviewers-tools (upstream master since October 2026) knows framework `ubuntu-touch-24.04-2.x` and policy 2404.2, so a reviewer that rejects the framework is stale and should be updated rather than skipped. Preserve the command exit code, inspect the generated click's manifest, ELF architecture/library closure, Qt plugins/QML, all bundled notices/source obligations and policy compatibility before installation. A present click alone is not a successful build. The target requires `ubuntu-touch-24.04-2.x` (Qt6), not the Qt5 1.x framework. Container/image and apt inputs are not fully snapshot/hash pinned, so this is an executable public path rather than a claimed byte-reproducible release.

Testing is proportional to scope under [CLAUDE.md](../../CLAUDE.md). A packaging release requires full applicable Rust and Rust/non-Rust CTest builds plus the device matrix below. Pure launcher tests use a fake executable and temporary HOME; they prove neither AppArmor nor real GUI/backend startup. Do not alter dependency locks incidentally. Build parallelism is capped at 18 jobs per current upstream guidance; lower it on smaller hosts.

## Credentials and accounts

Current `CMakeLists.txt` probes `libsignon-qt6` plus Qt6DBus. `SecretStore::createDefault` tries the desktop native store, then AccountsSSO/signond, then the explicit insecure QSettings fallback. The `accounts` policy group is already included in `lightning.apparmor`. Absence of freedesktop Secret Service therefore does not imply UT must use plaintext: signond support is implemented.

`SignonSecretStore::probe` currently checks a registered/activatable D-Bus service; this alone does not prove that the actual confined caller can store/read/delete credentials. Before real-account recommendation, use a synthetic account to verify storage, restart/read, migration from legacy settings, logout deletion, daemon unavailable/denied/timeout behavior and no destructive reset on failed reads. Inspect Settings → secret backend plus errors. If fallback is active, access tokens are plaintext in app settings; do not infer encryption from confinement or filesystem encryption. The current generic Settings remediation mentioning gnome-keyring/KWallet is desktop advice: UT needs signond and matching confinement/backend support, not a blind keyring installation. No core authentication behavior was changed as part of this packaging cleanup.

Per-app data/config/cache roots are set by `launch.sh` beneath `$HOME/.local/share/<package>`, `$HOME/.config/<package>` and `$HOME/.cache/<package>`; Matrix crypto/store data is separate from the system credential backend. Changing manifest package identity changes these paths and can orphan data. Preserve account/crypto state during upgrade; do not delete it to resolve a backend outage.

## Notifications

A confined click cannot call the freedesktop notification daemon, and Lomiri stops background apps, so the store build (`-DLIGHTNING_ENABLE_UBUNTU_TOUCH_PUSH=ON`) uses push. After the first sync the app asks `com.lomiri.PushNotifications` for a device token and registers a Matrix HTTP pusher with the UBports gateway (`https://push.ubports.com:5003/_matrix/push/v1/notify`) in `event_id_only` format, so the homeserver sends the gateway only room and event ids and unread counts, never message text or sender names. The click's `push` hook runs `bin/lightning-push-helper`, which turns each push into one card per room ("New message") plus the launcher badge; a push with no event (the room was read elsewhere) clears that room's card and updates the badge. What a card shows follows the existing notification preview settings: the app keeps `~/.local/share/lightning.thomasredstone/push-hints.json` with both preview levels and, wherever the applicable level is not Private, room names, so an ids-only push can still name the room without the gateway seeing it. With no hints file the card shows nothing personal. Settings > Notifications > "What the push service sees" (shown only in the click) switches the pusher to the full format, which gives the gateway the sender, room name and, outside encrypted rooms, the message text. Synapse deletes a device's pushers when its session is signed out.

## Installation, removal and telemetry

On a disposable compatible phone, inspect the artifact first, then `clickable install --arch arm64`. Start from the app grid. SSH launch may lack Wayland session variables and is not equivalent. Roll back using a preserved prior compatible click and account-data backup; confirm store schema compatibility before downgrade. Uninstall the click through the normal device package UI, preserve data unless explicitly requested, and remove any separately configured telemetry collector/opt-in file. This port does not install a root daemon or automatic OTA restore rule.

The store build (`clickable.yaml`) compiles the telemetry sender OUT (`-DLIGHTNING_ENABLE_TELEMETRY=OFF`) and also leaves out the development-only verification control (`-DLIGHTNING_ENABLE_DEV_VERIFICATION_CONTROL=OFF`). The rest of this paragraph applies only to a private diagnostic click built with telemetry switched ON: the sender then requires `LIGHTNING_TELEMETRY=1` and an endpoint. The launcher reads `telemetry.env` in the app config directory using a restricted parser (never sources shell code), recognizing LIGHTNING_TELEMETRY, LIGHTNING_OTEL_ENDPOINT and restricted RUST_LOG syntax. Only explicitly configure this for a reviewed diagnostic capture. A loopback endpoint may be a broker forwarding off-device; know its destination/retention before opting in. Remove the file and any externally supplied telemetry environment to disable. Never submit tokens, Matrix identities, private room contents or real device logs in a public fixture.

## Acceptance and unsupported features

Record source commit, click hash, device model, exact image/framework, credential backend and dated results for: install/launch, password and browser OAuth, tap/swipe typing and keyboard dismissal/orientation, sync, encrypted send/receive and restart, signond matrix above, suspend/reconnect, attachments through confined Content Hub, notifications, resource/battery behavior, upgrade/OTA and removal. Use upstream's real homeserver/Element/multi-device bars when claiming their interoperability.

Content Hub import/export, confined browser OAuth, push notifications and calls remain independent validation gates. Current target does not provide a tested GStreamer call-media stack; desktop calling support does not transfer automatically. Generic Qt FileDialog does not establish confined document access. Historic first-login success does not imply all login methods work. [Isolated host validation](VALIDATION-2026-10-13.md) records 12 relevant Qt suites
passing; complete Rust/non-Rust suites and real-device acceptance remain open.

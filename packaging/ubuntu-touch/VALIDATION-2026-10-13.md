# Isolated host validation — 2026-10-13

This records safe host evidence for the UT packaging proposal, not a release or
phone/Matrix interoperability acceptance. Source HEAD remained aa78f8ea57 and
all existing port work remained unstaged; no dependency lock, account, keyring,
network service, remote or deployed artifact was changed.

Host: Linux x86_64, Qt 6.10.2, GCC 15.2, CMake 4.2.1. A new cache build used
`ENABLE_RUST_SDK_BACKEND=OFF`, `BUILD_TESTING=ON`, `LIGHTNING_ENABLE_WEBRTC=OFF`,
and `LIGHTNING_DISABLE_CCACHE=ON`. Tests used private HOME/XDG data/cache roots,
offscreen QPA, and a deliberately absent session-bus socket; they did not access
the user's credential service or live Matrix accounts. No GUI application or
homeserver client was launched.

Executed CTest suites, 12 passed / 0 failed / 0 skipped:

- app-data-paths, portable-mode, portable-secret-store, rust-session-lifecycle,
  session-store-identity, session-diagnostics, cache-store-security: 151 Qt case
  invocations passed, 0 failed, 0 skipped.
- settings-session, account-registry, rust-timeline-ingest, timeline-model-diff,
  room-state-model: 175 Qt case invocations passed, 0 failed, 0 skipped.

These totals include Qt test init/cleanup invocations. The Rust-named suites
above test pure C++ policy/translation, not the compiled Rust SDK/FFI backend.
They establish account/storage namespace, synthetic lifecycle/state/room and
cache invariants only. They do not certify confined signond storage, target Qt
ABI, browser OAuth, Content Hub, notifications, encrypted send/receive or media.

The locked offline Nix shell was probed but began rebuilding uncached toolchain
inputs, so that task-owned probe was stopped and the installed host Qt environment
used instead. Existing `build/` and `build-rust/` were untouched. Full Rust tests,
Rust-enabled build/CTest, all remaining registered Qt suites, ARM64 Clickable
build, confinement/device and upstream live interoperability bars remain open.
Follow upstream CLAUDE.md before considering a packaging release.

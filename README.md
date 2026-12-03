# FH2-TheLapBoard

Native Windows FH2 mod that records completed Dunsfold Power Laps and sends
them to [The Lapboard](https://thelapboard.com). Development version 0.1.0;
not a published binary release.

## Requirements

- Windows x64 and the supported FH2 executable; instruction signatures are
  checked before enabling capture.
- FH2 Mod Platform 2.9.1 or newer, with API v11 or newer.
- TrackLoader 0.7.5 or newer (compatible 0.7.5 release candidates are accepted).
- [FH2_TopGearDLC](https://github.com/suderek22/FH2_TopGearDLC), exposing the
  Dunsfold single-lap event and its map-version manifest.
- If NitroSystem is loaded, its `NitroSystem.Control` v1 interface is required.

## Build and offline tests

Install Visual Studio C++ Build Tools with the Windows SDK. Obtain the
FH2 Mod Platform SDK separately; it is not vendored here. From this directory
in PowerShell:

```powershell
$env:FH2MOD_SDK = 'C:\path\to\fh2-mod-platform\include'
.\build.bat
.\test.bat
```

The build produces `build\TheLapBoard.dll`. The test runner covers capture,
names, timing, encoding, lifecycle, acknowledgement parsing and the bounded
queue using synthetic memory and fake senders. It makes no network requests
and does not need a database or hosting account.

## Install and use

Close the game before replacing a DLL. Copy `build\TheLapBoard.dll` into the
test/game runner's `fh2-mods` directory. Do not install the separate
TheLapBoard Trace diagnostic alongside it.

The **Power Lap uploads** setting defaults to On. It sends the raw in-game
nickname, car ID, official time, checkpoint positions/speeds, observed game
time/weather, aid status and runtime versions to the public leaderboard.
Turn it Off before a race to prevent capture; turning it Off during a run
rejects that unfinished run. There is no account or configured-name fallback.

Run the Dunsfold Power Lap offline. The mod requires world 10000, race track
10075, route 5075, event 90750, and HUD current/total laps equal to 1.
All 20 checkpoints must arrive in order, followed by the finish gate and the
separate official Best Lap result. Incomplete or inconsistent captures are
rejected rather than submitted.

## Behaviour and limitations

- Only single-lap Dunsfold Power Laps are supported. Bucket List submissions
  and multi-lap races are not implemented.
- Positions and speeds are captured at checkpoints only. No continuous
  driving line is recorded; the website labels its smoothed line as estimated.
- Nitro is blocked by a best-effort request while recording. The mod releases
  only its own request on finish, abort or restart. A request does not prove
  successful blocking or non-use; loaded aid usage remains explicitly unknown.
- The HTTPS sender verifies certificates, refuses redirects and bounds
  request/response sizes. Only HTTP 200 with the exact `saved` or `unchanged`
  acknowledgement is accepted. Queue acceptance alone is not success.
- The volatile queue holds at most four outstanding requests/results, has
  preallocated slots, and reports allocation failures. There is no disk queue
  or automatic retry. Abrupt game termination can lose pending requests.
- Game reads stay on the observed callback thread; the worker receives only
  copied JSON. Shutdown stops new submissions and waits for active result
  callbacks before destroying the queue.
- This is telemetry, not anti-cheat attestation. No client-side secret can
  prove that data from a modified game is genuine.

The preceding development build was live-tested through native capture,
HTTPS submission and leaderboard retrieval with two different cars. Both
stored all 20 checkpoint samples and displayed five splits and an estimated
line. An exact replay retained the existing best, and a stored lap survived
an application restart. Queue allocation-failure handling is covered by
offline tests; the publication-only hardening changes have not yet received
another live game test.

## Repository boundary

This repository contains the native DLL source and offline unit tests only.
Website/server source, hosting/deployment files, database configuration and
dumps, live-connection probes, diagnostic traces, logs, binaries, credentials
and keys are excluded. The public HTTPS destination is necessary runtime
code, not a private database connection.

Licensed under the repository's existing GNU GPL v3 license; see `LICENSE`.

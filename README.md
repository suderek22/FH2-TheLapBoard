# FH2-TheLapBoard

Native Windows FH2 mod that records completed single-lap races and sends
them to [The Lapboard](https://thelapboard.com). Production version: 0.2.0.
Preview release candidate: **0.2.0-rc.1**, for the isolated preview service only.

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
names, timing, encoding, lifecycle, startup waiting, acknowledgement parsing and the bounded
queue using synthetic memory and fake senders. It makes no network requests
and does not need a database or hosting account.

To build the TLB3 preview separately, set `FH2MOD_SDK` to an API 13 SDK
(platform 2.9.4 with `car_info`), then run `.\build.bat preview`.
It produces `build\preview\TheLapBoard.dll` without changing the production
build. `version.h` supplies the mod/resource version and the version used by
each transport's HTTP user agent. The preview DLL is marked prerelease in
Windows file properties. The preview has its own mod identity and its **Preview Power Lap uploads**
setting defaults to Off. It refuses to enable capture if the live uploader or
wheel probe is loaded and sends TLB3 only to the fixed `/preview/lapboard/v3/laps`
endpoint.
Enabling the setting sends real player telemetry to that endpoint.

Both builds compare 43 observed physics-part IDs and wheel style against
runtime stock baselines; missing, conflicting or changing observations reject
the lap. There are no exceptions for cosmetic parts: changed bumpers or wheels
count as modified. The tester accepted the stock/modified gameplay checks,
including additional checks after the modded-car report was resolved as an
upload-setting mistake. This does not establish coverage of every upgrade or
mod combination, and **tuning is not checked in v0.2.0**. Production and
preview accept single-lap races in environment 10000 and send their actual
track and event IDs; the website decides which events it supports.

## Install and use

### Production v0.2.0

Close the game before replacing a DLL. Copy `build\TheLapBoard.dll` into the
test/game runner's `fh2-mods` directory. Do not install the separate
TheLapBoard Trace diagnostic alongside it.
Capture becomes available after all mods finish initializing; slow loading may
produce a waiting message in the platform log.

The **Power Lap uploads** setting defaults to On. It sends TLB2 to the fixed
`/lapboard/v2/laps` endpoint with the live `TheLapBoard/0.2.0` user agent.
Payloads include the observed stock/modified status (`carMod`) and
`altCarId: null`, as well as the actual environment, track and event IDs.
The mod sends the raw in-game nickname, car ID, official time, checkpoint
positions/speeds, observed game time/weather, aid status and runtime versions.
Turn it Off before a race to prevent capture; turning it Off during a run
rejects that unfinished run. There is no account or configured-name fallback.

Run supported environment 10000 events offline. The race must have positive
track and event IDs, a nonnegative route, and HUD current/total laps equal to
1; the receiver decides which events it accepts. All 20 checkpoints must
arrive in order, followed by the finish gate and the separate official Best
Lap result. Incomplete or inconsistent captures are rejected rather than
submitted.
The current live policy accepts environment 10000, runtime track 10075 and
event 90750 (the Dunsfold Power Lap).

### Preview v0.2.0-rc.1

Close the test game before replacing a DLL. Use `build\preview\TheLapBoard.dll`,
renamed to `TheLapBoardPreview.dll`, or the identically named DLL in the
preview release package. Copy it into the test runner's `fh2-mods` directory.
Do not install a second copy under another filename. Disable the production
uploader, trace diagnostic and wheel probe before starting the preview.
Enable **Preview Power Lap uploads** for each new game process before a race;
it deliberately starts Off.

TLB3 includes the runtime environment, track and event, `carMod` (0 for observed
stock parts, 1 for modified), the runtime car ID and the platform car pack's
`source_id` as `altCarId` (or null if none is reported). The preview requires
platform API 13 and rejects laps if the active car lookup fails. The receiver
uses the source ID as the catalog and leaderboard identity when present, and
rejects unknown catalog IDs. The platform reports malformed pack source IDs as
zero, indistinguishable from an absent source ID; pack authors must verify them.
The receiver independently
retains the player's best per car on All Cars and Stock Cars. A slower stock
lap can improve Stock Cars without replacing a faster modified All Cars lap.
Historical laps with unknown modification status are not treated as stock.
Both websites default to Stock Cars. Existing production TLB1 times remain
on All Cars; their modification status is unknown, so Stock Cars starts empty
and is populated by verified v0.2.0 submissions. The production receiver keeps
the v1 endpoint for older clients without treating their laps as stock.

## Behaviour and limitations

- Only single-lap races in environment 10000 are supported. Bucket List
  submissions and multi-lap races are not implemented.
- Positions and speeds are captured at checkpoints only. No continuous
  driving line is recorded; the website labels its smoothed line as estimated.
- Nitro is blocked by a best-effort request while recording. The mod releases
  only its own request on finish, abort or restart. A request does not prove
  successful blocking or non-use; loaded aid usage remains explicitly unknown.
- The HTTPS sender verifies certificates, refuses redirects and bounds
  request/response sizes. Only HTTP 200 with the exact `saved` or `unchanged`
  acknowledgement is accepted. Queue acceptance alone is not success.
  For HTTP errors, a bounded, single-line receiver validation message is
  included in the platform log when the receiver provides one.
- The volatile queue holds at most four outstanding requests/results, has
  preallocated slots, and reports allocation failures. There is no disk queue
  or automatic retry. Abrupt game termination can lose pending requests.
- Game reads stay on the observed callback thread; the worker receives only
  copied JSON. Shutdown stops new submissions and waits for active result
  callbacks before destroying the queue.
- This is telemetry, not anti-cheat attestation. No client-side secret can
  prove that data from a modified game is genuine.

The startup-wait fix has been live-tested with successful lap uploads.
Earlier tests also verified checkpoint storage, five splits, the estimated
line, retaining existing bests, and persistence across an application restart.
Preview validation additionally covered independent stock/general bests and
all four Discord notification types with an isolated test application.
Local HTTP receiver/native-log simulations verified rejection feedback for
an unknown car, unsupported track and TrackLoader older than 0.7.5. The minimum
version is for TrackLoader; the receiver does not enforce a map-version minimum.
The RC metadata/transport changes passed offline tests; this RC has not been
loaded in-game. The production TLB2 build has not been validated in-game.

## Repository boundary

This repository contains the native DLL source and offline unit tests only.
Website/server source, hosting/deployment files, database configuration and
dumps, live-connection probes, diagnostic traces, logs, binaries, credentials
and keys are excluded. The public HTTPS destination is necessary runtime
code, not a private database connection.

Licensed under the repository's existing GNU GPL v3 license; see `LICENSE`.

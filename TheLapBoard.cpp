#include "fh2mod.h"
#include "game_name.h"
#include "game_time.h"
#include "lap_display.h"
#include "race_lifecycle.h"
#include "startup_wait.h"
#include "stock_parts.h"
#include "submission.h"
#include "upload_ack.h"
#include "version.h"
#include <Windows.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace {
constexpr char kVersion[] = TLB_VERSION_TEXT;
constexpr uintptr_t kTrackManager = 0x365ad70;
const FH2ModApi* g_api = nullptr;
FH2Mod* g_mod = nullptr;
uintptr_t g_base = 0;
std::atomic<DWORD> g_gameThread{0};
std::atomic<bool> g_invalid{false}, g_stopping{false};
#ifdef THELAPBOARD_PREVIEW
std::atomic<bool> g_enabled{false};
#else
std::atomic<bool> g_enabled{true};
#endif
lapboard::StockPartBaselines g_stockParts;
std::atomic<unsigned> g_stockErrors{0};
std::atomic<bool> g_stockFailed{false};
std::atomic<bool> g_cleanupRequested{false};
std::atomic<unsigned> g_submitting{0};
HANDLE g_stop = nullptr;
std::atomic<lapboard::UploadQueue*> g_queue{nullptr};
lapboard::SubmissionMetadata g_metadata{};

struct Run {
    lapboard::RaceLifecycle flow;
    lapboard::CaptureSession capture;
    lapboard::SubmissionMetadata metadata{};
    uintptr_t entity = 0, clock = 0;
    std::uint64_t participant = 0, hudTick = 0;
    bool singleLap = false, metadataKnown = false;
    lapboard::RaceIdentity identity{};
    lapboard::RacePartTracker parts;
    bool partsError = false;
};
Run* g_run = nullptr;
using StateFn = uintptr_t (*)(void*);
using DestroyFn = void (*)(void*);
StateFn g_start = nullptr, g_world = nullptr, g_race = nullptr;
DestroyFn g_destroy = nullptr;

void log(const char* message) { g_api->log(g_mod, message); }

bool read(uintptr_t address, void* output, size_t size) {
    SIZE_T count = 0;
    return address >= 0x10000 && size &&
        address <= (std::numeric_limits<uintptr_t>::max)() - (size - 1) &&
        ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address),
                          output, size, &count) && count == size;
}

template<typename T>
bool field(uintptr_t owner, uintptr_t offset, T& output) {
    return owner >= 0x10000 &&
        owner <= (std::numeric_limits<uintptr_t>::max)() - offset - (sizeof(T) - 1) &&
        read(owner + offset, &output, sizeof output);
}

void abortRun(const char* reason) {
    if (g_run->flow.Active()) log(reason);
    g_run->capture.Abort();
    g_run->flow.AbortRun();
    g_run->entity = g_run->clock = 0;
    g_run->participant = g_run->hudTick = 0;
    g_run->singleLap = g_run->metadataKnown = false;
    g_run->metadata = {};
    g_run->parts.End();
    g_run->partsError = false;
}

void stockParts(FH2Context* ctx, void*) try {
    if (!ctx || g_stopping.load(std::memory_order_acquire)) return;
    const auto car = static_cast<std::int32_t>(ctx->rsi);
    if (car <= 0) return;
    lapboard::PartSnapshot snapshot{};
    snapshot.carId = static_cast<std::uint32_t>(car);
    const bool readOk = lapboard::ReadStockParts(static_cast<uintptr_t>(ctx->r13),
                                                  snapshot.carId, read, snapshot);
    const auto result = g_stockParts.Observe(snapshot);
    if (!readOk || result != lapboard::BaselineResult::Stored) {
        const auto count = g_stockErrors.fetch_add(1, std::memory_order_relaxed);
        if (count < 10) {
            char message[160];
            std::snprintf(message, sizeof message,
                          "error: stock baseline unavailable or conflicting for car_id=%d", car);
            log(message);
        } else if (count == 10) {
            log("error: further stock baseline errors suppressed");
        }
    }
} catch (const std::system_error&) {
    g_stockFailed.store(true, std::memory_order_release);
    log("error: stock baseline synchronization failed; laps disabled");
}

bool observeParts() {
    if (g_run->partsError) return false;
    lapboard::PartSnapshot snapshot{};
    uintptr_t table = 0, token = 0;
    std::int32_t kind = -1;
    const auto entity = g_run->entity;
    const auto participant = g_run->participant;
    if (!field(entity, 0, table) || table != g_base + 0x2c5cb80 ||
        !field(entity, 0x4d08, kind) || kind != 0 ||
        !field(g_run->clock, 0x18, token) || token != entity ||
        !lapboard::ReadFittedParts(entity, participant, read, snapshot) ||
        !field(g_run->clock, 0x18, token) || token != entity ||
        !g_run->parts.Observe(entity, participant, snapshot)) {
        g_run->parts.Reject();
        g_run->partsError = true;
        log("error: player parts changed or could not be verified; lap rejected");
        return false;
    }
    return true;
}

bool gameThread() {
    if (g_stopping.load()) {
        if (g_gameThread.load(std::memory_order_relaxed) == GetCurrentThreadId() &&
            g_cleanupRequested.exchange(false, std::memory_order_acq_rel)) {
            abortRun("error: uploader stopped; active lap aborted");
            g_run->flow.LeaveWorld();
        }
        return false;
    }
    if (!g_queue.load(std::memory_order_acquire)) return false;
    DWORD expected = 0;
    const DWORD current = GetCurrentThreadId();
    g_gameThread.compare_exchange_strong(expected, current, std::memory_order_relaxed);
    if (g_gameThread.load(std::memory_order_relaxed) != current) {
        g_invalid.store(true, std::memory_order_release);
        return false;
    }
    if (g_invalid.exchange(false, std::memory_order_acq_rel)) {
        abortRun("error: race callbacks changed threads; lap rejected");
        g_run->flow.LeaveWorld();
    }
    return true;
}

bool targetWorld() {
    uintptr_t manager = 0, after = 0;
    int32_t fields[4]{};
    return field(g_base, kTrackManager, manager) && field(manager, 8, fields) &&
        field(g_base, kTrackManager, after) && manager == after &&
        fields[0] == 10000 && fields[1] == 10000 && fields[3] == 0;
}

lapboard::ModState barrelState() {
    const bool loaded = g_api->mod_version("Do A Barrel Roll") != nullptr;
    return {true, loaded, !loaded, false};
}

bool observeMods() {
    if (!g_enabled.load(std::memory_order_acquire) || g_api->playing_online() ||
        !targetWorld() ||
        !g_run->capture.ObserveMods(true, g_api->mod_version("NitroSystem") != nullptr, barrelState())) {
        abortRun("error: event, enabled state or driving-mod state changed; lap rejected");
        return false;
    }
    return true;
}

bool lapCount(uintptr_t hud, uintptr_t offset, std::uint32_t& value) {
    uintptr_t model = 0, object = 0, text = 0, after = 0;
    std::uint32_t length = 0, afterLength = 0;
    wchar_t characters[5]{}, afterCharacters[5]{};
    if (!field(hud, 0xd0, model) || !field(model, offset, object) ||
        !field(object, 0x28, text) || !field(object, 0x30, length) || !length || length > 5 ||
        !read(text, characters, length * sizeof(wchar_t)) ||
        !read(text, afterCharacters, length * sizeof(wchar_t)) ||
        std::memcmp(characters, afterCharacters, length * sizeof(wchar_t)) ||
        !field(object, 0x30, afterLength) || length != afterLength ||
        !field(object, 0x28, after) || text != after ||
        !field(model, offset, after) || object != after ||
        !field(hud, 0xd0, after) || model != after) return false;
    return lapboard::ParseLapDisplay(characters, length, value);
}

bool environment(std::string& output) {
    uintptr_t root = 0, manager = 0, simulation = 0, weather = 0, after = 0;
    float atmosphere = 0, environmentValue = 0, rain = 0;
    if (!field(g_base, 0x34aba60, root) || !field(root, 0x48, manager) ||
        !field(manager, 0x98, simulation) || !field(simulation, 0x488, weather) ||
        !field(weather, 8, atmosphere) || !field(weather, 0x18, environmentValue) ||
        !field(weather, 0x5c, rain) ||
        !std::isfinite(atmosphere) || atmosphere < 0 || atmosphere > 1 ||
        !std::isfinite(environmentValue) || environmentValue < 0 || environmentValue > 1 ||
        !std::isfinite(rain) || rain < 0 || rain > 1 ||
        !field(g_base, 0x34aba60, after) || root != after ||
        !field(root, 0x48, after) || manager != after ||
        !field(manager, 0x98, after) || simulation != after ||
        !field(simulation, 0x488, after) || weather != after) return false;
    std::ostringstream label;
    label.exceptions(std::ios::badbit | std::ios::failbit);
    label.imbue(std::locale::classic());
    label << std::fixed << std::setprecision(3) << "Observed atmosphere=" << atmosphere
          << "; environment=" << environmentValue << "; rain=" << rain;
    output = label.str();
    return true;
}

bool captureMetadata() {
    unsigned seconds = 0;
    std::string weather;
    if (!lapboard::ReadGameTime(g_base, read, seconds) || !environment(weather)) return false;
    char time[16];
    std::snprintf(time, sizeof time, "%02u:%02u:%02u",
                  seconds / 3600, seconds / 60 % 60, seconds % 60);
    g_run->metadata = g_metadata;
    g_run->metadata.gameTime = time;
    g_run->metadata.weatherPreset = std::move(weather);
    g_run->metadataKnown = true;
    return true;
}

void raceOptions(FH2Context* ctx, void*) {
    if (!gameThread() || !ctx) return;
    abortRun("race setup changed; previous capture aborted");
    int32_t event = 0, track = 0, route = 0;
    const bool identified = targetWorld() && field(static_cast<uintptr_t>(ctx->r13), 0xb0, event) &&
        field(static_cast<uintptr_t>(ctx->rbx), 0x128, track) &&
        field(static_cast<uintptr_t>(ctx->rbx), 0x148, route);
    const bool target = identified && event > 0 && track > 0 && route >= 0;
    g_run->identity = target ? lapboard::RaceIdentity{10000, track, route, event}
                             : lapboard::RaceIdentity{};
    g_run->flow.Setup(target);
    if (target) {
        log("Power Lap race setup identified; waiting for race mode and start");
    }
}

uintptr_t raceMode(void* self) {
    const auto result = g_race(self);
    if (gameThread()) g_run->flow.EnterRace();
    return result;
}

uintptr_t openWorld(void* self) {
    if (gameThread()) {
        abortRun("return to free roam; unfinished capture aborted");
        g_run->flow.LeaveWorld();
    }
    return g_world(self);
}

uintptr_t startRace(void* self) {
    if (gameThread()) {
        abortRun("race restarted; previous capture aborted");
        if (g_run->flow.Start()) {
            if (!g_enabled.load(std::memory_order_acquire) || g_api->playing_online() || !targetWorld()) {
                abortRun("Power Lap capture disabled or unavailable in this world/session");
            } else {
                const bool nitro = g_api->mod_version("NitroSystem") != nullptr;
                const void* control = nitro ? g_api->get_interface("NitroSystem.Control", 1) : nullptr;
                const auto result = g_run->capture.BeginTlb2(g_run->identity,
                    true, nitro, control, barrelState());
                if (result != lapboard::CaptureStart::Started)
                    abortRun("error: Nitro control is unavailable; Power Lap rejected");
                else {
                    g_run->parts.Begin();
                    log("Power Lap capture started; checkpoint-only telemetry");
                }
            }
        }
    }
    return g_start(self);
}

void hud(FH2Context* ctx, void*) {
    if (!gameThread() || !ctx || !g_run->flow.Recording()) return;
    uintptr_t entity = 0, clock = 0, table = 0, after = 0;
    std::uint64_t token = 0, participant = 0;
    int32_t kind = -1;
    std::uint32_t current = 0, total = 0;
    const auto view = static_cast<uintptr_t>(ctx->rbx);
    if (!field(view, 0x98, entity) || !field(view, 0xa8, clock) ||
        !field(clock, 0x18, token) || token != entity ||
        !field(entity, 0, table) || table != g_base + 0x2c5cb80 ||
        !field(entity, 0x4d08, kind) || kind != 0 ||
        !field(entity, 0x344, participant) || !participant ||
        !field(clock, 0, table) || !field(table, 0x78, after) || after != g_base + 0xf9da80 ||
        !field(view, 0x98, after) || after != entity ||
        !field(view, 0xa8, after) || after != clock) return;
    if (g_run->participant && (g_run->participant != participant || g_run->entity != entity)) {
        abortRun("error: local race participant changed; lap rejected");
        return;
    }
    g_run->entity = entity;
    g_run->clock = clock;
    g_run->participant = participant;
    g_run->hudTick = GetTickCount64();
    g_run->singleLap = lapCount(view, 0x120, current) && lapCount(view, 0x128, total) &&
        current == 1 && total == 1;
    observeParts();
}

void checkpoint(FH2Context* ctx, void*) try {
    if (!gameThread() || !ctx || !g_run->flow.Recording()) return;
    int32_t raw = -1, carId = 0, afterCar = 0, kind = -1;
    std::uint64_t participant = 0, token = 0, afterId = 0;
    uintptr_t state = 0, after = 0, table = 0;
    double elapsed = 0, start = 0;
    float speed = 0;
    lapboard::Position position{};
    const auto now = GetTickCount64();
    const auto entity = g_run->entity, clock = g_run->clock;
    if (!observeMods()) return;
    if (!observeParts()) {
        abortRun("error: player car parts unavailable; lap rejected");
        return;
    }
    if (!field(static_cast<uintptr_t>(ctx->rbp), 8, raw) ||
        !field(static_cast<uintptr_t>(ctx->rbp), 0, participant) ||
        !g_run->hudTick || now < g_run->hudTick || now - g_run->hudTick > 500 ||
        !g_run->singleLap || participant != g_run->participant ||
        !field(entity, 0, table) || table != g_base + 0x2c5cb80 ||
        !field(entity, 0x4d08, kind) || kind != 0 ||
        !field(entity, 0x344, afterId) || afterId != participant ||
        !field(clock, 0x18, token) || token != entity ||
        !field(clock, 0, table) || !field(table, 0x78, after) || after != g_base + 0xf9da80 ||
        !field(clock, 0x58, elapsed) || !field(clock, 0x68, start) ||
        !std::isfinite(elapsed) || !std::isfinite(start) || elapsed < start ||
        elapsed - start <= 0 || elapsed - start > 86400 ||
        !field(entity, 0x118, carId) || carId <= 0 ||
        !field(entity, 0x4c08, state) || !field(state, 0xe28, speed) ||
        !field(state, 0xef0, position) ||
        !field(entity, 0x4c08, after) || after != state ||
        !field(entity, 0x118, afterCar) || carId != afterCar ||
        !field(entity, 0x344, afterId) || afterId != participant ||
        !field(clock, 0x18, token) || token != entity ||
        (!g_run->metadataKnown && !captureMetadata())) {
        abortRun("error: checkpoint identity, single-lap clock or metadata unavailable; lap rejected");
        return;
    }
    const auto ms = static_cast<std::uint64_t>(std::llround((elapsed - start) * 1000));
    char message[192];
    std::snprintf(message, sizeof message,
        "Power Lap gate=%d time_ms=%llu car_id=%d speed_mps=%.3f position_finite=%d",
        raw, static_cast<unsigned long long>(ms), carId, speed,
        static_cast<int>(std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z)));
    log(message);
    const auto result = g_run->capture.Gate(static_cast<unsigned>(raw),
        static_cast<std::uint64_t>(carId), {ms, speed, position});
    if (result == lapboard::GateResult::Rejected) {
        abortRun("error: checkpoint sequence, sample or car changed; lap rejected");
        return;
    }
    if (result == lapboard::GateResult::AwaitingResult) g_run->flow.AwaitResult();
} catch (const std::bad_alloc&) {
    abortRun("error: checkpoint metadata ran out of memory; lap rejected");
} catch (const std::ios_base::failure&) {
    abortRun("error: checkpoint weather metadata formatting failed; lap rejected");
}

#ifdef THELAPBOARD_PREVIEW
bool resolveSourceId(std::uint64_t carId, std::uint64_t& sourceId, std::string& error) {
    if (carId > static_cast<std::uint64_t>((std::numeric_limits<std::int32_t>::max)())) {
        error = "Runtime car ID is out of range.";
        return false;
    }
    FH2CarInfo info{};
    info.size = sizeof(info);
    const int result = g_api->car_info(static_cast<std::int32_t>(carId), &info);
    if ((result != 0 && result != 1) || info.size < offsetof(FH2CarInfo, source_id) + sizeof(info.source_id) ||
        info.car_id != static_cast<std::int32_t>(carId) || info.source_id < 0 ||
        (result == 0 && info.source_id != 0)) {
        error = "Platform car information is unavailable or invalid; lap rejected.";
        return false;
    }
    sourceId = static_cast<std::uint64_t>(info.source_id);
    return true;
}
#endif

void bestLap(FH2Context* ctx, void*) try {
    struct SubmissionLease {
        // Stop and lease operations share a total order before queue destruction.
        SubmissionLease() { g_submitting.fetch_add(1); }
        ~SubmissionLease() { g_submitting.fetch_sub(1); }
    } lease;
    if (!gameThread() || !ctx || !g_run->flow.AwaitingResult()) return;
    unsigned char local = 0;
    if (!field(static_cast<uintptr_t>(ctx->rsi), 0x96, local) || local != 1) return;
    double seconds = 0;
    int32_t count = 0;
    if (!observeMods()) return;
    if (!g_run->metadataKnown || !field(static_cast<uintptr_t>(ctx->r14), 0x80, seconds) ||
        !field(static_cast<uintptr_t>(ctx->r14), 0x8c, count) || count != 1 ||
        !std::isfinite(seconds) || seconds <= 0 || seconds > 86400 ||
        !lapboard::ReadResultPlayerName(static_cast<uintptr_t>(ctx->rsi), g_base, read,
                                      g_run->metadata.playerName)) {
        abortRun("error: official single-lap result or native player name unavailable; lap rejected");
        return;
    }
    if (!observeParts()) {
        abortRun("error: player car parts unavailable at result; lap rejected");
        return;
    }
    if (g_stockFailed.load(std::memory_order_acquire)) {
        abortRun("error: stock baseline synchronization failed; lap rejected");
        return;
    }
    const auto comparison = g_run->parts.Compare(g_stockParts);
    if (comparison == lapboard::PartComparison::Unavailable) {
        abortRun("error: stock baseline unavailable or conflicting; lap rejected");
        return;
    }
    const lapboard::Tlb2Fields fields{static_cast<std::uint64_t>(g_run->identity.world),
        static_cast<std::uint64_t>(g_run->identity.track), static_cast<std::uint64_t>(g_run->identity.event),
        comparison == lapboard::PartComparison::Matches ? lapboard::CarMod::Stock
                                                        : lapboard::CarMod::Modified};
#ifdef THELAPBOARD_PREVIEW
    const auto result = lapboard::FinishAndQueueTlb3(g_run->capture,
        static_cast<std::uint64_t>(std::llround(seconds * 1000)), g_run->metadata,
        fields, *g_queue.load(std::memory_order_acquire), resolveSourceId);
#else
    const auto result = lapboard::FinishAndQueueTlb2(g_run->capture,
        static_cast<std::uint64_t>(std::llround(seconds * 1000)), g_run->metadata,
        fields, *g_queue.load(std::memory_order_acquire));
#endif
    g_run->parts.End();
    g_run->flow.AbortRun();
    if (result.status != lapboard::SubmissionStatus::Queued) {
        log(("error: Power Lap was not queued: " + result.error).c_str());
        return;
    }
    char message[128];
    std::snprintf(message, sizeof message, "Power Lap upload queued id=%llu; awaiting receiver acknowledgement",
                  static_cast<unsigned long long>(result.id));
    log(message);
} catch (const std::bad_alloc&) {
    log("error: lap processing ran out of memory");
    abortRun("incomplete capture discarded after allocation failure");
} catch (const std::ios_base::failure&) {
    log("error: lap JSON formatting failed");
    abortRun("incomplete capture discarded after formatting failure");
} catch (const std::system_error&) {
    g_stockFailed.store(true, std::memory_order_release);
    log("error: stock baseline synchronization failed");
    abortRun("capture discarded after synchronization failure");
}

void tick(FH2Context*, void*) {
    if (gameThread() && g_run->flow.Active()) observeMods();
}

void destroyGame(void* self) {
    if (gameThread()) {
        abortRun("game shutting down; unfinished capture aborted");
        g_run->flow.LeaveWorld();
    }
    g_stopping.store(true);
    SetEvent(g_stop);
    g_destroy(self);
}

void enabledChanged(void*, const char*, int value) {
    g_enabled.store(value != 0, std::memory_order_release);
}

std::string utf8(const wchar_t* value) {
    if (!value || !*value) return {};
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1,
                                       nullptr, 0, nullptr, nullptr);
    if (!size) throw std::invalid_argument("Map metadata is not valid UTF-16");
    std::string output(static_cast<size_t>(size), '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1,
                            output.data(), size, nullptr, nullptr))
        throw std::invalid_argument("Map metadata conversion failed");
    output.pop_back();
    return output;
}

bool loadMetadata() {
    const auto* owner = static_cast<const char*>(g_api->get_interface("TrackLoader.RuntimeOwner", 1));
    const auto* loader = owner ? g_api->mod_version(owner) : nullptr;
    if (!loader || !g_api->platform_version || !g_api->azimuth_dir || !*g_api->azimuth_dir) return false;
    g_metadata.platformVersion = g_api->platform_version;
    g_metadata.trackloaderVersion = loader;
    g_metadata.modVersion = kVersion;
    unsigned found = 0;
    const auto mods = std::filesystem::path(g_api->azimuth_dir) / L"fh2-mods";
    for (const auto* folder : {L"CustomTracks", L"TrackPacks"}) {
        const auto root = mods / folder;
        if (!std::filesystem::exists(root)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(root)) {
            if (!entry.is_directory()) continue;
            const auto manifest = entry.path() / L"track.ini";
            if (!std::filesystem::is_regular_file(manifest)) continue;
            if (GetPrivateProfileIntW(L"Track", L"Id", -1, manifest.c_str()) != 10000) continue;
            wchar_t version[65]{}, repository[128]{};
            GetPrivateProfileStringW(L"Track", L"Version", L"", version, 65, manifest.c_str());
            GetPrivateProfileStringW(L"Track", L"GitHubRepo", L"", repository, 128, manifest.c_str());
            if (std::wcscmp(repository, L"suderek22/FH2_TopGearDLC") || !*version) return false;
            g_metadata.mapVersion = utf8(version);
            ++found;
        }
    }
    return found == 1;
}

bool installHooks() {
    const struct { uintptr_t rva; const char* bytes; size_t size; } signatures[] = {
        {0x47d4b8, "\x48\x8b\x8e\x28\x01\x00\x00", 7},
        {0xbd23e5, "\xe8\xf6\x88\x3c\x00", 5},
        {0x7816d3, "\xc5\xf8\x28\xd8\x4c\x8d\x45\xe0\x48", 9},
        {0x78bb31, "\xc5\xf8\x28\xd8\x4c\x8d\x44\x24\x40", 9},
        {0x78ca49, "\xc5\xf8\x28\xd8\x4c\x8d\x44\x24\x40", 9},
        {0x93c6f0, "\x40\x57\x48\x83\xec\x40", 6},
        {0x8ebb60, "\x48\x83\xec\x28\xe8\xd7\xf8\x8e\xff", 9},
        {0x8fc390, "\x48\x83\xec\x28\xe8\xa7\xf0\x8d\xff", 9},
        {0x46e432, "\x45\x33\xf6\x44\x89\x75\x8c", 7},
        {0xf9da80, "\xc5\xfb\x10\x41\x58\xc3", 6},
        {0xcbb7c4, "\x48\x8b\x41\x70", 4},
        {0xc338fe, "\x48\x8b\x4e\x78", 4},
        {0x124aaaa, "\x48\x8b\x79\x28", 4},
        {0x1d9ca0, "\x48\x8b\x41\x08", 4},
        {0x2e1520, "\x48\x8b\x81\x98\x00\x00\x00\xc3", 8},
        {0x2e2e90, "\x48\x8b\x81\x88\x04\x00\x00\xc3", 8},
        {0x2175d0, "\x48\x89\x4c\x24\x08\x57\x48\x83\xec", 9},
        {0x104da41, "\x49\x8b\x0f\x48\x85\xc9", 6},
    };
    for (const auto& signature : signatures) {
        char actual[9]{};
        if (!read(g_base + signature.rva, actual, signature.size) ||
            std::memcmp(actual, signature.bytes, signature.size)) {
            char message[128];
            std::snprintf(message, sizeof message, "error: unsupported code at game+0x%llx; capture disabled",
                          static_cast<unsigned long long>(signature.rva));
            log(message);
            return false;
        }
    }
    const auto instruction = [&](uintptr_t rva, const char* name, FH2InstructionFn callback) {
        return g_api->hook_instruction(g_mod, name, reinterpret_cast<void*>(g_base + rva), callback, nullptr);
    };
    if (!instruction(0x104da41, "Stock parts", stockParts)) return false;
    if (!instruction(0x46e432, "Power Lap identity", raceOptions) ||
        !instruction(0x47d4b8, "Power Lap checkpoint", checkpoint) ||
        !instruction(0xbd23e5, "Power Lap official result", bestLap) ||
        !instruction(0x7816d3, "Power Lap HUD clock 1", hud) ||
        !instruction(0x78bb31, "Power Lap HUD clock 2", hud) ||
        !instruction(0x78ca49, "Power Lap HUD clock 3", hud) ||
        !instruction(0x3fcd84, "Power Lap lifecycle tick", tick) ||
        !g_api->hook_function(g_mod, "Power Lap start/restart", reinterpret_cast<void*>(g_base + 0x93c6f0),
                             reinterpret_cast<void*>(startRace), reinterpret_cast<void**>(&g_start)) ||
        !g_api->hook_function(g_mod, "Power Lap free roam", reinterpret_cast<void*>(g_base + 0x8ebb60),
                             reinterpret_cast<void*>(openWorld), reinterpret_cast<void**>(&g_world)) ||
        !g_api->hook_function(g_mod, "Power Lap race mode", reinterpret_cast<void*>(g_base + 0x8fc390),
                             reinterpret_cast<void*>(raceMode), reinterpret_cast<void**>(&g_race)) ||
        !g_api->hook_function(g_mod, "Power Lap shutdown", reinterpret_cast<void*>(g_base + 0x2175d0),
                             reinterpret_cast<void*>(destroyGame), reinterpret_cast<void**>(&g_destroy))) return false;
    if (!g_api->enable_hooks(g_mod, nullptr)) {
        g_stopping.store(true);
        if (!g_api->disable_hooks(g_mod, nullptr))
            log("error: incomplete hook installation could not be disabled; restart the game");
        return false;
    }
    return true;
}

DWORD runWorker() {
    if (!lapboard::WaitForMods(
            [](unsigned timeout) { return g_api->wait_for_mods(timeout) != 0; },
            [] { return g_stopping.load(std::memory_order_acquire); },
            [] { log("waiting for other mods to finish loading; Power Lap capture not ready yet"); }))
        return 0;
    if (g_api->mod_version("TheLapBoard Trace")) {
        log("error: TheLapBoard Trace is installed; capture disabled");
        return 0;
    }
#ifdef THELAPBOARD_PREVIEW
    if (g_api->mod_version("TheLapBoard") || g_api->mod_version("TheLapBoard Wheel Probe")) {
        log("error: live uploader or wheel probe is loaded; preview capture disabled");
        return 0;
    }
#endif
    g_base = reinterpret_cast<uintptr_t>(g_api->wait_for_code(30000));
    if (!g_base) { log("error: game code unavailable; capture disabled"); return 0; }
    try {
        if (!loadMetadata()) { log("error: unique supported map/TrackLoader metadata unavailable"); return 0; }
    } catch (const std::filesystem::filesystem_error& error) {
        log(("error: map metadata access failed: " + std::string(error.what())).c_str());
        return 0;
    } catch (const std::invalid_argument& error) {
        log(("error: " + std::string(error.what())).c_str());
        return 0;
    }
    lapboard::UploadQueue queue([](const std::string& body) {
#ifdef THELAPBOARD_PREVIEW
        return lapboard::PostPreviewTlb3Https(body);
#else
        return lapboard::PostTlb2Https(body);
#endif
    });
    struct QueueLifetime {
        ~QueueLifetime() {
            g_cleanupRequested.store(true, std::memory_order_release);
            g_stopping.store(true);
            while (g_submitting.load()) Sleep(1);
            g_queue.store(nullptr, std::memory_order_release);
        }
    } lifetime;
    g_queue.store(&queue, std::memory_order_release);
    if (!installHooks()) {
        log("error: Power Lap hooks unavailable; capture disabled");
        g_stopping.store(true);
        while (g_submitting.load()) Sleep(1);
        g_queue.store(nullptr, std::memory_order_release);
        return 0;
    }
#ifdef THELAPBOARD_PREVIEW
    log("preview Power Lap capture ready; uploads disabled by default");
#else
    log("Power Lap capture ready; uploads enabled to https://thelapboard.com");
#endif
    DWORD wait = WAIT_TIMEOUT;
    while ((wait = WaitForSingleObject(g_stop, 100)) == WAIT_TIMEOUT) {
        lapboard::UploadResult result;
        while (queue.TakeResult(result)) {
            const auto ack = lapboard::AcknowledgeUpload(result);
            const char* status = ack == lapboard::UploadAck::Saved ? "saved" :
                ack == lapboard::UploadAck::Unchanged ? "unchanged (existing best retained)" : "FAILED";
            char message[256];
            std::snprintf(message, sizeof message, "Power Lap upload id=%llu %s HTTP=%lu error=%lu stage=%s",
                static_cast<unsigned long long>(result.id), status, result.httpStatus,
                result.systemError, result.stage.c_str());
            log(message);
            const auto detail = lapboard::ReceiverErrorLogLine(result);
            if (!detail.empty()) log(detail.c_str());
            if (g_api->set_mod_description) g_api->set_mod_description(g_mod, message);
        }
    }
    if (wait != WAIT_OBJECT_0) log("error: uploader shutdown wait failed");
    g_stopping.store(true);
    while (g_submitting.load()) Sleep(1);
    log("Power Lap uploader stopping; queued requests are not persisted or retried");
    g_queue.store(nullptr, std::memory_order_release);
    return 0;
}

DWORD WINAPI worker(void*) {
    try {
        return runWorker();
    } catch (const std::system_error& error) {
        g_cleanupRequested.store(true, std::memory_order_release);
        g_stopping.store(true);
        char message[256];
        std::snprintf(message, sizeof message, "error: uploader failed: %.200s", error.what());
        log(message);
    } catch (const std::bad_alloc&) {
        g_cleanupRequested.store(true, std::memory_order_release);
        g_stopping.store(true);
        log("error: uploader ran out of memory");
    }
    return 0;
}
}

FH2MOD_EXPORT int fh2mod_init(const FH2ModApi* api) {
    if (!api || api->api_version < 11 ||
        api->size < offsetof(FH2ModApi, set_mod_description) + sizeof(api->set_mod_description) ||
        !api->register_mod || !api->log || !api->wait_for_mods || !api->wait_for_code ||
        !api->get_interface || !api->mod_version || !api->playing_online || !api->add_setting ||
        !api->hook_instruction || !api->hook_function || !api->enable_hooks || !api->disable_hooks)
        return 1;
#ifdef THELAPBOARD_PREVIEW
    if (api->api_version < 13 ||
        api->size < offsetof(FH2ModApi, car_info) + sizeof(api->car_info) || !api->car_info)
        return 1;
#endif

    FH2ModInfo info = {};
    info.size = sizeof(info);
#ifdef THELAPBOARD_PREVIEW
    info.name = "TheLapBoard Preview";
#else
    info.name = "TheLapBoard";
#endif
    info.version = kVersion;
    info.github_repo = "suderek22/FH2-TheLapBoard";
#ifdef THELAPBOARD_PREVIEW
    info.platform_version = "2.9.4";
#else
    info.platform_version = "2.9.1";
#endif
    info.check_updates =
#ifdef THELAPBOARD_PREVIEW
        0;
#else
        1;
#endif
    info.description = "Dunsfold Power Lap recording and HTTPS submission. Single-lap events only.";
    info.offline_only = 1;

    FH2Mod* mod = api->register_mod(&info);
    if (!mod) return 1;
    g_api = api;
    g_mod = mod;
    try {
        g_run = new Run;
    } catch (const std::bad_alloc&) {
        log("error: race recorder could not be allocated; capture disabled");
        return 1;
    }
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_stop) { log("error: uploader shutdown event could not be created"); return 1; }
    if (api->add_setting) {
        FH2Setting setting{};
        setting.size = sizeof setting;
        setting.key = "PowerLapUploads";
#ifdef THELAPBOARD_PREVIEW
        setting.label = "Preview Power Lap uploads";
        setting.description = "Send test laps and telemetry to the isolated preview leaderboard.";
        setting.value = 0;
#else
        setting.label = "Power Lap uploads";
        setting.description = "Send completed Dunsfold laps, your in-game name and checkpoint telemetry to thelapboard.com.";
        setting.value = 1;
#endif
        setting.on_change = enabledChanged;
        if (!api->add_setting(mod, &setting)) {
            log("error: upload consent setting could not be added; capture disabled");
            return 1;
        }
    }
    HANDLE thread = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr);
    if (!thread) { log("error: uploader setup thread could not be created"); return 1; }
    CloseHandle(thread);
    log("Power Lap integration initializing; no lap is submitted until all gates and official result pass validation");
    return 0;
}

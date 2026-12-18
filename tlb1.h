#pragma once

#include "race_recorder.h"
#include <Windows.h>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

namespace lapboard {

struct SubmissionMetadata {
    std::uint64_t carId;
    std::string playerName;
    std::string platformVersion;
    std::string trackloaderVersion;
    std::string mapVersion;
    std::string modVersion;
    std::string gameTime;
    std::string weatherPreset;
};

enum class CarMod : std::uint8_t { Stock = 0, Modified = 1, Unavailable = 255 };

struct Tlb2Fields {
    std::uint64_t environment = 0;
    std::uint64_t track = 0;
    std::uint64_t event = 0;
    CarMod carMod = CarMod::Unavailable;
};

namespace detail {

inline void JsonString(std::ostream& out, const std::string& value) {
    if (value.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)()) ||
        (!value.empty() && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                               static_cast<int>(value.size()), nullptr, 0))) {
        throw std::invalid_argument("Submission text is not valid UTF-8");
    }
    constexpr char hex[] = "0123456789abcdef";
    out.put('"');
    for (unsigned char ch : value) {
        if (ch == '"' || ch == '\\') {
            out.put('\\');
            out.put(static_cast<char>(ch));
        } else if (ch < 0x20) {
            out << "\\u00" << hex[ch >> 4] << hex[ch & 15];
        } else {
            out.put(static_cast<char>(ch));
        }
    }
    out.put('"');
}

inline void JsonTime(std::ostream& out, std::uint64_t value) {
    constexpr std::uint64_t maxSafeInteger = 9007199254740991ULL;
    if (value > maxSafeInteger) throw std::invalid_argument("Submission integer exceeds the safe JSON range");
    out << value;
}

inline void JsonPosition(std::ostream& out, const Position& position) {
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
        throw std::invalid_argument("Submission position is not finite");
    out << "{\"x\":" << position.x << ",\"y\":" << position.y << ",\"z\":" << position.z << '}';
}

inline const char* JsonBool(bool value) { return value ? "true" : "false"; }

inline std::string EncodeSubmission(const SubmissionMetadata& metadata, const Lap& lap,
                                    const Tlb2Fields* fields, bool tlb3 = false,
                                    std::uint64_t sourceId = 0) {
    if (fields && (!fields->environment || !fields->track || !fields->event ||
                   (fields->carMod != CarMod::Stock && fields->carMod != CarMod::Modified)))
        throw std::invalid_argument("Invalid TLB2 event or car modification status");
    if (lap.line.size() > 5000) throw std::invalid_argument("Submission driving line is too large");
    if (lap.nitroInitialized != lap.nitroBlockRequested ||
        (!lap.nitroUsedKnown && lap.nitroUsed) ||
        (!lap.nitroInitialized && (!lap.nitroUsedKnown || lap.nitroUsed)) ||
        (!lap.barrelRollKnown && lap.barrelRollUsed) ||
        (!lap.barrelRollInitialized && (!lap.barrelRollKnown || lap.barrelRollUsed))) {
        throw std::invalid_argument("Submission mod state is inconsistent");
    }
    std::ostringstream out;
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<float>::max_digits10);
    if (fields) {
        out << "{\"header\":{\"format\":\"" << (tlb3 ? "TLB3" : "TLB2") << "\",\"environment\":";
        JsonTime(out, fields->environment);
        out << ",\"track\":";
        JsonTime(out, fields->track);
        out << ",\"event\":";
        JsonTime(out, fields->event);
        out << ",\"carId\":";
    } else {
        out << "{\"header\":{\"format\":\"TLB1\",\"environment\":10000,\"track\":10000,"
               "\"event\":90750,\"carId\":";
    }
    detail::JsonTime(out, metadata.carId);
    if (fields) {
        out << ",\"carMod\":" << static_cast<unsigned>(fields->carMod) << ",\"altCarId\":";
        if (tlb3 && sourceId) JsonTime(out, sourceId);
        else out << "null";
    }
    out << ",\"playerName\":";
    detail::JsonString(out, metadata.playerName);
    out << ",\"platformVersion\":";
    detail::JsonString(out, metadata.platformVersion);
    out << ",\"trackloaderVersion\":";
    detail::JsonString(out, metadata.trackloaderVersion);
    out << ",\"mapVersion\":";
    detail::JsonString(out, metadata.mapVersion);
    out << ",\"modVersion\":";
    detail::JsonString(out, metadata.modVersion);
    out << "},\"lap\":{\"timeMs\":";
    detail::JsonTime(out, lap.timeMs);
    out << ",\"gameTime\":";
    detail::JsonString(out, metadata.gameTime);
    out << ",\"weatherPreset\":";
    detail::JsonString(out, metadata.weatherPreset);
    out << ",\"nitro\":{\"initialized\":" << detail::JsonBool(lap.nitroInitialized)
        << ",\"blockRequested\":" << detail::JsonBool(lap.nitroBlockRequested)
        << ",\"used\":";
    out << (lap.nitroUsedKnown ? detail::JsonBool(lap.nitroUsed) : "null");
    out << "},\"doABarrelRoll\":{\"initialized\":" << detail::JsonBool(lap.barrelRollInitialized)
        << ",\"used\":";
    out << (lap.barrelRollKnown ? detail::JsonBool(lap.barrelRollUsed) : "null");
    out << "},\"checkpoints\":[";
    for (std::size_t i = 0; i < lap.checkpoints.size(); ++i) {
        const auto& cp = lap.checkpoints[i];
        if (!std::isfinite(cp.speedMps)) throw std::invalid_argument("Submission speed is not finite");
        if (i) out << ',';
        out << "{\"index\":" << i + 1 << ",\"timeMs\":";
        detail::JsonTime(out, cp.timeMs);
        out << ",\"speedMps\":" << cp.speedMps << ",\"position\":";
        detail::JsonPosition(out, cp.position);
        out << '}';
    }
    out << "],\"linePoints\":[";
    for (std::size_t i = 0; i < lap.line.size(); ++i) {
        if (i) out << ',';
        out << "{\"timeMs\":";
        detail::JsonTime(out, lap.line[i].timeMs);
        out << ",\"position\":";
        detail::JsonPosition(out, lap.line[i].position);
        out << '}';
    }
    out << "]}}";
    auto encoded = out.str();
    if (encoded.size() > 1024 * 1024) throw std::length_error("Submission exceeds the receiver limit");
    return encoded;
}

}

inline std::string EncodeTlb1(const SubmissionMetadata& metadata, const Lap& lap) {
    return detail::EncodeSubmission(metadata, lap, nullptr);
}

inline std::string EncodeTlb2(const SubmissionMetadata& metadata, const Lap& lap,
                              const Tlb2Fields& fields) {
    return detail::EncodeSubmission(metadata, lap, &fields);
}

inline std::string EncodeTlb3(const SubmissionMetadata& metadata, const Lap& lap,
                              const Tlb2Fields& fields, std::uint64_t sourceId) {
    return detail::EncodeSubmission(metadata, lap, &fields, true, sourceId);
}

}

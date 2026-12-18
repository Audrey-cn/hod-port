#pragma once

#include "party.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>

namespace p22::net {

inline Bytes encodeParty(const Party& p) {
    if (!valid(p)) {
        throw std::invalid_argument("encodeParty: invalid party");
    }

    Bytes out;
    out.reserve(28u+90u*p.count);

    // magic + version
    out.push_back(static_cast<uint8_t>('P'));
    out.push_back(static_cast<uint8_t>('2'));
    out.push_back(static_cast<uint8_t>('2'));
    out.push_back(static_cast<uint8_t>(0x01));

    sync20::put32(out, p.session);
    sync20::put32(out, p.revision);

    // content (uint64_t, big endian)
    const uint64_t content = p.content;
    const uint32_t contentHi = static_cast<uint32_t>((content >> 32) & 0xFFFFFFFFu);
    const uint32_t contentLo = static_cast<uint32_t>(content & 0xFFFFFFFFu);
    sync20::put32(out, contentHi);
    sync20::put32(out, contentLo);

    out.push_back(uint8_t(p.stage>>8));
    out.push_back(uint8_t(p.stage));

    out.push_back(p.hard ? static_cast<uint8_t>(1) : static_cast<uint8_t>(0));
    out.push_back(static_cast<uint8_t>(p.count));

    for (std::size_t i = 0; i < static_cast<std::size_t>(p.count); ++i) {
        const Player& pl = p.players[i];

        out.push_back(uint8_t(pl.hero>>8));
        out.push_back(uint8_t(pl.hero));

        for (std::size_t j = 0; j < pl.equipment.size(); ++j) {
            sync20::put32(out, pl.equipment[j]);
        }

        for (std::size_t j = 0; j < pl.skills.size(); ++j) {
            sync20::put32(out, pl.skills[j]);
        }

        const uint64_t profile = pl.profile;
        const uint32_t profileHi = static_cast<uint32_t>((profile >> 32) & 0xFFFFFFFFu);
        const uint32_t profileLo = static_cast<uint32_t>(profile & 0xFFFFFFFFu);
        sync20::put32(out, profileHi);
        sync20::put32(out, profileLo);
    }

    const uint32_t crcVal = sync20::crc(View(out.data(), out.size()));
    sync20::put32(out, crcVal);

    return out;
}

inline std::optional<Party> decodeParty(View in) {
    // magic + version
    if (in.size() < 4) {
        return std::nullopt;
    }
    if (in[0] != static_cast<uint8_t>('P') ||
        in[1] != static_cast<uint8_t>('2') ||
        in[2] != static_cast<uint8_t>('2') ||
        in[3] != static_cast<uint8_t>(0x01)) {
        return std::nullopt;
    }

    constexpr std::size_t kHeader = 4;
    constexpr std::size_t kFixed = 4 + 4 + 8 + 2 + 1 + 1;
    constexpr std::size_t kPlayer = 2 + 12 * 4 + 8 * 4 + 8;

    if (in.size() < kHeader + kFixed + 4) {
        return std::nullopt;
    }

    std::size_t off = kHeader;

    const uint32_t session = sync20::get32(in, off); off += 4;
    const uint32_t revision = sync20::get32(in, off); off += 4;

    const uint32_t contentHi = sync20::get32(in, off); off += 4;
    const uint32_t contentLo = sync20::get32(in, off); off += 4;
    const uint64_t content = (static_cast<uint64_t>(contentHi) << 32) | static_cast<uint64_t>(contentLo);

    const uint16_t stage = uint16_t((uint16_t(in[off])<<8)|in[off+1]); off+=2;
    const uint8_t hardByte = in[off]; off += 1;
    if (hardByte > 1) {
        return std::nullopt;
    }
    const bool hard = (hardByte == 1);

    const uint8_t count = in[off]; off += 1;
    if (count < 1 || count > 6) {
        return std::nullopt;
    }

    const std::size_t expected = kHeader + kFixed + static_cast<std::size_t>(count) * kPlayer + 4;
    if (in.size() != expected) {
        return std::nullopt;
    }

    const std::size_t crcOffset = in.size() - 4;
    const uint32_t storedCrc = sync20::get32(in, crcOffset);
    const uint32_t computedCrc = sync20::crc(in.subspan(0, crcOffset));
    if (storedCrc != computedCrc) {
        return std::nullopt;
    }

    Party out{};
    out.session = session;
    out.revision = revision;
    out.content = content;
    out.stage = stage;
    out.hard = hard;
    out.count = count;

    for (std::size_t i = 0; i < out.players.size(); ++i) {
        out.players[i] = Player{};
    }

    for (std::size_t i = 0; i < static_cast<std::size_t>(count); ++i) {
        Player pl{};

        pl.hero = uint16_t((uint16_t(in[off])<<8)|in[off+1]); off+=2;
        for (std::size_t j = 0; j < pl.equipment.size(); ++j) {
            pl.equipment[j] = sync20::get32(in, off); off += 4;
        }

        for (std::size_t j = 0; j < pl.skills.size(); ++j) {
            pl.skills[j] = sync20::get32(in, off); off += 4;
        }

        const uint32_t profileHi = sync20::get32(in, off); off += 4;
        const uint32_t profileLo = sync20::get32(in, off); off += 4;
        pl.profile = (static_cast<uint64_t>(profileHi) << 32) | static_cast<uint64_t>(profileLo);

        out.players[i] = pl;
    }

    if (!valid(out)) {
        return std::nullopt;
    }

    return out;
}

} // namespace p22::net

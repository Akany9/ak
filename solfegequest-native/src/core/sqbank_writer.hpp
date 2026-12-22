// Écriture d'une banque .sqbank v2 (format du noyau solfege_quest_core, sqbank_loader.hpp).
//   [en-tête 128 o][zones 64 o × n][table des trames u32][bourrage → 16 o][réserve de préchargement PCM 16 bits]
//   [bourrage → 16 o][trames compressées DPCM + Rice, auto-délimitées]
// Les PRELOAD_SAMPLES premières trames (par canal) de chaque zone vont dans la réserve brute, le reste par blocs de
// FRAME_SLOTS emplacements (entrelacés en stéréo) via encodeFrameSelfDelimited. Écriture atomique : <fichier>.tmp puis rename.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "dpcm_rice_codec.hpp"
#include "sqbank_loader.hpp"

namespace audio::pack {

struct ZoneInput {
    std::vector<int16_t> pcm;   // entrelacé
    uint8_t channels = 1;
    uint8_t rootNote = 60, lowNote = 0, highNote = 127, lowVel = 1, highVel = 127;
    uint8_t instrumentId = 0;
    uint8_t loopMode = 0;
    uint32_t loopStart = 0, loopEnd = 0;
    uint16_t releaseMs = 0;     // 0 : 120 ms
    uint8_t velMode = 0;        // 1 : couches de nuances
};

static_assert(sizeof(bank::BankHeader) == 128 && sizeof(bank::SampleZone) == 64 && sizeof(ui::UiSpriteAsset) == 32,
              "tailles binaires .sqbank v2");

inline uint64_t align16(uint64_t v) { return (v + 15u) & ~uint64_t(15); }

// Renvoie une chaîne vide en cas de succès, sinon le message d'erreur.
inline std::string writeBank(const std::vector<ZoneInput>& in, uint32_t sampleRate, const std::filesystem::path& outPath) {
    using bank::PRELOAD_SAMPLES;
    using codec::FRAME_SLOTS;
    if (in.empty()) return "aucune zone";
    std::vector<bank::SampleZone> zones(in.size());
    std::vector<uint32_t> frameTable;
    std::vector<int16_t> preload;
    std::vector<uint8_t> comp;
    for (size_t i = 0; i < in.size(); ++i) {
        const ZoneInput& p = in[i];
        if (p.channels != 1 && p.channels != 2) return "zone " + std::to_string(i) + " : canaux invalides";
        bank::SampleZone& z = zones[i];
        const size_t ch = p.channels, frames = p.pcm.size() / ch;
        if (frames == 0) return "zone " + std::to_string(i) + " vide";
        z.instrumentId = p.instrumentId;
        z.rootNote = p.rootNote;
        z.lowNote = p.lowNote;
        z.highNote = p.highNote;
        z.lowVel = p.lowVel;
        z.highVel = p.highVel;
        z.channels = p.channels;
        z.loopMode = p.loopMode;
        z.loopStartFrame = p.loopStart;
        z.loopEndFrame = p.loopEnd;
        z.reserved[0] = uint8_t(p.releaseMs & 0xFF);
        z.reserved[1] = uint8_t(p.releaseMs >> 8);
        z.reserved[2] = p.velMode;
        z.totalFrames = uint32_t(frames);
        z.preloadSampleIndex = uint32_t(preload.size());
        const size_t pre = std::min(frames, PRELOAD_SAMPLES) * ch;
        preload.insert(preload.end(), p.pcm.begin(), p.pcm.begin() + std::ptrdiff_t(pre));
        z.firstFrameTableIdx = uint32_t(frameTable.size());
        z.compressedByteOffset = comp.size();
        const size_t rest = frames * ch - pre, nfr = (rest + FRAME_SLOTS - 1) / FRAME_SLOTS;
        for (size_t f = 0; f < nfr; ++f) {
            std::array<int16_t, FRAME_SLOTS> blk{};
            const size_t a = pre + f * FRAME_SLOTS, n = std::min<size_t>(FRAME_SLOTS, frames * ch - a);
            std::copy(p.pcm.begin() + std::ptrdiff_t(a), p.pcm.begin() + std::ptrdiff_t(a + n), blk.begin());
            frameTable.push_back(uint32_t(comp.size() - z.compressedByteOffset));
            codec::encodeFrameSelfDelimited(blk, comp);
        }
        z.compressedFrameCount = uint32_t(nfr);
        z.compressedByteSize = comp.size() - z.compressedByteOffset;
    }
    bank::BankHeader h{};
    h.magic = bank::MAGIC_SQBK;
    h.version = bank::FORMAT_VERSION;
    h.headerBytes = sizeof(bank::BankHeader);
    h.sampleRate = sampleRate;
    h.zoneCount = uint32_t(zones.size());
    h.frameTableCount = uint32_t(frameTable.size());
    h.zonesOffset = sizeof(bank::BankHeader);
    h.frameTableOffset = h.zonesOffset + zones.size() * sizeof(bank::SampleZone);
    h.preloadPoolOffset = align16(h.frameTableOffset + frameTable.size() * 4);      // réserve brute alignée sur 16 o
    h.compressedDataOffset = align16(h.preloadPoolOffset + preload.size() * 2);
    // NB : la réserve vue par le chargeur s'étend jusqu'à compressedDataOffset ; le bourrage final est nul et
    // n'est jamais lu (chaque zone borne son préchargement par min(totalFrames, PRELOAD_SAMPLES) × canaux).

    std::filesystem::path tmp = outPath;
    tmp += ".tmp";
    {
        std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
        if (!o) return "écriture impossible : " + tmp.string();
        auto pad = [&](uint64_t to) {
            static const char z[16] = {};
            uint64_t at = uint64_t(o.tellp());
            while (at < to) { uint64_t n = std::min<uint64_t>(16, to - at); o.write(z, std::streamsize(n)); at += n; }
        };
        o.write(reinterpret_cast<const char*>(&h), sizeof h);
        o.write(reinterpret_cast<const char*>(zones.data()), std::streamsize(zones.size() * sizeof(bank::SampleZone)));
        o.write(reinterpret_cast<const char*>(frameTable.data()), std::streamsize(frameTable.size() * 4));
        pad(h.preloadPoolOffset);
        o.write(reinterpret_cast<const char*>(preload.data()), std::streamsize(preload.size() * 2));
        pad(h.compressedDataOffset);
        o.write(reinterpret_cast<const char*>(comp.data()), std::streamsize(comp.size()));
        o.flush();
        if (!o) return "écriture impossible : " + tmp.string();
    }
    std::error_code ec;
    std::filesystem::rename(tmp, outPath, ec);
    if (ec) {  // Windows : rename n'écrase pas toujours une cible existante
        std::filesystem::remove(outPath, ec);
        ec.clear();
        std::filesystem::rename(tmp, outPath, ec);
        if (ec) return "renommage impossible : " + ec.message();
    }
    return {};
}

}  // namespace audio::pack

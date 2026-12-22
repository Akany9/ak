#pragma once
#include "sqbank_ui_atlas.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace audio::bank {

constexpr uint32_t MAGIC_SQBK = 0x4B425153u; // "SQBK" en little-endian
constexpr uint32_t FORMAT_VERSION = 2;
constexpr size_t PRELOAD_SAMPLES = 4096; // ~92.8 ms a 44.1 kHz, par canal

#pragma pack(push, 1)
// En-tete v2, 128 octets exacts. headerBytes permet de rejeter un fichier v1
// (dont les offsets sont calcules sur un en-tete de 64 octets) sans ambiguite.
struct BankHeader {
    uint32_t magic = 0;
    uint32_t version = 0;
    uint32_t headerBytes = 0;
    uint32_t sampleRate = 0;
    uint32_t zoneCount = 0;
    uint32_t frameTableCount = 0;
    uint32_t uiSpriteCount = 0;
    uint32_t reserved32 = 0;
    uint64_t zonesOffset = 0;
    uint64_t frameTableOffset = 0;
    uint64_t preloadPoolOffset = 0;
    uint64_t compressedDataOffset = 0;
    uint64_t uiTableOffset = 0;
    uint64_t uiPixelPoolOffset = 0;
    uint8_t reserved[48] = {};
};
#pragma pack(pop)
static_assert(sizeof(BankHeader) == 128, "BankHeader doit faire 128 octets");

#pragma pack(push, 1)
// Descripteur de zone audio, 64 octets exacts.
struct SampleZone {
    uint8_t instrumentId = 0;
    uint8_t rootNote = 60;
    uint8_t lowNote = 0;
    uint8_t highNote = 127;
    uint8_t lowVel = 0;
    uint8_t highVel = 127;
    uint8_t channels = 1;
    uint8_t loopMode = 0;
    uint32_t totalFrames = 0;
    uint32_t loopStartFrame = 0;
    uint32_t loopEndFrame = 0;
    uint32_t preloadSampleIndex = 0;
    uint32_t firstFrameTableIdx = 0;
    uint32_t compressedFrameCount = 0;
    uint64_t compressedByteOffset = 0;
    uint64_t compressedByteSize = 0;
    // reserved[0..1] : relâchement en ms (u16 LE, 0 = 120 ms) ; reserved[2] : mode de vélocité
    // (0 = gain vel², 1 = couches de nuances : la couche porte le timbre, gain doux à l'intérieur de la couche,
    // 2 = enregistrement unique : courbe douce 0,15 + 0,85·v^1,6)
    uint8_t reserved[16] = {};

    bool covers(uint8_t note) const noexcept { return note >= lowNote && note <= highNote; }
    uint32_t releaseMs() const noexcept { uint32_t v = uint32_t(reserved[0]) | (uint32_t(reserved[1]) << 8); return v ? v : 120u; }
    uint8_t velMode() const noexcept { return reserved[2]; }
};
#pragma pack(pop)
static_assert(sizeof(SampleZone) == 64, "SampleZone doit faire 64 octets");

// Matrice de recherche O(1) (128 notes x 128 velocites) pour un instrument donne.
class InstrumentLookupTable {
public:
    void build(uint8_t targetInstrumentId, std::span<const SampleZone> allZones) {
        for (auto& row : table_) row.fill(nullptr);
        for (const auto& zone : allZones) {
            if (zone.instrumentId != targetInstrumentId) continue;
            for (int note = zone.lowNote; note <= zone.highNote && note < 128; ++note)
                for (int vel = zone.lowVel; vel <= zone.highVel && vel < 128; ++vel)
                    table_[size_t(note)][size_t(vel)] = &zone;
        }
    }
    [[nodiscard]] const SampleZone* find(uint8_t note, uint8_t velocity) const noexcept {
        return table_[note & 0x7F][velocity & 0x7F];
    }
private:
    std::array<std::array<const SampleZone*, 128>, 128> table_{};
};

// Chargeur RAII memory-mapped multiplateforme (zero-copie, lecture seule).
class MappedSoundBank {
public:
    explicit MappedSoundBank(const std::filesystem::path& filePath) {
        mapFile(filePath);
        try {
            validate();
        } catch (...) {
            unmapFile();
            throw;
        }
    }

    // Banque contenue dans un fichier plus grand (charge utile à la fin de l'exécutable) : [offset, offset + size).
    // offset doit être aligné sur 16 octets.
    MappedSoundBank(const std::filesystem::path& filePath, uint64_t offset, uint64_t size) {
        mapFile(filePath);
        if ((offset & 15u) != 0 || offset > fileSize_ || size > fileSize_ - offset) {
            unmapFile();
            throw std::runtime_error("Banque incluse hors du fichier.");
        }
        mappedData_ = mapBase_ + offset;
        fileSize_ = size_t(size);
        try {
            validate();
        } catch (...) {
            unmapFile();
            throw;
        }
    }

    ~MappedSoundBank() { unmapFile(); }
    MappedSoundBank(const MappedSoundBank&) = delete;
    MappedSoundBank& operator=(const MappedSoundBank&) = delete;

    [[nodiscard]] const BankHeader& header() const noexcept { return *header_; }
    [[nodiscard]] std::span<const SampleZone> zones() const noexcept { return zones_; }
    [[nodiscard]] std::span<const uint32_t> frameOffsets() const noexcept { return frameOffsets_; }
    [[nodiscard]] std::span<const uint8_t> compressedData() const noexcept { return compressedData_; }

    [[nodiscard]] std::span<const int16_t> getPreloadBuffer(const SampleZone& zone) const noexcept {
        const size_t count = std::min<size_t>(size_t(zone.totalFrames) * zone.channels,
                                               PRELOAD_SAMPLES * zone.channels);
        if (zone.preloadSampleIndex >= preloadPool_.size()) return {};
        const size_t avail = preloadPool_.size() - zone.preloadSampleIndex;
        return preloadPool_.subspan(zone.preloadSampleIndex, std::min(count, avail));
    }

    // Renvoie un flux commencant au debut de la trame demandee et s'etendant
    // jusqu'a la fin du bloc compresse de la zone. La trame est auto-delimitee
    // (prefixe de longueur), donc ce flux n'a pas besoin d'etre borne exactement.
    [[nodiscard]] std::span<const uint8_t> getCompressedFrame(const SampleZone& zone,
                                                               uint32_t frameIdx) const noexcept {
        if (frameIdx >= zone.compressedFrameCount) return {};
        const size_t idx = size_t(zone.firstFrameTableIdx) + frameIdx;
        if (idx >= frameOffsets_.size()) return {};
        const uint64_t begin = frameOffsets_[idx];
        if (begin > zone.compressedByteSize) return {};
        const uint64_t absBegin = zone.compressedByteOffset + begin;
        if (absBegin > compressedData_.size()) return {};
        return compressedData_.subspan(size_t(absBegin), size_t(compressedData_.size() - absBegin));
    }

    [[nodiscard]] std::span<const ui::UiSpriteAsset> uiSprites() const noexcept { return uiSprites_; }

    [[nodiscard]] const ui::UiSpriteAsset* findUiSprite(uint32_t assetId) const noexcept {
        for (const auto& sp : uiSprites_) if (sp.assetId == assetId) return &sp;
        return nullptr;
    }

    [[nodiscard]] std::span<const uint8_t> getUiPixelData(const ui::UiSpriteAsset& sprite) const noexcept {
        if (sprite.pixelByteOffset > uiPixelPool_.size() ||
            sprite.pixelByteSize > uiPixelPool_.size() - sprite.pixelByteOffset)
            return {};
        return uiPixelPool_.subspan(size_t(sprite.pixelByteOffset), size_t(sprite.pixelByteSize));
    }

private:
    static bool fits(uint64_t off, uint64_t len, uint64_t fileSize) noexcept {
        return off <= fileSize && len <= fileSize - off;
    }

    void validate() {
        if (fileSize_ < sizeof(BankHeader))
            throw std::runtime_error("Fichier .sqbank trop petit pour l'en-tete.");
        header_ = reinterpret_cast<const BankHeader*>(mappedData_);
        if (header_->magic != MAGIC_SQBK)
            throw std::runtime_error("Signature MAGIC_SQBK absente.");
        if (header_->version != FORMAT_VERSION || header_->headerBytes != sizeof(BankHeader))
            throw std::runtime_error("Version .sqbank non geree (attendu v2, en-tete 128 octets).");

        if (!fits(header_->zonesOffset, uint64_t(header_->zoneCount) * sizeof(SampleZone), fileSize_) ||
            !fits(header_->frameTableOffset, uint64_t(header_->frameTableCount) * 4, fileSize_) ||
            header_->preloadPoolOffset > header_->compressedDataOffset ||
            header_->compressedDataOffset > fileSize_)
            throw std::runtime_error("Sections audio hors fichier (.sqbank tronquee).");

        zones_ = std::span<const SampleZone>(
            reinterpret_cast<const SampleZone*>(mappedData_ + header_->zonesOffset), header_->zoneCount);
        frameOffsets_ = std::span<const uint32_t>(
            reinterpret_cast<const uint32_t*>(mappedData_ + header_->frameTableOffset),
            header_->frameTableCount);
        compressedData_ = std::span<const uint8_t>(
            mappedData_ + header_->compressedDataOffset, fileSize_ - size_t(header_->compressedDataOffset));
        preloadPool_ = std::span<const int16_t>(
            reinterpret_cast<const int16_t*>(mappedData_ + header_->preloadPoolOffset),
            (size_t(header_->compressedDataOffset) - size_t(header_->preloadPoolOffset)) / sizeof(int16_t));

        for (const SampleZone& z : zones_) {
            if (size_t(z.firstFrameTableIdx) + z.compressedFrameCount > frameOffsets_.size())
                throw std::runtime_error("Table de trames incoherente pour une zone.");
            if (z.compressedByteOffset > compressedData_.size() ||
                z.compressedByteSize > compressedData_.size() - z.compressedByteOffset)
                throw std::runtime_error("Bloc compresse de zone hors fichier.");
        }

        if (header_->uiSpriteCount > 0) {
            const uint64_t uiTableBytes = uint64_t(header_->uiSpriteCount) * sizeof(ui::UiSpriteAsset);
            if (!fits(header_->uiTableOffset, uiTableBytes, fileSize_))
                throw std::runtime_error("Table de sprites UI hors fichier.");
            if ((header_->uiPixelPoolOffset & 15ULL) != 0)
                throw std::runtime_error("uiPixelPoolOffset non aligne sur 16 octets.");
            if (header_->uiPixelPoolOffset > fileSize_)
                throw std::runtime_error("uiPixelPoolOffset hors fichier.");

            uiSprites_ = std::span<const ui::UiSpriteAsset>(
                reinterpret_cast<const ui::UiSpriteAsset*>(mappedData_ + header_->uiTableOffset),
                header_->uiSpriteCount);
            uiPixelPool_ = std::span<const uint8_t>(
                mappedData_ + header_->uiPixelPoolOffset, fileSize_ - size_t(header_->uiPixelPoolOffset));

            for (const auto& sp : uiSprites_) {
                if (sp.width == 0 || sp.height == 0 || sp.frameCount == 0 ||
                    (sp.height % sp.frameCount) != 0)
                    throw std::runtime_error("Geometrie UiSpriteAsset incoherente.");
                if ((sp.pixelByteOffset & 15u) != 0)
                    throw std::runtime_error("Sprite UI desaligne (16 octets requis).");
                if (sp.pixelByteOffset > uiPixelPool_.size() ||
                    sp.pixelByteSize > uiPixelPool_.size() - sp.pixelByteOffset)
                    throw std::runtime_error("Sprite UI hors du pool de pixels.");
                const uint64_t expectedBytes = uint64_t(sp.width) * uint64_t(sp.height) * 4ULL;
                if (uint64_t(sp.pixelByteSize) != expectedBytes)
                    throw std::runtime_error("Taille de sprite UI incoherente avec width*height*4.");
            }
            for (size_t i = 0; i < uiSprites_.size(); ++i)
                for (size_t j = i + 1; j < uiSprites_.size(); ++j)
                    if (uiSprites_[i].assetId == uiSprites_[j].assetId)
                        throw std::runtime_error("assetId UiSprite duplique.");
        }
    }

    const uint8_t* mappedData_ = nullptr;   // début de la banque
    size_t fileSize_ = 0;                   // taille de la banque
    const uint8_t* mapBase_ = nullptr;      // projection complète du fichier
    size_t mapSize_ = 0;
    const BankHeader* header_ = nullptr;
    std::span<const SampleZone> zones_;
    std::span<const uint32_t> frameOffsets_;
    std::span<const int16_t> preloadPool_;
    std::span<const uint8_t> compressedData_;
    std::span<const ui::UiSpriteAsset> uiSprites_;
    std::span<const uint8_t> uiPixelPool_;

#ifdef _WIN32
    HANDLE fileHandle_ = INVALID_HANDLE_VALUE;
    HANDLE mapHandle_ = nullptr;
    void mapFile(const std::filesystem::path& path) {
        fileHandle_ = CreateFileW(path.c_str(), GENERIC_READ,
                                   FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS, nullptr);
        if (fileHandle_ == INVALID_HANDLE_VALUE)
            throw std::runtime_error("Impossible d'ouvrir le fichier .sqbank.");
        LARGE_INTEGER size{};
        GetFileSizeEx(fileHandle_, &size);
        fileSize_ = static_cast<size_t>(size.QuadPart);
        mapHandle_ = CreateFileMappingW(fileHandle_, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (!mapHandle_) { CloseHandle(fileHandle_); fileHandle_ = INVALID_HANDLE_VALUE; throw std::runtime_error("Echec CreateFileMapping."); }
        mappedData_ = static_cast<const uint8_t*>(MapViewOfFile(mapHandle_, FILE_MAP_READ, 0, 0, 0));
        mapBase_ = mappedData_;
        mapSize_ = fileSize_;
        if (!mappedData_) {
            CloseHandle(mapHandle_); mapHandle_ = nullptr;
            CloseHandle(fileHandle_); fileHandle_ = INVALID_HANDLE_VALUE;
            throw std::runtime_error("Echec MapViewOfFile.");
        }
    }
    void unmapFile() noexcept {
        if (mapBase_) { UnmapViewOfFile(mapBase_); mapBase_ = nullptr; }
        mappedData_ = nullptr;
        if (mapHandle_) { CloseHandle(mapHandle_); mapHandle_ = nullptr; }
        if (fileHandle_ != INVALID_HANDLE_VALUE) { CloseHandle(fileHandle_); fileHandle_ = INVALID_HANDLE_VALUE; }
    }
#else
    int fd_ = -1;
    void mapFile(const std::filesystem::path& path) {
        fd_ = ::open(path.c_str(), O_RDONLY);
        if (fd_ < 0) throw std::runtime_error("Impossible d'ouvrir le fichier .sqbank.");
        struct stat st{};
        if (::fstat(fd_, &st) < 0) { ::close(fd_); fd_ = -1; throw std::runtime_error("Echec fstat."); }
        fileSize_ = static_cast<size_t>(st.st_size);
        if (fileSize_ == 0) { ::close(fd_); fd_ = -1; throw std::runtime_error("Fichier .sqbank vide."); }
        void* ptr = ::mmap(nullptr, fileSize_, PROT_READ, MAP_PRIVATE, fd_, 0);
        if (ptr == MAP_FAILED) { ::close(fd_); fd_ = -1; throw std::runtime_error("Echec mmap."); }
        ::madvise(ptr, fileSize_, MADV_RANDOM);
        mappedData_ = static_cast<const uint8_t*>(ptr);
        mapBase_ = mappedData_;
        mapSize_ = fileSize_;
    }
    void unmapFile() noexcept {
        if (mapBase_) { ::munmap(const_cast<uint8_t*>(mapBase_), mapSize_); mapBase_ = nullptr; }
        mappedData_ = nullptr;
        if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
    }
#endif
};

} // namespace audio::bank

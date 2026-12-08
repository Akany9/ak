#include "sqbank_loader.hpp"
#include "sqbank_ui_atlas.hpp"
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

static uint32_t fnv1a(std::string_view s) noexcept {
    uint32_t h = 2166136261u;
    for (char c : s) { h ^= uint8_t(c); h *= 16777619u; }
    return h;
}

struct SpriteSpec { uint32_t id; uint32_t off; uint32_t size; uint16_t w, h, fc; };

// poolBytes controle la taille REELLE du pool ecrit dans le fichier: trop petit
// pour forcer le rejet "hors bornes".
static fs::path buildBank(const std::vector<SpriteSpec>& specs, size_t poolBytes) {
    const fs::path p = fs::temp_directory_path() / ("sq_ui_" + std::to_string(std::rand()) + ".sqbank");

    audio::bank::BankHeader h{};
    h.magic = audio::bank::MAGIC_SQBK;
    h.version = audio::bank::FORMAT_VERSION;
    h.headerBytes = sizeof(audio::bank::BankHeader);
    h.sampleRate = 48000;
    h.zoneCount = 0;
    h.frameTableCount = 0;
    h.zonesOffset = sizeof(audio::bank::BankHeader);
    h.frameTableOffset = sizeof(audio::bank::BankHeader);
    h.preloadPoolOffset = sizeof(audio::bank::BankHeader);
    h.compressedDataOffset = sizeof(audio::bank::BankHeader);
    h.uiSpriteCount = uint32_t(specs.size());
    h.uiTableOffset = sizeof(audio::bank::BankHeader);
    uint64_t afterTable = h.uiTableOffset + specs.size() * sizeof(audio::ui::UiSpriteAsset);
    h.uiPixelPoolOffset = (afterTable + 15ULL) & ~uint64_t(15);

    std::vector<audio::ui::UiSpriteAsset> table;
    for (const auto& s : specs) {
        audio::ui::UiSpriteAsset a{};
        a.assetId = s.id; a.width = s.w; a.height = s.h; a.frameCount = s.fc;
        a.pixelByteOffset = s.off; a.pixelByteSize = s.size;
        table.push_back(a);
    }

    std::ofstream o(p, std::ios::binary);
    o.write(reinterpret_cast<const char*>(&h), sizeof h);
    o.write(reinterpret_cast<const char*>(table.data()),
            std::streamsize(table.size() * sizeof(audio::ui::UiSpriteAsset)));
    std::vector<char> pad(size_t(h.uiPixelPoolOffset) - sizeof h
                               - table.size() * sizeof(audio::ui::UiSpriteAsset), 0);
    o.write(pad.data(), std::streamsize(pad.size()));
    std::vector<char> pool(poolBytes, char(0xAB));
    o.write(pool.data(), std::streamsize(pool.size()));
    return p;
}

template <typename F>
static bool expectThrow(F&& f, const char* what) {
    try { f(); } catch (const std::exception&) { return true; }
    std::cerr << "[ECHEC] aucune exception: " << what << '\n';
    return false;
}

int main() {
    bool ok = true;

    // 1. Clamp UV (tolerance flottante).
    audio::ui::UiSpriteAsset knob{};
    knob.width = 64; knob.height = 64 * 128; knob.frameCount = 128;
    const auto lo = audio::ui::computeFilmstripUv(knob, -0.2f);
    const auto hi = audio::ui::computeFilmstripUv(knob, 1.4f);
    if (std::fabs(lo.v0) > 1e-6f || std::fabs(hi.v1 - 1.0f) > 1e-6f) {
        ok = false; std::cerr << "[ECHEC] clamp UV\n";
    }

    // 2. Chemin nominal: un sprite 4x4 RGBA8 (64 octets), pool exact.
    const fs::path good = buildBank({{fnv1a("knob_reverb"), 0, 64, 4, 4, 1}}, 64);
    try {
        audio::bank::MappedSoundBank bank(good);
        const auto* sp = bank.findUiSprite(fnv1a("knob_reverb"));
        if (!sp || bank.findUiSprite(fnv1a("absent"))) { ok = false; std::cerr << "[ECHEC] lookup\n"; }
        else {
            const auto px = bank.getUiPixelData(*sp);
            if (px.size() != 64 || px[0] != uint8_t(0xAB) || px[63] != uint8_t(0xAB)) {
                ok = false; std::cerr << "[ECHEC] pixels\n";
            }
        }
    } catch (const std::exception& e) { ok = false; std::cerr << "[ECHEC] " << e.what() << '\n'; }
    fs::remove(good);

    // 3. Sprite hors des bornes du pool (pool trop petit).
    const fs::path oob = buildBank({{fnv1a("a"), 0, 64, 4, 4, 1}}, 16);
    ok &= expectThrow([&] { audio::bank::MappedSoundBank b(oob); }, "sprite hors pool");
    fs::remove(oob);

    // 4. Desalignement sur 16 octets.
    const fs::path mis = buildBank({{fnv1a("a"), 1, 64, 4, 4, 1}}, 80);
    ok &= expectThrow([&] { audio::bank::MappedSoundBank b(mis); }, "sprite desaligne");
    fs::remove(mis);

    // 5. assetId duplique.
    const fs::path dup = buildBank({{fnv1a("a"), 0, 64, 4, 4, 1}, {fnv1a("a"), 64, 64, 4, 4, 1}}, 128);
    ok &= expectThrow([&] { audio::bank::MappedSoundBank b(dup); }, "assetId duplique");
    fs::remove(dup);

    std::cout << (ok ? "[OK] atlas UI\n" : "[ECHEC]\n");
    return ok ? 0 : 1;
}

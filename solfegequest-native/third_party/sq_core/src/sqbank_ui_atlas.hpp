#pragma once
#include <algorithm>
#include <cstdint>

namespace audio::ui {

#pragma pack(push, 1)
// 32 octets exacts: table indexable en O(1), alignable sur 16 octets.
struct UiSpriteAsset {
    uint32_t assetId = 0;
    uint16_t width = 0;
    uint16_t height = 0;
    uint16_t frameCount = 1;  // 1 = image fixe
    uint16_t flags = 0;       // bit0 = filmstrip vertical
    uint32_t pixelByteOffset = 0; // relatif a uiPixelPoolOffset
    uint32_t pixelByteSize = 0;   // width * (height/frameCount) * 4 * frameCount
    uint8_t reserved[12] = {};
};
#pragma pack(pop)
static_assert(sizeof(UiSpriteAsset) == 32, "UiSpriteAsset doit faire 32 octets");

struct UvRect { float u0, v0, u1, v1; };

// t dans [0,1] -> rectangle UV de la vignette correspondante dans le filmstrip.
inline UvRect computeFilmstripUv(const UiSpriteAsset& s, float t) noexcept {
    UvRect r{0.0f, 0.0f, 1.0f, 1.0f};
    if (s.frameCount == 0 || s.height == 0) return r;
    t = std::clamp(t, 0.0f, 1.0f);
    const uint32_t frame = uint32_t(t * float(s.frameCount - 1) + 0.5f);
    const float step = 1.0f / float(s.frameCount);
    r.v0 = float(frame) * step;
    r.v1 = r.v0 + step;
    return r;
}

} // namespace audio::ui

#pragma once

#include <windows.h>

#include <d2d1_1.h>
#include <wrl/client.h>

#include <cstdint>
#include <string>
#include <unordered_map>

namespace segah {

enum class IconId : std::uint8_t {
    Copy,
    Check,
    Heart,
    Settings,
    Info,
    Back,
    ChevronDown,
    Sun,
    Moon,
    Sunrise,
    Windows,
    Power,
    Star,
    Dawn,
    Sunset,
    Midnight,
    Calendar,
    Pin,
    More,
    AppDark,
    AppLight,
    Blu,
    Github,
};

class IconCache {
public:
    IconCache() = default;
    ~IconCache();

    IconCache(const IconCache&) = delete;
    IconCache& operator=(const IconCache&) = delete;

    bool Initialize(ID2D1Device* device, HINSTANCE instance);
    void Shutdown();

    bool Draw(ID2D1DeviceContext* context, IconId icon, float centerX, float centerY, float sizePx,
              const D2D1_COLOR_F& color);

private:
    struct BitmapKey {
        std::uint8_t icon = 0;
        std::uint8_t r = 0;
        std::uint8_t g = 0;
        std::uint8_t b = 0;
        std::uint16_t pixels = 0;

        bool operator==(const BitmapKey& other) const {
            return icon == other.icon && r == other.r && g == other.g && b == other.b &&
                   pixels == other.pixels;
        }
    };
    struct BitmapKeyHash {
        std::size_t operator()(const BitmapKey& key) const;
    };

    ID2D1Bitmap* BitmapFor(IconId icon, int pixels, const D2D1_COLOR_F& color);
    const std::string& SvgSource(IconId icon);
    static UINT ResourceIdFor(IconId icon);

    ID2D1Device* device_ = nullptr;
    HINSTANCE instance_ = nullptr;
    Microsoft::WRL::ComPtr<ID2D1DeviceContext> context_;
    void* rasterizer_ = nullptr;
    std::unordered_map<IconId, std::string> sources_;
    std::unordered_map<BitmapKey, Microsoft::WRL::ComPtr<ID2D1Bitmap>, BitmapKeyHash> bitmaps_;
};

}

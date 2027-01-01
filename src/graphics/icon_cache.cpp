#include "icon_cache.hpp"

#include <nanosvg.h>
#include <nanosvgrast.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "resource_ids.hpp"

namespace segah {
namespace {

constexpr int kSupersample = 2;
constexpr int kMinPixels = 8;
constexpr int kMaxPixels = 256;

std::uint8_t ToByte(float channel) {
    return static_cast<std::uint8_t>(std::clamp(std::lround(channel * 255.0F), 0L, 255L));
}

std::string WithColor(const std::string& svg, const D2D1_COLOR_F& color) {
    char hex[8];
    std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", ToByte(color.r), ToByte(color.g),
                  ToByte(color.b));
    std::string tinted = svg;
    constexpr char kCurrentColor[] = "currentColor";
    std::size_t position = 0;
    while ((position = tinted.find(kCurrentColor, position)) != std::string::npos) {
        tinted.replace(position, sizeof(kCurrentColor) - 1, hex);
        position += std::strlen(hex);
    }
    return tinted;
}

}

IconCache::~IconCache() {
    Shutdown();
}

bool IconCache::Initialize(ID2D1Device* device, HINSTANCE instance) {
    Shutdown();
    if (device == nullptr || instance == nullptr) {
        return false;
    }
    device_ = device;
    instance_ = instance;
    if (FAILED(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,
                                           context_.ReleaseAndGetAddressOf()))) {
        Shutdown();
        return false;
    }
    rasterizer_ = nsvgCreateRasterizer();
    if (rasterizer_ == nullptr) {
        Shutdown();
        return false;
    }
    return true;
}

void IconCache::Shutdown() {
    bitmaps_.clear();
    sources_.clear();
    if (rasterizer_ != nullptr) {
        nsvgDeleteRasterizer(static_cast<NSVGrasterizer*>(rasterizer_));
        rasterizer_ = nullptr;
    }
    context_.Reset();
    device_ = nullptr;
    instance_ = nullptr;
}

bool IconCache::Draw(ID2D1DeviceContext* context, IconId icon, float centerX, float centerY,
                     float sizePx, const D2D1_COLOR_F& color) {
    if (context == nullptr || sizePx <= 0.0F) {
        return false;
    }
    const int pixels =
        std::clamp(static_cast<int>(std::lround(sizePx * kSupersample)), kMinPixels, kMaxPixels);
    ID2D1Bitmap* const bitmap = BitmapFor(icon, pixels, color);
    if (bitmap == nullptr) {
        return false;
    }
    const float half = sizePx * 0.5F;
    context->DrawBitmap(bitmap,
                        D2D1::RectF(centerX - half, centerY - half, centerX + half, centerY + half),
                        color.a, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr);
    return true;
}

ID2D1Bitmap* IconCache::BitmapFor(IconId icon, int pixels, const D2D1_COLOR_F& color) {
    const BitmapKey key{static_cast<std::uint8_t>(icon), ToByte(color.r), ToByte(color.g),
                        ToByte(color.b), static_cast<std::uint16_t>(pixels)};
    const auto cached = bitmaps_.find(key);
    if (cached != bitmaps_.end()) {
        return cached->second.Get();
    }
    if (context_ == nullptr || rasterizer_ == nullptr) {
        return nullptr;
    }

    const std::string& source = SvgSource(icon);
    if (source.empty()) {
        return nullptr;
    }
    std::string tinted = WithColor(source, color);
    std::vector<char> markup(tinted.begin(), tinted.end());
    markup.push_back('\0');
    NSVGimage* const image = nsvgParse(markup.data(), "px", 96.0F);
    if (image == nullptr) {
        return nullptr;
    }

    const float scale = static_cast<float>(pixels) / std::max(image->width, image->height);
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(pixels) * pixels * 4, 0);
    const float offsetX = (static_cast<float>(pixels) - image->width * scale) / 2.0F;
    const float offsetY = (static_cast<float>(pixels) - image->height * scale) / 2.0F;
    nsvgRasterize(static_cast<NSVGrasterizer*>(rasterizer_), image, offsetX, offsetY, scale,
                  rgba.data(), pixels, pixels, pixels * 4);
    nsvgDelete(image);

    std::vector<std::uint8_t> bgra(rgba.size());
    for (std::size_t i = 0; i < rgba.size(); i += 4) {
        const std::uint32_t alpha = rgba[i + 3];
        bgra[i] = static_cast<std::uint8_t>((rgba[i + 2] * alpha + 127) / 255);
        bgra[i + 1] = static_cast<std::uint8_t>((rgba[i + 1] * alpha + 127) / 255);
        bgra[i + 2] = static_cast<std::uint8_t>((rgba[i] * alpha + 127) / 255);
        bgra[i + 3] = static_cast<std::uint8_t>(alpha);
    }

    D2D1_BITMAP_PROPERTIES1 properties{};
    properties.pixelFormat =
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    properties.dpiX = 96.0F;
    properties.dpiY = 96.0F;
    properties.bitmapOptions = D2D1_BITMAP_OPTIONS_NONE;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
    if (FAILED(context_->CreateBitmap(D2D1::SizeU(pixels, pixels), bgra.data(), pixels * 4,
                                      properties, bitmap.ReleaseAndGetAddressOf()))) {
        return nullptr;
    }
    ID2D1Bitmap* const result = bitmap.Get();
    bitmaps_.emplace(key, std::move(bitmap));
    return result;
}

const std::string& IconCache::SvgSource(IconId icon) {
    const auto cached = sources_.find(icon);
    if (cached != sources_.end()) {
        return cached->second;
    }
    std::string& slot = sources_[icon];
    const UINT resourceId = ResourceIdFor(icon);
    if (resourceId == 0) {
        return slot;
    }
    const HRSRC resource = FindResourceW(instance_, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    if (resource == nullptr) {
        return slot;
    }
    const HGLOBAL loaded = LoadResource(instance_, resource);
    const DWORD size = SizeofResource(instance_, resource);
    const void* const data = loaded != nullptr ? LockResource(loaded) : nullptr;
    if (data == nullptr || size == 0) {
        return slot;
    }
    slot.assign(static_cast<const char*>(data), size);
    return slot;
}

UINT IconCache::ResourceIdFor(IconId icon) {
    switch (icon) {
        case IconId::Copy:
            return IDR_ICON_COPY;
        case IconId::Check:
            return IDR_ICON_CHECK;
        case IconId::Heart:
            return IDR_ICON_HEART;
        case IconId::Settings:
            return IDR_ICON_SETTINGS;
        case IconId::Info:
            return IDR_ICON_INFO;
        case IconId::Back:
            return IDR_ICON_BACK;
        case IconId::ChevronDown:
            return IDR_ICON_CHEVRON_DOWN;
        case IconId::Sun:
            return IDR_ICON_SUN;
        case IconId::Moon:
            return IDR_ICON_MOON;
        case IconId::Sunrise:
            return IDR_ICON_SUNRISE;
        case IconId::Windows:
            return IDR_ICON_WINDOWS;
        case IconId::Power:
            return IDR_ICON_POWER;
        case IconId::Star:
            return IDR_ICON_STAR;
        case IconId::Dawn:
            return IDR_ICON_DAWN;
        case IconId::Sunset:
            return IDR_ICON_SUNSET;
        case IconId::Midnight:
            return IDR_ICON_MIDNIGHT;
        case IconId::Calendar:
            return IDR_ICON_CALENDAR;
        case IconId::Pin:
            return IDR_ICON_PIN;
        case IconId::More:
            return IDR_ICON_MORE;
        case IconId::AppDark:
            return IDR_ICON_APP_DARK;
        case IconId::AppLight:
            return IDR_ICON_APP_LIGHT;
        case IconId::Blu:
            return IDR_ICON_BLU;
        case IconId::Github:
            return IDR_ICON_GITHUB;
    }
    return 0;
}

std::size_t IconCache::BitmapKeyHash::operator()(const BitmapKey& key) const {
    std::uint64_t hash = key.icon;
    hash = hash * 131 + key.r;
    hash = hash * 131 + key.g;
    hash = hash * 131 + key.b;
    hash = hash * 131 + key.pixels;
    return static_cast<std::size_t>(hash);
}

}

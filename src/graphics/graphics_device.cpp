#include "graphics_device.hpp"

#include <cwchar>
#include <iterator>

#include "resource_ids.hpp"

namespace segah {

GraphicsDevice::~GraphicsDevice() {
    Shutdown();
}

bool GraphicsDevice::Initialize(HINSTANCE instance) {
    return InitGraphics3D() && InitDirect2D() && InitComposition() && InitText(instance);
}

void GraphicsDevice::Shutdown() {
    formats_.clear();
    deviceLost_ = false;
    fontCollection_.Reset();
    if (dwriteFactory_ != nullptr && fontLoader_ != nullptr) {
        dwriteFactory_->UnregisterFontFileLoader(fontLoader_.Get());
    }
    fontLoader_.Reset();
    dwriteFactory_.Reset();
    familyName_.clear();
    compDevice_.Reset();
    d2dDevice_.Reset();
    d2dFactory_.Reset();
    dxgiDevice_.Reset();
    d3dDevice_.Reset();
}

bool GraphicsDevice::InitGraphics3D() {
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0};
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> immediate;
    HRESULT result = D3D11CreateDevice(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
        static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION,
        d3dDevice_.ReleaseAndGetAddressOf(), nullptr, immediate.ReleaseAndGetAddressOf());
    if (FAILED(result)) {
        result = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
            static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION,
            d3dDevice_.ReleaseAndGetAddressOf(), nullptr, immediate.ReleaseAndGetAddressOf());
    }
    return SUCCEEDED(result) && SUCCEEDED(d3dDevice_.As(&dxgiDevice_));
}

bool GraphicsDevice::InitDirect2D() {
    D2D1_FACTORY_OPTIONS const factoryOptions{};
    HRESULT const result = D2D1CreateFactory(
        D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &factoryOptions,
        reinterpret_cast<void**>(d2dFactory_.ReleaseAndGetAddressOf()));
    return SUCCEEDED(result) && SUCCEEDED(d2dFactory_->CreateDevice(
                                    dxgiDevice_.Get(), d2dDevice_.ReleaseAndGetAddressOf()));
}

bool GraphicsDevice::InitComposition() {
    return SUCCEEDED(
        DCompositionCreateDevice(dxgiDevice_.Get(), __uuidof(IDCompositionDevice),
                                 reinterpret_cast<void**>(compDevice_.ReleaseAndGetAddressOf())));
}

bool GraphicsDevice::InitText(HINSTANCE instance) {
    HRESULT const result =
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory5),
                            reinterpret_cast<IUnknown**>(dwriteFactory_.ReleaseAndGetAddressOf()));
    if (FAILED(result)) {
        return false;
    }

    // Fonts are served straight from the exe's resources: nothing is written to
    // disk, so there is no temp file to clean up (even after a crash).
    constexpr int kEmbeddedFonts[] = {
        IDR_ESTEDAD_LIGHT, IDR_ESTEDAD_REGULAR, IDR_ESTEDAD_MEDIUM,
    };

    Microsoft::WRL::ComPtr<IDWriteFontSetBuilder> setBuilderBase;
    Microsoft::WRL::ComPtr<IDWriteFontSetBuilder1> setBuilder;
    if (FAILED(dwriteFactory_->CreateInMemoryFontFileLoader(
            fontLoader_.ReleaseAndGetAddressOf())) ||
        FAILED(dwriteFactory_->RegisterFontFileLoader(fontLoader_.Get())) ||
        FAILED(dwriteFactory_->CreateFontSetBuilder(setBuilderBase.ReleaseAndGetAddressOf())) ||
        FAILED(setBuilderBase.As(&setBuilder))) {
        return true;
    }

    int embeddedCount = 0;
    for (const int resourceId : kEmbeddedFonts) {
        HRSRC const resource = FindResourceW(instance, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
        HGLOBAL const loaded = resource != nullptr ? LoadResource(instance, resource) : nullptr;
        const void* const data = loaded != nullptr ? LockResource(loaded) : nullptr;
        const DWORD size = resource != nullptr ? SizeofResource(instance, resource) : 0;
        Microsoft::WRL::ComPtr<IDWriteFontFile> fontFile;
        if (data == nullptr || size == 0 ||
            FAILED(fontLoader_->CreateInMemoryFontFileReference(
                dwriteFactory_.Get(), data, size, nullptr, fontFile.ReleaseAndGetAddressOf())) ||
            FAILED(setBuilder->AddFontFile(fontFile.Get()))) {
            continue;
        }
        ++embeddedCount;
    }
    if (embeddedCount == 0) {
        return true;
    }

    Microsoft::WRL::ComPtr<IDWriteFontSet> fontSet;
    if (FAILED(setBuilder->CreateFontSet(fontSet.ReleaseAndGetAddressOf()))) {
        return true;
    }
    dwriteFactory_->CreateFontCollectionFromFontSet(fontSet.Get(),
                                                    fontCollection_.ReleaseAndGetAddressOf());

    Microsoft::WRL::ComPtr<IDWriteFontFamily> family;
    Microsoft::WRL::ComPtr<IDWriteLocalizedStrings> familyNames;
    if (fontCollection_ != nullptr &&
        SUCCEEDED(fontCollection_->GetFontFamily(0, family.ReleaseAndGetAddressOf())) &&
        family != nullptr &&
        SUCCEEDED(family->GetFamilyNames(familyNames.ReleaseAndGetAddressOf())) &&
        familyNames != nullptr) {
        wchar_t name[128]{};
        if (SUCCEEDED(familyNames->GetString(0, name, static_cast<UINT32>(std::size(name))))) {
            familyName_ = name;
        }
    }
    return true;
}

Microsoft::WRL::ComPtr<IDWriteTextFormat> GraphicsDevice::CreateTextFormat(
    float size, DWRITE_TEXT_ALIGNMENT alignment, DWRITE_READING_DIRECTION direction,
    DWRITE_WORD_WRAPPING wrapping, DWRITE_PARAGRAPH_ALIGNMENT paragraph,
    DWRITE_FONT_WEIGHT weight) {
    const TextFormatKey key{size, static_cast<int>(alignment), static_cast<int>(direction),
                            static_cast<int>(wrapping), static_cast<int>(paragraph),
                            static_cast<int>(weight)};
    const auto found = formats_.find(key);
    if (found != formats_.end()) {
        return found->second;
    }
    auto format = BuildTextFormat(size, alignment, direction, wrapping, paragraph, weight);
    if (format != nullptr) {
        formats_.emplace(key, format);
    }
    return format;
}

Microsoft::WRL::ComPtr<IDWriteTextFormat> GraphicsDevice::BuildTextFormat(
    float size, DWRITE_TEXT_ALIGNMENT alignment, DWRITE_READING_DIRECTION direction,
    DWRITE_WORD_WRAPPING wrapping, DWRITE_PARAGRAPH_ALIGNMENT paragraph,
    DWRITE_FONT_WEIGHT weight) const {
    Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
    if (dwriteFactory_ == nullptr) {
        return format;
    }
    HRESULT result = E_FAIL;
    if (fontCollection_ != nullptr) {
        const wchar_t* familyName = familyName_.empty() ? L"Estedad" : familyName_.c_str();
        result = dwriteFactory_->CreateTextFormat(
            familyName, fontCollection_.Get(), weight, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, size, L"fa-IR", format.ReleaseAndGetAddressOf());
    }
    if (FAILED(result)) {
        result = dwriteFactory_->CreateTextFormat(
            L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, size, L"fa-IR", format.ReleaseAndGetAddressOf());
    }
    if (FAILED(result) || format == nullptr) {
        return format;
    }
    format->SetTextAlignment(alignment);
    format->SetParagraphAlignment(paragraph);
    format->SetReadingDirection(direction);
    format->SetWordWrapping(wrapping);
    return format;
}

}

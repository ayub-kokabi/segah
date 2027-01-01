#pragma once

#include <windows.h>

#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwrite_3.h>
#include <dxgi1_3.h>
#include <wrl/client.h>

#include <map>
#include <string>
#include <tuple>

namespace segah {

class GraphicsDevice {
public:
    GraphicsDevice() = default;
    ~GraphicsDevice();

    GraphicsDevice(const GraphicsDevice&) = delete;
    GraphicsDevice& operator=(const GraphicsDevice&) = delete;

    bool Initialize(HINSTANCE instance);
    void Shutdown();

    bool DeviceLost() const { return deviceLost_; }
    void MarkDeviceLost() { deviceLost_ = true; }

    ID3D11Device* D3DDevice() const { return d3dDevice_.Get(); }
    IDXGIDevice* DxgiDevice() const { return dxgiDevice_.Get(); }
    ID2D1Factory1* D2DFactory() const { return d2dFactory_.Get(); }
    ID2D1Device* D2DDevice() const { return d2dDevice_.Get(); }
    IDCompositionDevice* CompositionDevice() const { return compDevice_.Get(); }
    IDWriteFactory5* TextFactory() const { return dwriteFactory_.Get(); }

    Microsoft::WRL::ComPtr<IDWriteTextFormat> CreateTextFormat(
        float size, DWRITE_TEXT_ALIGNMENT alignment, DWRITE_READING_DIRECTION direction,
        DWRITE_WORD_WRAPPING wrapping,
        DWRITE_PARAGRAPH_ALIGNMENT paragraph = DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
        DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL);

private:
    struct TextFormatKey {
        float size;
        int alignment;
        int direction;
        int wrapping;
        int paragraph;
        int weight;

        bool operator<(const TextFormatKey& other) const {
            return std::tie(size, alignment, direction, wrapping, paragraph, weight) <
                   std::tie(other.size, other.alignment, other.direction, other.wrapping,
                            other.paragraph, other.weight);
        }
    };

    bool InitGraphics3D();
    bool InitDirect2D();
    bool InitComposition();
    bool InitText(HINSTANCE instance);
    Microsoft::WRL::ComPtr<IDWriteTextFormat> BuildTextFormat(
        float size, DWRITE_TEXT_ALIGNMENT alignment, DWRITE_READING_DIRECTION direction,
        DWRITE_WORD_WRAPPING wrapping, DWRITE_PARAGRAPH_ALIGNMENT paragraph,
        DWRITE_FONT_WEIGHT weight) const;

    Microsoft::WRL::ComPtr<ID3D11Device> d3dDevice_;
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice_;
    Microsoft::WRL::ComPtr<ID2D1Factory1> d2dFactory_;
    Microsoft::WRL::ComPtr<ID2D1Device> d2dDevice_;
    Microsoft::WRL::ComPtr<IDCompositionDevice> compDevice_;
    Microsoft::WRL::ComPtr<IDWriteFactory5> dwriteFactory_;
    Microsoft::WRL::ComPtr<IDWriteFontCollection1> fontCollection_;
    Microsoft::WRL::ComPtr<IDWriteInMemoryFontFileLoader> fontLoader_;
    std::wstring familyName_;
    std::map<TextFormatKey, Microsoft::WRL::ComPtr<IDWriteTextFormat>> formats_;
    bool deviceLost_ = false;
};

}

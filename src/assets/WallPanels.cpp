#include "assets/WallPanels.h"
#include "assets/AssetCache.h"
#include "assets/Skin.h"
#include "levels/LevelThemes.h"

#include <array>
#include <stdexcept>

#include "platform/windows/Window.h"

#include <wincodec.h> // needs <windows.h>, which Window.h provides
#include <wrl/client.h>

#pragma comment(lib, "windowscodecs.lib")

namespace {
constexpr unsigned kMaxPanelDimension = 2048;
using Microsoft::WRL::ComPtr;
std::vector<std::uint32_t> readPixels(IWICImagingFactory *factory, const std::filesystem::path &path, unsigned &w, unsigned &h) {
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> convert;

    if (FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                  &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || !w || !h || w > kMaxPanelDimension || h > kMaxPanelDimension ||
        FAILED(factory->CreateFormatConverter(&convert)) ||
        FAILED(convert->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0,
                                   WICBitmapPaletteTypeCustom)))
        throw std::runtime_error("Cannot decode wall panel " + path.filename().string());
    std::vector<std::uint32_t> pixels(std::size_t(w) * h);
    if (FAILED(convert->CopyPixels(nullptr, w * 4, w * h * 4, reinterpret_cast<BYTE *>(pixels.data()))))
        throw std::runtime_error("Cannot read wall panel pixels");
    return pixels;
}
struct Apartment {
    HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Apartment() {
        if (SUCCEEDED(status))
            CoUninitialize();
    }
};
} // namespace

void addWallPanels(Scene &scene, const std::filesystem::path &assets, std::span<const Picture> pictures,
                   AssetCache &cache) {
    Apartment apartment;
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
        throw std::runtime_error("Windows imaging component is unavailable");
    const auto decode = [&](const auto &path, auto &w, auto &h) { return readPixels(factory.Get(), path, w, h); };
    constexpr std::array names{"comp1_4", "aqmetl01", "grk_arch_tcap", "plank4", "gig1_skull", "aqconc03"};
    std::array<Skin, names.size()> skins{};
    for (const auto &[room, at, normal] : pictures) {
        const auto index = kLevelThemes[sectors[room].level].wallPanel;
        if (!skins[index].width) {
            const std::string name = names[index];
            auto it = cache.panels.find(name);
            if (it == cache.panels.end()) {
                constexpr unsigned scale = 4;
                unsigned w{}, h{};
                auto pixels = decode(assets / "panels" / (name + ".png"), w, h);
                AssetCache::Surface surface{w * scale, h * scale, refineRgba(pixels, w, h, scale), {}};
                it = cache.panels.emplace(name, std::move(surface)).first;
            }
            skins[index] = it->second.append(scene);
        }
        const Vec3 across = Vec3{normal.z, 0, -normal.x} * 1.7f, up{0, 1.05f, 0};
        Mesh mesh;
        mesh.vertices = {{at - across + up, normal, 0, 0},
                         {at + across + up, normal, 1, 0},
                         {at + across - up, normal, 1, 1},
                         {at - across - up, normal, 0, 1}};
        mesh.indices = {0, 2, 1, 0, 3, 2};
        scene.instances.push_back({.mesh = static_cast<std::uint32_t>(scene.meshes.size()),
                                   .albedo = {1.3f, 1.3f, 1.3f},
                                   .reflectivity = .03f,
                                   .material = gpu::kPaint,
                                   .mask = 1,
                                   .motion = Motion::Fixed,
                                   .firstRoom = room,
                                   .lastRoom = room,
                                   .skin = skins[index]});
        scene.meshes.push_back(std::make_shared<Mesh>(std::move(mesh)));
    }
}

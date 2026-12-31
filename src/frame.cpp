#include "frame.h"
#include <memory>
#include <d3d11.h>
#include <dxgi.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>

namespace screen {
using namespace winrt;
namespace dx = winrt::Windows::Graphics::DirectX;
using namespace winrt::Windows::Graphics::Capture;
Frame capture(HWND window) {
    if (!GraphicsCaptureSession::IsSupported())
        throw hresult_error(E_NOTIMPL);
    Frame result;
    auto interop = get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    GraphicsCaptureItem item{nullptr};
    if (window) {
        GetWindowRect(window, &result.bounds);
        check_hresult(interop->CreateForWindow(window, guid_of<GraphicsCaptureItem>(), put_abi(item)));
    } else {
        POINT p{};
        GetCursorPos(&p);
        auto monitor = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
        MONITORINFO info{sizeof info};
        check_bool(GetMonitorInfoW(monitor, &info));
        result.bounds = info.rcMonitor;
        check_hresult(interop->CreateForMonitor(monitor, guid_of<GraphicsCaptureItem>(), put_abi(item)));
    }
    com_ptr<ID3D11Device> gpu;
    com_ptr<ID3D11DeviceContext> ctx;
    check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                    D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                                    gpu.put(), nullptr, ctx.put()));
    com_ptr<::IInspectable> device;
    check_hresult(CreateDirect3D11DeviceFromDXGIDevice(gpu.as<IDXGIDevice>().get(), device.put()));
    auto pool = Direct3D11CaptureFramePool::CreateFreeThreaded(
        device.as<dx::Direct3D11::IDirect3DDevice>(), dx::DirectXPixelFormat::B8G8R8A8UIntNormalized, 1,
        item.Size());
    auto signal = std::make_shared<handle>(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    check_bool(static_cast<bool>(*signal));
    auto token = pool.FrameArrived([signal](auto const&, auto const&) { SetEvent(signal->get()); });
    auto session = pool.CreateCaptureSession(item);
    session.IsCursorCaptureEnabled(false);
    session.StartCapture();
    auto wait = WaitForSingleObject(signal->get(), 1800);
    pool.FrameArrived(token);
    auto frame = pool.TryGetNextFrame();
    session.Close();
    if (wait != WAIT_OBJECT_0 || !frame) {
        pool.Close();
        throw hresult_error(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    }
    auto surface =
        frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
    com_ptr<ID3D11Texture2D> texture;
    check_hresult(surface->GetInterface(__uuidof(ID3D11Texture2D), texture.put_void()));
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    if (!window && (int(desc.Width) != result.width() || int(desc.Height) != result.height()))
        throw hresult_error(E_CHANGED_STATE);
    result.bounds.right = result.bounds.left + desc.Width;
    result.bounds.bottom = result.bounds.top + desc.Height;
    desc.BindFlags = 0;
    desc.MiscFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    com_ptr<ID3D11Texture2D> staging;
    check_hresult(gpu->CreateTexture2D(&desc, nullptr, staging.put()));
    ctx->CopyResource(staging.get(), texture.get());
    frame.Close();
    pool.Close();
    size_t stride = size_t(desc.Width) * 4;
    result.pixels.resize(stride * desc.Height);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    check_hresult(ctx->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
    for (unsigned y = 0; y < desc.Height; ++y)
        memcpy(result.pixels.data() + y * stride,
               static_cast<unsigned char*>(mapped.pData) + y * mapped.RowPitch, stride);
    ctx->Unmap(staging.get(), 0);
    return result;
}
} // namespace screen

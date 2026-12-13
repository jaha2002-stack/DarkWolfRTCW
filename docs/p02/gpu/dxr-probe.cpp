#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <cstdio>

using Microsoft::WRL::ComPtr;

int main()
{
    ComPtr<IDXGIFactory4> factory;
    const HRESULT factoryHr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    if (FAILED(factoryHr)) {
        std::fprintf(stderr, "CreateDXGIFactory1 failed: 0x%08X\n", static_cast<unsigned>(factoryHr));
        return 1;
    }

    std::puts("luid,software,vendorId,deviceId,dxrTier,deviceHr,featureHr");
    for (UINT index = 0; ; ++index) {
        ComPtr<IDXGIAdapter1> adapter;
        const HRESULT enumHr = factory->EnumAdapters1(index, &adapter);
        if (enumHr == DXGI_ERROR_NOT_FOUND)
            return 0;
        if (FAILED(enumHr)) {
            std::fprintf(stderr, "EnumAdapters1 failed: 0x%08X\n", static_cast<unsigned>(enumHr));
            return 1;
        }

        DXGI_ADAPTER_DESC1 desc = {};
        if (FAILED(adapter->GetDesc1(&desc)))
            return 1;

        ComPtr<ID3D12Device> device;
        const HRESULT deviceHr = D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device));
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 options = {};
        const HRESULT featureHr = SUCCEEDED(deviceHr)
            ? device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &options, static_cast<UINT>(sizeof(options)))
            : deviceHr;

        std::printf("%08X:%08X,%u,%04X,%04X,%u,%08X,%08X\n",
            static_cast<unsigned>(desc.AdapterLuid.HighPart), static_cast<unsigned>(desc.AdapterLuid.LowPart),
            unsigned((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0), desc.VendorId, desc.DeviceId,
            static_cast<unsigned>(options.RaytracingTier), static_cast<unsigned>(deviceHr),
            static_cast<unsigned>(featureHr));
    }
}

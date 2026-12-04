#pragma once

#include <cstdint>
#include <d3d12.h>
#include <dxgi.h>
#include "gl_d3d12profile.h"
#include "gl_d3d12hang.h"

inline HRESULT QD3D12_FenceStatus(ID3D12Fence* fence, UINT64 value)
{
	const UINT64 completed = fence->GetCompletedValue();
	if (completed == UINT64_MAX)
		return DXGI_ERROR_DEVICE_REMOVED;
	return completed >= value ? S_OK : S_FALSE;
}

inline HRESULT QD3D12_WaitForFence(ID3D12Fence* fence, HANDLE event, UINT64 value,
	DWORD timeoutMs, const char* waitMetric, const char* stage)
{
	if (!value)
		return S_OK;
	if (!fence || !event)
		return E_POINTER;

	QD3D12HangScope watch(stage);
	HRESULT hr = QD3D12_FenceStatus(fence, value);
	if (hr != S_FALSE)
		return hr;

	hr = fence->SetEventOnCompletion(value, event);
	if (FAILED(hr))
		return hr;

	QD3D12CpuTimer timer(waitMetric);
	const DWORD result = WaitForSingleObject(event, timeoutMs);
	if (result == WAIT_TIMEOUT)
		return HRESULT_FROM_WIN32(WAIT_TIMEOUT);
	if (result == WAIT_FAILED)
		return HRESULT_FROM_WIN32(GetLastError());
	if (result != WAIT_OBJECT_0)
		return E_FAIL;

	hr = QD3D12_FenceStatus(fence, value);
	return hr == S_FALSE ? E_FAIL : hr;
}

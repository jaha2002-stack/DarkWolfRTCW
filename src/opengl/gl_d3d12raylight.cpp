#include "../game/dw_ula08a1.h"
#include "../client/dw_ula05.h"
#include "opengl.h"
#include "../game/dw_ula03.h"
#include "../game/dw_ula08a.h"
#include "../game/dw_ula04.h"
#include "../renderer/dw_p04f.h"

#if defined(_MSC_VER)
extern void __cdecl Com_Printf(const char* fmt, ...);
#endif

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>
#include <dxcapi.h>
#include <wrl/client.h>

#include <stdint.h>
#include <vector>
#include <unordered_map>
#include <thread>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <utility>
#include <string>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <assert.h>
#include "gl_d3d12fence.h"
#include "dw_p02b_color_contract.h"
#include "dw_def005_blas_arena.h"
#include "../renderer/dw_p03b_animated_contract.h"

#pragma comment(lib, "dxcompiler.lib")
#pragma comment(lib, "d3dcompiler.lib")

using Microsoft::WRL::ComPtr;

bool QD3D12_P00DiagnosticsEnabled();
void QD3D12_ReportFatalDiagnostic(const char* message);

// ============================================================
// Logging / checks
// ============================================================

static void glRaytracingLog(const char* fmt, ...)
{
	char buffer[4096];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buffer, sizeof(buffer), fmt, args);
	va_end(args);
	OutputDebugStringA(buffer);
	OutputDebugStringA("\n");
}

static void glRaytracingFatal(const char* fmt, ...)
{
	char buffer[4096];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buffer, sizeof(buffer), fmt, args);
	va_end(args);
	OutputDebugStringA(buffer);
	OutputDebugStringA("\n");
	Com_Printf("^1DXR ERROR:^7 %s\n", buffer);
}

static int glRaytracingHandleFailure(HRESULT hr, const char* what, const char* file, int line);
static int glRaytracingShouldAbortWork(void);

#define GLR_CHECK(x) \
    do { HRESULT _hr = (x); if (FAILED(_hr)) { glRaytracingHandleFailure(_hr, #x, __FILE__, __LINE__); return 0; } } while (0)

#define GLR_CHECKV(x) \
    do { HRESULT _hr = (x); if (FAILED(_hr)) { glRaytracingHandleFailure(_hr, #x, __FILE__, __LINE__); return; } } while (0)

// ============================================================
// Helpers
// ============================================================

static UINT64 glRaytracingAlignUp(UINT64 v, UINT64 a)
{
	return (v + (a - 1)) & ~(a - 1);
}

template<typename T>
static T glRaytracingClamp(T v, T lo, T hi)
{
	return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static DXGI_FORMAT glRaytracingGetSrvFormatForDepth(DXGI_FORMAT fmt)
{
	switch (fmt)
	{
	case DXGI_FORMAT_D32_FLOAT:         return DXGI_FORMAT_R32_FLOAT;
	case DXGI_FORMAT_D24_UNORM_S8_UINT: return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
	case DXGI_FORMAT_D16_UNORM:         return DXGI_FORMAT_R16_UNORM;
	default:                            return fmt;
	}
}

struct glRaytracingBuffer_t
{
	ComPtr<ID3D12Resource> resource;
	UINT64 size;
	D3D12_GPU_VIRTUAL_ADDRESS gpuVA;

	glRaytracingBuffer_t()
	{
		size = 0;
		gpuVA = 0;
	}
};

static glRaytracingBuffer_t glRaytracingCreateBuffer(
	ID3D12Device* device,
	UINT64 size,
	D3D12_HEAP_TYPE heapType,
	D3D12_RESOURCE_STATES initialState,
	D3D12_RESOURCE_FLAGS flags)
{
	glRaytracingBuffer_t out;

	if (glRaytracingShouldAbortWork() || !device || size == 0)
		return out;

	D3D12_HEAP_PROPERTIES hp = {};
	hp.Type = heapType;

	D3D12_RESOURCE_DESC rd = {};
	rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	rd.Width = size;
	rd.Height = 1;
	rd.DepthOrArraySize = 1;
	rd.MipLevels = 1;
	rd.Format = DXGI_FORMAT_UNKNOWN;
	rd.SampleDesc.Count = 1;
	rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
	rd.Flags = flags;

	HRESULT hr = device->CreateCommittedResource(
		&hp,
		D3D12_HEAP_FLAG_NONE,
		&rd,
		initialState,
		nullptr,
		IID_PPV_ARGS(&out.resource));

	if (FAILED(hr))
	{
		glRaytracingHandleFailure(hr, "CreateCommittedResource", __FILE__, __LINE__);
		return out;
	}

	out.size = size;
	out.gpuVA = out.resource->GetGPUVirtualAddress();
	return out;
}

static bool glRaytracingMapCopy(ID3D12Resource* res, const void* src, size_t bytes)
{
	if (glRaytracingShouldAbortWork() || !res || !src || bytes == 0)
		return false;

	void* dst = nullptr;
	HRESULT hr = res->Map(0, nullptr, &dst);
	if (FAILED(hr) || !dst)
	{
		glRaytracingHandleFailure(FAILED(hr) ? hr : E_FAIL, "Map", __FILE__, __LINE__);
		return false;
	}

	memcpy(dst, src, bytes);
	res->Unmap(0, nullptr);
	return true;
}

static void glRaytracingTransition(
	ID3D12GraphicsCommandList* cmd,
	ID3D12Resource* res,
	D3D12_RESOURCE_STATES before,
	D3D12_RESOURCE_STATES after)
{
	if (!res || before == after)
		return;

	D3D12_RESOURCE_BARRIER b = {};
	b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	b.Transition.pResource = res;
	b.Transition.StateBefore = before;
	b.Transition.StateAfter = after;
	b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	cmd->ResourceBarrier(1, &b);
}

static D3D12_CPU_DESCRIPTOR_HANDLE glRaytracingOffsetCpu(D3D12_CPU_DESCRIPTOR_HANDLE h, UINT stride, UINT idx)
{
	h.ptr += UINT64(stride) * UINT64(idx);
	return h;
}

static D3D12_GPU_DESCRIPTOR_HANDLE glRaytracingOffsetGpu(D3D12_GPU_DESCRIPTOR_HANDLE h, UINT stride, UINT idx)
{
	h.ptr += UINT64(stride) * UINT64(idx);
	return h;
}

// ============================================================
// Shared command context
// ============================================================

enum { P01_BLAS, P01_TLAS, P01_DISPATCH, P01_RESOLVE, P04_OPAQUE, P04_ALPHA, ULA03A_PROBE, P01_DXR_QUERY_COUNT };

struct glRaytracingCmdContext_t
{
	ComPtr<ID3D12Device5> device;
	ComPtr<ID3D12CommandQueue> queue;

	ComPtr<ID3D12CommandAllocator> cmdAlloc;
	ComPtr<ID3D12GraphicsCommandList4> cmdList;
	UINT64 cmdLastFenceValue;

	ComPtr<ID3D12CommandAllocator> blasCmdAlloc;
	ComPtr<ID3D12GraphicsCommandList4> blasCmdList;
	UINT64 blasLastFenceValue;

	ComPtr<ID3D12CommandAllocator> tlasCmdAlloc;
	ComPtr<ID3D12GraphicsCommandList4> tlasCmdList;
	UINT64 tlasLastFenceValue;

	QD3D12TimestampQueries<P01_DXR_QUERY_COUNT> profile;
	ComPtr<ID3D12Fence> fence;
	HANDLE fenceEvent;
	UINT64 nextFenceValue;
	bool initialized;
	bool loggedFirstDispatch = false;

	glRaytracingCmdContext_t()
	{
		cmdLastFenceValue = 0;
		blasLastFenceValue = 0;
		tlasLastFenceValue = 0;
		fenceEvent = nullptr;
		nextFenceValue = 0;
		initialized = false;
	}
};

static glRaytracingCmdContext_t g_glRaytracingCmd;

struct glRaytracingCleanVisualSafety_t
{
	int safeMode;
	int errorLimit;
	int fenceWaitMs;
};

static glRaytracingCleanVisualSafety_t g_glRaytracingCleanVisualSafety = { 1, 2, 2500 };
struct glRaytracingCleanVisualPerformance_t
{
	int asyncSubmit;
	int buildInterval;
	int dispatchInterval;
};

static glRaytracingCleanVisualPerformance_t g_glRaytracingCleanVisualPerformance = { 1, 2, 1 };
static int g_glRaytracingCleanVisualBuildFrame = 0;
static int g_glRaytracingCleanVisualDispatchFrame = 0;
static int g_glRaytracingCleanVisualHasOutput = 0;
static ID3D12Resource* g_glRaytracingCleanVisualLastOutput = nullptr;
static volatile LONG g_glRaytracingDeviceLost = 0;
static HRESULT g_glRaytracingDeviceLostHr = S_OK;
static HRESULT g_glRaytracingDeviceRemovedReason = S_OK;
static int g_glRaytracingErrorCount = 0;

static int glRaytracingIsDeviceRemovedLike(HRESULT hr)
{
	return hr == DXGI_ERROR_DEVICE_REMOVED ||
		hr == DXGI_ERROR_DEVICE_RESET ||
		hr == DXGI_ERROR_DEVICE_HUNG;
}

static int glRaytracingCanLogError(void)
{
	int limit = g_glRaytracingCleanVisualSafety.errorLimit;
	if (limit < 1)
		limit = 1;

	if (g_glRaytracingErrorCount < limit)
	{
		++g_glRaytracingErrorCount;
		return 1;
	}
	return 0;
}

static void glRaytracingStopQueueWork(HRESULT hr, const char* work)
{
	if (InterlockedCompareExchange(&g_glRaytracingDeviceLost, 1, 0) != 0)
		return;

	g_glRaytracingDeviceLostHr = hr;
	g_glRaytracingDeviceRemovedReason = g_glRaytracingCmd.device
		? g_glRaytracingCmd.device->GetDeviceRemovedReason() : hr;
	Com_Printf("P02 DXR queue failure: stage=%s hr=0x%08X removedReason=0x%08X\n",
		work, unsigned(hr), unsigned(g_glRaytracingDeviceRemovedReason));
	QD3D12_ReportFatalDiagnostic(work);
}

static int glRaytracingHandleFailure(HRESULT hr, const char* what, const char* file, int line)
{
	if (glRaytracingIsDeviceRemovedLike(hr))
	{
		glRaytracingStopQueueWork(hr, what);
		return 0;
	}

	if (glRaytracingCanLogError())
	{
		glRaytracingFatal(
			"%s failed 0x%08X at %s:%d",
			what ? what : "D3D12 call",
			(unsigned)hr,
			file ? file : "?",
			line);
	}
	return 0;
}

static int glRaytracingShouldAbortWork(void)
{
	return g_glRaytracingDeviceLost != 0;
}

void glRaytracingSetCleanVisualSafetyOptions(int safeMode, int errorLimit, int fenceWaitMs)
{
	g_glRaytracingCleanVisualSafety.safeMode = safeMode ? 1 : 0;
	g_glRaytracingCleanVisualSafety.errorLimit = glRaytracingClamp<int>(errorLimit, 1, 64);
	g_glRaytracingCleanVisualSafety.fenceWaitMs = glRaytracingClamp<int>(fenceWaitMs, 250, 30000);
}

void glRaytracingSetCleanVisualPerformanceOptions(int asyncSubmit, int buildInterval, int dispatchInterval)
{
	g_glRaytracingCleanVisualPerformance.asyncSubmit = asyncSubmit ? 1 : 0;
	g_glRaytracingCleanVisualPerformance.buildInterval = glRaytracingClamp<int>(buildInterval, 1, 8);
	g_glRaytracingCleanVisualPerformance.dispatchInterval = glRaytracingClamp<int>(dispatchInterval, 1, 8);
}

int glRaytracingHasDeviceLost(void)
{
	return g_glRaytracingDeviceLost ? 1 : 0;
}

static bool glRaytracingWaitFenceValue(UINT64 value, const char* work, const char* metric = "cpu_dxr_fence_wait_ms")
{
	if (glRaytracingShouldAbortWork())
		return false;

	const DWORD waitMs = g_glRaytracingCleanVisualSafety.safeMode
		? DWORD(g_glRaytracingCleanVisualSafety.fenceWaitMs) : 30000;
	const HRESULT hr = QD3D12_WaitForFence(g_glRaytracingCmd.fence.Get(),
		g_glRaytracingCmd.fenceEvent, value, waitMs, metric, work);
	if (FAILED(hr))
	{
		glRaytracingStopQueueWork(hr, work);
		return false;
	}
	return true;
}

static UINT64 glRaytracingSignalQueue(void)
{
	const UINT64 value = g_glRaytracingCmd.nextFenceValue + 1;
	const HRESULT hr = g_glRaytracingCmd.queue->Signal(g_glRaytracingCmd.fence.Get(), value);
	if (FAILED(hr))
	{
		glRaytracingStopQueueWork(hr, "Signal");
		return 0;
	}
	g_glRaytracingCmd.nextFenceValue = value;
	return value;
}

static int glRaytracingInitCmdContext(void)
{
	if (g_glRaytracingCmd.initialized)
		return 1;

	ID3D12Device* baseDevice = QD3D12_GetDevice();
	ID3D12CommandQueue* baseQueue = QD3D12_GetQueue();

	if (!baseDevice || !baseQueue)
	{
		glRaytracingFatal("glRaytracingInitCmdContext: missing device or queue");
		return 0;
	}

	GLR_CHECK(baseDevice->QueryInterface(IID_PPV_ARGS(&g_glRaytracingCmd.device)));

	D3D12_FEATURE_DATA_D3D12_OPTIONS5 options5 = {};
	HRESULT optionsHr = g_glRaytracingCmd.device->CheckFeatureSupport(
		D3D12_FEATURE_D3D12_OPTIONS5,
		&options5,
		sizeof(options5));
	if (FAILED(optionsHr) || options5.RaytracingTier == D3D12_RAYTRACING_TIER_NOT_SUPPORTED)
	{
		glRaytracingFatal("D3D12 device does not report DXR raytracing support");
		return 0;
	}

	g_glRaytracingCmd.queue = baseQueue;

	GLR_CHECK(g_glRaytracingCmd.device->CreateCommandAllocator(
		D3D12_COMMAND_LIST_TYPE_DIRECT,
		IID_PPV_ARGS(&g_glRaytracingCmd.cmdAlloc)));

	GLR_CHECK(g_glRaytracingCmd.device->CreateCommandList(
		0,
		D3D12_COMMAND_LIST_TYPE_DIRECT,
		g_glRaytracingCmd.cmdAlloc.Get(),
		nullptr,
		IID_PPV_ARGS(&g_glRaytracingCmd.cmdList)));

	if (QD3D12_P00DiagnosticsEnabled())
		g_glRaytracingCmd.cmdList->SetName(L"P00 DXR Lighting");
	GLR_CHECK(g_glRaytracingCmd.cmdList->Close());

	GLR_CHECK(g_glRaytracingCmd.device->CreateCommandAllocator(
		D3D12_COMMAND_LIST_TYPE_DIRECT,
		IID_PPV_ARGS(&g_glRaytracingCmd.blasCmdAlloc)));

	GLR_CHECK(g_glRaytracingCmd.device->CreateCommandList(
		0,
		D3D12_COMMAND_LIST_TYPE_DIRECT,
		g_glRaytracingCmd.blasCmdAlloc.Get(),
		nullptr,
		IID_PPV_ARGS(&g_glRaytracingCmd.blasCmdList)));

	if (QD3D12_P00DiagnosticsEnabled())
		g_glRaytracingCmd.blasCmdList->SetName(L"P00 DXR BLAS");
	GLR_CHECK(g_glRaytracingCmd.blasCmdList->Close());

	GLR_CHECK(g_glRaytracingCmd.device->CreateCommandAllocator(
		D3D12_COMMAND_LIST_TYPE_DIRECT,
		IID_PPV_ARGS(&g_glRaytracingCmd.tlasCmdAlloc)));

	GLR_CHECK(g_glRaytracingCmd.device->CreateCommandList(
		0,
		D3D12_COMMAND_LIST_TYPE_DIRECT,
		g_glRaytracingCmd.tlasCmdAlloc.Get(),
		nullptr,
		IID_PPV_ARGS(&g_glRaytracingCmd.tlasCmdList)));

	if (QD3D12_P00DiagnosticsEnabled())
		g_glRaytracingCmd.tlasCmdList->SetName(L"P00 DXR TLAS");
	GLR_CHECK(g_glRaytracingCmd.tlasCmdList->Close());

	GLR_CHECK(g_glRaytracingCmd.device->CreateFence(
		0,
		D3D12_FENCE_FLAG_NONE,
		IID_PPV_ARGS(&g_glRaytracingCmd.fence)));

	g_glRaytracingCmd.fenceEvent = CreateEventA(nullptr, FALSE, FALSE, nullptr);
	if (!g_glRaytracingCmd.fenceEvent)
	{
		glRaytracingFatal("CreateEventA failed");
		return 0;
	}

	g_glRaytracingCmd.profile.Init(g_glRaytracingCmd.device.Get(), g_glRaytracingCmd.queue.Get());
	g_glRaytracingCmd.initialized = true;
	return 1;
}

static void glRaytracingShutdownCmdContext(void)
{
	if (g_glRaytracingCmd.fenceEvent)
	{
		CloseHandle(g_glRaytracingCmd.fenceEvent);
		g_glRaytracingCmd.fenceEvent = nullptr;
	}

	g_glRaytracingCmd = glRaytracingCmdContext_t();
}

static int glRaytracingBeginCmd(void)
{
	if (!glRaytracingWaitFenceValue(g_glRaytracingCmd.cmdLastFenceValue, "lighting list"))
		return 0;
	g_glRaytracingCmd.profile.Collect(P01_DISPATCH, "gpu_dispatch_ms",
		g_glRaytracingCmd.fence.Get(), g_glRaytracingCmd.cmdLastFenceValue);
	g_glRaytracingCmd.profile.Collect(P04_OPAQUE, "gpu_p04e2_opaque_ms",
        g_glRaytracingCmd.fence.Get(), g_glRaytracingCmd.cmdLastFenceValue);
    g_glRaytracingCmd.profile.Collect(P04_ALPHA, "gpu_p04e2_anyhit_ms",
        g_glRaytracingCmd.fence.Get(), g_glRaytracingCmd.cmdLastFenceValue);
    g_glRaytracingCmd.profile.Collect(ULA03A_PROBE, "gpu_ula03a_probe_ms",
        g_glRaytracingCmd.fence.Get(), g_glRaytracingCmd.cmdLastFenceValue);
    g_glRaytracingCmd.profile.Collect(P01_RESOLVE, "gpu_resolve_ms",
		g_glRaytracingCmd.fence.Get(), g_glRaytracingCmd.cmdLastFenceValue);

	GLR_CHECK(g_glRaytracingCmd.cmdAlloc->Reset());
	GLR_CHECK(g_glRaytracingCmd.cmdList->Reset(g_glRaytracingCmd.cmdAlloc.Get(), nullptr));
	return 1;
}

static int glRaytracingEndCmd(void)
{
	{
		QD3D12HangScope watch("DXR lighting Close");
		GLR_CHECK(g_glRaytracingCmd.cmdList->Close());
	}

	ID3D12CommandList* lists[] = { g_glRaytracingCmd.cmdList.Get() };
	{
		QD3D12HangScope watch("DXR lighting ExecuteCommandLists");
		g_glRaytracingCmd.queue->ExecuteCommandLists(1, lists);
	}

	QD3D12HangScope watch("DXR lighting Signal");
	g_glRaytracingCmd.cmdLastFenceValue = glRaytracingSignalQueue();
	return g_glRaytracingCmd.cmdLastFenceValue != 0;
}

static int glRaytracingBeginBlasCmd(void)
{
	GLR_CHECK(g_glRaytracingCmd.blasCmdAlloc->Reset());
	GLR_CHECK(g_glRaytracingCmd.blasCmdList->Reset(g_glRaytracingCmd.blasCmdAlloc.Get(), nullptr));
	g_glRaytracingCmd.profile.Begin(g_glRaytracingCmd.blasCmdList.Get(), P01_BLAS);
	return 1;
}

static UINT64 glRaytracingEndBlasCmd(void)
{
	g_glRaytracingCmd.profile.End(g_glRaytracingCmd.blasCmdList.Get(), P01_BLAS);
	GLR_CHECK(g_glRaytracingCmd.blasCmdList->Close());

	ID3D12CommandList* lists[] = { g_glRaytracingCmd.blasCmdList.Get() };
	g_glRaytracingCmd.queue->ExecuteCommandLists(1, lists);

	g_glRaytracingCmd.blasLastFenceValue = glRaytracingSignalQueue();
	return g_glRaytracingCmd.blasLastFenceValue;
}

static int glRaytracingBeginTlasCmd(void)
{
	GLR_CHECK(g_glRaytracingCmd.tlasCmdAlloc->Reset());
	GLR_CHECK(g_glRaytracingCmd.tlasCmdList->Reset(g_glRaytracingCmd.tlasCmdAlloc.Get(), nullptr));
	g_glRaytracingCmd.profile.Begin(g_glRaytracingCmd.tlasCmdList.Get(), P01_TLAS);
	return 1;
}

static UINT64 glRaytracingEndTlasCmd(void)
{
	g_glRaytracingCmd.profile.End(g_glRaytracingCmd.tlasCmdList.Get(), P01_TLAS);
	GLR_CHECK(g_glRaytracingCmd.tlasCmdList->Close());

	ID3D12CommandList* lists[] = { g_glRaytracingCmd.tlasCmdList.Get() };
	g_glRaytracingCmd.queue->ExecuteCommandLists(1, lists);

	g_glRaytracingCmd.tlasLastFenceValue = glRaytracingSignalQueue();
	return g_glRaytracingCmd.tlasLastFenceValue;
}

// ============================================================
// Scene builder state
// ============================================================

static unsigned g_p04Epoch=0;
static void P04Collect();
static void P04DReset();
struct glRaytracingMeshRecord_t
{
    unsigned p04Bsp=0;
    std::vector<unsigned char> p04Alpha;
	uint32_t handle;
	int      alive;

	glRaytracingMeshDesc_t descCpu;

	std::vector<glRaytracingVertex_t> verticesCpu;
	std::vector<uint32_t>             indicesCpu;

	glRaytracingBuffer_t vertexBuffer;
	glRaytracingBuffer_t indexBuffer;

	glRaytracingBuffer_t blasScratch;
	glRaytracingBuffer_t blasResult[2];

	UINT64 blasScratchSize;
	UINT64 blasResultSize;

	int blasBuilt;
	int dirty;
	int currentBlasIndex;
	bool needsUpload = true;
    // Existing BLAS may remain live while a changed topology is rebuilt into
    // the alternate result slot. Never refit a changed topology.
    bool forceFullBuild = false;
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO cachedPrebuild{};
    UINT cachedVertexCount=0,cachedIndexCount=0,cachedBuildFlags=0,cachedGeometryFlags=0;

	glRaytracingMeshRecord_t()
	{
		handle = 0;
		alive = 0;
		memset(&descCpu, 0, sizeof(descCpu));
		blasScratchSize = 0;
		blasResultSize = 0;
		blasBuilt = 0;
		dirty = 0;
		currentBlasIndex = 0;
	}
};

struct glRaytracingInstanceRecord_t
{
    float p04Time=0;
    unsigned p04Override=0;
    bool p03Inactive=false;
    bool p03bTracked=false;
    uint64_t p03bSeen=0;
	uint64_t personalShadowFrame = 0;
	uint32_t handle;
	int      alive;
	glRaytracingInstanceDesc_t descCpu;
	int dirty;
	int cachedActive;
	D3D12_GPU_VIRTUAL_ADDRESS cachedBlasGpuVA;
	D3D12_RAYTRACING_INSTANCE_DESC cachedDescCpu;

	glRaytracingInstanceRecord_t()
	{
		handle = 0;
		alive = 0;
		memset(&descCpu, 0, sizeof(descCpu));
		dirty = 0;
		cachedActive = 0;
		cachedBlasGpuVA = 0;
		memset(&cachedDescCpu, 0, sizeof(cachedDescCpu));
	}
};

struct glRaytracingSceneUploadBuffer_t
{
	glRaytracingBuffer_t buffer;
	UINT64 capacityBytes;
	D3D12_RAYTRACING_INSTANCE_DESC* mapped;

	glRaytracingSceneUploadBuffer_t()
	{
		capacityBytes = 0;
		mapped = nullptr;
	}
};

struct glRaytracingSceneState_t
{
	std::vector<glRaytracingMeshRecord_t> meshes;
	std::vector<ComPtr<ID3D12Resource>> replacedBlas;
	std::vector<glRaytracingInstanceRecord_t> instances;
	std::vector<int> activeInstanceIndices;
	std::vector<D3D12_RAYTRACING_INSTANCE_DESC> cpuInstanceDescs;

	std::vector<int> meshHandleToIndex;
	std::vector<int> instanceHandleToIndex;
	std::vector<glRaytracingInstanceHandle_t> personalShadows;
	uint64_t personalShadowFrame = 0;

	uint32_t nextMeshHandle;
	uint32_t nextInstanceHandle;

	glRaytracingSceneUploadBuffer_t instanceDescUpload[2];
	// Keep temporary BLAS allocations alive until the submitted fence completes.
	glRaytracingBuffer_t blasScratchArena;
	glRaytracingBuffer_t staticBlasUpload;
	glRaytracingBuffer_t tlasScratch;
	glRaytracingBuffer_t tlasResult[2];

	int initialized;

	UINT activeInstanceCount;
	UINT builtInstanceCount;

	int tlasBuilt;
	int tlasNeedsRebuild;
	int tlasNeedsUpdate;
	int currentTLASIndex;

	glRaytracingSceneState_t()
	{
		nextMeshHandle = 1;
		nextInstanceHandle = 1;
		initialized = 0;

		activeInstanceCount = 0;
		builtInstanceCount = 0;
		tlasBuilt = 0;
		tlasNeedsRebuild = 1;
		tlasNeedsUpdate = 1;
		currentTLASIndex = 0;
	}
};

static glRaytracingSceneState_t g_glRaytracingScene;
static unsigned g_p02CombatPerfMode=0;
static unsigned g_p02FramePacingMode=0;
static bool g_p02DeferredAS=false;
static std::vector<glRaytracingInstanceHandle_t> g_p03bTracked;
static uint64_t g_p03bFrame=0;
static bool g_p03bEnabled=false;
static unsigned g_p03bActivated=0;
void glRaytracingSetFramePacingMode(unsigned mode){g_p02FramePacingMode=mode<=3u?mode:0u;}
bool glRaytracingQueueRasterBeforeLighting(bool qualified,bool capture){
    return DW_BLAS::queueRaster(g_p02FramePacingMode,qualified,
        g_glRaytracingCmd.queue.Get()!=nullptr && g_glRaytracingCmd.queue.Get()==QD3D12_GetQueue(),capture);
}
void glRaytracingSetCombatPerfMode(unsigned mode){g_p02CombatPerfMode=mode<=3u?mode:0u;}

static void glRaytracingRetainReplacedBlas(glRaytracingBuffer_t& buffer)
{
	// The last published TLAS can still reference this address, including on
	// frames where the build interval reuses that TLAS after a mesh update.
	if (buffer.resource)
		g_glRaytracingScene.replacedBlas.push_back(std::move(buffer.resource));
	buffer = glRaytracingBuffer_t();
}

void glRaytracingClear(void);

static void glRaytracingEnsureMeshHandleTable(uint32_t handle)
{
	if (handle >= g_glRaytracingScene.meshHandleToIndex.size())
		g_glRaytracingScene.meshHandleToIndex.resize((size_t)handle + 1, -1);
}

static void glRaytracingEnsureInstanceHandleTable(uint32_t handle)
{
	if (handle >= g_glRaytracingScene.instanceHandleToIndex.size())
		g_glRaytracingScene.instanceHandleToIndex.resize((size_t)handle + 1, -1);
}

static glRaytracingBuffer_t* glRaytracingGetMeshCurrentBLAS(glRaytracingMeshRecord_t* mesh)
{
	if (!mesh)
		return nullptr;
	return &mesh->blasResult[mesh->currentBlasIndex & 1];
}

static const glRaytracingBuffer_t* glRaytracingGetMeshCurrentBLASConst(const glRaytracingMeshRecord_t* mesh)
{
	if (!mesh)
		return nullptr;
	return &mesh->blasResult[mesh->currentBlasIndex & 1];
}

static int glRaytracingGetInactiveTLASIndex(void)
{
	return g_glRaytracingScene.currentTLASIndex ^ 1;
}

static glRaytracingSceneUploadBuffer_t* glRaytracingGetBuildInstanceUpload(void)
{
	return &g_glRaytracingScene.instanceDescUpload[glRaytracingGetInactiveTLASIndex()];
}

static glRaytracingBuffer_t* glRaytracingGetCurrentTLASBuffer(void)
{
	return &g_glRaytracingScene.tlasResult[g_glRaytracingScene.currentTLASIndex & 1];
}

static const glRaytracingBuffer_t* glRaytracingGetCurrentTLASBufferConst(void)
{
	return &g_glRaytracingScene.tlasResult[g_glRaytracingScene.currentTLASIndex & 1];
}

static glRaytracingBuffer_t* glRaytracingGetBuildTLASBuffer(void)
{
	return &g_glRaytracingScene.tlasResult[glRaytracingGetInactiveTLASIndex()];
}


static int glRaytracingEnsureTLASBuffers(
	const D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS* inputs)
{
	D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO prebuild = {};
	g_glRaytracingCmd.device->GetRaytracingAccelerationStructurePrebuildInfo(inputs, &prebuild);

	if (prebuild.ResultDataMaxSizeInBytes == 0)
	{
		glRaytracingFatal("TLAS prebuild size is zero");
		return 0;
	}

	const UINT64 requiredScratch = glRaytracingAlignUp(
		(std::max)(prebuild.ScratchDataSizeInBytes, prebuild.UpdateScratchDataSizeInBytes),
		D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT);

	const UINT64 requiredResult = glRaytracingAlignUp(
		prebuild.ResultDataMaxSizeInBytes,
		D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT);

	if (!g_glRaytracingScene.tlasScratch.resource ||
		g_glRaytracingScene.tlasScratch.size < requiredScratch)
	{
		g_glRaytracingScene.tlasScratch.resource.Reset();
		g_glRaytracingScene.tlasScratch = glRaytracingCreateBuffer(
			g_glRaytracingCmd.device.Get(),
			requiredScratch,
			D3D12_HEAP_TYPE_DEFAULT,
			D3D12_RESOURCE_STATE_COMMON,
			D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);

		if (!g_glRaytracingScene.tlasScratch.resource)
			return 0;

	}

	// The active TLAS can still be read by queued lighting or serve as the
	// next refit's source. Only replace the destination from a completed build.
	glRaytracingBuffer_t& destination = *glRaytracingGetBuildTLASBuffer();
	if (!destination.resource || destination.size < requiredResult)
	{
		auto replacement = glRaytracingCreateBuffer(
			g_glRaytracingCmd.device.Get(),
			requiredResult,
			D3D12_HEAP_TYPE_DEFAULT,
			D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE,
			D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
		if (!replacement.resource)
			return 0;
		destination = std::move(replacement);
	}

	return 1;
}

static glRaytracingMeshRecord_t* glRaytracingFindMesh(uint32_t handle)
{
	if (handle == 0 || handle >= g_glRaytracingScene.meshHandleToIndex.size())
		return nullptr;

	const int index = g_glRaytracingScene.meshHandleToIndex[handle];
	if (index < 0 || (size_t)index >= g_glRaytracingScene.meshes.size())
		return nullptr;

	glRaytracingMeshRecord_t& mesh = g_glRaytracingScene.meshes[(size_t)index];
	if (!mesh.alive || mesh.handle != handle)
		return nullptr;

	return &mesh;
}

static const glRaytracingMeshRecord_t* glRaytracingFindMeshConst(uint32_t handle)
{
	if (handle == 0 || handle >= g_glRaytracingScene.meshHandleToIndex.size())
		return nullptr;

	const int index = g_glRaytracingScene.meshHandleToIndex[handle];
	if (index < 0 || (size_t)index >= g_glRaytracingScene.meshes.size())
		return nullptr;

	const glRaytracingMeshRecord_t& mesh = g_glRaytracingScene.meshes[(size_t)index];
	if (!mesh.alive || mesh.handle != handle)
		return nullptr;

	return &mesh;
}

static glRaytracingInstanceRecord_t* glRaytracingFindInstance(uint32_t handle)
{
	if (handle == 0 || handle >= g_glRaytracingScene.instanceHandleToIndex.size())
		return nullptr;

	const int index = g_glRaytracingScene.instanceHandleToIndex[handle];
	if (index < 0 || (size_t)index >= g_glRaytracingScene.instances.size())
		return nullptr;

	glRaytracingInstanceRecord_t& inst = g_glRaytracingScene.instances[(size_t)index];
	if (!inst.alive || inst.handle != handle)
		return nullptr;

	return &inst;
}

static int glRaytracingEnsureMeshScratch(glRaytracingMeshRecord_t* mesh, UINT64 requiredScratch)
{
	if (!mesh)
		return 0;

	requiredScratch = glRaytracingAlignUp(requiredScratch, D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT);

	if (!mesh->blasScratch.resource || mesh->blasScratchSize < requiredScratch)
	{
		mesh->blasScratch.resource.Reset();
		mesh->blasScratch = glRaytracingCreateBuffer(
			g_glRaytracingCmd.device.Get(),
			requiredScratch,
			D3D12_HEAP_TYPE_DEFAULT,
			D3D12_RESOURCE_STATE_COMMON,
			D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);

		if (!mesh->blasScratch.resource)
			return 0;

		mesh->blasScratchSize = requiredScratch;
	}

	return 1;
}

static int glRaytracingEnsureMeshResultBuffers(glRaytracingMeshRecord_t* mesh, UINT64 requiredResult)
{
	if (!mesh)
		return 0;

	requiredResult = glRaytracingAlignUp(requiredResult, D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT);

	const int resultCount = mesh->descCpu.allowUpdate ? 2 : 1;
	for (int i = 0; i < resultCount; ++i)
	{
		if (!mesh->blasResult[i].resource ||
            ((g_p02CombatPerfMode!=0 && mesh->descCpu.allowUpdate)?mesh->blasResult[i].size:mesh->blasResultSize)<requiredResult)
		{
			glRaytracingRetainReplacedBlas(mesh->blasResult[i]);
			mesh->blasResult[i] = glRaytracingCreateBuffer(
				g_glRaytracingCmd.device.Get(),
				requiredResult,
				D3D12_HEAP_TYPE_DEFAULT,
				D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE,
				D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);

			if (!mesh->blasResult[i].resource)
				return 0;
		}
	}

	if (!mesh->descCpu.allowUpdate)
		glRaytracingRetainReplacedBlas(mesh->blasResult[1]);

	mesh->blasResultSize = (g_p02CombatPerfMode!=0 && mesh->descCpu.allowUpdate)
        ? (std::min)(mesh->blasResult[0].size,mesh->blasResult[1].size) : requiredResult;
	return 1;
}

// Capture alpha separately so pose comparisons and the accepted 32-byte BLAS vertex stay unchanged.
void glRaytracingP04Alpha(unsigned handle,const unsigned char* alpha,unsigned stride,unsigned count){
    auto* mesh=glRaytracingFindMesh(handle);
    if(!mesh || !alpha || !stride || count!=mesh->verticesCpu.size())return;
    mesh->p04Alpha.resize(count);
    for(unsigned i=0;i<count;++i)mesh->p04Alpha[i]=alpha[size_t(i)*stride];
}
void glRaytracingP04Bsp(unsigned handle,unsigned material){
    auto* m=glRaytracingFindMesh(handle);
    if(!m || m->p04Bsp==material)return;
    m->p04Bsp=material;
    g_glRaytracingScene.tlasNeedsUpdate=1;
}
void glRaytracingP04Instance(unsigned handle,unsigned material,float time){
    auto* i=glRaytracingFindInstance(handle);
    if(!i)return;
    i->p04Time=time;
    if(i->p04Override==material)return;
    i->p04Override=material;
    i->dirty=1;g_glRaytracingScene.tlasNeedsUpdate=1;
}
static inline void glRaytracingBuildInstanceDesc(
	D3D12_RAYTRACING_INSTANCE_DESC* outDesc,
	const glRaytracingInstanceRecord_t& inst,
	D3D12_GPU_VIRTUAL_ADDRESS blasGpuVA,unsigned bspSlot)
{
	memcpy(outDesc->Transform, inst.descCpu.transform, sizeof(float) * 12);
	outDesc->InstanceID = DW_P04C::pack(inst.descCpu.instanceID,
        inst.p04Override?inst.p04Override:bspSlot,g_p04Epoch);
	// Keep static BSP, live instances and the personal caster disjoint.
    outDesc->InstanceMask = DW_Direct::casterMask(inst.descCpu.mask,inst.descCpu.instanceID);
	outDesc->InstanceContributionToHitGroupIndex = 0;
	outDesc->Flags = D3D12_RAYTRACING_INSTANCE_FLAG_NONE;
	outDesc->AccelerationStructure = blasGpuVA;
}

static void glRaytracingInvalidateInstanceCache(glRaytracingInstanceRecord_t* inst)
{
	if (!inst)
		return;

	inst->cachedActive = 0;
	inst->cachedBlasGpuVA = 0;
	memset(&inst->cachedDescCpu, 0, sizeof(inst->cachedDescCpu));
}

static int glRaytracingResolveInstanceDesc(
	glRaytracingInstanceRecord_t* inst,
	D3D12_RAYTRACING_INSTANCE_DESC* outDesc,
	D3D12_GPU_VIRTUAL_ADDRESS* outBlasGpuVA)
{
	if (!inst || !inst->alive || inst->p03Inactive ||
		(inst->descCpu.instanceID == GL_RAYTRACING_INSTANCE_PERSONAL_SHADOW && !inst->descCpu.mask))
		return 0;

	const glRaytracingMeshRecord_t* mesh = glRaytracingFindMeshConst(inst->descCpu.meshHandle);
	if (!mesh || !mesh->blasBuilt)
		return 0;

	const glRaytracingBuffer_t* blas = glRaytracingGetMeshCurrentBLASConst(mesh);
	if (!blas || !blas->resource || blas->gpuVA == 0)
		return 0;

	if (outDesc)
		glRaytracingBuildInstanceDesc(outDesc, *inst, blas->gpuVA,mesh->p04Bsp);
	if (outBlasGpuVA)
		*outBlasGpuVA = blas->gpuVA;
	return 1;
}

static int glRaytracingRebuildActiveInstanceCache(void)
{
	g_glRaytracingScene.activeInstanceIndices.clear();
	g_glRaytracingScene.cpuInstanceDescs.clear();
	g_glRaytracingScene.activeInstanceIndices.reserve(g_glRaytracingScene.instances.size());
	g_glRaytracingScene.cpuInstanceDescs.reserve(g_glRaytracingScene.instances.size());

	for (size_t i = 0; i < g_glRaytracingScene.instances.size(); ++i)
	{
		glRaytracingInstanceRecord_t& inst = g_glRaytracingScene.instances[i];
		glRaytracingInvalidateInstanceCache(&inst);

		if (!inst.alive)
			continue;

		D3D12_RAYTRACING_INSTANCE_DESC desc = {};
		D3D12_GPU_VIRTUAL_ADDRESS blasGpuVA = 0;
		if (!glRaytracingResolveInstanceDesc(&inst, &desc, &blasGpuVA))
			continue;

		inst.cachedActive = 1;
		inst.cachedBlasGpuVA = blasGpuVA;
		inst.cachedDescCpu = desc;
		inst.dirty = 0;

		g_glRaytracingScene.activeInstanceIndices.push_back((int)i);
		g_glRaytracingScene.cpuInstanceDescs.push_back(desc);
	}

	g_glRaytracingScene.activeInstanceCount = (UINT)g_glRaytracingScene.cpuInstanceDescs.size();
	return 1;
}

static int glRaytracingRefreshDirtyInstanceCache(void)
{
	for (size_t listIndex = 0; listIndex < g_glRaytracingScene.activeInstanceIndices.size(); ++listIndex)
	{
		const int instIndex = g_glRaytracingScene.activeInstanceIndices[listIndex];
		if (instIndex < 0 || (size_t)instIndex >= g_glRaytracingScene.instances.size())
			return 0;

		glRaytracingInstanceRecord_t& inst = g_glRaytracingScene.instances[(size_t)instIndex];
		if (!inst.alive)
			return 0;

		D3D12_RAYTRACING_INSTANCE_DESC desc = {};
		D3D12_GPU_VIRTUAL_ADDRESS blasGpuVA = 0;
		if (!glRaytracingResolveInstanceDesc(&inst, &desc, &blasGpuVA))
			return 0;

		if (inst.dirty || !inst.cachedActive || inst.cachedBlasGpuVA != blasGpuVA || inst.cachedDescCpu.InstanceID!=desc.InstanceID)
		{
			inst.cachedActive = 1;
			inst.cachedBlasGpuVA = blasGpuVA;
			inst.cachedDescCpu = desc;
			g_glRaytracingScene.cpuInstanceDescs[listIndex] = desc;
		}

		inst.dirty = 0;
	}

	g_glRaytracingScene.activeInstanceCount = (UINT)g_glRaytracingScene.cpuInstanceDescs.size();
	return 1;
}

static int glRaytracingEnsureSceneUploadBuffer(UINT64 requiredBytes);
static int glRaytracingUploadCachedInstanceDescs(void)
{
	const UINT activeCount = (UINT)g_glRaytracingScene.cpuInstanceDescs.size();
	const UINT64 instBytes = glRaytracingAlignUp(
		(UINT64)activeCount * (UINT64)sizeof(D3D12_RAYTRACING_INSTANCE_DESC),
		D3D12_RAYTRACING_INSTANCE_DESCS_BYTE_ALIGNMENT);

	if (!glRaytracingEnsureSceneUploadBuffer(instBytes))
		return 0;

	glRaytracingSceneUploadBuffer_t* upload = glRaytracingGetBuildInstanceUpload();
	if (!upload->mapped)
		return 0;

	if (activeCount > 0)
		memcpy(upload->mapped, g_glRaytracingScene.cpuInstanceDescs.data(), (size_t)activeCount * sizeof(D3D12_RAYTRACING_INSTANCE_DESC));

	return 1;
}


static int glRaytracingUploadMeshBuffers(glRaytracingMeshRecord_t* mesh);

static_assert(DW_BLAS::Alignment == D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT, "DXR AS alignment");
static bool glRaytracingUsePooledBlas(void)
{
    if (!QD3D12_P01Enabled()) return true;
    char mode[2] = {};
    return !(GetEnvironmentVariableA("DARKWOLF_DEF005_LEGACY", mode, sizeof(mode)) == 1 && mode[0] == '1');
}
static int glRaytracingBuildDirtyMeshesInternal(void)
{
	QD3D12HangScope watch("BLAS build");
	std::vector<glRaytracingMeshRecord_t*> dirtyMeshes;
	dirtyMeshes.reserve(g_glRaytracingScene.meshes.size());

	for (size_t i = 0; i < g_glRaytracingScene.meshes.size(); ++i)
	{
		glRaytracingMeshRecord_t& mesh = g_glRaytracingScene.meshes[i];
		if (!mesh.alive)
			continue;

		if (!mesh.blasBuilt || mesh.dirty)
			dirtyMeshes.push_back(&mesh);
	}

	if (dirtyMeshes.empty())
		return 1;

	// The build fence protects CPU writes to input uploads and replacement of scratch.
	if (!glRaytracingWaitFenceValue(g_glRaytracingCmd.blasLastFenceValue, "BLAS input reuse"))
		return 0;
	QD3D12_P01Sample("blas_dirty_meshes", double(dirtyMeshes.size()));
	const bool pooled = glRaytracingUsePooledBlas();
    const bool reuseDynamic=DW_BLAS::combatReuse(g_p02CombatPerfMode);
    const bool poolDynamic=DW_BLAS::combatPool(g_p02CombatPerfMode,pooled);
    QD3D12_P01Sample("p02b9_as_mode",double(g_p02CombatPerfMode));
	QD3D12CpuTimer prepare("cpu_blas_prepare_ms");
	struct glRaytracingMeshBuildInfo_t
	{
		glRaytracingMeshRecord_t* mesh;
		D3D12_RAYTRACING_GEOMETRY_DESC geomDesc;
		D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS inputs;
		D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC buildDesc;
		ID3D12Resource* barrierResource;
		int newBlasIndex;
		bool staticInput, needsStaticSlice;
		UINT64 vertexOffset, indexOffset, scratchBytes, resultBytes, resultOffset;
		size_t resultPage;
        bool dynamicSlice[2];
        size_t dynamicPage[2];
        UINT64 dynamicOffset[2];
	};

	std::vector<glRaytracingMeshBuildInfo_t> builds;
	builds.resize(dirtyMeshes.size());
	size_t refitCount = 0, staticCount = 0, staticResultCount = 0;
    size_t cachedPrebuildCount=0,dynamicSliceCount=0,fullReuseCount=0;
    UINT64 dynamicInputBytes=0;
	UINT64 staticInputBytes = 0, scratchBudget = 0, largestScratch = 0, staticResultBytes = 0;
	std::vector<DW_BLAS::Size> resultPageSizes;
	// Static input ranges are disjoint; dynamic meshes keep dedicated uploads.
	for (size_t i = 0; i < dirtyMeshes.size(); ++i)
	{
		auto& info = builds[i];
		info = {};
		info.mesh = dirtyMeshes[i];
		auto* mesh = info.mesh;
		if (!mesh->descCpu.allowUpdate) ++staticCount;
		info.staticInput = pooled && (!mesh->descCpu.allowUpdate || poolDynamic);
        if(info.staticInput && mesh->descCpu.allowUpdate){
            dynamicInputBytes+=UINT64(mesh->verticesCpu.size())*sizeof(glRaytracingVertex_t)+UINT64(mesh->indicesCpu.size())*sizeof(uint32_t);
            // The dedicated upload, if any, no longer matches this pose.
            mesh->needsUpload=true;
        }
		if (info.staticInput &&
			(!DW_BLAS::append(staticInputBytes, UINT64(mesh->verticesCpu.size()) * sizeof(glRaytracingVertex_t), DW_BLAS::InputAlignment, info.vertexOffset) ||
			 !DW_BLAS::append(staticInputBytes, UINT64(mesh->indicesCpu.size()) * sizeof(uint32_t), DW_BLAS::InputAlignment, info.indexOffset)))
		{
			glRaytracingFatal("BLAS static upload size overflow");
			return 0;
		}
	}
	if (staticInputBytes)
	{
		auto& upload = g_glRaytracingScene.staticBlasUpload;
		if (!upload.resource || upload.size < staticInputBytes)
		{
			auto replacement = glRaytracingCreateBuffer(g_glRaytracingCmd.device.Get(), staticInputBytes,
				D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE);
			if (!replacement.resource) return 0;
			upload = std::move(replacement);
		}
		void* mapped = nullptr;
		const D3D12_RANGE noRead = {0, 0};
		const HRESULT hr = upload.resource->Map(0, &noRead, &mapped);
		if (FAILED(hr) || !mapped)
		{
			glRaytracingHandleFailure(FAILED(hr) ? hr : E_FAIL, "BLAS static upload Map", __FILE__, __LINE__);
			return 0;
		}
		for (const auto& info : builds)
		{
			if (!info.staticInput) continue;
			const auto* mesh = info.mesh;
			memcpy(static_cast<unsigned char*>(mapped) + info.vertexOffset, mesh->verticesCpu.data(),
				mesh->verticesCpu.size() * sizeof(glRaytracingVertex_t));
			memcpy(static_cast<unsigned char*>(mapped) + info.indexOffset, mesh->indicesCpu.data(),
				mesh->indicesCpu.size() * sizeof(uint32_t));
		}
		const D3D12_RANGE written = {0, static_cast<SIZE_T>(staticInputBytes)};
		upload.resource->Unmap(0, &written);
	}
	for (size_t i = 0; i < dirtyMeshes.size(); ++i)
	{
		glRaytracingMeshBuildInfo_t& info = builds[i];
		glRaytracingMeshRecord_t* mesh = info.mesh;
		if (!info.staticInput && mesh->needsUpload && !glRaytracingUploadMeshBuffers(mesh))
			return 0;

		info.geomDesc.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
		info.geomDesc.Flags = mesh->descCpu.opaque
			? D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE
			: D3D12_RAYTRACING_GEOMETRY_FLAG_NONE;
		info.geomDesc.Triangles.Transform3x4 = 0;
		info.geomDesc.Triangles.IndexFormat = DXGI_FORMAT_R32_UINT;
		info.geomDesc.Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT;
		info.geomDesc.Triangles.IndexCount = (UINT)mesh->indicesCpu.size();
		info.geomDesc.Triangles.VertexCount = (UINT)mesh->verticesCpu.size();
		info.geomDesc.Triangles.IndexBuffer = info.staticInput
			? g_glRaytracingScene.staticBlasUpload.gpuVA + info.indexOffset : mesh->indexBuffer.gpuVA;
		info.geomDesc.Triangles.VertexBuffer.StartAddress = info.staticInput
			? g_glRaytracingScene.staticBlasUpload.gpuVA + info.vertexOffset : mesh->vertexBuffer.gpuVA;
		info.geomDesc.Triangles.VertexBuffer.StrideInBytes = sizeof(glRaytracingVertex_t);

		info.inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
		info.inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
		info.inputs.NumDescs = 1;
		info.inputs.pGeometryDescs = &info.geomDesc;
		info.inputs.Flags = mesh->descCpu.allowUpdate
			? (D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE |
				D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_UPDATE)
			: D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;

		D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO prebuild = {};
		const UINT vertexCount=info.geomDesc.Triangles.VertexCount,indexCount=info.geomDesc.Triangles.IndexCount;
        const UINT buildFlags=UINT(info.inputs.Flags),geometryFlags=UINT(info.geomDesc.Flags);
        if(reuseDynamic && mesh->descCpu.allowUpdate && mesh->cachedPrebuild.ResultDataMaxSizeInBytes &&
           DW_BLAS::cacheMatches(mesh->cachedVertexCount,mesh->cachedIndexCount,mesh->cachedBuildFlags,mesh->cachedGeometryFlags,
               vertexCount,indexCount,buildFlags,geometryFlags)){
            prebuild=mesh->cachedPrebuild;++cachedPrebuildCount;
        }else{
            g_glRaytracingCmd.device->GetRaytracingAccelerationStructurePrebuildInfo(&info.inputs, &prebuild);
            if(reuseDynamic && mesh->descCpu.allowUpdate){
                mesh->cachedPrebuild=prebuild;mesh->cachedVertexCount=vertexCount;mesh->cachedIndexCount=indexCount;
                mesh->cachedBuildFlags=buildFlags;mesh->cachedGeometryFlags=geometryFlags;
            }
        }
		if (prebuild.ResultDataMaxSizeInBytes == 0)
		{
			glRaytracingFatal("BLAS prebuild size is zero");
			return 0;
		}

		const int oldIndex = mesh->currentBlasIndex & 1;
		const bool canRefit=DW_BLAS::canRefit(mesh->blasBuilt!=0,mesh->forceFullBuild,mesh->descCpu.allowUpdate!=0,
            mesh->blasResult[oldIndex].resource.Get()!=nullptr,mesh->blasResultSize,prebuild.ResultDataMaxSizeInBytes);
		if (canRefit)
		{
			info.inputs.Flags |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE;
			++refitCount;
		}

		if (!DW_BLAS::align((std::max)(prebuild.ScratchDataSizeInBytes, prebuild.UpdateScratchDataSizeInBytes), DW_BLAS::Alignment, info.scratchBytes) ||
			!DW_BLAS::align(prebuild.ResultDataMaxSizeInBytes, DW_BLAS::Alignment, info.resultBytes) || !info.scratchBytes)
		{
			glRaytracingFatal("BLAS invalid prebuild size");
			return 0;
		}
		scratchBudget = DW_BLAS::addScratchBudget(scratchBudget, info.scratchBytes);
		largestScratch = (std::max)(largestScratch, info.scratchBytes);
        if(mesh->forceFullBuild && mesh->blasBuilt)++fullReuseCount;
        if(poolDynamic && mesh->descCpu.allowUpdate){
            for(int slot=0;slot<2;++slot){
                if(!mesh->blasResult[slot].resource || mesh->blasResult[slot].size<info.resultBytes){
                    info.dynamicSlice[slot]=true;++dynamicSliceCount;
                    if(!DW_BLAS::resultSlice(resultPageSizes,info.resultBytes,info.dynamicPage[slot],info.dynamicOffset[slot]))return 0;
                }
            }
        }
		if (!mesh->descCpu.allowUpdate && (!mesh->blasResult[0].resource || mesh->blasResultSize < info.resultBytes))
		{
			++staticResultCount;
			staticResultBytes += info.resultBytes;
			if (pooled)
			{
				info.needsStaticSlice = true;
				if (!DW_BLAS::resultSlice(resultPageSizes, info.resultBytes, info.resultPage, info.resultOffset)) return 0;
			}
		}
	}
	std::vector<glRaytracingBuffer_t> resultPages;
	UINT64 scratchCapacity = 0;
	if (pooled)
	{
		scratchCapacity = (std::max)(scratchBudget, largestScratch);
		auto& arena = g_glRaytracingScene.blasScratchArena;
		if (!arena.resource || arena.size < scratchCapacity)
		{
			auto replacement = glRaytracingCreateBuffer(g_glRaytracingCmd.device.Get(), scratchCapacity,
				D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
			if (!replacement.resource) return 0;
			arena = std::move(replacement);
		}
		scratchCapacity = arena.size;
		resultPages.reserve(resultPageSizes.size());
		for (auto bytes : resultPageSizes)
		{
			auto page = glRaytracingCreateBuffer(g_glRaytracingCmd.device.Get(), bytes,
				D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE,
				D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
			if (!page.resource) return 0;
			resultPages.push_back(std::move(page));
		}
	}
	for (auto& info : builds)
	{
		auto* mesh = info.mesh;
		const int oldIndex = mesh->currentBlasIndex & 1;
		if (info.needsStaticSlice)
		{
			const auto& page = resultPages[info.resultPage];
			glRaytracingRetainReplacedBlas(mesh->blasResult[0]);
			mesh->blasResult[0].resource = page.resource;
			mesh->blasResult[0].gpuVA = page.gpuVA + info.resultOffset;
			mesh->blasResult[0].size = info.resultBytes;
			mesh->blasResultSize = info.resultBytes;
		}
		if(poolDynamic && mesh->descCpu.allowUpdate){
            for(int slot=0;slot<2;++slot)if(info.dynamicSlice[slot]){
                const auto& page=resultPages[info.dynamicPage[slot]];
                glRaytracingRetainReplacedBlas(mesh->blasResult[slot]);
                mesh->blasResult[slot].resource=page.resource;
                mesh->blasResult[slot].gpuVA=page.gpuVA+info.dynamicOffset[slot];
                mesh->blasResult[slot].size=info.resultBytes;
            }
            mesh->blasResultSize=(std::min)(mesh->blasResult[0].size,mesh->blasResult[1].size);
        }
		if (!pooled && !glRaytracingEnsureMeshScratch(mesh, info.scratchBytes)) return 0;
		if (!glRaytracingEnsureMeshResultBuffers(mesh, info.resultBytes)) return 0;
		info.newBlasIndex=DW_BLAS::destinationSlot(oldIndex,mesh->blasBuilt!=0,mesh->descCpu.allowUpdate!=0);
		info.buildDesc.Inputs = info.inputs;
		info.buildDesc.ScratchAccelerationStructureData = pooled ? 0 : mesh->blasScratch.gpuVA;
		info.buildDesc.DestAccelerationStructureData = mesh->blasResult[info.newBlasIndex].gpuVA;
		info.buildDesc.SourceAccelerationStructureData =
			(info.inputs.Flags & D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE)
			? mesh->blasResult[oldIndex].gpuVA : 0;
		info.barrierResource = mesh->blasResult[info.newBlasIndex].resource.Get();
	}
	QD3D12_P01Sample("def005_pooled", pooled ? 1.0 : 0.0);
	QD3D12_P01Sample("def005_static_meshes", double(staticCount));
	QD3D12_P01Sample("def005_dynamic_meshes", double(builds.size() - staticCount));
	QD3D12_P01Sample("def005_static_upload_bytes", double(staticCount?staticInputBytes-dynamicInputBytes:0));
	QD3D12_P01Sample("def005_new_static_results", double(staticResultCount));
	QD3D12_P01Sample("def005_static_result_bytes", double(staticResultBytes));
	size_t staticPages=0;
    if(pooled){
        std::vector<bool> staticPageUsed(resultPages.size(),false);
        for(const auto& info:builds)if(info.needsStaticSlice && !staticPageUsed[info.resultPage]){
            staticPageUsed[info.resultPage]=true;++staticPages;
        }
    }
    QD3D12_P01Sample("def005_static_result_allocations", double(pooled ? staticPages : staticResultCount));
    QD3D12_P01Sample("p02b9_total_result_pages",double(resultPages.size()));
    QD3D12_P01Sample("p02b9_prebuild_cache_hits",double(cachedPrebuildCount));
    QD3D12_P01Sample("p02b9_full_build_reuse",double(fullReuseCount));
    QD3D12_P01Sample("p02b9_dynamic_result_slices",double(dynamicSliceCount));
    QD3D12_P01Sample("p02b9_dynamic_input_bytes",double(dynamicInputBytes));
	QD3D12_P01Sample("def005_scratch_capacity_bytes", double(scratchCapacity));

	QD3D12_P01Sample("blas_refit_meshes", double(refitCount));
	prepare.Finish();
	QD3D12CpuTimer submit("cpu_blas_submit_ms");
	if (!glRaytracingBeginBlasCmd())
		return 0;

	UINT64 scratchCursor = 0;
	size_t wraps = 0;
	for (auto& info : builds)
	{
		if (pooled)
		{
			UINT64 offset = 0;
			bool wrap = false;
			if (!DW_BLAS::scratchSlice(scratchCapacity, info.scratchBytes, scratchCursor, offset, wrap))
			{
				glRaytracingFatal("BLAS scratch range invalid");
				g_glRaytracingCmd.blasCmdList->Close();
				return 0;
			}
			if (wrap)
			{
				D3D12_RESOURCE_BARRIER reuse = {};
				reuse.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
				reuse.UAV.pResource = g_glRaytracingScene.blasScratchArena.resource.Get();
				g_glRaytracingCmd.blasCmdList->ResourceBarrier(1, &reuse);
				++wraps;
			}
			info.buildDesc.ScratchAccelerationStructureData = g_glRaytracingScene.blasScratchArena.gpuVA + offset;
		}
		g_glRaytracingCmd.blasCmdList->BuildRaytracingAccelerationStructure(&info.buildDesc, 0, nullptr);
		if (!pooled)
		{
			D3D12_RESOURCE_BARRIER uav = {};
			uav.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
			uav.UAV.pResource = info.barrierResource;
			g_glRaytracingCmd.blasCmdList->ResourceBarrier(1, &uav);
		}
	}
	if (pooled)
	{
		D3D12_RESOURCE_BARRIER uav = {};
		uav.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
		uav.UAV.pResource = nullptr;
		g_glRaytracingCmd.blasCmdList->ResourceBarrier(1, &uav);
	}
	QD3D12_P01Sample("def005_scratch_wraps", double(wraps));

	const UINT64 blasFenceValue = glRaytracingEndBlasCmd();
	submit.Finish();
	if (!blasFenceValue)
		return 0;

	if (!glRaytracingWaitFenceValue(blasFenceValue, "BLAS submission", "cpu_blas_fence_wait_ms"))
		return 0;
	g_glRaytracingCmd.profile.Collect(P01_BLAS, "gpu_blas_ms", g_glRaytracingCmd.fence.Get(), blasFenceValue);
	// Only release staging after the successful fence; CPU geometry is retained.
	// The previous BLAS fence has completed. Reuse only a small dynamic-only
    // staging buffer, never retain the large level-load arena.
    if (!DW_BLAS::retainDynamicUpload(poolDynamic,staticCount,g_glRaytracingScene.staticBlasUpload.size)){
        if (pooled) g_glRaytracingScene.staticBlasUpload = glRaytracingBuffer_t{};
    }

	for (size_t i = 0; i < builds.size(); ++i)
	{
		glRaytracingMeshRecord_t* mesh = builds[i].mesh;
		mesh->currentBlasIndex = builds[i].newBlasIndex;
		mesh->blasBuilt = 1;
        mesh->forceFullBuild=false;
		mesh->dirty = 0;
	}

	g_glRaytracingScene.tlasNeedsRebuild = 1;
	g_glRaytracingScene.tlasNeedsUpdate = 0;
	return 1;
}

static int glRaytracingUploadMeshBuffers(glRaytracingMeshRecord_t* mesh)
{
	if (!mesh)
		return 0;

	if (mesh->verticesCpu.empty() || mesh->indicesCpu.empty())
		return 0;

	const UINT64 vbBytes = UINT64(mesh->verticesCpu.size()) * sizeof(glRaytracingVertex_t);
	const UINT64 ibBytes = UINT64(mesh->indicesCpu.size()) * sizeof(uint32_t);

	if (!mesh->vertexBuffer.resource || mesh->vertexBuffer.size < vbBytes)
		mesh->vertexBuffer = glRaytracingCreateBuffer(g_glRaytracingCmd.device.Get(), vbBytes,
			D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE);

	if (!mesh->indexBuffer.resource || mesh->indexBuffer.size < ibBytes)
		mesh->indexBuffer = glRaytracingCreateBuffer(g_glRaytracingCmd.device.Get(), ibBytes,
			D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE);

	if (!glRaytracingMapCopy(mesh->vertexBuffer.resource.Get(), mesh->verticesCpu.data(), (size_t)vbBytes) ||
		!glRaytracingMapCopy(mesh->indexBuffer.resource.Get(), mesh->indicesCpu.data(), (size_t)ibBytes))
		return 0;

	mesh->needsUpload = false;
	return 1;
}

static int glRaytracingBuildMeshInternal(glRaytracingMeshRecord_t* mesh)
{
	if (!mesh)
		return 0;

	const int oldDirty = mesh->dirty;
	mesh->dirty = 1;
	const int ok = glRaytracingBuildDirtyMeshesInternal();
	if (!ok)
		mesh->dirty = oldDirty;
	return ok;
}

static int glRaytracingEnsureSceneUploadBuffer(UINT64 requiredBytes)
{
	glRaytracingSceneUploadBuffer_t* upload = glRaytracingGetBuildInstanceUpload();

	if (requiredBytes == 0)
		requiredBytes = D3D12_RAYTRACING_INSTANCE_DESCS_BYTE_ALIGNMENT;

	requiredBytes = glRaytracingAlignUp(
		requiredBytes,
		D3D12_RAYTRACING_INSTANCE_DESCS_BYTE_ALIGNMENT);

	if (upload->buffer.resource &&
		upload->capacityBytes >= requiredBytes &&
		upload->mapped)
	{
		return 1;
	}

	if (upload->buffer.resource && upload->mapped)
		upload->buffer.resource->Unmap(0, nullptr);

	upload->mapped = nullptr;
	upload->buffer.resource.Reset();
	upload->capacityBytes = 0;

	upload->buffer = glRaytracingCreateBuffer(
		g_glRaytracingCmd.device.Get(),
		requiredBytes,
		D3D12_HEAP_TYPE_UPLOAD,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		D3D12_RESOURCE_FLAG_NONE);

	if (!upload->buffer.resource)
		return 0;

	void* mapped = nullptr;
	D3D12_RANGE readRange = {};
	if (FAILED(upload->buffer.resource->Map(0, &readRange, &mapped)) || !mapped)
	{
		upload->buffer.resource.Reset();
		return 0;
	}

	upload->mapped = (D3D12_RAYTRACING_INSTANCE_DESC*)mapped;
	upload->capacityBytes = requiredBytes;
	return 1;
}

struct glRaytracingResolvedInstance_t
{
	const glRaytracingInstanceRecord_t* inst;
	D3D12_GPU_VIRTUAL_ADDRESS blasGpuVA;
};

static int glRaytracingBuildSceneInternal(void)
{
	QD3D12HangScope watch("TLAS build");
	UINT aliveCount = 0;
	int anyDirty = 0;
	int needsRebuild = g_glRaytracingScene.tlasNeedsRebuild;
	int needsUpdate = g_glRaytracingScene.tlasNeedsUpdate;

	for (size_t i = 0; i < g_glRaytracingScene.instances.size(); ++i)
	{
		const glRaytracingInstanceRecord_t& inst = g_glRaytracingScene.instances[i];
		if (!inst.alive)
			continue;

		++aliveCount;
		if (inst.dirty)
			anyDirty = 1;
	}

	if (aliveCount == 0)
	{
		g_glRaytracingScene.activeInstanceIndices.clear();
		g_glRaytracingScene.cpuInstanceDescs.clear();
		g_glRaytracingScene.activeInstanceCount = 0;
		g_glRaytracingScene.builtInstanceCount = 0;
		g_glRaytracingScene.tlasBuilt = 0;
		g_glRaytracingScene.tlasNeedsRebuild = 0;
		g_glRaytracingScene.tlasNeedsUpdate = 0;
		return 1;
	}

	if (!g_glRaytracingScene.tlasBuilt)
		needsRebuild = 1;

	if ((UINT)g_glRaytracingScene.activeInstanceIndices.size() != g_glRaytracingScene.builtInstanceCount)
		needsRebuild = 1;

	if (needsRebuild)
	{
		if (!glRaytracingRebuildActiveInstanceCache())
			return 0;
	}
	else
	{
		if (!needsUpdate && !anyDirty)
		{
			g_glRaytracingScene.activeInstanceCount = (UINT)g_glRaytracingScene.cpuInstanceDescs.size();
			return 1;
		}

		if (!glRaytracingRefreshDirtyInstanceCache())
		{
			g_glRaytracingScene.tlasNeedsRebuild = 1;
			if (!glRaytracingRebuildActiveInstanceCache())
				return 0;
			needsRebuild = 1;
		}
	}

	const UINT activeCount = (UINT)g_glRaytracingScene.cpuInstanceDescs.size();
	if (activeCount == 0)
	{
		g_glRaytracingScene.activeInstanceCount = 0;
		g_glRaytracingScene.builtInstanceCount = 0;
		g_glRaytracingScene.tlasBuilt = 0;
		g_glRaytracingScene.tlasNeedsRebuild = 0;
		g_glRaytracingScene.tlasNeedsUpdate = 0;
		return 1;
	}

	if (!g_glRaytracingScene.tlasBuilt || activeCount != g_glRaytracingScene.builtInstanceCount)
		needsRebuild = 1;

	if (!glRaytracingWaitFenceValue(g_glRaytracingCmd.tlasLastFenceValue, "TLAS allocator and instance upload"))
		return 0;
	if (!glRaytracingUploadCachedInstanceDescs())
		return 0;

	glRaytracingSceneUploadBuffer_t* upload = glRaytracingGetBuildInstanceUpload();

	D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS inputs = {};
	inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
	inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
	inputs.NumDescs = activeCount;
	inputs.InstanceDescs = upload->buffer.gpuVA;
	inputs.Flags =
		D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE |
		D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_UPDATE;

	if (!glRaytracingEnsureTLASBuffers(&inputs))
		return 0;

	glRaytracingBuffer_t* dstTLAS = glRaytracingGetBuildTLASBuffer();
	const glRaytracingBuffer_t* srcTLAS = glRaytracingGetCurrentTLASBufferConst();

	if (!glRaytracingWaitFenceValue(g_glRaytracingCmd.blasLastFenceValue, "BLAS list"))
		return 0;

	if (!glRaytracingBeginTlasCmd())
		return 0;

	D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC buildDesc = {};
	buildDesc.Inputs = inputs;
	buildDesc.ScratchAccelerationStructureData = g_glRaytracingScene.tlasScratch.gpuVA;
	buildDesc.DestAccelerationStructureData = dstTLAS->gpuVA;
	buildDesc.SourceAccelerationStructureData = 0;

	if (!needsRebuild && g_glRaytracingScene.tlasBuilt)
	{
		buildDesc.Inputs.Flags |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE;
		buildDesc.SourceAccelerationStructureData = srcTLAS->gpuVA;
	}

	g_glRaytracingCmd.tlasCmdList->BuildRaytracingAccelerationStructure(&buildDesc, 0, nullptr);

	D3D12_RESOURCE_BARRIER uav = {};
	uav.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
	uav.UAV.pResource = dstTLAS->resource.Get();
	g_glRaytracingCmd.tlasCmdList->ResourceBarrier(1, &uav);

	const UINT64 tlasFenceValue = glRaytracingEndTlasCmd();
	if (!tlasFenceValue)
		return 0;

	if (!glRaytracingWaitFenceValue(tlasFenceValue, "TLAS submission", "cpu_tlas_fence_wait_ms"))
		return 0;
	g_glRaytracingCmd.profile.Collect(P01_TLAS, "gpu_tlas_ms", g_glRaytracingCmd.fence.Get(), tlasFenceValue);

	g_glRaytracingScene.currentTLASIndex = glRaytracingGetInactiveTLASIndex();
	g_glRaytracingScene.activeInstanceCount = activeCount;
	g_glRaytracingScene.builtInstanceCount = activeCount;
	g_glRaytracingScene.tlasBuilt = 1;
	g_glRaytracingScene.tlasNeedsRebuild = 0;
	g_glRaytracingScene.tlasNeedsUpdate = 0;
	// This signal follows earlier lighting dispatches on the same direct queue.
	g_glRaytracingScene.replacedBlas.clear();

	for (size_t i = 0; i < g_glRaytracingScene.instances.size(); ++i)
	{
		if (g_glRaytracingScene.instances[i].alive)
			g_glRaytracingScene.instances[i].dirty = 0;
	}

	return 1;
}

// ============================================================
// Scene public API
// ============================================================

int glRaytracingInit(void)
{
	if (g_glRaytracingScene.initialized)
		return 1;

	if (!glRaytracingInitCmdContext())
		return 0;

	g_glRaytracingScene.initialized = 1;
	glRaytracingLog("glRaytracingInit ok");
	return 1;
}

void glRaytracingShutdown(void)
{
	// Device teardown follows the shared-queue drain in the compatibility shim.
	glRaytracingLightingShutdown();
	glRaytracingShutdownCmdContext();

	// Release through Clear so persistently mapped instance buffers are unmapped.
	// The command context is now empty, so this does not wait on the old fence.
	InterlockedExchange(&g_glRaytracingDeviceLost, 0);
	glRaytracingClear();
	g_glRaytracingScene = glRaytracingSceneState_t();
	g_glRaytracingDeviceLostHr = S_OK;
	g_glRaytracingDeviceRemovedReason = S_OK;
	g_glRaytracingErrorCount = 0;
}

void glRaytracingClear(void)
{
	// All AS and lighting submissions are ordered by this one fence.
	if (!glRaytracingWaitFenceValue(g_glRaytracingCmd.nextFenceValue, "map unload"))
		return;

	g_glRaytracingCleanVisualBuildFrame = 0;
    g_p02DeferredAS=false;
    P04Collect();P04DReset();++g_p04Epoch; // All old GPU work is fenced before releasing the registry.
    g_p03bTracked.clear();g_p03bFrame=0;g_p03bEnabled=false;g_p03bActivated=0;
	glRaytracingLightingInvalidateOutput();
	if (g_glRaytracingCmd.initialized && QD3D12_P01Enabled())
		Com_Printf("P02_LIFETIME map_reset dxr_fence=%llu\n", g_glRaytracingCmd.nextFenceValue);

	g_glRaytracingScene.replacedBlas.clear();
	g_glRaytracingScene.meshes.clear();
	g_glRaytracingScene.instances.clear();
	g_glRaytracingScene.activeInstanceIndices.clear();
	g_glRaytracingScene.cpuInstanceDescs.clear();
	g_glRaytracingScene.meshHandleToIndex.clear();
	g_glRaytracingScene.instanceHandleToIndex.clear();
	g_glRaytracingScene.personalShadows.clear();
	g_glRaytracingScene.personalShadowFrame = 0;

	for (int i = 0; i < 2; ++i)
	{
		if (g_glRaytracingScene.instanceDescUpload[i].buffer.resource && g_glRaytracingScene.instanceDescUpload[i].mapped)
			g_glRaytracingScene.instanceDescUpload[i].buffer.resource->Unmap(0, nullptr);

		g_glRaytracingScene.instanceDescUpload[i] = glRaytracingSceneUploadBuffer_t();
		g_glRaytracingScene.tlasResult[i] = glRaytracingBuffer_t{};
	}

	g_glRaytracingScene.blasScratchArena = glRaytracingBuffer_t{};
	g_glRaytracingScene.staticBlasUpload = glRaytracingBuffer_t{};
	g_glRaytracingScene.tlasScratch = glRaytracingBuffer_t{};
	g_glRaytracingScene.activeInstanceCount = 0;
	g_glRaytracingScene.builtInstanceCount = 0;
	g_glRaytracingScene.tlasBuilt = 0;
	g_glRaytracingScene.tlasNeedsRebuild = 1;
	g_glRaytracingScene.tlasNeedsUpdate = 1;
	g_glRaytracingScene.currentTLASIndex = 0;
}

glRaytracingMeshHandle_t glRaytracingCreateMesh(const glRaytracingMeshDesc_t* desc)
{
	if (glRaytracingShouldAbortWork() || !g_glRaytracingScene.initialized || !desc)
		return 0;

	if (!desc->vertices || !desc->indices || desc->vertexCount == 0 || desc->indexCount == 0)
		return 0;

	glRaytracingMeshRecord_t mesh;
	mesh.handle = g_glRaytracingScene.nextMeshHandle++;
	mesh.alive = 1;
	mesh.descCpu = *desc;
	mesh.verticesCpu.assign(desc->vertices, desc->vertices + desc->vertexCount);
	mesh.indicesCpu.assign(desc->indices, desc->indices + desc->indexCount);
	mesh.descCpu.vertices = nullptr;
	mesh.descCpu.indices = nullptr;
	mesh.dirty = 1;

	const auto handle = mesh.handle;
	g_glRaytracingScene.meshes.push_back(std::move(mesh));
	const size_t newIndex = g_glRaytracingScene.meshes.size() - 1;
	glRaytracingEnsureMeshHandleTable(handle);
	g_glRaytracingScene.meshHandleToIndex[handle] = (int)newIndex;

	return handle;
}

int glRaytracingUpdateMesh(glRaytracingMeshHandle_t meshHandle, const glRaytracingMeshDesc_t* desc, bool comparePose)
{
	if (glRaytracingShouldAbortWork() || !g_glRaytracingScene.initialized || !desc)
		return 0;

	glRaytracingMeshRecord_t* mesh = glRaytracingFindMesh(meshHandle);
	if (!mesh)
		return 0;

	if (!desc->vertices || !desc->indices || desc->vertexCount == 0 || desc->indexCount == 0)
		return 0;

	const bool sameTopology = comparePose && mesh->descCpu.allowUpdate == desc->allowUpdate &&
		mesh->descCpu.opaque == desc->opaque &&
		mesh->verticesCpu.size() == desc->vertexCount && mesh->indicesCpu.size() == desc->indexCount &&
		memcmp(mesh->indicesCpu.data(), desc->indices, mesh->indicesCpu.size() * sizeof(uint32_t)) == 0;
	if (sameTopology &&
		memcmp(mesh->verticesCpu.data(), desc->vertices, mesh->verticesCpu.size() * sizeof(glRaytracingVertex_t)) == 0)
		return 1;

	mesh->descCpu = *desc;
	mesh->verticesCpu.assign(desc->vertices, desc->vertices + desc->vertexCount);
	mesh->indicesCpu.assign(desc->indices, desc->indices + desc->indexCount);
	mesh->descCpu.vertices = nullptr;
	mesh->descCpu.indices = nullptr;

	mesh->needsUpload = true;
	mesh->dirty = 1;
	// Keep the current BLAS alive and refit into its alternate slot. The
	// normal build path refreshes the TLAS after the ordered BLAS submission.
	if (sameTopology && mesh->blasBuilt && desc->allowUpdate)
		return 1;

    // P02B9A_BEGIN topology reuse
    // Always rebuild for changed topology. Keep the published slot until
    // the new BLAS and subsequent TLAS complete on the existing direct queue.
    // A full TLAS cache rebuild already invalidates every cached descriptor.
    if (DW_BLAS::combatReuse(g_p02CombatPerfMode) && mesh->blasBuilt && desc->allowUpdate){
        mesh->forceFullBuild=true;
        g_glRaytracingScene.tlasNeedsRebuild=1;
        g_glRaytracingScene.tlasNeedsUpdate=0;
        return 1;
    }
    mesh->forceFullBuild=false;
    // P02B9A_END topology reuse
	glRaytracingRetainReplacedBlas(mesh->blasResult[0]);
	glRaytracingRetainReplacedBlas(mesh->blasResult[1]);
	mesh->blasBuilt = 0;
	mesh->currentBlasIndex = 0;

	for (size_t i = 0; i < g_glRaytracingScene.instances.size(); ++i)
	{
		if (g_glRaytracingScene.instances[i].alive &&
			g_glRaytracingScene.instances[i].descCpu.meshHandle == meshHandle)
		{
			glRaytracingInvalidateInstanceCache(&g_glRaytracingScene.instances[i]);
			g_glRaytracingScene.instances[i].dirty = 1;
		}
	}
	g_glRaytracingScene.tlasNeedsRebuild = 1;
	g_glRaytracingScene.tlasNeedsUpdate = 0;

	return 1;
}

void glRaytracingDeleteMesh(glRaytracingMeshHandle_t meshHandle)
{
	glRaytracingMeshRecord_t* mesh = glRaytracingFindMesh(meshHandle);
	if (!mesh)
		return;

	for (size_t i = 0; i < g_glRaytracingScene.instances.size(); ++i)
	{
		if (g_glRaytracingScene.instances[i].alive &&
			g_glRaytracingScene.instances[i].descCpu.meshHandle == meshHandle)
		{
			glRaytracingInvalidateInstanceCache(&g_glRaytracingScene.instances[i]);
			g_glRaytracingScene.instances[i].alive = 0;
			if (g_glRaytracingScene.instances[i].handle < g_glRaytracingScene.instanceHandleToIndex.size())
				g_glRaytracingScene.instanceHandleToIndex[g_glRaytracingScene.instances[i].handle] = -1;
		}
	}

	mesh->alive = 0;

	if (meshHandle < g_glRaytracingScene.meshHandleToIndex.size())
		g_glRaytracingScene.meshHandleToIndex[meshHandle] = -1;

	g_glRaytracingScene.tlasNeedsRebuild = 1;
}

bool glRaytracingP03CanReclaim()
{
    if(glRaytracingShouldAbortWork() || !g_glRaytracingScene.initialized || !g_glRaytracingCmd.fence) return false;
    const auto complete=g_glRaytracingCmd.fence->GetCompletedValue();
    return complete!=UINT64(-1) && complete>=g_glRaytracingCmd.nextFenceValue;
}
void glRaytracingP03ReclaimMesh(glRaytracingMeshHandle_t handle)
{
    auto* mesh=glRaytracingFindMesh(handle);
    if(!mesh || !mesh->descCpu.allowUpdate || !glRaytracingP03CanReclaim()) return;
    glRaytracingDeleteMesh(handle);
    // Old TLAS can still contain these addresses even after its GPU fence.
    glRaytracingRetainReplacedBlas(mesh->blasResult[0]);
    glRaytracingRetainReplacedBlas(mesh->blasResult[1]);
    *mesh=glRaytracingMeshRecord_t{};
}

glRaytracingInstanceHandle_t glRaytracingCreateInstance(const glRaytracingInstanceDesc_t* desc)
{
	if (!g_glRaytracingScene.initialized || !desc)
		return 0;

	if (!glRaytracingFindMeshConst(desc->meshHandle))
		return 0;

	glRaytracingInstanceRecord_t inst;
	inst.handle = g_glRaytracingScene.nextInstanceHandle++;
	inst.alive = 1;
	inst.descCpu = *desc;
	inst.dirty = 1;

	if (desc->instanceID == GL_RAYTRACING_INSTANCE_PERSONAL_SHADOW)
	{
		inst.personalShadowFrame = g_glRaytracingScene.personalShadowFrame;
		g_glRaytracingScene.personalShadows.push_back(inst.handle);
	}
	g_glRaytracingScene.instances.push_back(inst);
	const size_t newIndex = g_glRaytracingScene.instances.size() - 1;
	glRaytracingEnsureInstanceHandleTable(inst.handle);
	g_glRaytracingScene.instanceHandleToIndex[inst.handle] = (int)newIndex;
	g_glRaytracingScene.tlasNeedsRebuild = 1;
	return inst.handle;
}

int glRaytracingUpdateInstance(glRaytracingInstanceHandle_t instanceHandle, const glRaytracingInstanceDesc_t* desc)
{
	if (!g_glRaytracingScene.initialized || !desc)
		return 0;

	if (!glRaytracingFindMeshConst(desc->meshHandle))
		return 0;

	glRaytracingInstanceRecord_t* inst = glRaytracingFindInstance(instanceHandle);
	if (!inst)
		return 0;

	const uint32_t oldMeshHandle = inst->descCpu.meshHandle;
	const bool maskChanged = inst->descCpu.mask != desc->mask || inst->descCpu.instanceID != desc->instanceID;
	if (desc->instanceID == GL_RAYTRACING_INSTANCE_PERSONAL_SHADOW)
	{
		inst->personalShadowFrame = g_glRaytracingScene.personalShadowFrame;
		if (!maskChanged && oldMeshHandle == desc->meshHandle &&
			memcmp(inst->descCpu.transform, desc->transform, sizeof(desc->transform)) == 0)
			return 1;
	}

	if(oldMeshHandle!=desc->meshHandle)inst->p04Override=0;
    inst->descCpu = *desc;
    inst->dirty = 1;

	if (oldMeshHandle != desc->meshHandle || maskChanged)
	{
		glRaytracingInvalidateInstanceCache(inst);
		g_glRaytracingScene.tlasNeedsRebuild = 1;
	}
	else
	{
		g_glRaytracingScene.tlasNeedsUpdate = 1;
	}

	return 1;
}

int glRaytracingSetP03InstanceActive(glRaytracingInstanceHandle_t handle,bool active)
{
    auto* inst=glRaytracingFindInstance(handle);
    if(!inst || (inst->descCpu.instanceID!=GL_RAYTRACING_INSTANCE_TRANSFORMED_BRUSH && inst->descCpu.instanceID!=GL_RAYTRACING_INSTANCE_OFFSCREEN_BRUSH)) return 0;
    if(inst->p03Inactive==!active) return 1;
    inst->p03Inactive=!active;
    glRaytracingInvalidateInstanceCache(inst);
    g_glRaytracingScene.tlasNeedsRebuild=1;
    return 1;
}

// P03B.1: track only explicitly submitted ordinary animated instances.
void glRaytracingP03BeginAnimated()
{
    ++g_p03bFrame;
    g_p03bEnabled=true;
    g_p03bActivated=0;
}
bool glRaytracingP03TouchAnimated(glRaytracingInstanceHandle_t handle)
{
    auto* inst=glRaytracingFindInstance(handle);
    if(!inst || (inst->descCpu.instanceID!=0 && inst->descCpu.instanceID!=GL_RAYTRACING_INSTANCE_HIDDEN_NPC)) return false;
    const auto* mesh=glRaytracingFindMeshConst(inst->descCpu.meshHandle);
    if(!mesh || !mesh->descCpu.allowUpdate) return false;
    if(!inst->p03bTracked){inst->p03bTracked=true;g_p03bTracked.push_back(handle);}
    inst->p03bSeen=g_p03bFrame;
    if(inst->p03Inactive){
        inst->p03Inactive=false;
        glRaytracingInvalidateInstanceCache(inst);
        g_glRaytracingScene.tlasNeedsRebuild=1;
        ++g_p03bActivated;
    }
    return true;
}
void glRaytracingP03EndAnimated()
{
    unsigned active=0,retired=0;size_t write=0;
    for(auto handle:g_p03bTracked){
        auto* inst=glRaytracingFindInstance(handle);
        if(!inst) continue;
        g_p03bTracked[write++]=handle;
        if(DW_P03B::touched(inst->p03bSeen,g_p03bFrame)){++active;continue;}
        if(DW_P03B::retire(!inst->p03Inactive,inst->p03bSeen,g_p03bFrame)){
            inst->p03Inactive=true;
            glRaytracingInvalidateInstanceCache(inst);
            g_glRaytracingScene.tlasNeedsRebuild=1;
            ++retired;
        }
    }
    g_p03bTracked.resize(write);
    QD3D12_P01Sample("p03b_active",double(active));
    QD3D12_P01Sample("p03b_retired",double(retired));
    QD3D12_P01Sample("p03b_reactivated",double(g_p03bActivated));
    QD3D12_P01Sample("p03b_tracked",double(write));
}

void glRaytracingDeleteInstance(glRaytracingInstanceHandle_t instanceHandle)
{
	glRaytracingInstanceRecord_t* inst = glRaytracingFindInstance(instanceHandle);
	if (!inst)
		return;

	glRaytracingInvalidateInstanceCache(inst);
	inst->alive = 0;
	if (instanceHandle < g_glRaytracingScene.instanceHandleToIndex.size())
		g_glRaytracingScene.instanceHandleToIndex[instanceHandle] = -1;
	g_glRaytracingScene.tlasNeedsRebuild = 1;
	g_glRaytracingScene.tlasNeedsUpdate = 0;
}

void glRaytracingBeginPersonalShadows(void)
{
	++g_glRaytracingScene.personalShadowFrame;
}

void glRaytracingEndPersonalShadows(void)
{
	auto& scene = g_glRaytracingScene;
	size_t write = 0;
	unsigned active = 0;
	for (const auto handle : scene.personalShadows)
	{
		auto* instance = glRaytracingFindInstance(handle);
		if (!instance)
			continue;
		scene.personalShadows[write++] = handle;
		if (instance->personalShadowFrame == scene.personalShadowFrame)
		{
			++active;
		}
		else if (instance->descCpu.mask)
		{
			// Keep cached geometry, but drop this instance from the next TLAS.
			instance->descCpu.mask = 0;
			glRaytracingInvalidateInstanceCache(instance);
			scene.tlasNeedsRebuild = 1;
		}
	}
	scene.personalShadows.resize(write);

	static ULONGLONG nextReport = 0;
	if (QD3D12_P01Enabled() && GetTickCount64() >= nextReport)
	{
		nextReport = GetTickCount64() + 1000;
		Com_Printf("P02_PERSONAL_SHADOW active=%u\n", active);
	}
}

int glRaytracingBuildMesh(glRaytracingMeshHandle_t meshHandle)
{
	if (!g_glRaytracingScene.initialized)
		return 0;

	glRaytracingMeshRecord_t* mesh = glRaytracingFindMesh(meshHandle);
	if (!mesh)
		return 0;

	return glRaytracingBuildMeshInternal(mesh);
}

int glRaytracingBuildAllMeshes(void)
{
	if (!g_glRaytracingScene.initialized)
		return 0;

	return glRaytracingBuildDirtyMeshesInternal();
}

int glRaytracingBuildScene(void)
{
	if (glRaytracingShouldAbortWork())
		return 0;

	if (!g_glRaytracingScene.initialized)
		return 0;

	// Clean visual performance: keep the exact full-resolution lighting path,
	// but reuse the last valid TLAS on interval frames. Static world appearance
	// is unchanged; only moving RT geometry updates at the selected cadence.
	if (g_glRaytracingScene.activeInstanceCount > 0 &&
		g_glRaytracingCleanVisualPerformance.buildInterval > 1)
	{
		++g_glRaytracingCleanVisualBuildFrame;
		if ((g_glRaytracingCleanVisualBuildFrame % g_glRaytracingCleanVisualPerformance.buildInterval) != 0)
			return 1;
	}

	{
		QD3D12CpuTimer timer("cpu_blas_path_ms");
		if (!glRaytracingBuildAllMeshes())
			return 0;
	}

	QD3D12CpuTimer timer("cpu_tlas_path_ms");
	return glRaytracingBuildSceneInternal();
}

ID3D12Resource* glRaytracingGetTopLevelAS(void)
{
	return glRaytracingGetCurrentTLASBuffer()->resource.Get();
}

uint32_t glRaytracingGetMeshCount(void)
{
	uint32_t count = 0;
	for (size_t i = 0; i < g_glRaytracingScene.meshes.size(); ++i)
	{
		if (g_glRaytracingScene.meshes[i].alive)
			++count;
	}
	return count;
}

uint32_t glRaytracingGetInstanceCount(void)
{
	uint32_t count = 0;
	for (size_t i = 0; i < g_glRaytracingScene.instances.size(); ++i)
	{
		if (g_glRaytracingScene.instances[i].alive)
			++count;
	}
	return count;
}

// ============================================================
// Lighting state
// ============================================================

struct glRaytracingLightingConstants_t
{
	float invViewProj[16];
	float invViewMatrix[16];
	float cameraPos[4];
	float ambientColor[4];
	float screenSize[4];
	float normalReconstructZ;
	uint32_t lightCount;
	uint32_t enableSpecular;
	uint32_t enableHalfLambert;
	float shadowBias;
	float exposure;
	float legacyBlend;
	uint32_t debugMode;
	glRaytracingEffectsOptions_t effects;
	uint32_t historyValid;
	uint32_t passMode;
	uint32_t cameraFillIndex;
	float sceneLightGain;
	float cameraSpecular[4]; // strength, power override, material-aware flag, independent mode
	uint32_t independentAlbedo;
	uint32_t independentAlbedoPad[3];
};

static_assert(sizeof(glRaytracingEffectsOptions_t) == 256, "DXR Lab effects constants must stay cbuffer-compatible");
static_assert(sizeof(glRaytracingLightingConstants_t) == 512, "DXR Lab lighting constants layout changed");

static const uint32_t GL_RAYTRACING_LIGHT_UPLOAD_CAPACITY = GL_RAYTRACING_MAX_LIGHTS + 1;
static_assert(GL_RAYTRACING_LIGHT_UPLOAD_CAPACITY == 257, "DXR light buffer must match the shader loop limit");

struct P04Row {unsigned word,primitives,mesh,instance,kind,channels;};
struct P04Sample {unsigned state,raster;float distance;unsigned serial,index,primitive,word;float hit;
    float uv[2],lod;unsigned flags;
    float normal[3],positionError;
    float tangent[3],normalAgreement;
    float rgba[4];
};
static_assert(sizeof(P04Sample)==96,"P04C GPU sample");
struct P04EPair {unsigned result,index,primitive,word;float distance;unsigned serial;
    unsigned lightKey,blocked,filtered;float energy;
};
static_assert(sizeof(P04EPair)==40,"P04E resolved record");
using P04Segment=DW_P04E2::Segment;
static_assert(sizeof(P04Segment)==64 && offsetof(P04Segment,spec)==28 &&
              offsetof(P04Segment,serial)==32 && offsetof(P04Segment,waterStatus)==48 &&
              offsetof(P04Segment,totalEnergy)==56,"P04E.2 segment ABI");
static_assert(640*sizeof(P04Sample)+576*sizeof(P04EPair)==DW_P04E2::segmentBase,"segment offset");
constexpr unsigned p04Bytes=DW_P04E2::segmentOffset(DW_P04E2::gridCells);
static_assert(sizeof(glRaytracingVertex_t)==32 && offsetof(glRaytracingVertex_t,st)==24,"P04D vertex ABI");
static_assert(sizeof(unsigned)==4,"DXR index");
struct P04DView {P04DLookup lookup;float time,axes[3][4];};
static P04DView p04View{};
// Service missing material slots at the next raster frame, never inside DXR command recording.
static unsigned char p04Warm[2049]{};
static unsigned p04Cursor=0;
void glRaytracingP04ViewData(P04DLookup fn,float time,const float* v,float dx,float dy){
    p04View.lookup=fn;p04View.time=time;
    if(fn)for(unsigned j=0;j<2048;++j){
        p04Cursor=p04Cursor%2048+1;
        if(!p04Warm[p04Cursor])continue;
        // At most one preload per F4 frame, including auxiliary liquid layers.
        unsigned ordinal=0;
        while(ordinal<2 && !(p04Warm[p04Cursor]&(1u<<ordinal)))++ordinal;
        p04Warm[p04Cursor]&=static_cast<unsigned char>(~(1u<<ordinal));
        const auto image=fn(p04Cursor,time,ordinal);
        if(image.texture)QD3D12_PreloadTexture(image.texture);
        break;
    }
    for(unsigned i=0;i<3;i++)memcpy(p04View.axes[i],v+i*3,12);
    p04View.axes[1][3]=dx;p04View.axes[2][3]=dy;
}
struct P04DHeader {
    unsigned vertex,index,numV,numT,tex,flags,word,pad;
    float u[4],v[4];
};
static_assert(sizeof(P04DHeader)==64,"P04D lookup ABI");
struct P04DTarget {float origin[3];unsigned expected;float direction[3];unsigned category;};
static_assert(sizeof(P04DTarget)==32,"target stride");
constexpr unsigned p04Table=64+64*32;
constexpr unsigned p04Heap=24;

struct P04Capture {
    glRaytracingBuffer_t gpu,cpu,geometry;
    std::vector<unsigned char> packed;
    std::vector<ComPtr<ID3D12Resource>> keep;
    std::vector<D3D12_RESOURCE_BARRIER> transitions;
    P04DTarget targets[64]{};
    float camera[16]{},lastCamera[16]{};
    unsigned lastEpoch=0,lastSerial=0;
    unsigned lastRaster[576]{},lastRaw[576]{},lastBase[576]{};
    unsigned lastKey[576]{},lastShadow[576]{},lastFiltered[576]{};
    float lastEnergy[576]{},lastSpec[576]{},lastTotal[576]{};
    unsigned lastContributors[576]{};
    bool lastReceiver[576]{};
    std::uint64_t lastFrame=0;
    unsigned targetCount=0;
    std::vector<P04Row> rows;
    unsigned serial=0,epoch=0,interval=0;
    QD3D12ProfileStamp stamp{};
    bool pending=false;
    unsigned auditTicket=0,phase=0;
    bool control=false,combat=false;
    unsigned auditWidth=0,auditHeight=0,fixture=0,checkPass=0;
    bool targetProbe=false,hardProbe=false,directProbe=false,fireProbe=false,spotProbe=false,eventProbe=false,impactProbe=false;
    DW_ALDR::V solarRGB{}; // snapshot at submission, not the next map
};
static constexpr unsigned auditBytes=576*sizeof(DW_Spatial::Pair);
static constexpr unsigned directBytes=auditBytes+576*sizeof(DW_Direct::Pair);
static constexpr unsigned targetBytes=directBytes+64*sizeof(DW_Direct::TargetResult);
static_assert(targetBytes==121344,"ULA06B control offset");
constexpr unsigned fixtureOffset=targetBytes+576*sizeof(DW_Direct::ControlLane);
static_assert(fixtureOffset==148992 && sizeof(DW_Spatial::Result)==16,"Fixture reference layout");
constexpr unsigned checkOffset=fixtureOffset+576*32;
static_assert(checkOffset==167424,"Independent control layout");
constexpr unsigned controlBytes=checkOffset+576*32;
static_assert(directBytes==119808 && targetBytes<=p04Bytes,"ULA06 readback tail");
static_assert(auditBytes==73728 && directBytes<=p04Bytes,"ULA05 staging tail");
// Extra SRV rows are bit masks, never counted as emitters.
static constexpr unsigned ULA03Rows=3*32;
static constexpr unsigned ULA03Storage=GL_RAYTRACING_LIGHT_UPLOAD_CAPACITY+ULA03Rows;
static constexpr unsigned auditWorld=ULA03Storage+8*96;
static constexpr unsigned auditRows=auditWorld+2048;
static constexpr unsigned localBase=auditRows+768, storageRows=localBase+512;
static_assert(auditRows==3169 && localBase==3937 && sizeof(glRaytracingLight_t)==96,"Local grid ABI");
static_assert(ULA03Storage==353 && auditWorld==1121,"ULA03A SRV offsets");
static_assert(sizeof(glRaytracingLight_t)==96 && sizeof(DW_Spatial::Scene::Mask)==32,"ULA03 SRV layout");
static unsigned ula03Rejected=0;
struct glRaytracingLightingState_t
{
    P04Capture audit;
    bool worldReady=false;
    unsigned residentRows=0;
    DW_Temporal::Schedule probeSchedule{};
    DW_Direct::ImpactAudit impactAudit{};
	std::vector<glRaytracingLight_t> cpuLights;
	glRaytracingLight_t cameraFill{};
	bool hasCameraFill = false;
	bool localLightSelection = false;
	glRaytracingLight_t selectedLights[ULA03Storage] = {};
	uint32_t selectedSceneIndices[GL_RAYTRACING_MAX_LIGHTS] = {};
	uint32_t selectedLightCount = 0;
	uint32_t selectedSceneLightCount = 0;
	glRaytracingLightingConstants_t constants;

	ComPtr<ID3D12DescriptorHeap> descriptorHeap;
	UINT descriptorStride;

	glRaytracingBuffer_t constantBuffer;
	glRaytracingBuffer_t resolveConstantBuffer;
	glRaytracingBuffer_t lightBuffer;
	glRaytracingBuffer_t hdrReadback;

	ComPtr<ID3D12Resource> labRawTexture;
	ComPtr<ID3D12Resource> labHistoryTexture;
	D3D12_RESOURCE_STATES labRawState;
	D3D12_RESOURCE_STATES labHistoryState;
	uint32_t labWidth;
	uint32_t labHeight;
	DXGI_FORMAT labFormat;
	int historyValid;
	int havePreviousView;
	float previousView[16];

	ComPtr<ID3D12RootSignature> globalRootSig;
	ComPtr<ID3D12RootSignature> localRootSig;

	ComPtr<ID3D12StateObject> rtStateObject;
	ComPtr<ID3D12PipelineState> p02ComputeResolvePSO;
	ComPtr<ID3D12StateObjectProperties> rtStateProps;

	glRaytracingBuffer_t raygenTable;
	glRaytracingBuffer_t missTable;
	glRaytracingBuffer_t hitTable;

	bool initialized;

	glRaytracingLightingState_t()
	{
		memset(&constants, 0, sizeof(constants));
		descriptorStride = 0;
		labRawState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
		labHistoryState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
		labWidth = 0;
		labHeight = 0;
		labFormat = DXGI_FORMAT_UNKNOWN;
		historyValid = 0;
		havePreviousView = 0;
		memset(previousView, 0, sizeof(previousView));
		initialized = false;
	}
};

static glRaytracingLightingState_t g_glRaytracingLighting;
static D3D12_CPU_DESCRIPTOR_HANDLE P04DHandle(unsigned n){
    auto& l=g_glRaytracingLighting;
    return glRaytracingOffsetCpu(l.descriptorHeap->GetCPUDescriptorHandleForHeapStart(),l.descriptorStride,p04Heap+n);
}
static void P04DNull(unsigned n){
    D3D12_SHADER_RESOURCE_VIEW_DESC v{};
    v.Format=DXGI_FORMAT_R8G8B8A8_UNORM;v.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
    v.Texture2D.MipLevels=1;v.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    g_glRaytracingCmd.device->CreateShaderResourceView(nullptr,&v,P04DHandle(n));
}
static void P04DRetire(){
    auto& a=g_glRaytracingLighting.audit;
    for(unsigned i=0;i<a.keep.size();++i)P04DNull(i);
    a.keep.clear();a.transitions.clear();
}
static bool P04DUpload(P04Capture& a){
    if(!p04View.lookup || a.rows.empty())return false;
    QD3D12CpuTimer timer("cpu_p04d_prepare_ms");
    auto& sc=g_glRaytracingScene;
    const size_t cap=128u<<20;
    size_t bytes=p04Table+a.rows.size()*(sizeof(P04DHeader)+64);
    for(auto& row:a.rows){
        auto m=glRaytracingFindMeshConst(row.mesh);
        if(m)bytes+=32*m->verticesCpu.size()+4*m->indicesCpu.size()+((m->p04Alpha.size()+3)&~size_t(3));
        if(bytes>cap){QD3D12_P01Sample("p04d_budget_error",1);return false;}
    }
    if(bytes>a.geometry.size){
        auto buf=glRaytracingCreateBuffer(g_glRaytracingCmd.device.Get(),(bytes+65535)&~size_t(65535),
            D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,D3D12_RESOURCE_FLAG_NONE);
        if(!buf.resource)return false;
        a.geometry=std::move(buf);
    }
    a.packed.resize(bytes);
    auto* base=a.packed.data();
    memcpy(base,p04View.axes,48);
    unsigned info[4]={unsigned(a.rows.size()),a.serial,a.epoch,0};
    unsigned cursor=p04Table+info[0]*64;
    std::unordered_map<unsigned,unsigned> textures;
    auto bindImage=[&](unsigned texture)->unsigned{
        if(!texture)return 0u;
        auto it=textures.emplace(texture,0u);
        if(it.second && a.keep.size()<2048){
            unsigned mapping=0,clampUV=0;
            auto* tex=QD3D12_P04Texture(texture,&mapping,&clampUV);
            if(tex){
                const auto desc=tex->GetDesc();
                D3D12_SHADER_RESOURCE_VIEW_DESC v{};
                v.Format=desc.Format;v.Shader4ComponentMapping=mapping;
                v.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;v.Texture2D.MipLevels=desc.MipLevels;
                unsigned slot=unsigned(a.keep.size());
                g_glRaytracingCmd.device->CreateShaderResourceView(tex,&v,P04DHandle(slot));
                a.keep.emplace_back(tex);
                D3D12_RESOURCE_BARRIER x{};x.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                x.Transition.pResource=tex;x.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
                x.Transition.StateBefore=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
                x.Transition.StateAfter=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
                a.transitions.push_back(x);
                it.first->second=(slot+1)|(clampUV<<16);
            }
        }
        return it.first->second;
    };
    P04DImage cache[2049]{};
    bool used[2049]{};
    std::vector<unsigned> choices[3];
    unsigned missing=0;
    for(unsigned i=0;i<a.rows.size();i++){
        auto& row=a.rows[i];auto& inst=sc.instances[sc.activeInstanceIndices[i]];
        auto m=glRaytracingFindMeshConst(row.mesh);
        P04DHeader rec{};rec.word=row.word;
        if(m){
            rec.numV=unsigned(m->verticesCpu.size());rec.numT=row.primitives;
            rec.vertex=cursor;
            if(rec.numV)memcpy(base+cursor,m->verticesCpu.data(),size_t(rec.numV)*32);
            cursor+=rec.numV*32;
            rec.index=cursor;
            if(rec.numT)memcpy(base+cursor,m->indicesCpu.data(),size_t(rec.numT)*12);
            cursor+=rec.numT*12;
            const unsigned id=DW_P04C::material(row.word);
            if(!used[id]){cache[id]=p04View.lookup(id,p04View.time,0);used[id]=true;}
            auto image=cache[id];
            if(inst.p04Override && inst.p04Time!=p04View.time)image=p04View.lookup(id,inst.p04Time,0);
            memcpy(rec.u,image.affine,12);memcpy(rec.v,image.affine+3,12);
            rec.flags=image.flags;
            rec.u[3]=image.constantAlpha;
            row.channels=image.channels;
            static_assert(offsetof(P04DHeader,v)==48 && offsetof(P04Segment,reserved)==60,"channel ABI");
            memcpy(&rec.v[3],&row.channels,4);
            if(image.flags&(1u<<29)){
                for(unsigned k=0;k<rec.numV;++k){
                    const auto* v=m->verticesCpu[k].xyz;
                    float st[2];
                    for(unsigned axis=0;axis<2;++axis){
                        const auto* dir=image.vectors[axis];
                        st[axis]=v[0]*dir[0]+v[1]*dir[1]+v[2]*dir[2];
                    }
                    memcpy(base+rec.vertex+32*k+24,st,sizeof(st));
                }
            }
            if(rec.flags&(1u<<25)){
                if(m->p04Alpha.size()==rec.numV && rec.numV){
                    rec.pad=cursor;
                    memcpy(base+cursor,m->p04Alpha.data(),rec.numV);
                    cursor+=(rec.numV+3u)&~3u;
                }else rec.flags|=1u<<23;
            }
            const unsigned binding=bindImage(image.texture);
            rec.tex=binding&65535u;rec.flags|=binding>>16;
            // Store two independent DST_COLOR + ONE layers. The lightmap is baked separately.
            if((image.flags&0x40000000u) && !(image.flags&(1u<<25))){
                struct Layer {float u[3];unsigned tex;float v[3];unsigned flags;};
                static_assert(sizeof(Layer)==32,"water layer ABI");
                Layer layers[2]{};
                for(unsigned j=0;j<2;++j){
                    auto pass=p04View.lookup(id,inst.p04Override?inst.p04Time:p04View.time,j+1);
                    if(!pass.texture){if(pass.flags&(64u|(1u<<24)))layers[j].flags=8u;break;}
                    auto slot=bindImage(pass.texture);
                    if(!slot){
                        layers[j].flags=8u;
                        if(id && id<=2048)p04Warm[id]|=static_cast<unsigned char>(1u<<(j+1));
                        break;
                    }
                    memcpy(layers[j].u,pass.affine,12);memcpy(layers[j].v,pass.affine+3,12);
                    layers[j].tex=slot&65535u;layers[j].flags=(slot>>16)&3u;
                    if(j==1){
                        const auto extra=p04View.lookup(id,inst.p04Override?inst.p04Time:p04View.time,3);
                        if(extra.texture || (extra.flags&64u))layers[j].flags|=8u;
                    }
                }
                rec.pad=cursor;memcpy(base+cursor,layers,sizeof(layers));cursor+=sizeof(layers);
            }
            if(!rec.tex){
                ++missing;
                if(image.texture && id && id<=2048 && (row.kind==3 || (image.flags&((1u<<20)|(1u<<28)|0x40000000u|16u))))
                    p04Warm[id]|=1u;
            }
            if(row.kind==2 || row.kind==3)choices[(image.flags&128)?1:(row.kind==3 || (image.flags&(1u<<20)))?0:2].push_back(i);
        }
        memcpy(base+p04Table+i*64,&rec,sizeof(rec));
    }
    a.targetCount=0;
    for(unsigned group=0;group<3;group++){
        auto& list=choices[group];
        unsigned n=0;
        for(unsigned j=0;j<list.size() && n<(group==2?16u:24u);j++){
            unsigned idx=list[(j+a.serial*23)%list.size()];
            const auto* m=glRaytracingFindMeshConst(a.rows[idx].mesh);
            P04DTarget t{};t.category=group;t.expected=idx;
            if(m && DW_P04D::aim(t,*m,sc.cpuInstanceDescs[idx].Transform[0],a.serial)){
                a.targets[a.targetCount++]=t;++n;
            }
        }
    }
    info[3]=a.targetCount;memcpy(base+48,info,16);
    memcpy(base+64,a.targets,sizeof(a.targets));
    QD3D12_P01Sample("p04d_missing_images",missing);
    QD3D12_P01Sample("p04d_resident",double(a.keep.size()));
    QD3D12_P01Sample("p04d_bytes",double(cursor));
    return glRaytracingMapCopy(a.geometry.resource.Get(),base,cursor);
}

static void P04DReset(){
    P04DRetire();p04View=P04DView{};memset(p04Warm,0,sizeof(p04Warm));
    auto& a=g_glRaytracingLighting.audit;
    a.rows.clear();a.targetCount=0;a.interval=0;
}
static void P04Collect(){
    auto& a=g_glRaytracingLighting.audit;
    if(a.auditTicket){
        const unsigned ticket=a.auditTicket;
        a.auditTicket=0;
        void* mapped=nullptr;
        D3D12_RANGE range{0,a.control ? controlBytes : a.targetProbe ? targetBytes : a.directProbe ? directBytes : auditBytes};
        auto sample=[&](const char* k,double v){QD3D12_P01SampleAt(k,v,a.stamp);};
        if(FAILED(a.cpu.resource->Map(0,&range,&mapped))){sample("ula03a_map_error",1);return;}
        unsigned causes[DW_Provenance::Count]{},badCause=0;
        DW_Composition::Evidence evidence{};
        DW_Spatial::Summary sum{};
        DW_Direct::Summary direct{};
        DW_Direct::Contrast contrast{},isolated{},alternative{};
        char coverage[577]{};
        auto& screen=DW_Direct::evidenceState();
        const bool staged=a.control && screen.staged==a.stamp.frame &&
            screen.width==a.auditWidth && screen.height==a.auditHeight;
        unsigned modelChanges=0,blockerChanges=0,within[2]{},facing[2]{},blocked[2]{};
        DW_Direct::SourceContrast sources{};
        unsigned witness[7]{},selfChanged=0,proxyChanged=0;
        bool noted=false,example=false;unsigned peakLane=0,peakSource=0;
        for(unsigned i=0;i<576;++i){
            DW_Spatial::Pair pair;
            std::memcpy(&pair,static_cast<const unsigned char*>(mapped)+i*sizeof(pair),sizeof(pair));
            const unsigned errors=sum.mismatch+sum.invalid+sum.missing;
            const unsigned valid=sum.receivers;
            const float previous=sum.displayShift;
            sum.add(pair,ticket);
            if(a.directProbe){
                DW_Direct::Pair probe;
                std::memcpy(&probe,static_cast<const unsigned char*>(mapped)+auditBytes+i*sizeof(probe),sizeof(probe));
                unsigned kinds=(probe.ownerPlusOne>>16)&31u;
                for(unsigned j=0;j<2;++j){
                    within[j]+=(probe.ownerPlusOne>>(21+j))&1u;
                    facing[j]+=(probe.ownerPlusOne>>(23+j))&1u;
                    blocked[j]+=(kinds>>(2+j))&1u;
                }
                const unsigned proof=probe.ownerPlusOne>>25;
                for(unsigned j=0;j<7;++j)witness[j]+=(proof>>j)&1u;
                probe.ownerPlusOne&=65535u;
                direct.add(probe,ticket,i);
                if(a.control){
                    DW_Direct::ControlLane lane;
                    std::memcpy(&lane,static_cast<const unsigned char*>(mapped)+targetBytes+i*sizeof(lane),sizeof(lane));
                    DW_Spatial::Result comparison{};
                    std::memcpy(&comparison,static_cast<const unsigned char*>(mapped)+checkOffset+32*i+16,sizeof(comparison));
                    // Pass 15 removes light, so it is the lower side of
                    // the pair. Passes 12/13 compare unshadowed falloff.
                    if(a.checkPass==15)alternative.add(comparison,pair.reference,ticket,i);
                    else if(a.checkPass<12 || a.checkPass>=16)alternative.add(pair.reference,comparison,ticket,i);
                    else alternative.add(comparison,lane.display,ticket,i);
                    if(a.fixture){
                        DW_Spatial::Result off{};
                        std::memcpy(&off,static_cast<const unsigned char*>(mapped)+fixtureOffset+32*i+16,sizeof(off));
                        isolated.add(pair.reference,off,ticket,i);
                    }
                    contrast.reach(lane,ticket,i);
                    const unsigned before=contrast.changed,oldStrong=contrast.strong;
                    contrast.add(pair.reference,lane.display,ticket,i);
                    const unsigned flags=probe.lamp.surfacePlusOne>>27;
                    if(contrast.changed>before){
                        sources.add(kinds,contrast.strong>oldStrong);
                        selfChanged+=(proof&12u)!=0;
                        proxyChanged+=(proof&64u)!=0;
                        modelChanges+=(flags&4)!=0;
                        blockerChanges+=(flags&8)!=0;
                        if(staged)screen.record(i,ticket,a.hardProbe,pair.reference,lane.display,kinds);
                    }
                    coverage[i]=contrast.changed>before ? (flags&4?'S':flags&8?'D':'X') :
                        flags&2?'b':flags&1?'c':'.';
                }
            }
            if(pair.stamp==ticket && pair.route==5u){
                evidence.add(pair.displayDelta);
                const float packed=pair.baseDelta;
                if(std::isfinite(packed) && packed>=0 && packed<65568 && float(unsigned(packed))==packed &&
                   (unsigned(packed)&31u)<DW_Provenance::Count){
                    const unsigned cause=unsigned(packed)&31u;
                    ++causes[cause];
                    sample("ula081_cause",cause);
                    sample("ula081_slot",unsigned(packed)>>5);
                }else ++badCause;
                sample("ula08a_lane",i);
                sample("ula08a_ticket",ticket);
                sample("ula08a_source_word",pair.displayDelta);
            }
            if(sum.displayShift>previous){peakLane=i;peakSource=pair.firstVisible&65535u;}
            if(!example && sum.receivers>valid && (pair.absent>>16)){
                sample("ula03a_unmatched_slot_plus1",pair.absent>>16);
                sample("ula03a_unmatched_lane",i);
                example=true;
            }
            if(!noted && errors!=sum.mismatch+sum.invalid+sum.missing){
                sample("ula03a_fault_lane",i);
                if(pair.fast.tag==(ticket|1u) && pair.full.tag==pair.fast.tag)
                    Com_Printf("ULA03A_HDR frame=%llu ticket=%u lane=%u fast=%g,%g,%g full=%g,%g,%g\n",
                        (unsigned long long)a.stamp.frame,ticket,i,pair.fast.rgb[0],pair.fast.rgb[1],pair.fast.rgb[2],
                        pair.full.rgb[0],pair.full.rgb[1],pair.full.rgb[2]);
                noted=true;
            }
        }
        if(a.targetProbe){
            DW_Direct::TargetSummary brush,npc;
            for(unsigned i=0;i<64;++i){
                DW_Direct::TargetResult row;
                std::memcpy(&row,static_cast<const unsigned char*>(mapped)+directBytes+i*sizeof(row),sizeof(row));
                (i<32?brush:npc).add(row,ticket,i<32?16u:32u);
                if(row.ticket==ticket && row.expected &&
                   (row.forward!=row.expected || row.reverse!=row.expected || (i>=32 && (row.ownerPlusOne&65535u))))
                    Com_Printf("ULA06_PAIR ticket=%u lane=%u expected=%u forward=%u reverse=%u retryMask=%u lightPlus1=%u fromLight=%u extra=%u\n",
                        ticket,i,row.expected,row.forward,row.reverse,(row.ownerPlusOne>>16)&3u,
                        row.ownerPlusOne&65535u,row.fromLight,row.ownerPlusOne>>18);
            }
            sample("ula06_target_recovered",brush.recovered+npc.recovered);
            sample("ula06_target_unresolved",brush.unresolved+npc.unresolved);
            sample("ula06_npc_extra_rays",npc.retries);
            sample("ula06_target_invalid",brush.invalid+npc.invalid);
            sample("ula06_target_miss",brush.miss+npc.miss);
            sample("ula06_target_other",brush.other+npc.other);
            sample("ula06_brush_targets",brush.count);
            sample("ula06_npc_targets",npc.count);
            sample("ula06_brush_both",brush.both);
            sample("ula06_npc_both",npc.both);
            sample("ula06_brush_in_range",brush.lit);
            sample("ula06_npc_in_range",npc.lit);
            sample("ula06_brush_from_light",brush.lightHit);
            sample("ula06_npc_from_light",npc.lightHit);
            sample("ula06_brush_instance_plus1",brush.firstInstancePlusOne);
            sample("ula06_brush_light_plus1",brush.firstLightPlusOne);
            sample("ula06_npc_instance_plus1",npc.firstInstancePlusOne);
            sample("ula06_npc_light_plus1",npc.firstLightPlusOne);
        }
        D3D12_RANGE empty{0,0};a.cpu.resource->Unmap(0,&empty);
        if(a.directProbe){
            if(a.control){
                if(contrast.changed || direct.occluded)
                    Com_Printf("ULA06B_GRID frame=%llu ticket=%u data=%s\n",
                        (unsigned long long)a.stamp.frame,ticket,coverage);
                sample("ula06b_ab_inside",contrast.inside);
                sample("ula06b_ab_outside",contrast.outside);
                sample("ula06b_ab_no_source",contrast.withoutSource);
                sample("ula06b_ab_nearest_plus1",contrast.nearest);
                sample("ula06b_ab_nearest_lane",contrast.closestLane);
                if(contrast.nearest)sample("ula06b_ab_min_d_over_r",contrast.minimum);
                sample("ula06b_ab_valid",contrast.valid);
                sample("ula06b_ab_invalid",contrast.bad);
                sample("ula06b_ab_changed",contrast.changed);
                sample("ula06b_ab_strong",contrast.strong);
                sample("ula06b_ab_brighter",contrast.brighter);
                sample("ula06b_ab_peak",contrast.peak);
                sample("ula06b_ab_lane",contrast.lane);
                unsigned flags=(direct.modelBlocked?1u:0u)|(a.combat?2u:0u)|
                    (direct.dynamicBlocker?4u:0u)|(contrast.strong?8u:0u)|
                    (direct.occluded && !contrast.changed?16u:0u)|
                    (!direct.tested && a.stamp.frame>750?32u:0u);
                if(contrast.bad || direct.invalid)flags=64;
                sample("ula06b_triggers",flags);
                if(a.fixture==14 && a.checkPass==15){
                    sample("ula06b_arc_valid",isolated.valid);
                    sample("ula06b_arc_light_changed",alternative.changed);
                    sample("ula06b_arc_light_peak",alternative.peak);
                    sample("ula06b_arc_shadow_changed",isolated.changed);
                    sample("ula06b_arc_shadow_peak",isolated.peak);
                    sample("ula06b_arc_shadow_strong",isolated.strong);
                }
                if(a.checkPass>=16 && a.checkPass<=19){
                    static const char* const names[]={"ula06b_cone_delta","ula06b_pulse_delta",
                        "ula06b_prop_delta","ula06b_overlap_delta"};
                    sample(names[a.checkPass-16],alternative.changed+alternative.brighter);
                }
                sample("ula06b_check_pass",a.checkPass);
                sample("ula06b_check_valid",alternative.valid);
                sample("ula06b_check_invalid",alternative.bad);
                sample("ula06b_check_changed",alternative.changed);
                sample("ula06b_check_strong",alternative.strong);
                sample("ula06b_check_brighter",alternative.brighter);
                sample("ula06b_check_peak",alternative.peak);
                sample("ula06b_check_lane",alternative.lane);
                sample("ula06b_receiver_unresolved",witness[0]);
                sample("ula06b_near_hit",witness[1]);
                sample("ula06b_self_sun",witness[2]);
                sample("ula06b_self_local",witness[3]);
                sample("ula06b_other_instance",witness[4]);
                sample("ula06b_model_proxy",witness[5]);
                sample("ula06b_proxy_blocked",witness[6]);
                sample("ula06b_self_changed",selfChanged);
                sample("ula06b_proxy_changed",proxyChanged);
                sample("ula06b_sun_strong",sources.strong[0]);
                sample("ula06b_muzzle_strong",sources.strong[1]);
                sample("ula06b_lamp_inside",within[0]);
                sample("ula06b_fire_inside",within[1]);
                sample("ula06b_lamp_facing",facing[0]);
                sample("ula06b_fire_facing",facing[1]);
                sample("ula06b_lamp_blocked",blocked[0]);
                sample("ula06b_fire_blocked",blocked[1]);
                sample("ula06b_lamp_strong",sources.strong[2]);
                sample("ula06b_fire_strong",sources.strong[3]);
                sample("ula06b_other_strong",sources.strong[4]);
                if(a.fixture){
                    sample("ula06b_fixture_pass",a.fixture);
                    sample("ula06b_fixture_valid",isolated.valid);
                    sample("ula06b_fixture_invalid",isolated.bad);
                    sample("ula06b_fixture_changed",isolated.changed);
                    sample("ula06b_fixture_strong",isolated.strong);
                    sample("ula06b_fixture_peak",isolated.peak);
                    sample("ula06b_fixture_brighter",isolated.brighter);
                    if(!isolated.bad)screen.observe(a.stamp.frame,a.fixture,isolated.strong);
                }
                sample("ula06b_mixed_strong",sources.mixed);
                sample("ula06b_model_changed",modelChanges);
                sample("ula06b_blocker_changed",blockerChanges);
                if(screen.staged==a.stamp.frame){
                    sample("ula06b_screen_size_mismatch",staged?0:1);
                    screen.review(a.stamp.frame,flags,contrast.strong,sources.mask);
                }
            }
            sample("ula06b_tested_pixels",direct.tested);
            sample("ula06b_blocked_pixels",direct.occluded);
            sample("ula06b_skeletal_blocked",direct.modelBlocked);
            sample("ula06b_dynamic_blocker",direct.dynamicBlocker);
            sample("ula06b_guarded",direct.guarded);
            if(a.hardProbe){
                const auto& h=direct.hard;
                sample("ula06_ticket",ticket);
                sample("ula06_clear",h.clear);
                sample("ula06_blocked",h.blocked);
                sample("ula06_invalid_segment",h.invalid);
                sample("ula06_range",h.range);
                sample("ula06_asymmetric",h.asymmetric);
                sample("ula06_offscreen_brush",h.offBrush);
                sample("ula06_hidden_npc",h.hiddenNPC);
                sample("ula06_transformed_brush",h.brush);
                sample("ula06_personal",h.personal);
                sample("ula06_signature",h.signature);
            }
            sample("ula05_ticket",ticket);
            sample("ula05_compared",direct.compared);
            sample("ula05_invalid",direct.invalid);
            sample("ula05_mismatch",direct.mismatch);
            sample("ula05_positive",direct.positive);
            if(a.spotProbe){
                sample("ula05_spot_range",direct.inRange);
                sample("ula05_spot_cone",direct.inCone);
                sample("ula05_sun_facing",direct.sunFacing);
                sample("ula05_sun_clear",direct.sunClear);
                sample("ula05_sun_sky",direct.sunSky);
                sample("ula05_sun_aux",direct.sunAux);
                sample("ula05_sun_visible",direct.sunVisible);
                sample("ula05_sun_peak_r",a.solarRGB[0]*direct.sunPeak/255.);
                sample("ula05_sun_peak_g",a.solarRGB[1]*direct.sunPeak/255.);
                sample("ula05_sun_peak_b",a.solarRGB[2]*direct.sunPeak/255.);
            }else if(a.fireProbe)sample("ula05_fire_range",direct.inRange);
            struct Metrics { const char *positive,*mismatch,*lane,*owner,*r,*g,*b; };
            static const Metrics names[]={
                {"ula05_impact_positive","ula05_impact_mismatch","ula05_impact_peak_lane","ula05_impact_peak_owner_plus1",
                 "ula05_impact_peak_r","ula05_impact_peak_g","ula05_impact_peak_b"},
                {"ula05_event_positive","ula05_event_mismatch","ula05_event_peak_lane","ula05_event_peak_owner_plus1",
                 "ula05_event_peak_r","ula05_event_peak_g","ula05_event_peak_b"},
                {"ula05_spot_positive","ula05_spot_mismatch","ula05_spot_peak_lane","ula05_spot_peak_owner_plus1",
                 "ula05_spot_peak_r","ula05_spot_peak_g","ula05_spot_peak_b"},
                {"ula05_fire_positive","ula05_fire_mismatch","ula05_fire_peak_lane","ula05_fire_surface_plus1",
                 "ula05_fire_peak_r","ula05_fire_peak_g","ula05_fire_peak_b"},
                {"ula05_lamp_positive","ula05_lamp_mismatch","ula05_lamp_peak_lane","ula05_lamp_surface_plus1",
                 "ula05_lamp_peak_r","ula05_lamp_peak_g","ula05_lamp_peak_b"},
            };
            const auto& metrics=names[a.impactProbe?0:a.eventProbe?1:a.spotProbe?2:a.fireProbe?3:4];
            sample(metrics.positive,direct.lampPositive);
            sample(metrics.mismatch,direct.lampMismatch);
            sample(metrics.lane,direct.lampLane);
            sample(metrics.owner,direct.lampSurface);
            sample(metrics.r,direct.lampRGB[0]);
            sample(metrics.g,direct.lampRGB[1]);
            sample(metrics.b,direct.lampRGB[2]);
            sample("ula05_peak_lane",direct.lane);
            sample("ula05_lane_owner_plus1",direct.ownerPlusOne);
            sample("ula05_lane_owner_r",direct.first[0]);
            sample("ula05_lane_owner_g",direct.first[1]);
            sample("ula05_lane_owner_b",direct.first[2]);
            sample("ula05_peak_r",direct.rgb[0]);
            sample("ula05_peak_g",direct.rgb[1]);
            sample("ula05_peak_b",direct.rgb[2]);
        }
        sample("ula03b_receivers",sum.receivers);
        sample("ula03b_stale_dense",sum.staleDense);
        sample("ula03b_background",sum.routes[0]);
        sample("ula03b_bad_position",sum.routes[1]);
        sample("ula03b_opaque_fog",sum.routes[2]);
        sample("ula03b_unlit",sum.routes[3]);
        sample("ula03b_no_hdr_input",sum.routes[4]);
        sample("ula03b_bad_source",sum.routes[5]);
        static const char* labels[]={"no_writer","no_stage","gloss","blend","masked","no_tex","format","npot",
            "alpha_mips","budget","upload","stage_mismatch","coverage","untextured","other","view","sky_decal",
            "sort","depth_detail","tint","uv","role","lightmap","complex","secondary","terrain"};
        static_assert(sizeof(labels)/sizeof(labels[0])==DW_Provenance::Count,"Raster cause ABI");
        unsigned classified=0;
        for(unsigned j=0;j<DW_Provenance::Count;++j)if(causes[j]){
            classified+=causes[j];
            char metric[64];snprintf(metric,sizeof(metric),"ula081_raster_%s",labels[j]);sample(metric,causes[j]);
        }
        sample("ula081_invalid",badCause);
        sample("ula081_balance",double(sum.routes[5])-classified);
        sample("ula08a_decode_errors",evidence.invalid);
        sample("ula08a_unaccounted",double(sum.routes[5])-evidence.decoded);
        sample("ula08a_zero_tag",evidence.reason[1]);
        sample("ula08a_fractional_tag",evidence.reason[2]);
        sample("ula08a_other_tag",evidence.reason[3]);
        sample("ula08a_nonfinite",evidence.reason[4]);
        sample("ula08a_negative",evidence.reason[5]);
        sample("ula08a_above_range",evidence.reason[6]);
        sample("ula08a_unknown",evidence.reason[7]);
        sample("ula08a_weapon",evidence.weapon);
        sample("ula08a_skeletal",evidence.geo[1]);
        sample("ula08a_fog",evidence.fog);
        sample("ula08a_bake_tag",evidence.taggedBake);
        sample("ula03b_untrusted_bake",sum.routes[6]);
        sample("ula03b_original",sum.routes[7]);
        sample("ula03b_recovered",sum.routes[8]);
        if(sum.changed){
            sample("ula03c_peak_lane",peakLane);
            sample("ula03c_first_visible_plus1",peakSource);
        }
        sample("ula03e_clear",sum.reasons[1]);
        sample("ula03e_blocked",sum.reasons[2]);
        sample("ula03e_unsupported",sum.reasons[3]);
        sample("ula03e_weapon",sum.reasons[4]);
        sample("ula03e_weak",sum.reasons[5]);
        sample("ula03e_range",sum.reasons[6]);
        sample("ula03e_invalid_segment",sum.reasons[7]);
        sample("ula03e_no_as",sum.reasons[8]);
        sample("ula03e_mismatch",sum.disagree);
        sample("ula03e_unexpected_delta",sum.guarded);
        sample("ula03e_reference_rays",sum.spent);
        sample("ula03e_reference_skipped",sum.refSkipped);
        sample("ula03e_clear_changed",sum.clearChanged);
        sample("ula03e_blocked_changed",sum.blockedChanged);
        sample("ula03d_pick_errors",sum.pickErrors);
        sample("ula03d_traced",sum.traced);
        sample("ula03d_partial",sum.partial);
        sample("ula03d_bypass",sum.bypass);
        sample("ula03d_applied",sum.applied);
        sample("ula03d_selected",sum.selected);
        sample("ula03d_occluded",sum.zero);
        sample("ula03d_adjusted",sum.adjusted);
        sample("ula03d_reconstructed",sum.routes[11]);
        sample("ula03c_compat",sum.routes[10]);
        sample("ula03c_evaluated",sum.evaluated);
        sample("ula03c_stale",sum.stale);
        sample("ula03c_routed",sum.routed);
        sample("ula03c_visible",sum.visible);
        sample("ula03c_blocked",sum.blocked);
        sample("ula03c_errors",sum.wrong);
        sample("ula03c_changed",sum.changed);
        sample("ula03c_controls",sum.controls);
        sample("ula03c_drift",sum.drift);
        sample("ula03c_major",sum.major);
        sample("ula03c_peak_lsb",sum.displayShift);
        sample("ula03b_guard",sum.routes[9]);
        sample("ula03b_base_rejected",sum.baseRejected);
        sample("ula03b_output_rejected",sum.routes[9]-sum.baseRejected);
        sample("ula03b_base_lsb",255.*sum.basePeak);
        sample("ula03b_display_lsb",255.*sum.displayPeak);
        sample("ula03a_returned",1);
        sample("ula03a_hdr_pairs",sum.compared);
        sample("ula03a_missing",sum.missing);
        sample("ula03a_invalid",sum.invalid);
        sample("ula03a_hdr_errors",sum.mismatch);
        sample("ula03a_peak_micro",double(sum.peak)*1e6);
        sample("ula03a_support",sum.inside);
        sample("ula03a_after256",sum.tail);
        sample("ula03a_page_miss",sum.miss);
        sample("ula03a_no_position_match",sum.absent);
    }
    if(!a.pending)return;
    a.pending=false;
    auto log=[&](const char* k,unsigned v){QD3D12_P01SampleAt(k,double(v),a.stamp);};
    void* data=nullptr;D3D12_RANGE range{0,p04Bytes};
    if(FAILED(a.cpu.resource->Map(0,&range,&data))){log("p04c_map_error",1);return;}
    unsigned empty=0,guns=0,miss=0,bad=0,depth=0,same=0,diff=0,details=0;
    unsigned kinds[5]={};
    unsigned good=0,failed=0,textured=0,noImage=0,mips=0,coarse=0,mirrored=0;
    unsigned normalFallback=0,tangentFallback=0,normalCompared=0,normalDiff=0;
    unsigned decals=0,alphaTest=0,alphaLow=0,blended=0,unsupported=0,animated=0,deformed=0;
    unsigned mismatchDecal=0,gapAlpha=0,examples=0;
    unsigned aimed[3]{},landed[3]{},readTex[3]{},targetMiss=0,other=0,targetBad=0;
    unsigned paired=0,invalid=0,resolved=0,newMiss=0,gained=0,lost=0,gaps=0,different=0;
    unsigned cut=0,passed=0,layers=0,overlay=0,unknown=0,visible=0,visibleTex=0;
    unsigned water=0,waterRead=0,waterFull=0,waterTwo=0,waterUnsupported=0,waterBehind=0,waterGap=0,waterMiss=0,stretched=0;
    unsigned waterKept=0,waterLost=0,waterSkipped=0,waterDest=0,shadowCut=0,shadowWater=0;
    unsigned lightingPairs[3]{},lightingChange[3]{},lightingToggle[3]{},receiverNotes=0;
    unsigned controls=0,controlOpen=0,noSource=0,completed=0,incomplete=0,specChange[3]{},specCount[3]{};
    double specSum[3]{};
    unsigned vertex=0,vertexMissing=0,vertexReject=0,trees=0,treeRead=0,treeLost=0,treeGained=0,unsupportedNotes=0;
    unsigned tested=0,opened=0,unexpected=0,shadowUnknown=0,shadowInvalid=0;
    unsigned lit[3]{},openedByGroup[3]{},comparable[3]{},rawFlip[3]{},filteredFlip[3]{},lightChanged[3]{};
    unsigned primaryBoundary=0,rawDisagree=0,depthTie=0;
    unsigned witnessed=0,noWitness=0,edgeLoss=0,depthLoss=0,otherLoss=0,alphaNotes=0,alphaFar=0;
    double alphaSum=0;
    unsigned records=0,transferBad=0,classBad=0,channelPairs=0,maskRead=0,alphaEdge=0,maskMissing=0,waterRouteBad=0;
    unsigned cold=0,placeholder=0,actorCold=0,actorUnsupported=0;
    unsigned stable[3]{},rawSwitch[3]{},baseSwitch[3]{},seen[3]{},notes=0;
    const bool fixedView=DW_P04E2::sameFramePair(a.epoch,a.lastEpoch,a.serial,a.lastSerial,a.stamp.frame,a.lastFrame)
        && !memcmp(a.camera,a.lastCamera,sizeof(a.camera));
    a.lastFrame=a.stamp.frame;
    double lodSum=0;
    auto surface=[&](const P04Sample& s,bool compare,bool target){
        auto dot=[](const float* a,const float* b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
        const unsigned f=s.flags;
        const bool lookup=(f&16384u)!=0;
        bool ok=(f&1024u) && std::isfinite(s.uv[0]) && std::isfinite(s.uv[1]) &&
            std::isfinite(s.lod) && s.lod>=0 && s.lod<=16 && s.positionError>=0 &&
            s.positionError<=0.03f+s.hit*0.00001f &&
            fabsf(dot(s.normal,s.normal)-1)<.01f && fabsf(dot(s.tangent,s.tangent)-1)<.01f &&
            fabsf(dot(s.normal,s.tangent))<.01f;
        if(lookup)for(float c:s.rgba)ok=ok && std::isfinite(c);
        if(!ok){
            if(failed++<3)Com_Printf("P04E_INVALID epoch=%u frame=%llu slot=%u target=%u flags=%x prim=%u err=%g uv=%g,%g lod=%g nn=%g tt=%g nt=%g\n",
                a.epoch,(unsigned long long)a.stamp.frame,DW_P04C::material(s.word),unsigned(target),f,s.primitive,
                s.positionError,s.uv[0],s.uv[1],s.lod,dot(s.normal,s.normal),dot(s.tangent,s.tangent),dot(s.normal,s.tangent));
            return false;
        }
        ++good;
        if(lookup){++textured;lodSum+=s.lod;coarse+=s.lod>=1;mips+=!!(f&32768);}
        else {
            ++noImage;
            if(f&(1u<<24))++placeholder;
            else if(!(f&64))++cold;
        }
        mirrored+=!!(f&8192);normalFallback+=!!(f&2048);tangentFallback+=!!(f&4096);
        decals+=!!(f&8);alphaTest+=!!(f&16);blended+=!!(f&32);
        alphaLow+=lookup && (f&16) && s.rgba[3]<.5f;
        unsupported+=!!(f&64);deformed+=!!(f&256);animated+=!!(f&512);
        if(compare){++normalCompared;normalDiff+=!(s.normalAgreement>=.95f);}
        if(lookup && (examples==0 || (target && examples==1))){
            ++examples;
            Com_Printf("P04D_HIT frame=%llu slot=%u inst=%u prim=%u target=%u uv=%.5f,%.5f mip=%.3f rgba=%.4f,%.4f,%.4f,%.4f flags=%x err=%.6f\n",
              (unsigned long long)a.stamp.frame,DW_P04C::material(s.word),s.index,s.primitive,unsigned(target),
              s.uv[0],s.uv[1],s.lod,s.rgba[0],s.rgba[1],s.rgba[2],s.rgba[3],f,s.positionError);
        }
        return lookup;
    };
    for(unsigned i=0;i<576;i++){
        P04Sample s;
        memcpy(&s,static_cast<const char*>(data)+i*sizeof(s),sizeof(s));
        const unsigned previous=a.lastRaster[i],oldKey=a.lastKey[i];
        const bool wasReceiver=a.lastReceiver[i];
        a.lastReceiver[i]=false;
        a.lastKey[i]=0;
        a.lastRaster[i]=0;
        if(s.serial!=a.serial || a.epoch!=g_p04Epoch){++bad;continue;}
        if(!s.state){++empty;continue;}
        if(s.state==1){++guns;continue;}
        P04EPair q{};
        memcpy(&q,static_cast<const char*>(data)+640*sizeof(P04Sample)+i*sizeof(q),sizeof(q));
        P04Segment seg{};
        memcpy(&seg,static_cast<const char*>(data)+DW_P04E2::segmentOffset(i),sizeof(seg));
        const unsigned rasterClass=(seg.waterStatus>>8)&15u;
        const unsigned witness=seg.waterStatus>>16;
        const float primaryAlpha=witness?float(witness-1)/1024.f:-1.f;
        seg.waterStatus&=255;
        const bool done=seg.complete(a.serial);
        const bool validPair=done && q.serial==a.serial && !(q.filtered&0xff800000u) && q.blocked<=1 &&
            std::isfinite(seg.spec) && std::isfinite(q.energy) && std::isfinite(seg.totalEnergy) &&
            ((seg.status==1 && q.lightKey && seg.contributors) || (seg.status==2 && !q.lightKey && !seg.contributors));
        if(seg.serial!=a.serial)++noSource;
        else if(!done)++incomplete;
        else{
            ++completed;
            if(!validPair)++shadowInvalid;
            else{
                if(seg.status==2){++controls;controlOpen+=q.blocked && !(q.filtered&1u);}
                shadowCut+=!!(q.filtered&0x10000u);
                shadowWater+=!!(q.filtered&0x200000u);
                shadowUnknown+=!!(q.filtered&0x80000u);
                const unsigned blocked=q.filtered&1u;
                unexpected+=!q.blocked && blocked;
                if(seg.status==1){++tested;opened+=q.blocked && !blocked;}
            }
        }
        const unsigned code=q.result&4095u;
        const unsigned baseId=code?code-1:0;
        const bool accepted=q.serial==a.serial && !(q.result&0xff800000u) && (!code ||
            (q.index<a.rows.size() && DW_P04C::valid(q.word,a.rows[q.index].word,q.primitive,a.rows[q.index].primitives) &&
             DW_P04C::material(q.word)==baseId && std::isfinite(q.distance) && q.distance>=0));
        const bool nearBase=code && fabsf(q.distance-s.distance)<=0.125f+0.0001f*s.distance;
        const bool match=accepted && nearBase && baseId==s.raster;
        if(!accepted)++invalid;
        else{
            primaryBoundary+=!!(q.result&0x400000u);
            ++paired;waterSkipped+=!!(q.result&0x200000u);
            if(!code)++newMiss;else if(!nearBase)++gaps;else if(match)++resolved;else ++different;
            cut+=!!(q.result&0x10000);overlay+=!!(q.result&0x20000);layers+=!!(q.result&0x40000);
            unknown+=!!(q.result&0x80000);passed+=!!(q.result&0x100000);
        }
        if(s.state==2){++miss;gained+=match;continue;}
        if(s.index>=a.rows.size()){++bad;continue;}
        const auto& row=a.rows[s.index];
        const unsigned id=DW_P04C::material(s.word);
        const bool valid=DW_P04C::valid(s.word,row.word,s.primitive,row.primitives) && s.state==3+id &&
            std::isfinite(s.hit) && std::isfinite(s.distance);
        const bool nearSurface=valid && fabsf(s.hit-s.distance)<=0.125f+0.0001f*s.distance;
        if(!valid)++bad;
        else {
            ++kinds[row.kind];
            depthTie+=s.raster!=id && fabsf(s.hit-s.distance)<.002f;
            bool sampled=surface(s,nearSurface && s.raster==id,false);
            ++records;
            if(!DW_P04F::valid(seg.reserved) || seg.reserved!=row.channels)++transferBad;
            else{
                if(nearSurface && s.raster==id){++channelPairs;classBad+=(seg.reserved&15)!=rasterClass;}
                if(s.flags&0x40000000u)waterRouteBad+=DW_P04F::route(seg.reserved)!=DW_P04F::Water;
                if(DW_P04F::route(seg.reserved)==DW_P04F::Mask){
                    const float none[4]{};
                    const bool known=sampled && (s.flags&16u) && !(s.flags&(64u|(1u<<23)|(1u<<24)));
                    auto mat=DW_P04F::resolve(seg.reserved,none,none,s.normal,known?s.rgba[3]:-1.f);
                    maskRead+=mat.opacityOK;maskMissing+=!mat.opacityOK;
                    alphaEdge+=mat.opacityOK && fabsf(mat.opacity-.5f)<.002f;
                }
            }
            if(s.flags&0x80000000u)++stretched;
            if(s.flags&0x40000000u){
                ++water;waterRead+=sampled;waterFull+=sampled && seg.waterStatus==3;
                waterTwo+=sampled && seg.waterStatus==1;
                waterDest+=!!(s.flags&32u);
                waterUnsupported+=!sampled || (seg.waterStatus&4u);
                if(accepted){
                    waterKept+=match && nearSurface;
                    waterLost+=nearSurface && id==s.raster && !match;
                    waterBehind+=match && !nearSurface;waterGap+=code && !nearBase;waterMiss+=!code;
                }
                if(water==1)Com_Printf("P04E2_WATER epoch=%u slot=%u layers=%u flags=%x raster=%u base=%u rawDelta=%.4f baseDelta=%.4f rgb=%.4f,%.4f,%.4f\n",a.epoch,id,seg.waterStatus,s.flags,s.raster,baseId,s.hit-s.distance,code?q.distance-s.distance:0.f,s.rgba[0],s.rgba[1],s.rgba[2]);
            }
            if((s.flags&(1u<<20)) && row.kind==2){++visible;visibleTex+=sampled;}
            if(accepted){
                bool before=nearSurface && s.raster==id;
                if(before && (s.flags&16)){
                    if(primaryAlpha<0)++noWitness;
                    else if(sampled){
                        ++witnessed;
                        rawDisagree+=((s.flags>>16)&7)==4 && primaryAlpha>=.5f && s.rgba[3]<.5f-.00001f;
                        const float err=fabsf(primaryAlpha-s.rgba[3]);
                        alphaSum+=err;alphaFar+=err>1.f/255.f;
                    }
                    if(!match){
                        auto cause=DW_P04F::loss(s.flags,primaryAlpha,s.rgba[3],s.hit-s.distance);
                        if(cause==1)++edgeLoss;else if(cause==2)++depthLoss;else ++otherLoss;
                        if(alphaNotes++<3)Com_Printf("P04F1_MASK epoch=%u frame=%llu cell=%u id=%u inst=%u prim=%u next=%u flags=%x event=%x raster=%.6f ray=%.6f dz=%.6f uv=%.5f,%.5f mip=%.3f normal=%.4f cause=%u\n",
                            a.epoch,(unsigned long long)a.stamp.frame,i,id,s.index,s.primitive,baseId,s.flags,q.result>>16,primaryAlpha,s.rgba[3],s.hit-s.distance,s.uv[0],s.uv[1],s.lod,s.normalAgreement,cause);
                    }
                }
                gained+=!before && match;lost+=before && !match;
                int group=(s.flags&(1u<<21))?1:(s.flags&(1u<<22))?2:0;
                ++seen[group];
                if(s.flags&(1u<<25)){
                    ++vertex;vertexMissing+=!!(s.flags&(1u<<23)) || !sampled;
                    vertexReject+=!!(q.result&0x10000);
                }
                if(s.flags&(1u<<28)){
                    if(before && !match && !treeLost)Com_Printf("P04F_EDGE epoch=%u id=%u alpha=%.6f lod=%.3f flags=%x delta=%.5f\n",a.epoch,id,s.rgba[3],s.lod,s.flags,s.hit-s.distance);
                    ++trees;treeRead+=sampled;treeLost+=before && !match;treeGained+=!before && match;
                }
                if(!sampled && unsupportedNotes++<2)
                    Com_Printf("P04E1_MISSING epoch=%u frame=%llu slot=%u flags=%x kind=%u\n",a.epoch,(unsigned long long)a.stamp.frame,id,s.flags,row.kind);
                // Only attribute a light to a receiver with matching material and depth.
                // Include zero-energy controls in the temporal comparison, never in the lit count.
                if(validPair && before){
                    const unsigned blocked=q.filtered&1u;
                    if(seg.status==1){
                        specSum[group]+=seg.spec;specCount[group]+=seg.spec>1.e-5f;
                        ++lit[group];openedByGroup[group]+=q.blocked && !blocked;
                    }
                    if(fixedView && wasReceiver && previous==s.raster){
                        ++lightingPairs[group];
                        const bool toggle=(oldKey==0)!=(q.lightKey==0);
                        const bool change=oldKey!=q.lightKey || fabsf(a.lastEnergy[i]-q.energy)>.02f*(q.energy+.0001f);
                        const bool flux=a.lastContributors[i]!=seg.contributors ||
                            fabsf(a.lastTotal[i]-seg.totalEnergy)>.02f*(seg.totalEnergy+.0001f);
                        const bool highlight=fabsf(a.lastSpec[i]-seg.spec)>.002f+.05f*seg.spec;
                        lightingToggle[group]+=toggle;lightingChange[group]+=flux;
                        specChange[group]+=highlight;
                        if(change)++lightChanged[group];
                        else if(q.lightKey){
                            ++comparable[group];
                            rawFlip[group]+=a.lastShadow[i]!=q.blocked;
                            filteredFlip[group]+=a.lastFiltered[i]!=blocked;
                        }
                        if(group && (change || flux || highlight || (!change && q.lightKey &&
                            (a.lastShadow[i]!=q.blocked || a.lastFiltered[i]!=blocked))) && receiverNotes++<2)
                            Com_Printf("P04E2_LIGHT epoch=%u frame=%llu cell=%u slot=%u key=%x/%x n=%u/%u flux=%.5f/%.5f spec=%.6f/%.6f raw=%u/%u alpha=%u/%u\n",
                                a.epoch,(unsigned long long)a.stamp.frame,i,id,oldKey,q.lightKey,
                                a.lastContributors[i],seg.contributors,a.lastTotal[i],seg.totalEnergy,a.lastSpec[i],seg.spec,
                                a.lastShadow[i],q.blocked,a.lastFiltered[i],blocked);
                    }
                    a.lastReceiver[i]=true;a.lastTotal[i]=seg.totalEnergy;a.lastContributors[i]=seg.contributors;
                    a.lastSpec[i]=seg.spec;a.lastKey[i]=q.lightKey;a.lastShadow[i]=q.blocked;
                    a.lastFiltered[i]=blocked;a.lastEnergy[i]=q.energy;
                }
                if(fixedView && previous==s.raster && previous){
                    ++stable[group];rawSwitch[group]+=id!=a.lastRaw[i];baseSwitch[group]+=baseId!=a.lastBase[i];
                }
                a.lastRaster[i]=s.raster;a.lastRaw[i]=id;a.lastBase[i]=baseId;
                if(((before && !match) || (!match && (q.result&0xf0000))) && notes++<2)
                    Com_Printf("P04E_PAIR epoch=%u frame=%llu cell=%u raster=%u raw=%u base=%u events=%x alpha=%.5f mip=%.3f delta=%.5f lost=%u\n",
                        a.epoch,(unsigned long long)a.stamp.frame,i,s.raster,id,baseId,q.result>>16,s.rgba[3],s.lod,code?q.distance-s.distance:0.f,unsigned(before && !match));
            }
            mismatchDecal+=nearSurface && s.raster!=id && (s.flags&8);
            gapAlpha+=!nearSurface && (s.flags&16);
            if(!nearSurface)++depth;
            else if(s.raster==id)++same;
            else ++diff;
        }
        if((!valid || (nearSurface && s.raster!=id)) && details++<3)
            Com_Printf("P04C_DIFF frame=%llu epoch=%u cell=%u instance=%u mesh=%u primitive=%u raster=%u hit=%u tag=%u delta=%.4f valid=%u\n",
              (unsigned long long)a.stamp.frame,a.epoch,i,row.instance,row.mesh,s.primitive,s.raster,id,s.word&63u,s.hit-s.distance,unsigned(valid));
    }
    for(unsigned i=0;i<a.targetCount;++i){
        const auto& t=a.targets[i];unsigned k=t.category;++aimed[k];
        P04Sample s;memcpy(&s,static_cast<const char*>(data)+(576+i)*sizeof(s),sizeof(s));
        if(s.serial!=a.serial || a.epoch!=g_p04Epoch || s.raster!=t.expected){++targetBad;continue;}
        if(s.state==2){++targetMiss;continue;}
        if(s.index>=a.rows.size() || s.state!=DW_P04C::material(s.word)+3 ||
           !DW_P04C::valid(s.word,a.rows[s.index].word,s.primitive,a.rows[s.index].primitives)){++targetBad;continue;}
        if(s.index!=t.expected){++other;continue;}
        ++landed[k];
        bool sampled=surface(s,false,true);readTex[k]+=sampled;
        if(!sampled && !k){
            if(s.flags&(64u|(1u<<24)))++actorUnsupported;
            else if((s.flags&1024u) && !(s.flags&16384u))++actorCold;
            if(notes++<3)Com_Printf("P04E_ACTOR epoch=%u slot=%u flags=%x instance=%u\n",a.epoch,DW_P04C::material(s.word),s.flags,s.index);
        }
    }
    D3D12_RANGE none{0,0};a.cpu.resource->Unmap(0,&none);
    memcpy(a.lastCamera,a.camera,sizeof(a.camera));a.lastEpoch=a.epoch;a.lastSerial=a.serial;
    log("p04f_rt_records",records);
    log("p04f2_boundary_used",primaryBoundary);
    log("p04f2_raw_disagree",rawDisagree);
    log("p04f2_depth_tie",depthTie);
    log("p04f1_witnessed",witnessed);
    log("p04f1_noWitness",noWitness);
    QD3D12_P01SampleAt("p04f1_alphaSum",alphaSum,a.stamp);
    log("p04f1_alphaFar",alphaFar);
    log("p04f1_edgeLoss",edgeLoss);
    log("p04f1_depthLoss",depthLoss);
    log("p04f1_otherLoss",otherLoss);
    log("p04f_rt_transferBad",transferBad);
    log("p04f_rt_paired",channelPairs);
    log("p04f_rt_classBad",classBad);
    log("p04f_rt_maskRead",maskRead);
    log("p04f_rt_maskMissing",maskMissing);
    log("p04f_rt_alphaEdge",alphaEdge);
    log("p04f_rt_waterRouteBad",waterRouteBad);
    log("p04e2_water_two_layers",waterTwo);log("p04e2_water_needs_destination",waterDest);
    log("p04e2_water_kept",waterKept);log("p04e2_water_lost",waterLost);log("p04e2_water_skipped",waterSkipped);
    log("p04e2_shadow_cut",shadowCut);log("p04e2_shadow_water",shadowWater);
    log("p04e2_furniture_receivers",lightingPairs[1]);log("p04e2_mesh_receivers",lightingPairs[2]);
    log("p04e2_furniture_flux_change",lightingChange[1]);log("p04e2_mesh_flux_change",lightingChange[2]);
    log("p04e2_furniture_on_off",lightingToggle[1]);log("p04e2_mesh_on_off",lightingToggle[2]);
    log("p04e2_water",water);log("p04e2_water_read",waterRead);log("p04e2_water_three_layers",waterFull);
    log("p04e2_water_unsupported",waterUnsupported);log("p04e2_water_behind",waterBehind);log("p04e2_water_gap",waterGap);
    log("p04e2_water_miss",waterMiss);log("p04e2_stretch",stretched);
    log("p04e2_completed",completed);log("p04e2_incomplete",incomplete);log("p04e2_no_source",noSource);
    log("p04e2_controls",controls);log("p04e2_control_open",controlOpen);log("p04e2_alpha_first",a.serial&1u);
    log("p04e2_furniture_spec_nonzero",specCount[1]);log("p04e2_mesh_spec_nonzero",specCount[2]);
    log("p04e2_furniture_spec_change",specChange[1]);log("p04e2_mesh_spec_change",specChange[2]);
    QD3D12_P01SampleAt("p04e2_furniture_spec_sum",specSum[1],a.stamp);
    QD3D12_P01SampleAt("p04e2_mesh_spec_sum",specSum[2],a.stamp);
    if(!completed || incomplete)Com_Printf("P04E2_COVERAGE epoch=%u frame=%llu complete=%u incomplete=%u noSource=%u\n",a.epoch,(unsigned long long)a.stamp.frame,completed,incomplete,noSource);
    log("p04e1_vertex",vertex);log("p04e1_vertex_missing",vertexMissing);log("p04e1_vertex_reject",vertexReject);
    log("p04e1_foliage",trees);log("p04e1_foliage_read",treeRead);log("p04e1_foliage_lost",treeLost);log("p04e1_foliage_gained",treeGained);
    log("p04e1_shadow_pairs",tested);log("p04e1_shadow_open",opened);log("p04e1_shadow_extra",unexpected);
    log("p04e1_shadow_unknown",shadowUnknown);log("p04e1_shadow_invalid",shadowInvalid);
    log("p04e1_furniture_lit",lit[1]);log("p04e1_furniture_open",openedByGroup[1]);log("p04e1_furniture_comparable",comparable[1]);
    log("p04e1_furniture_opaque_flip",rawFlip[1]);log("p04e1_furniture_alpha_flip",filteredFlip[1]);log("p04e1_furniture_light_change",lightChanged[1]);
    log("p04e1_mesh_lit",lit[2]);log("p04e1_mesh_open",openedByGroup[2]);log("p04e1_mesh_comparable",comparable[2]);
    log("p04e1_mesh_opaque_flip",rawFlip[2]);log("p04e1_mesh_alpha_flip",filteredFlip[2]);log("p04e1_mesh_light_change",lightChanged[2]);
    log("p04e_paired",paired);log("p04e_invalid",invalid);log("p04e_match",resolved);
    log("p04e_miss",newMiss);log("p04e_gap",gaps);log("p04e_different",different);
    log("p04e_gained",gained);log("p04e_lost",lost);log("p04e_cut_reject",cut);log("p04e_cut_pass",passed);
    log("p04e_overlay",overlay);log("p04e_blend",layers);log("p04e_alpha_unavailable",unknown);
    log("p04e_model_screen",visible);log("p04e_model_screen_tex",visibleTex);
    log("p04e_cold",cold);log("p04e_placeholder",placeholder);
    log("p04e_actor_cold",actorCold);log("p04e_actor_unsupported",actorUnsupported);
    log("p04e_furniture_seen",seen[1]);log("p04e_mesh_seen",seen[2]);
    log("p04e_furniture_pairs",stable[1]);log("p04e_furniture_raw_switch",rawSwitch[1]);log("p04e_furniture_base_switch",baseSwitch[1]);
    log("p04e_mesh_pairs",stable[2]);log("p04e_mesh_raw_switch",rawSwitch[2]);log("p04e_mesh_base_switch",baseSwitch[2]);
    log("p04e_surface_pairs",stable[0]);log("p04e_surface_raw_switch",rawSwitch[0]);log("p04e_surface_base_switch",baseSwitch[0]);
    log("p04d_surface_ok",good);log("p04d_surface_invalid",failed);log("p04d_textured",textured);log("p04d_no_image",noImage);
    log("p04d_mipped",mips);log("p04d_lod_ge1",coarse);log("p04d_mirrored",mirrored);
    QD3D12_P01SampleAt("p04d_lod_sum",lodSum,a.stamp);
    log("p04d_normal_fallback",normalFallback);log("p04d_tangent_fallback",tangentFallback);
    log("p04d_normal_compared",normalCompared);log("p04d_normal_diff",normalDiff);
    log("p04d_decal",decals);log("p04d_cutout",alphaTest);log("p04d_alpha_lt_half",alphaLow);
    log("p04d_blend",blended);log("p04d_unsupported",unsupported);log("p04d_animated",animated);log("p04d_deformed",deformed);
    log("p04d_mismatch_decal",mismatchDecal);log("p04d_gap_cutout",gapAlpha);
    log("p04d_target_miss",targetMiss);log("p04d_target_other",other);log("p04d_target_invalid",targetBad);
    log("p04d_actor_aim",aimed[0]);log("p04d_actor_hit",landed[0]);log("p04d_actor_tex",readTex[0]);
    log("p04d_weapon_aim",aimed[1]);log("p04d_weapon_hit",landed[1]);log("p04d_weapon_tex",readTex[1]);
    log("p04d_dynamic_aim",aimed[2]);log("p04d_dynamic_hit",landed[2]);log("p04d_dynamic_tex",readTex[2]);
    log("p04c_epoch",a.epoch);log("p04c_samples",576);log("p04c_background_or_untagged",empty);
    log("p04c_viewmodel",guns);log("p04c_miss",miss);log("p04c_invalid",bad);
    log("p04c_depth_gap",depth);log("p04c_match",same);log("p04c_mismatch",diff);
    log("p04c_world_hits",kinds[0]);log("p04c_brush_hits",kinds[1]);log("p04c_dynamic_hits",kinds[2]);
    log("p04c_actor_hits",kinds[3]);log("p04c_personal_hits",kinds[4]);
}
static void P04Snapshot(P04Capture& a){
    auto& scene=g_glRaytracingScene;
    a.stamp=QD3D12_CurrentProfileStamp();a.epoch=g_p04Epoch;
    if(!++a.serial)++a.serial;
    memcpy(a.camera,p04View.axes,48);
    memcpy(a.camera+12,g_glRaytracingLighting.constants.cameraPos,16);
    a.rows.clear();a.rows.reserve(scene.activeInstanceIndices.size());
    unsigned unbound=0,drift=0,counts[5]={};
    for(int k:scene.activeInstanceIndices){
        const auto& inst=scene.instances[k];
        const auto* m=glRaytracingFindMeshConst(inst.descCpu.meshHandle);
        const unsigned tag=inst.descCpu.instanceID;
        const unsigned id=inst.p04Override?inst.p04Override:(m?m->p04Bsp:0);
        const unsigned word=DW_P04C::pack(tag,id,a.epoch);
        const unsigned kind=tag==8?4:tag==32?3:(tag==4||tag==16||tag==2)?1:inst.p04Override?2:0;
        ++counts[kind];
        const unsigned n=m?unsigned(m->indicesCpu.size()/3):0;
        unbound+=!id || id>2048 || !n;
        drift+=!inst.alive || inst.p03Inactive || a.rows.size()>=scene.cpuInstanceDescs.size() ||
            scene.cpuInstanceDescs[a.rows.size()].InstanceID!=word;
        a.rows.push_back({word,n,inst.descCpu.meshHandle,inst.handle,kind,0});
    }
    QD3D12_P01Sample("p04c_active",double(a.rows.size()));
    QD3D12_P01Sample("p04c_unbound",unbound);QD3D12_P01Sample("p04c_cache_drift",drift);
    QD3D12_P01Sample("p04c_brush_instances",counts[1]);QD3D12_P01Sample("p04c_dynamic_instances",counts[2]);
    QD3D12_P01Sample("p04c_actor_instances",counts[3]);QD3D12_P01Sample("p04c_personal_instances",counts[4]);
}
static bool ULA03EConsumer(){
    const auto& state=g_glRaytracingLighting;
    const auto& e=state.constants.effects;
    const auto& world=DW_Spatial::snapshot();
    if(!DW_Spatial::recover() || DW_Spatial::mode()!=1 ||
       !e.dynamicLightsEnabled || !e.maxLights || state.constants.debugMode || e.debugEffect)return false;
    if(DW_Direct::batch().needsRuntimeScene(world.count,e.shadowsEnabled && e.dynamicLightShadows))return true;
    if(!world.count)return false;
    const unsigned n=unsigned(state.cpuLights.size());
    if(n>256 || n>e.maxLights || world.count>n)return true;
    DW_Spatial::Sphere scene[256];
    for(unsigned j=0;j<n;++j){
        const auto& v=state.cpuLights[j];
        scene[j]={{v.position.x,v.position.y,v.position.z},v.radius};
    }
    static DW_Temporal::Membership preflight{};
    DW_Spatial::Word membership[64]{};
    const auto& history=DW_Temporal::history();
    const bool check=QD3D12_P01Enabled() && history.serial%history.budget.stride()==0;
    const unsigned absent=preflight.resolve(world,scene,n,history.era,history.budget.level,check,membership);
    if(QD3D12_P01Enabled()){
        QD3D12_P01Sample("ula04a_pre_hit",preflight.hit);
        QD3D12_P01Sample("ula04a_pre_checked",check);
        QD3D12_P01Sample("ula04a_pre_error",preflight.errors);
        QD3D12_P01Sample("ula04a_pre_fast",preflight.fast);
        QD3D12_P01Sample("ula04a_pre_scans",preflight.scans);
    }
    const bool solar=QD3D12_P01Enabled() &&
        DW_Direct::batch().needsSolarScene(world.count,QD3D12_IsFinalCaptureRequested(),e.sunEnabled!=0);
    if(solar)QD3D12_P01Sample("ula05_sun_as_required",1);
    return absent!=0 || solar || (QD3D12_P01Enabled() &&
        DW_Direct::batch().needsHardScene(world.count,QD3D12_IsFinalCaptureRequested()));
}
// The original TLAS remains valid and bound. Dirty CPU geometry is retained;
// the first ray-consuming frame must rebuild before dispatch, regardless of cadence.
int glRaytracingBuildSceneForLighting(bool qualified,bool capture)
{
    g_glRaytracingLighting.worldReady=false;
    const bool worldRays=ULA03EConsumer();
    if(DW_Spatial::recover())QD3D12_P01Sample("ula03e_as_required",worldRays?1.0:0.0);
    if(glRaytracingShouldAbortWork() || !g_glRaytracingScene.initialized)return 0;
    const auto& e=g_glRaytracingLighting.constants.effects;
    const bool consumer=worldRays || e.shadowsEnabled || e.dynamicLightShadows || e.contactShadows ||
        e.aoEnabled || e.skyEnabled || e.reflectionsEnabled || e.giEnabled || e.sunEnabled ||
        e.debugEffect || g_glRaytracingLighting.constants.debugMode;
    const bool valid=g_glRaytracingScene.tlasBuilt && g_glRaytracingScene.activeInstanceCount>0 &&
        glRaytracingGetTopLevelAS()!=nullptr;
    const bool defer=DW_BLAS::deferUnusedAS(g_p02FramePacingMode,qualified,valid,consumer,capture,
        g_glRaytracingScene.replacedBlas.size());
    QD3D12_P01Sample("p02b9b_mode",double(g_p02FramePacingMode));
    QD3D12_P01Sample("p02b9b_as_deferred",defer?1.0:0.0);
    QD3D12_P01Sample("p02b9b_retained_blas",double(g_glRaytracingScene.replacedBlas.size()));
    if(defer){g_p02DeferredAS=true;return 1;}
    if(worldRays || g_p02DeferredAS || (g_p03bEnabled && consumer) || g_glRaytracingLighting.constants.debugMode==6){
        QD3D12_P01Sample("p03b_force_current_as",g_p03bEnabled && consumer?1.0:0.0);
        QD3D12_P01Sample("p02b9b_as_resume",g_p02DeferredAS?1.0:0.0);
        {QD3D12CpuTimer timer("cpu_blas_path_ms");if(!glRaytracingBuildAllMeshes())return 0;}
        {QD3D12CpuTimer timer("cpu_tlas_path_ms");if(!glRaytracingBuildSceneInternal())return 0;}
        g_p02DeferredAS=false;
        if(worldRays){
            g_glRaytracingLighting.worldReady=g_glRaytracingScene.tlasBuilt &&
                g_glRaytracingScene.activeInstanceCount>0 && glRaytracingGetTopLevelAS()!=nullptr;
            QD3D12_P01Sample("ula03e_as_ready",g_glRaytracingLighting.worldReady?1.0:0.0);
        }
        return 1;
    }
    return glRaytracingBuildScene();
}
static const UINT GL_RAYTRACING_LAB_DESCRIPTORS_PER_PASS = 12;
static const UINT GL_RAYTRACING_LAB_PASS_COUNT = 2;
static const char* const g_glRaytracingLightingHlslParts[] =
{
R"DXRHLSL(struct Light
{
    float3 position;
    float  radius;
    float3 color;
    float  intensity;
    float3 normal;
    uint   type;
    float3 axisU;
    float  halfWidth;
    float3 axisV;
    float  halfHeight;
    uint   samples;
    uint   twoSided;
    float  persistant;
    float  skipLegacyShadow;
};

struct ShadowPayload
{
    uint hit;
};

cbuffer LightingCB : register(b0)
{
    float4x4 gInvViewProj;
    float4x4 gInvViewMatrix;
    float4   gCameraPos;
    float4   gAmbientColor;
    float4   gScreenSize;
    float    gNormalReconstructZ;
    uint     gLightCount;
    uint     gEnableSpecular;
    uint     gEnableHalfLambert;
    float    gShadowBias;
    float    gExposure;
    float    gLegacyBlend;
    uint     gDebugMode;

    uint     gShadowsEnabled;
    float    gShadowStrength;
    uint     gShadowSamples;
    float    gShadowSoftness;

    float    gShadowMaxDistance;
    uint     gShadowCullMode;
    uint     gContactShadows;
    float    gContactShadowLength;

    uint     gSunEnabled;
    float    gSunIntensity;
    float    gSunAngularRadius;
    uint     gSunSamples;

    float4   gSunDirection;
    float4   gSunColor;

    uint     gDynamicLightsEnabled;
    uint     gDynamicLightShadows;
    uint     gMaxLights;
    float    gDynamicLightIntensityScale;

    float    gDynamicLightRadiusScale;
    uint     gAOEnabled;
    uint     gAOSamples;
    float    gAORadius;

    float    gAOStrength;
    uint     gReflectionsEnabled;
    uint     gReflectionSamples;
    float    gReflectionStrength;

    float    gReflectionMaxDistance;
    float    gReflectionRoughness;
    uint     gGIEnabled;
    uint     gGISamples;

    float    gGIStrength;
    float    gGIMaxDistance;
    uint     gDenoiserEnabled;
    uint     gDenoiserRadius;

    float    gDenoiserStrength;
    float    gDenoiserDepthSigma;
    float    gDenoiserNormalSigma;
    uint     gTemporalEnabled;

    float    gTemporalWeight;
    float    gTemporalClamp;
    float    gTemporalResetThreshold;
    uint     gSkyEnabled;

    float    gSkyStrength;
    uint     gSkySamples;
    float    gSkyMaxDistance;
    uint     gSpecularEnabled;

    float    gSpecularStrength;
    float    gSpecularPower;
    float    gShadowMinVisibility;
    uint     gTonemapMode;

    float    gHDRWhitePoint;
    float    gBloomStrength;
    float    gBloomThreshold;
    float    gSaturation;

    float    gContrast;
    float    gOutputGamma;
    uint     gFrameIndex;
    uint     gDebugEffect;

    uint     gHistoryValid;
    uint     gPassMode;
    uint     gCameraFillIndex;
    float    gSceneLightGain;
    float4   gCameraSpecular;
    uint     gIndependentAlbedo;
    uint3    gIndependentAlbedoPad;
};

StructuredBuffer<Light> gLights : register(t0);
void ULA03Mask(uint row,out uint4 lo,out uint4 hi){
    Light m=gLights[257u+row];
    lo=asuint(float4(m.position,m.radius));
    hi=asuint(float4(m.color,m.intensity));
}
Texture2D<float4>       gAlbedoTex       : register(t1);
Texture2D<float>        gDepthTex        : register(t2);
Texture2D<float4>       gNormalTex       : register(t3);
Texture2D<float4>       gPositionTex     : register(t4);
RaytracingAccelerationStructure gSceneBVH : register(t5);
Texture2D<float4>       gRawLightingTex  : register(t6);
Texture2D<float4>       gHistoryTex      : register(t7);
Texture2D<float4>       gIndependentAlbedoTex : register(t8);
Texture2D<float4>       gBakedRadianceTex : register(t9);
Texture2D<float4>       gAtmosphereTex : register(t10);
RWTexture2D<float4>     gOutputTex       : register(u0);

static const uint GL_RAYTRACING_LIGHT_TYPE_POINT = 0;
static const uint GL_RAYTRACING_LIGHT_TYPE_RECT  = 1;
static const uint GL_RAYTRACING_LIGHT_TYPE_AMBIENT_FILL = 2;
static const uint GEOMETRY_FLAG_SKELETAL = 1;
static const uint GEOMETRY_FLAG_UNLIT    = 2;
static const uint GEOMETRY_FLAG_METAL    = 3;

)DXRHLSL",
R"DXRHLSL(
// ABI v1. One geometry per BLAS, material constant over its primitive range.
RWByteAddressBuffer p04Result : register(u1);
cbuffer P04Params : register(b1) { uint p04Probe; uint p04Pass; };
uint P04Offset(uint2 pixel){
    uint2 cell=(pixel*uint2(32,18))/uint2(gScreenSize.xy);
    return (cell.y*32+cell.x)*96;
}
)DXRHLSL",
R"DXRHLSL(ByteAddressBuffer p04Data : register(t11);
Texture2D<float4> p04Images[2048] : register(t12);
SamplerState p04Wrap : register(s0);
SamplerState p04ClampX : register(s1);
SamplerState p04ClampY : register(s2);
SamplerState p04Clamp : register(s3);
SamplerState p04AF : register(s4);
// P04E_INTERPOLATE_BEGIN
float P04Interpolate(float a,float b,float c,float x,float y,bool invert){
    float value=(1.0f-x-y)*a+x*b+y*c;
    return invert?1.0f-value:value;
}
// P04E_INTERPOLATE_END
float P04VertexAlpha(uint startByte,uint index){
    uint word=p04Data.Load(startByte+(index&~3u));
    return float((word>>((index&3u)*8u))&255u)/255.0;
}


float2 P04UV(uint address,float3 s,float3 t){
    float3 uv=float3(asfloat(p04Data.Load2(address+24)),1);
    return float2(dot(uv,s),dot(uv,t));
}
// Project a one-pixel camera differential onto the triangle plane.
float2 P04Grad(float3 shift,float3 ray,float3 geo,float3 gu,float3 gv){
    // Intersect the adjacent pixel ray with the actual plane (perspective-correct finite difference).
    float3 adjacent=ray+shift;
    float d=dot(geo,adjacent);
    float3 delta=shift-adjacent*(dot(geo,shift)/((d<0?-1.0:1.0)*max(abs(d),1.e-6)));
    return float2(dot(gu,delta),dot(gv,delta));
}
struct SurfaceData { float2 uv; float lod; uint flags; float4 normalError; float4 tangentAgreement; float4 color; uint waterStatus; uint channels; };
SurfaceData P04Surface(float2 bary,bool targeted){
    SurfaceData result=(SurfaceData)0;
    uint ii=InstanceIndex(),prim=PrimitiveIndex();
    uint4 scene=p04Data.Load4(48);

    if(ii>=scene.x || scene.y!=p04Probe)return result;
    uint entry=2112u+64u*ii;
    uint4 meta=p04Data.Load4(entry);
    uint4 img=p04Data.Load4(entry+16);
    if(prim>=meta.w || img.z!=InstanceID() || img.x>2048u)return result;
    uint3 idx=p04Data.Load3(meta.y+prim*12u);
    if(any(idx>=meta.z))return result;
    uint3 addr=meta.x+32u*idx;
    float3 w=float3(1-bary.x-bary.y,bary);
    float3 a=asfloat(p04Data.Load3(addr.x)),b=asfloat(p04Data.Load3(addr.y)),c=asfloat(p04Data.Load3(addr.z));
    float3 pos=mul(ObjectToWorld3x4(),float4(a*w.x+b*w.y+c*w.z,1));
    float err=length(pos-(WorldRayOrigin()+RayTCurrent()*WorldRayDirection()));
    float3 e=mul((float3x3)ObjectToWorld3x4(),b-a),f=mul((float3x3)ObjectToWorld3x4(),c-a);
    float3 g=cross(e,f);
    float area=dot(g,g);
    if(!(area>1.e-18))return result;
    float3 geo=g*rsqrt(area);
    float3 n=asfloat(p04Data.Load3(addr.x+12))*w.x+asfloat(p04Data.Load3(addr.y+12))*w.y+asfloat(p04Data.Load3(addr.z+12))*w.z;
    n=mul(n,(float3x3)WorldToObject3x4());
    uint flags=img.y|1024u;
    if(!(dot(n,n)>1.e-10) || !all(isfinite(n))){n=geo;flags|=2048u;}
    else n=normalize(n);
    float3 s=asfloat(p04Data.Load3(entry+32)),t=asfloat(p04Data.Load3(entry+48));
    float2 uv0=P04UV(addr.x,s,t),uv1=P04UV(addr.y,s,t),uv2=P04UV(addr.z,s,t);
    float2 uv=uv0*w.x+uv1*w.y+uv2*w.z;
    float2 d1=uv1-uv0,d2=uv2-uv0;
    float det=d1.x*d2.y-d1.y*d2.x;
    float3 tangent=(e*d2.y-f*d1.y)*(det<0?-1.0:1.0);
    // Scale before projection. Avoid cancellation on skinny, nearly parallel model triangles.
    float scale2=dot(tangent,tangent);
    if(scale2>1.e-18 && isfinite(scale2))tangent*=rsqrt(scale2);
    else tangent=0;
    tangent=cross(n,cross(tangent,n));
    if(abs(det)<1.e-12 || !(dot(tangent,tangent)>1.e-10)){
        tangent=cross(n,abs(n.z)<.9?float3(0,0,1):float3(0,1,0));flags|=4096u;
    }
    tangent=normalize(tangent);
    if(dot(cross(n,tangent),(f*d1.x-e*d2.x)*(det<0?-1.0:1.0))<0)flags|=8192u;
    float agreement=0;
    if(!targeted){
        float3 refN=gNormalTex.Load(int3(DispatchRaysIndex().xy,0)).xyz;
        if(dot(refN,refN)>1.e-10)agreement=dot(n,normalize(refN));
    }
    float lod=0;
    float4 color=0;uint waterStatus=0;
    if(img.x!=0 && all(isfinite(uv))){
        uint tex=img.x-1u;
        uint width,height,levels;
        p04Images[NonUniformResourceIndex(tex)].GetDimensions(0,width,height,levels);
        float3 ge=cross(f,g)/area,gf=cross(g,e)/area;
        float3 gu=ge*d1.x+gf*d2.x,gv=ge*d1.y+gf*d2.y;
        float3 forward=asfloat(p04Data.Load3(0));
        float4 side=asfloat(p04Data.Load4(16)),up=asfloat(p04Data.Load4(32));
)DXRHLSL",
R"DXRHLSL(        float3 ray=targeted?pos-gCameraPos.xyz:WorldRayDirection()*RayTCurrent();
        float depth=abs(dot(ray,forward));
        float2 dims=float2(width,height);
        uint2 pix=DispatchRaysIndex().xy;
        if(p04Pass!=0u)pix=((2u*pix+1u)*uint2(gScreenSize.xy))/uint2(64,36);
        float2 dx=P04Grad(side.xyz*(side.w*depth)*((pix.x&1u)?1.0:-1.0),ray,geo,gu,gv)*dims;
        float2 dy=P04Grad(up.xyz*(up.w*depth)*((pix.y&1u)?1.0:-1.0),ray,geo,gu,gv)*dims;
        if(!targeted && (flags&16u) && any((pix&1u)!=0u)){
            float3 sx=-side.xyz*(side.w*depth),sy=-up.xyz*(up.w*depth);
            float3 corner=-sx*float(pix.x&1u)-sy*float(pix.y&1u);
            float2 originUV=P04Grad(corner,ray,geo,gu,gv);
            float2 qx=(P04Grad(corner+sx,ray,geo,gu,gv)-originUV)*dims;
            float2 qy=(P04Grad(corner+sy,ray,geo,gu,gv)-originUV)*dims;
            if(all(isfinite(qx)) && all(isfinite(qy))){dx=qx;dy=qy;}
        }
        lod=clamp(.5*log2(max(1.0,max(dot(dx,dx),dot(dy,dy)))),0.0,max(float(levels)-1.0,0.0));
        if(width>0u && height>0u && levels>0u && isfinite(lod)){
            uint mode=flags&3u;
            // Match the raster base sampler for cutout alpha. The companion is premultiplied.
            if((flags&16u)!=0u){
                if(flags&4u)color=p04Images[NonUniformResourceIndex(tex)].SampleGrad(p04AF,uv,dx/dims,dy/dims);
                else if(mode==1u)color=p04Images[NonUniformResourceIndex(tex)].SampleGrad(p04ClampX,uv,dx/dims,dy/dims);
                else if(mode==2u)color=p04Images[NonUniformResourceIndex(tex)].SampleGrad(p04ClampY,uv,dx/dims,dy/dims);
                else if(mode==3u)color=p04Images[NonUniformResourceIndex(tex)].SampleGrad(p04Clamp,uv,dx/dims,dy/dims);
                else color=p04Images[NonUniformResourceIndex(tex)].SampleGrad(p04Wrap,uv,dx/dims,dy/dims);
                if((flags&0x2000000u) && img.w!=0u){
                    float av=P04Interpolate(P04VertexAlpha(img.w,idx.x),P04VertexAlpha(img.w,idx.y),
                        P04VertexAlpha(img.w,idx.z),bary.x,bary.y,(flags&0x4000000u)!=0u);
                    color.a*=saturate(av);
                }else if(flags&0x8000000u)color.a*=asfloat(p04Data.Load(entry+44));
            }
            else if(mode==0u)color=p04Images[NonUniformResourceIndex(tex)].SampleLevel(p04Wrap,uv,lod);
            else if(mode==1u)color=p04Images[NonUniformResourceIndex(tex)].SampleLevel(p04ClampX,uv,lod);
            else if(mode==2u)color=p04Images[NonUniformResourceIndex(tex)].SampleLevel(p04ClampY,uv,lod);
            else color=p04Images[NonUniformResourceIndex(tex)].SampleLevel(p04Clamp,uv,lod);
            if((flags&0x40000000u) && !(flags&0x2000000u) && img.w){
                // Transform each layer from the original mesh UVs, never from the previous layer.
                [unroll] for(uint j=0;j<2;j++){
                    uint ptr=img.w+32u*j;
                    uint4 su=p04Data.Load4(ptr),sv=p04Data.Load4(ptr+16);
                    if(sv.w&8u)waterStatus|=4u;
                    if(su.w==0u || su.w>2048u)break;
                    float3 u=asfloat(su.xyz),v=asfloat(sv.xyz);
                    float2 a0=P04UV(addr.x,u,v),a1=P04UV(addr.y,u,v),a2=P04UV(addr.z,u,v);
                    float2 layerUV=a0*w.x+a1*w.y+a2*w.z;
                    float3 du=ge*(a1.x-a0.x)+gf*(a2.x-a0.x),dv=ge*(a1.y-a0.y)+gf*(a2.y-a0.y);
                    float2 lx=P04Grad(side.xyz*(side.w*depth)*((pix.x&1u)?1.0:-1.0),ray,geo,du,dv);
                    float2 ly=P04Grad(up.xyz*(up.w*depth)*((pix.y&1u)?1.0:-1.0),ray,geo,du,dv);
                    if(!all(isfinite(layerUV)) || !all(isfinite(lx)) || !all(isfinite(ly))){waterStatus|=4u;break;}
                    uint src=su.w-1u;
                    float3 layerRGB;
                    if(sv.w==1u)layerRGB=p04Images[NonUniformResourceIndex(src)].SampleGrad(p04ClampX,layerUV,lx,ly).rgb;
                    else if(sv.w==2u)layerRGB=p04Images[NonUniformResourceIndex(src)].SampleGrad(p04ClampY,layerUV,lx,ly).rgb;
                    else if(sv.w==3u)layerRGB=p04Images[NonUniformResourceIndex(src)].SampleGrad(p04Clamp,layerUV,lx,ly).rgb;
                    else layerRGB=p04Images[NonUniformResourceIndex(src)].SampleGrad(p04Wrap,layerUV,lx,ly).rgb;
                    // Unlit material stack only. A blended first pass needs the raster destination.

                    color.rgb=saturate(color.rgb*(1.0+layerRGB));
                    waterStatus|=1u<<j;
                }
            }
            flags|=16384u;
            if(levels>1u)flags|=32768u;
        }
    }
    result.uv=uv;result.lod=lod;result.flags=flags;
    result.normalError=float4(n,err);result.tangentAgreement=float4(tangent,agreement);
    result.waterStatus=waterStatus;result.channels=p04Data.Load(entry+60u);
    result.color=color;
    return result;
}
// The second probe keeps traversal events in bits 16..23. OR is insensitive
// to candidate order and duplicate any-hit calls. Bits 0..11 hold the final ID + 1.
// P04E_POLICY_BEGIN
bool P04ProbeAllowed(uint enabled,uint count){
    return enabled!=0u && count!=0u;
}
// For camera rays keep a depth-writing liquid at the receiver. A nearer
// transparent layer can be passed without moving the original camera ray.
bool P04ThroughWater(bool shadow,bool writesDepth,float hit,float depth){
    return shadow || !writesDepth || hit+0.125f+0.0001f*depth<depth;
}
uint P04Policy(uint f,float a,bool known){
    if((f&8u)!=0u)return 0x20000u;
    if((f&0x40000000u)!=0u && !(f&16u))return 0x240000u;
    uint events=0u;
    if((f&16u)!=0u){
        uint op=(f>>16)&7u;
        if(!known || (f&0x800000u)!=0u || (op!=1u && op!=2u && op!=4u))return 0x80000u;
        bool keepAlpha=op==1u ? a-0.00001f>=0 : op==2u ? 0.5f-a-0.00001f>=0 : a-0.5f+0.00001f>=0;
        if(!keepAlpha)return 0x10000u;
        events=0x100000u;
    }
    if((f&32u)!=0u && (f&0x80000u)==0u)events|=0x40000u;
    return events;
}
bool P04PrimaryBoundary(uint f,float ray,float raster,float dz,bool same,bool shadow){
    const float step8=1.0f/255.0f;
    return !shadow && same && (f&0x870018u)==0x40010u && dz>=-.001f && dz<=.001f &&
        ray>=.5f-step8 && ray<.5f-.00001f && raster>=.5f && raster<=.5f+step8;
}
// P04E_POLICY_END
)DXRHLSL",
R"DXRHLSL([shader("anyhit")]
void P04Any(inout ShadowPayload payload, in BuiltInTriangleIntersectionAttributes attr){
    // ULA06_BEGIN
    if((payload.hit>>26)==24u){
        if(InstanceIndex()!=(payload.hit&0x3ffffffu))IgnoreHit();
        else {payload.hit=0x20000000u;AcceptHitAndEndSearch();}
        return;
    }
    // ULA06_END
    if((payload.hit&0xe0000000u)!=0xc0000000u || !p04Probe)return;
    uint ii=InstanceIndex();
    uint4 scene=p04Data.Load4(48);
    if(ii>=scene.x || scene.y!=p04Probe){payload.hit|=0x800000u;return;}
    uint4 img=p04Data.Load4(2112u+64u*ii+16u);
    if(img.z!=InstanceID()){payload.hit|=0x800000u;return;}
    uint f=img.y;
    float alpha=1;bool known=false;
    if((f&24u)==16u && img.x!=0u && (f&0x800000u)==0u){
        SurfaceData v=P04Surface(attr.barycentrics,(payload.hit&0x10000000u)!=0u);
        alpha=v.color.a;known=(v.flags&16384u)!=0u && isfinite(alpha);
    }
    uint events=P04Policy(f,alpha,known);
    if(events==0x10000u && alpha>=.5-1.0/255.0 && (payload.hit&0x10000000u)==0u){
        int3 pixel=int3(DispatchRaysIndex().xy,0);
        float4 receiver=gPositionTex.Load(pixel);
        uint raw=asuint(receiver.w)-0x90000000u;
        bool same=raw<0x40000000u && 1u+(raw>>19u)==((img.z>>6u)&4095u);
        float dz=RayTCurrent()-length(receiver.xyz-gCameraPos.xyz);
        float rasterAlpha=-1.0-gNormalTex.Load(pixel).w;
        if(P04PrimaryBoundary(f,alpha,rasterAlpha,dz,same,false))events=0x500000u;
    }
    if((events&0x200000u)!=0u && (payload.hit&0x10000000u)==0u){
        float3 receiver=gPositionTex.Load(int3(DispatchRaysIndex().xy,0)).xyz;
        if(!P04ThroughWater(false,(f&0x80000u)!=0u,RayTCurrent(),length(receiver-gCameraPos.xyz)))events=0u;
    }
    payload.hit|=events;
    if((events&0x70000u)!=0u)IgnoreHit();
}
[shader("miss")]
void ShadowMiss(inout ShadowPayload payload)
{
    payload.hit=(payload.hit&0xe0000000u)==0xc0000000u ? (payload.hit&0xff0000u) : 0u;
}

[shader("closesthit")]
void ShadowClosestHit(inout ShadowPayload payload, in BuiltInTriangleIntersectionAttributes attr)
{
    // ULA06_BEGIN
    if(payload.hit==0x20000000u){
        payload.hit=((InstanceIndex()+1u)<<6)|(InstanceID()&63u);
        return;
    }
    if(payload.hit==0x40000000u){
        payload.hit=2u|((InstanceID()&63u)<<3);
        return;
    }
    // ULA06_END
    if((payload.hit&0xf0000000u)==0xd0000000u){
        payload.hit=(payload.hit&0xff0000u)|1u;
        return;
    }
    if((payload.hit&0xf0000000u)==0xc0000000u){
        uint dst=61440u+(P04Offset(DispatchRaysIndex().xy)/96u)*40u;
        p04Result.Store4(dst+4,uint4(InstanceIndex(),PrimitiveIndex(),InstanceID(),asuint(RayTCurrent())));
        payload.hit=(payload.hit&0xff0000u)|(1u+((InstanceID()>>6u)&4095u));
        return;
    }
    if((payload.hit&0x80000000u)!=0u){
        bool targeted=payload.hit!=0xffffffffu;
        uint off=targeted?(576u+(payload.hit&63u))*96u:P04Offset(DispatchRaysIndex().xy);
        SurfaceData v=P04Surface(attr.barycentrics,targeted);
        if(!targeted){
            uint addr=84480u+64u*(off/96u);
            uint tag=asuint(gPositionTex.Load(int3(DispatchRaysIndex().xy,0)).w)-0x90000000u;
            float aw=gNormalTex.Load(int3(DispatchRaysIndex().xy,0)).w;
            uint witness=aw>=-2.0 && aw<=-1.0 ? 1u+(uint)round(saturate(-aw-1.0)*1024.0) : 0u;
            p04Result.Store(addr+48u,v.waterStatus|(((tag>>15u)&15u)<<8u)|(witness<<16u));
            p04Result.Store(addr+60u,v.channels);
        }
        p04Result.Store4(off+32,uint4(asuint(v.uv),asuint(v.lod),v.flags));
        p04Result.Store4(off+48,asuint(v.normalError));
        p04Result.Store4(off+64,asuint(v.tangentAgreement));
        p04Result.Store4(off+80,asuint(v.color));
        uint word=InstanceID();
        p04Result.Store4(off+16,uint4(InstanceIndex(),PrimitiveIndex(),word,asuint(RayTCurrent())));
        payload.hit=1u+((word>>6u)&4095u);
        return;
    }
    payload.hit = 1;
    if (gDebugEffect == 6)
    {
        // Match the Lab InstanceID tags in opengl.h. Untagged geometry is blue.
        uint instanceTag = InstanceID() & 63u;
        if (instanceTag == 2u || instanceTag == 4u || instanceTag == 16u || instanceTag == 32u)
            payload.hit = instanceTag;
    }
}

uint GetShadowRayFlags()
{
    uint flags = RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE;
    if (gShadowCullMode == 1)
        flags |= RAY_FLAG_CULL_FRONT_FACING_TRIANGLES;
    else if (gShadowCullMode == 2)
        flags |= RAY_FLAG_CULL_BACK_FACING_TRIANGLES;
    return flags;
}

uint TraceShadowHit(float3 origin, float3 dir, float maxT, bool closestHit, uint mask)
{
    if (maxT <= 0.001)
        return 0u;

    RayDesc ray;
    ray.Origin = origin;
    ray.Direction = normalize(dir);
    ray.TMin = 0.001;
    ray.TMax = maxT;

    ShadowPayload payload;
    payload.hit = 0;

    uint flags = GetShadowRayFlags();
    if (closestHit)
        flags &= ~RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH;
    TraceRay(gSceneBVH, flags, mask, 0, 1, 0, ray, payload);
    return payload.hit;
}

float TraceVisibility(float3 origin, float3 dir, float maxT)
{
    return (TraceShadowHit(origin, dir, maxT, false, 0xFFu) != 0u) ? 0.0 : 1.0;
}

float Hash12(float2 p)
{
    float3 p3 = frac(float3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

float SamplingSeed(uint2 pixel, float3 worldPos)
{
    float temporalJitter = (gTemporalEnabled != 0) ? ((float)gFrameIndex * 0.61803398875) : 0.0;
    return Hash12((float2)pixel + worldPos.xy * 0.071 + worldPos.zz * 0.013 + temporalJitter);
}

float2 Hammersley2D(uint i, uint N, float rand)
{
    float e1 = frac((float)i / max((float)N, 1.0) + rand);
    uint bits = i;
    bits = (bits << 16) | (bits >> 16);
    bits = ((bits & 0x55555555u) << 1) | ((bits & 0xAAAAAAAAu) >> 1);
    bits = ((bits & 0x33333333u) << 2) | ((bits & 0xCCCCCCCCu) >> 2);
    bits = ((bits & 0x0F0F0F0Fu) << 4) | ((bits & 0xF0F0F0F0u) >> 4);
    bits = ((bits & 0x00FF00FFu) << 8) | ((bits & 0xFF00FF00u) >> 8);
    float e2 = (float)bits * 2.3283064365386963e-10;
    return float2(e1, e2);
}

float2 ConcentricSampleDisk(float2 u)
{
    float2 o = 2.0 * u - 1.0;
    if (abs(o.x) < 1e-6 && abs(o.y) < 1e-6)
        return 0.0;
    float r;
    float theta;
    if (abs(o.x) > abs(o.y))
    {
        r = o.x;
        theta = 0.78539816339 * (o.y / o.x);
    }
    else
    {
        r = o.y;
        theta = 1.57079632679 - 0.78539816339 * (o.x / o.y);
    }
    return r * float2(cos(theta), sin(theta));
}

void BuildOrthonormalBasis(float3 n, out float3 t, out float3 b)
{
    float3 up = (abs(n.z) < 0.999) ? float3(0.0, 0.0, 1.0) : float3(0.0, 1.0, 0.0);
    t = normalize(cross(up, n));
    b = cross(n, t);
}

float3 CosineSampleHemisphere(float2 u)
{
    float2 d = ConcentricSampleDisk(u);
    return float3(d.x, d.y, sqrt(saturate(1.0 - dot(d, d))));
}

float FinalShadowVisibility(float visibility)
{
    visibility = max(visibility, saturate(gShadowMinVisibility));
    return lerp(1.0, visibility, saturate(gShadowStrength));
}

float PointLightShadow(float3 worldPos, float3 N, Light light, float3 toLight, float dist, uint2 pixel, uint mask, inout uint blockers,out float rawVisibility)
{
    rawVisibility=-1.0;
    if (gShadowsEnabled == 0 || gDynamicLightShadows == 0)
        return 1.0;
    if (dist > max(gShadowMaxDistance, 1.0))
        return 1.0;

    uint sampleCount = clamp(gShadowSamples, 1u, 16u);
    float3 centerDir = toLight / max(dist, 1e-5);
    float3 tangent, bitangent;
    BuildOrthonormalBasis(centerDir, tangent, bitangent);
    float areaRadius = max(light.radius * 0.03 * max(gShadowSoftness, 0.0), 0.12);
)DXRHLSL",
R"DXRHLSL(    float seed = SamplingSeed(pixel, worldPos);
    float visibility = 0.0;

    [loop]
    for (uint s = 0; s < sampleCount; ++s)
    {
        float2 disk = (sampleCount == 1) ? float2(0.0, 0.0) : ConcentricSampleDisk(Hammersley2D(s, sampleCount, seed));
        float3 samplePos = light.position + tangent * disk.x * areaRadius + bitangent * disk.y * areaRadius;
        float3 sampleVec = samplePos - worldPos;
        float sampleDist = length(sampleVec);
        float3 sampleDir = sampleVec / max(sampleDist, 1e-5);
        float ndl = saturate(dot(N, sampleDir));
        float bias = lerp(gShadowBias * 3.0, gShadowBias * 0.65, ndl);
        float3 origin = worldPos + N * bias + sampleDir * (gShadowBias * 0.35);
        uint hit = TraceShadowHit(origin, sampleDir, max(sampleDist - gShadowBias, 0.001), gDebugEffect == 6, mask);
        blockers |= hit;
        visibility += (hit == 0u) ? 1.0 : 0.0;
    }
    visibility /= (float)sampleCount;

    if (gContactShadows != 0 && gContactShadowLength > 0.0)
    {
        float3 origin = worldPos + N * max(gShadowBias * 0.65, 0.002);
        uint hit = TraceShadowHit(origin, centerDir, min(dist, gContactShadowLength), gDebugEffect == 6, mask);
        blockers |= hit;
        visibility = min(visibility, (hit == 0u) ? 1.0 : 0.0);
    }

    rawVisibility=visibility;
    return FinalShadowVisibility(visibility);
}

float RectLightShadow(float3 worldPos, float3 N, Light light, uint2 pixel)
{
    if (gShadowsEnabled == 0 || gDynamicLightShadows == 0)
        return 1.0;

    float centerDistance = length(light.position - worldPos);
    if (centerDistance > max(gShadowMaxDistance, 1.0))
        return 1.0;

    uint sampleCount = clamp(min(max(light.samples, 1u), max(gShadowSamples, 1u)), 1u, 16u);
    float seed = SamplingSeed(pixel, worldPos);
    float visibility = 0.0;

    [loop]
    for (uint s = 0; s < sampleCount; ++s)
    {
        float2 uv = ((sampleCount == 1) ? float2(0.5, 0.5) : Hammersley2D(s, sampleCount, seed)) * 2.0 - 1.0;
        uv *= max(gShadowSoftness, 0.0);
        float3 samplePos = light.position + light.axisU * (uv.x * light.halfWidth) + light.axisV * (uv.y * light.halfHeight);
        float3 toLight = samplePos - worldPos;
        float dist = length(toLight);
        float3 L = toLight / max(dist, 1e-5);
        float emit = (light.twoSided != 0) ? abs(dot(light.normal, -L)) : dot(light.normal, -L);
        if (dot(N, L) <= 0.0 || emit <= 0.0)
            continue;
        float3 origin = worldPos + N * max(gShadowBias, 0.002) + L * (gShadowBias * 0.35);
        visibility += TraceVisibility(origin, L, max(dist - gShadowBias, 0.001));
    }
    visibility /= (float)sampleCount;
    return FinalShadowVisibility(visibility);
}

float SunShadow(float3 worldPos, float3 N, uint2 pixel)
{
    if (gShadowsEnabled == 0 || gSunEnabled == 0)
        return 1.0;

    float3 sunDir = normalize(gSunDirection.xyz);
    uint sampleCount = clamp(gSunSamples, 1u, 16u);
    float3 tangent, bitangent;
    BuildOrthonormalBasis(sunDir, tangent, bitangent);
    float angular = tan(radians(max(gSunAngularRadius, 0.0)));
    float seed = SamplingSeed(pixel, worldPos + sunDir);
    float visibility = 0.0;

    [loop]
    for (uint s = 0; s < sampleCount; ++s)
    {
        float2 disk = (sampleCount == 1) ? float2(0.0, 0.0) : ConcentricSampleDisk(Hammersley2D(s, sampleCount, seed));
        float3 L = normalize(sunDir + tangent * disk.x * angular + bitangent * disk.y * angular);
        float3 origin = worldPos + N * max(gShadowBias, 0.002) + L * (gShadowBias * 0.35);
        visibility += TraceVisibility(origin, L, max(gShadowMaxDistance, 64.0));
    }
    visibility /= (float)sampleCount;

    if (gContactShadows != 0 && gContactShadowLength > 0.0)
    {
        float3 origin = worldPos + N * max(gShadowBias * 0.65, 0.002);
        visibility = min(visibility, TraceVisibility(origin, sunDir, gContactShadowLength));
    }
    return FinalShadowVisibility(visibility);
}

float ComputeAmbientOcclusion(float3 worldPos, float3 N, uint2 pixel)
{
    if (gAOEnabled == 0 || gAOStrength <= 0.0)
        return 1.0;
    uint sampleCount = clamp(gAOSamples, 1u, 32u);
    float3 tangent, bitangent;
    BuildOrthonormalBasis(N, tangent, bitangent);
    float seed = SamplingSeed(pixel, worldPos + N);
    float visibility = 0.0;
    [loop]
    for (uint i = 0; i < sampleCount; ++i)
    {
        float3 h = CosineSampleHemisphere(Hammersley2D(i, sampleCount, seed));
        float3 dir = normalize(tangent * h.x + bitangent * h.y + N * h.z);
        float3 origin = worldPos + N * max(gShadowBias * 0.5, 0.002);
        visibility += TraceVisibility(origin, dir, max(gAORadius, 1.0));
    }
    visibility /= (float)sampleCount;
    visibility = saturate(pow(visibility, 1.35));
    return lerp(1.0, visibility, saturate(gAOStrength));
}

float ComputeSkyVisibility(float3 worldPos, float3 N, uint2 pixel)
{
    if (gSkyEnabled == 0)
        return 0.0;
    uint sampleCount = clamp(gSkySamples, 1u, 16u);
    float3 tangent, bitangent;
    BuildOrthonormalBasis(N, tangent, bitangent);
    float seed = SamplingSeed(pixel, worldPos + N * 3.17);
    float visibility = 0.0;
    [loop]
    for (uint i = 0; i < sampleCount; ++i)
    {
        float3 h = CosineSampleHemisphere(Hammersley2D(i, sampleCount, seed));
        float3 dir = normalize(tangent * h.x + bitangent * h.y + N * h.z);
        visibility += TraceVisibility(worldPos + N * max(gShadowBias, 0.002), dir, max(gSkyMaxDistance, 64.0));
    }
    return visibility / (float)sampleCount;
}

float3 SkyColorForDirection(float3 dir)
{
    float t = saturate(dir.z * 0.5 + 0.5);
    return lerp(float3(0.16, 0.18, 0.22), float3(0.52, 0.57, 0.66), t);
}

float3 ComputeReflection(float3 worldPos, float3 N, float3 V, uint2 pixel)
{
    if (gReflectionsEnabled == 0 || gReflectionStrength <= 0.0)
        return 0.0;
    uint sampleCount = clamp(gReflectionSamples, 1u, 8u);
    float3 R = normalize(reflect(-V, N));
    float3 tangent, bitangent;
    BuildOrthonormalBasis(R, tangent, bitangent);
    float seed = SamplingSeed(pixel, worldPos + R);
    float3 accum = 0.0;
    float roughness = saturate(gReflectionRoughness);
    [loop]
    for (uint i = 0; i < sampleCount; ++i)
    {
        float2 disk = (sampleCount == 1) ? float2(0.0, 0.0) : ConcentricSampleDisk(Hammersley2D(i, sampleCount, seed));
        float3 dir = normalize(R + (tangent * disk.x + bitangent * disk.y) * roughness);
        float visibility = TraceVisibility(worldPos + N * max(gShadowBias, 0.002), dir, max(gReflectionMaxDistance, 16.0));
        accum += SkyColorForDirection(dir) * visibility;
    }
    accum /= (float)sampleCount;
    float fresnel = 0.04 + 0.96 * pow(1.0 - saturate(dot(N, V)), 5.0);
    return accum * (gReflectionStrength * fresnel);
}

float3 ComputeGI(float3 worldPos, float3 N, float3 baseAlbedo, uint2 pixel)
{
    if (gGIEnabled == 0 || gGIStrength <= 0.0)
        return 0.0;
    uint sampleCount = clamp(gGISamples, 1u, 8u);
    float3 tangent, bitangent;
    BuildOrthonormalBasis(N, tangent, bitangent);
    float seed = SamplingSeed(pixel, worldPos + N * 7.31);
    float3 accum = 0.0;
    [loop]
    for (uint i = 0; i < sampleCount; ++i)
    {
        float3 h = CosineSampleHemisphere(Hammersley2D(i, sampleCount, seed));
)DXRHLSL",
R"DXRHLSL(        float3 dir = normalize(tangent * h.x + bitangent * h.y + N * h.z);
        float visibility = TraceVisibility(worldPos + N * max(gShadowBias, 0.002), dir, max(gGIMaxDistance, 8.0));
        accum += (SkyColorForDirection(dir) * 0.55 + gAmbientColor.rgb * 0.45) * visibility;
    }
    return baseAlbedo * (accum / (float)sampleCount) * gGIStrength;
}

float ComputeCavity(uint2 pixel, float3 worldPos, float3 N)
{
    static const int2 taps[12] =
    {
        int2(-2, 0), int2(2, 0), int2(0, -2), int2(0, 2),
        int2(-2, -2), int2(2, -2), int2(-2, 2), int2(2, 2),
        int2(-4, 0), int2(4, 0), int2(0, -4), int2(0, 4)
    };
    float accum = 0.0;
    float weightSum = 0.0;
    [unroll]
    for (int i = 0; i < 12; ++i)
    {
        int2 sp = int2(pixel) + taps[i];
        if (sp.x < 0 || sp.y < 0 || sp.x >= (int)gScreenSize.x || sp.y >= (int)gScreenSize.y)
            continue;
        float3 samplePos = gPositionTex.Load(int3(sp, 0)).xyz;
        float3 sampleN = normalize(gNormalTex.Load(int3(sp, 0)).xyz);
        float3 d = samplePos - worldPos;
        float distSq = dot(d, d);
        if (distSq > 576.0 || dot(N, sampleN) < 0.65)
            continue;
        float curvature = 1.0 - saturate(dot(N, sampleN));
        float w = 1.0 / (1.0 + distSq * 0.02);
        accum += curvature * w;
        weightSum += w;
    }
    float cavity = (weightSum > 0.0) ? saturate((accum / weightSum) * 2.0) : 0.0;
    return 1.0 - cavity * 0.10;
}

float3 ComputeSpecular(float3 N, float3 V, float3 L, float3 lightColor, float intensity, float attenuation, float shadow, float3 baseAlbedo, bool metalSurface, float powerOverride, bool boundedDielectric, bool linearMaterial)
{
    if (gEnableSpecular == 0 || gSpecularEnabled == 0 || gSpecularStrength <= 0.0)
        return 0.0;
    float3 H = normalize(V + L);
    float NdotL = saturate(dot(N, L));
    float NdotV = saturate(dot(N, V));
    float NdotH = saturate(dot(N, H));
    float VdotH = saturate(dot(V, H));
    if (NdotL <= 0.0 || NdotV <= 0.0)
        return 0.0;
    float power = clamp(powerOverride > 0.0 ? powerOverride : gSpecularPower, 2.0, 256.0);
    float specPow = pow(NdotH, power);
    float3 dielectricF0 = 0.04;
    float metalHint = saturate((max(max(baseAlbedo.r, baseAlbedo.g), baseAlbedo.b) - 0.75) * 1.5);
    float3 F0 = lerp(dielectricF0, baseAlbedo, metalHint);
    if (metalSurface)
        F0 = max(F0, 0.16);
    // Explicit classification for linear material, not brightness heuristic.
    if(linearMaterial)F0=metalSurface?clamp(baseAlbedo,0.04,1.0):dielectricF0;
    float3 fresnel = F0 + (1.0 - F0) * pow(1.0 - VdotH, 5.0);
    // Experimental dielectric response: never infer metallic F0 from bright stone.
    if (boundedDielectric)
        fresnel = (0.04 + 0.04 * pow(1.0 - VdotH, 5.0)).xxx;
    float energyNorm = (power + 8.0) * 0.125;
    return lightColor * (intensity * attenuation * shadow * NdotL) * fresnel * specPow * energyNorm * gSpecularStrength;
}

float3 ApplyOutputPost(float3 color)
{
    color = max(color, 0.0);
    if (gBloomStrength > 0.0)
        color += max(color - gBloomThreshold, 0.0) * gBloomStrength;
    if (gTonemapMode == 1)
    {
        float whitePoint = max(gHDRWhitePoint, 0.1);
        color = (color * (1.0 + color / (whitePoint * whitePoint))) / (1.0 + color);
    }
    else if (gTonemapMode == 2)
    {
        color = saturate((color * (2.51 * color + 0.03)) / (color * (2.43 * color + 0.59) + 0.14));
    }
    float luma = dot(color, float3(0.299, 0.587, 0.114));
    color = lerp(luma.xxx, color, max(gSaturation, 0.0));
    color = (color - 0.5) * max(gContrast, 0.0) + 0.5;
    color = pow(max(color, 0.0), 1.0 / max(gOutputGamma, 0.1));
    return color;
}

bool NeedsResolvePass()
{
    return gIndependentAlbedo!=0 || gDenoiserEnabled != 0 || gTemporalEnabled != 0 || gTonemapMode != 0 ||
        gBloomStrength > 0.0 || abs(gSaturation - 1.0) > 0.001 ||
        abs(gContrast - 1.0) > 0.001 || abs(gOutputGamma - 1.0) > 0.001;
}

// Scene-linear opaque HDR path; transfer functions are applied only at
// the boundary. Legacy fallback is separately decoded and round-tripped.
float P02EncodeLinear(float x){
    x=max(x,0.0);
    return x<=0.0031308?12.92*x:1.055*pow(x,1.0/2.4)-0.055;
}
float3 P02EncodeLinearRGB(float3 x){
    return float3(P02EncodeLinear(x.r),P02EncodeLinear(x.g),P02EncodeLinear(x.b));
}
)DXRHLSL",
R"DXRHLSL(float P02DecodeCode(float x){
    x=max(x,0.0);
    return x<=0.04045?x/12.92:pow((x+0.055)/1.055,2.4);
}
float3 P02DecodeRGB(float3 x){
    return float3(P02DecodeCode(x.r),P02DecodeCode(x.g),P02DecodeCode(x.b));
}
// Same accepted raster look, applied to the reconstructed material and
// original modulation product. No new saturation, contrast or tint setting.
float3 P02AcceptedLook(float3 c){
    c=saturate(c);
    float luma0=dot(c,float3(0.299,0.587,0.114));
    float3 tinted=c*float3(1.01,1.00,0.995);
    float luma1=dot(tinted,float3(0.299,0.587,0.114));
    tinted=lerp(luma1.xxx,tinted,1.10);
    float luma2=dot(tinted,float3(0.299,0.587,0.114));
    if(luma2>0.0001)tinted*=luma0/luma2;
    return saturate(tinted);
}
// Calibrate the nonlinear legacy light response as nonnegative incremental
// linear energies. The light coefficients are artistic gains, not watts;
// no extra Lambert 1/pi and no blanket removal of persistent emitters.
// A single baked baseline, one diffuse increment, one specular increment.
float3 P02CalibratedRadiance(float3 baseCode,float3 lighting,float3 specular,
                             float cavityFactor,float3 visibility,float legacyWeight){
    float rtWeight=1.0-saturate(legacyWeight);
    float3 base=baseCode*(saturate(legacyWeight)*visibility);
    float3 local=baseCode*max(lighting,0.0)*(rtWeight*cavityFactor);
    float3 spec=max(specular,0.0)*rtWeight;
    // The nonnegative increments telescope; decode once after applying
    // the accepted code-space exposure exactly, rather than approximate
    // it with pow(exposure,2.4). Raw FP16 is now exposure-calibrated.
    float3 floorCode=base+baseCode*(rtWeight*0.15);
    return P02DecodeRGB(max(base+local+spec,floorCode)*max(gExposure,0.001));
}
// Exposure is already calibrated in the raw FP16 target. Only shoulder
// and output transfer remain. Mode 2 isolates shoulder from calibration.
float3 P02HDRToSDR(float3 radiance){
    float3 c=max(radiance,0.0);
    if(gIndependentAlbedo==2)return P02EncodeLinearRGB(saturate(c));
    float peak=max(c.r,max(c.g,c.b));
    if(peak>0.95){
        float mapped=0.95+0.05*(peak-0.95)/(peak-0.90);
        c*=mapped/peak;
    }
    return P02EncodeLinearRGB(c);
}
float4 ResolveLabPixel(uint2 pixel)
{
    float4 centerSample = gRawLightingTex.Load(int3(pixel, 0));
    if(gIndependentAlbedo!=0){
        // Raw FP16 alpha identifies genuinely scene-linear pixels. Fallback
        // pixels are reversible display-code proxies, excluded from HDR tone map.
        float3 sdr=(centerSample.a==1.0 || centerSample.a==2.0)?P02HDRToSDR(centerSample.rgb):ApplyOutputPost(P02EncodeLinearRGB(centerSample.rgb));
        if(centerSample.a==2.0){
            float4 atmosphere=gAtmosphereTex.Load(int3(pixel,0));
            sdr=saturate(sdr*atmosphere.a+atmosphere.rgb);
        }
        return float4(sdr,gAlbedoTex.Load(int3(pixel,0)).a);
    }
    float centerDepth = gDepthTex.Load(int3(pixel, 0));
    if (centerDepth <= 0.0 || centerDepth >= 1.0)
        return float4(ApplyOutputPost(centerSample.rgb), centerSample.a);

    float3 centerAlbedo = gAlbedoTex.Load(int3(pixel, 0)).rgb;
    float3 stableBase = centerAlbedo * saturate(gLegacyBlend) * max(gExposure, 0.001);
    float3 currentResidual = centerSample.rgb - stableBase;
    float3 centerNormal = normalize(gNormalTex.Load(int3(pixel, 0)).xyz);
    float3 centerPosition = gPositionTex.Load(int3(pixel, 0)).xyz;

    // Filter only the RT/light residual. The original full-resolution albedo
    // stays at the center pixel, so HD texture packs and fine RTCW details are
    // not blurred by the denoiser.
    if (gDenoiserEnabled != 0 && gDenoiserRadius > 0)
    {
        int radius = min((int)gDenoiserRadius, 3);
        float3 accumResidual = 0.0;
        float weightSum = 0.0;
        [loop]
        for (int y = -3; y <= 3; ++y)
        {
            [loop]
            for (int x = -3; x <= 3; ++x)
            {
                if (abs(x) > radius || abs(y) > radius)
                    continue;
                int2 sp = int2(pixel) + int2(x, y);
                if (sp.x < 0 || sp.y < 0 || sp.x >= (int)gScreenSize.x || sp.y >= (int)gScreenSize.y)
                    continue;
                float sampleDepth = gDepthTex.Load(int3(sp, 0));
                if (sampleDepth <= 0.0 || sampleDepth >= 1.0)
                    continue;
                float3 sampleColor = gRawLightingTex.Load(int3(sp, 0)).rgb;
                float3 sampleAlbedo = gAlbedoTex.Load(int3(sp, 0)).rgb;
                float3 sampleBase = sampleAlbedo * saturate(gLegacyBlend) * max(gExposure, 0.001);
                float3 sampleResidual = sampleColor - sampleBase;
                float3 sampleNormal = normalize(gNormalTex.Load(int3(sp, 0)).xyz);
                float3 samplePosition = gPositionTex.Load(int3(sp, 0)).xyz;
                float spatial = exp(-0.5 * (float)(x * x + y * y) / max((float)(radius * radius), 1.0));
                float depthWeight = exp(-abs(sampleDepth - centerDepth) * max(gDenoiserDepthSigma, 0.0));
                float normalWeight = pow(saturate(dot(centerNormal, sampleNormal)), max(gDenoiserNormalSigma, 1.0));
                float positionWeight = exp(-length(samplePosition - centerPosition) * 0.035);
                float3 delta = sampleResidual - currentResidual;
                float colorWeight = 1.0 / (1.0 + dot(delta, delta) * 3.0);
                float w = spatial * depthWeight * normalWeight * positionWeight * colorWeight;
                accumResidual += sampleResidual * w;
                weightSum += w;
            }
        }
        float3 filteredResidual = (weightSum > 0.0) ? (accumResidual / weightSum) : currentResidual;
        currentResidual = lerp(currentResidual, filteredResidual, saturate(gDenoiserStrength));
    }

    if (gTemporalEnabled != 0 && gHistoryValid != 0)
    {
        float3 historyResidual = gHistoryTex.Load(int3(pixel, 0)).rgb - stableBase;
        float3 minResidual = currentResidual;
        float3 maxResidual = currentResidual;
        [unroll]
        for (int yy = -1; yy <= 1; ++yy)
        {
            [unroll]
            for (int xx = -1; xx <= 1; ++xx)
            {
                int2 sp = clamp(int2(pixel) + int2(xx, yy), int2(0, 0), int2((int)gScreenSize.x - 1, (int)gScreenSize.y - 1));
)DXRHLSL",
R"DXRHLSL(                float3 c = gRawLightingTex.Load(int3(sp, 0)).rgb;
                float3 a = gAlbedoTex.Load(int3(sp, 0)).rgb;
                float3 residual = c - a * saturate(gLegacyBlend) * max(gExposure, 0.001);
                minResidual = min(minResidual, residual);
                maxResidual = max(maxResidual, residual);
            }
        }
        float clampAmount = max(gTemporalClamp, 0.0);
        historyResidual = clamp(historyResidual, minResidual - clampAmount, maxResidual + clampAmount);
        currentResidual = lerp(currentResidual, historyResidual, saturate(gTemporalWeight));
    }

    float3 current = stableBase + currentResidual;
    return float4(ApplyOutputPost(current), centerSample.a);
}

// Test the same point-light segment with both intersection policies. F4 only.
// Use the dominant point source, excluding camera fill and ambient lights.
uint4 P04LightPair(float3 pos,uint2 pix){
    // Production shadow toggles do not gate this F4-only experiment.
    uint seg=84480u+(P04Offset(pix)/96u)*64u;
    if(!P04ProbeAllowed(gDynamicLightsEnabled,gLightCount))return uint4(0,0,0,0);
    float3 n=gNormalTex.Load(int3(pix,0)).xyz;
    if(!(dot(n,n)>1.e-8))return uint4(0,0,0,0);
    n=normalize(n);
    // Use the F2 optical flags, never the semantic display colour. The estimate
    // measures unoccluded scene-light specular, before the final HDR resolve.
    uint raw=asuint(gPositionTex.Load(int3(pix,0)).w)-0x90000000u;
    uint geoFlag=(raw>>8)&3u,materialClass=(raw>>10)&15u;
    float3 albedo=gAlbedoTex.Load(int3(pix,0)).rgb;
    float3 view=normalize(gCameraPos.xyz-pos);
    bool metalSurface=geoFlag==GEOMETRY_FLAG_METAL;
    bool classifiedMetal=metalSurface || materialClass==5u || materialClass==8u || materialClass==14u;
    bool boundedDielectric=gCameraSpecular.w>=2.5 && !classifiedMetal;
    float scale=1.0,power=0.0;
    if(gCameraSpecular.w>=1.5 && !classifiedMetal){
        scale=.12;power=12;
        if(materialClass==3u || materialClass==6u){scale=.18;power=16;}
        else if(materialClass==4u){scale=.30;power=24;}
        else if(materialClass==7u){scale=.45;power=32;}
        else if(materialClass==15u){scale=.35;power=32;}
        if(gCameraSpecular.w>=3.5)scale=0;
    }
    float highlight=0,totalEnergy=0;
    uint contributors=0;
    float best=0,dist=0;float3 dir=0;
    float nearest=1.e20;
    uint key=0;
    [loop] for(uint i=0;i<min(gLightCount,min(gMaxLights,257u));++i){
        Light l=gLights[i];
        if(i==gCameraFillIndex || l.type!=GL_RAYTRACING_LIGHT_TYPE_POINT)continue;
        float3 d=l.position-pos;
        float r=max(l.radius*max(gDynamicLightRadiusScale,0.01),0.01);
        float len=length(d);
        if(len<=max(gShadowBias+.001,.002) || len>max(gShadowMaxDistance,1.0))continue;
        if(best==0 && len<nearest){
            nearest=len;dist=len;dir=d/len;
        }
        if(len>=r)continue;
        float3 unitDir=d/len;
        float a=1.0-len/r;
        float intensity=l.intensity*max(gDynamicLightIntensityScale,0.0);
        float gain=l.skipLegacyShadow==0.0?gSceneLightGain:1.0;
        float energy=intensity*a*a*saturate((dot(n,unitDir)+.35)/1.35)*dot(l.color,float3(.2126,.7152,.0722));
        if(!(energy>0.0) || !isfinite(energy))continue;
        totalEnergy+=energy*gain;++contributors;
        if(dot(n,unitDir)>0.0 && scale>0.0){
            float sceneSpecGain=gCameraSpecular.w>=.5?1.0:gain;
            float3 spec=ComputeSpecular(n,view,unitDir,l.color,intensity*sceneSpecGain,a*a,
                1.0,albedo,metalSurface,power,boundedDielectric,false);
            highlight+=scale*dot(spec,float3(.2126,.7152,.0722));
        }
        if(energy>best){
            best=energy;dist=len;dir=unitDir;
            uint3 bits=asuint(l.position);
            key=(bits.x*73856093u ^ bits.y*19349663u ^ bits.z*83492791u ^ asuint(l.radius))|1u;
        }
    }
    if(!key && nearest>=1.e20)return uint4(0,0,0,0);
    // Zero-energy controls can be outside the radius or facing away from all lights.
    uint status=key?1u:2u;
    RayDesc ray;
    float bias=lerp(gShadowBias*3.0,gShadowBias*.65,saturate(dot(n,dir)));
    ray.Origin=pos+n*bias+dir*(gShadowBias*.35);
    ray.Direction=dir;ray.TMin=.001;ray.TMax=dist-gShadowBias;
    p04Result.Store4(seg,asuint(float4(ray.Origin,ray.TMax)));
    p04Result.Store4(seg+16,asuint(float4(ray.Direction,highlight)));
    p04Result.Store2(seg+32,uint2(p04Probe,status));
    p04Result.Store2(seg+52,uint2(contributors,asuint(totalEnergy)));
    return uint4(key,0,0,asuint(best));
}
// The two timed dispatches reuse exactly the same positions, biases and lengths.
void P04TraceSegment(uint cell){
    uint seg=84480u+cell*64u;
    if(p04Result.Load(seg+32)!=p04Probe)return;
    float4 a=asfloat(p04Result.Load4(seg));
    RayDesc ray;ray.Origin=a.xyz;ray.Direction=asfloat(p04Result.Load3(seg+16));
    ray.TMin=.001;ray.TMax=a.w;
    uint flags=GetShadowRayFlags();
    uint dst=61440u+cell*40u;
    ShadowPayload h;
    if(p04Pass==1u){
        h.hit=0;
        TraceRay(gSceneBVH,flags,0xff,0,1,0,ray,h);
)DXRHLSL",
R"DXRHLSL(        p04Result.Store(dst+28,h.hit!=0u?1u:0u);
        p04Result.Store(seg+40,p04Probe);
    }else{
        h.hit=0xd0000000u;
        TraceRay(gSceneBVH,(flags&~RAY_FLAG_FORCE_OPAQUE)|RAY_FLAG_FORCE_NON_OPAQUE,0xff,0,1,0,ray,h);
        p04Result.Store(dst+32,h.hit);
        p04Result.Store(seg+44,p04Probe);
    }
}
    // ULA06_BEGIN
// Use nearest same-surface raster neighbours to estimate the geometric
// normal. Reject depth discontinuities, degenerate edges and unrelated slots.
float3 ULA06Edge(int2 pixel,int2 stepDir,float4 p,float3 n){
    float3 edge=0;
    float best=1e30;
    [unroll] for(int signDir=-1;signDir<=1;signDir+=2){
        int2 q=pixel+stepDir*signDir;
        if(any(q<0) || any(q>=int2(gScreenSize.xy)))continue;
        float4 v=gPositionTex.Load(int3(q,0));
        if(asuint(v.w)!=asuint(p.w))continue;
        float3 d=(v.xyz-p.xyz)*signDir;
        float dd=dot(d,d);
        if(dd>1e-10 && dd<best && abs(dot(d,n))<.65*sqrt(dd)){
            best=dd;edge=d;
        }
    }
    return edge;
}
float3 ULA06Normal(int2 pixel,float4 p,float3 n){
    float3 x=ULA06Edge(pixel,int2(1,0),p,n);
    float3 y=ULA06Edge(pixel,int2(0,1),p,n);
    float3 g=cross(x,y);
    float gg=dot(g,g);
    if(!(gg>1e-12 && isfinite(gg)))return n;
    g*=rsqrt(gg);
    float c=dot(g,n);
    return abs(c)>.65 ? (c<0?-g:g) : n;
}
// Hard opaque reference. Retain same-instance intersections and both faces.
// Mask FF includes the personal world mesh. The view weapon is not a receiver.
// Sparse proof on an opaque skeletal receiver. Identify the live
// instance from both sides of the raster hit, then require a separated
// closest blocker on the same TLAS instance. No primary ray exclusions.
bool ULA06ProxySurface(uint semantic,uint optical,float3 base,float4 layer){
    // Both material policies must allow the fallback. Require the exact
    // opaque reset value from P02AtmosOutput, before overlay composition.
    return semantic!=10u && semantic!=11u && semantic!=14u &&
           optical!=10u && optical!=11u && optical!=14u &&
           all(isfinite(base)) && all(base>=0) && all(base<=1.001) &&
           all(layer==float4(0,0,0,1));
}
// 18 omits static prop mask 17 while retaining structural mask 33.
uint ULA06Mask(uint mode){
    return mode==9u?251u:mode==10u?127u:mode==11u?247u:mode==18u?238u:255u;
}
float ULA06Falloff(float oldWeight,float d2,float radius,float tail){
    float t=saturate(1-d2/(radius*radius));
    return oldWeight+(1-oldWeight)*tail*t*t;
}
uint ULA06Index(float3 p,float3 L,float stop,uint mask){
    RayDesc ray;
    ray.Origin=p;ray.Direction=L;ray.TMin=.001;ray.TMax=stop;
    ShadowPayload h;h.hit=0x20000000u;
    TraceRay(gSceneBVH,RAY_FLAG_FORCE_OPAQUE,mask,0,1,0,ray,h);
    return h.hit;
}
uint ULA06Witness(float3 p,float3 origin,float3 L,float stop,bool sun){
    float3 v=gCameraPos.xyz-p;
    if(dot(v,v)<.01 || stop<=.1)return 0;
    v=normalize(v);
    uint a=ULA06Index(p+.04*v,-v,.08,14u);
    if(!a || a!=ULA06Index(p-.04*v,v,.08,14u))return 512u;
    if(ULA06Index(origin,L,.1,255u))return 1024u;
    uint b=ULA06Index(origin,L,stop,255u);
    if(!b)return 512u;
    return b==a?(sun?2048u:4096u):8192u;
}
float ULA06Runtime(uint2 pixel,float4 pos,float3 n,float3 source,uint geo,
                  inout float3 face,inout uint bits){
    float3 p=pos.xyz;
    float3 v=source-p;
    float d=length(v);
    float bias=clamp(max(max(abs(p.x),abs(p.y)),abs(p.z))*0.000001,.012,.05);
    if(!all(isfinite(n)) || dot(n,n)<.5 || !isfinite(d) || d<=4*bias ||
       d>max(gShadowMaxDistance,1.0)){bits|=16u;return 1;}
    if(!any(face))face=ULA06Normal(int2(pixel),pos,n);
    RayDesc ray;
    ray.Origin=p+face*bias;
    float3 delta=source-ray.Origin;
    float len=length(delta);
    ray.Direction=delta/len;
    ray.TMin=.001;
    ray.TMax=len-bias;
    ShadowPayload h;h.hit=0x40000000u;
    TraceRay(gSceneBVH,RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH,ULA06Mask(p04Pass),0,1,0,ray,h);
    bits|=1u;
    if(!h.hit)return 1;
    uint role=h.hit>>3;
    bits|=2u;
    if(geo==GEOMETRY_FLAG_SKELETAL)bits|=4u;
    if(role==4u || role==8u || role==16u || role==32u)bits|=8u;
    return 0;
}
// Control grid only. Test support at the actual receiver before N.L,
// independent of the scene cluster, without extending any emitter.
uint4 ULA06Reach(float3 p,uint ticket){
    float best=1e30;
    uint owner=0,slot=0;
    [loop] for(uint j=0;j<min(gLightCount,min(gMaxLights,256u));++j){
        Light l=gLights[j];
        if(j==gCameraFillIndex || l.type!=GL_RAYTRACING_LIGHT_TYPE_POINT ||
           l.halfWidth<=0 || l.intensity<=0 || !any(l.color>0))continue;
        float radius=max(max(l.radius,l.normal.x)*max(gDynamicLightRadiusScale,.01),.01);
        float3 d=l.position-p;
        float score=dot(d,d)/(radius*radius);
        if(score<best){best=score;owner=uint(l.halfWidth);slot=j;}
    }
    return uint4(owner,asuint(sqrt(best)),slot,ticket|1u);
}
uint ULA06TargetHit(float3 a,float3 dir,float stop){
    RayDesc ray;
    ray.Origin=a;ray.Direction=dir;ray.TMin=.001;ray.TMax=stop;
    ShadowPayload h;h.hit=0x20000000u;
    TraceRay(gSceneBVH,RAY_FLAG_FORCE_OPAQUE,127u,0,1,0,ray,h);
    return h.hit;
}
// Same short segment, ignoring all but the requested TLAS instance.
bool ULA06Only(float3 a,float3 dir,uint expected){
    RayDesc ray;
    ray.Origin=a;ray.Direction=dir;ray.TMin=.001;ray.TMax=.1;
    ShadowPayload h;h.hit=0x60000000u|((expected>>6)-1u);
    TraceRay(gSceneBVH,RAY_FLAG_FORCE_NON_OPAQUE,127u,0,1,0,ray,h);
    return h.hit==expected;
}
uint ULA06Source(float3 a,float3 b){
    float3 v=b-a;
    float d=length(v);
    if(d>.1)return ULA06TargetHit(a,v/d,d+.05);
    return 0;
}
void ULA06Target(uint lane,uint ticket){
    Light t=gLights[3105u+lane];
    uint dst=119808u+24u*lane;
    uint f=0,r=0,s=0,owner=t.twoSided,flags=0;
    if(t.samples!=0u){
        f=ULA06TargetHit(t.position,t.axisU,.1);
        r=ULA06TargetHit(t.position+.1*t.axisU,-t.axisU,.1);
        if(f!=t.samples){
            if(ULA06Only(t.position,t.axisU,t.samples))flags|=1u;
        }
        if(r!=t.samples){
            if(ULA06Only(t.position+.1*t.axisU,-t.axisU,t.samples))flags|=2u;
        }
        float3 b=t.position+.05*t.axisU;
        if(owner!=0u)s=ULA06Source(t.axisV,b);
        if(s!=t.samples && t.radius>0){
            owner=uint(t.radius);s=ULA06Source(t.color,b);flags+=4u;
        }
        if(s!=t.samples && t.intensity>0){
            owner=uint(t.intensity);s=ULA06Source(t.normal,b);flags+=4u;
        }
    }
    p04Result.Store4(dst,uint4(ticket,t.samples,f,r));
    p04Result.Store2(dst+16u,uint2(owner|(flags<<16),s));
}
    // ULA06_END
        // ULA03A_BEGIN
// Audit each stationary page against a brute force radius test.
// A missing position match is a routing observation, not proof of missing energy.
// Cursor and pending bits are local to one receiver. Never truncate at the scene budget.
)DXRHLSL",
R"DXRHLSL(// The strongest missing source replaces a fraction of visibility, never adds a second baked term.
    // ULA05_BEGIN
// ULA.06A. Closest opaque blocker, two-sided. Exclude personal shadows.
// Reverse the identical trimmed segment to expose unstable intersections.
uint ULA06Hit(float3 origin,float3 direction,float stop){
    RayDesc ray;
    ray.Origin=origin;ray.Direction=direction;ray.TMin=.001;ray.TMax=stop;
    ShadowPayload h;h.hit=0x40000000u;
    TraceRay(gSceneBVH,RAY_FLAG_FORCE_OPAQUE,0x7fu,0,1,0,ray,h);
    return h.hit;
}
uint ULA06Hard(float3 p,float3 n,float3 centre){
    float3 v=centre-p;
    float d=length(v),bias=max(.001,gShadowBias);
    if(!isfinite(d) || !all(isfinite(n)) || dot(n,n)<.5 || d<=4*bias)return 3u;
    if(d>max(1.0,gShadowMaxDistance))return 4u;
    float3 L=v/d;
    float3 a=p+n*(bias*lerp(3.0,.65,saturate(dot(n,L))))+L*(.35*bias);
    float3 delta=centre-a;
    float len=length(delta);
    float stop=len-max(.002,bias);
    if(!isfinite(len) || stop<=.001 || dot(delta,L)<=0)return 3u;
    float3 dir=delta/len;
    uint f=ULA06Hit(a,dir,stop);
    uint r=ULA06Hit(a+dir*(stop+.001),-dir,stop);
    if((f==0u)!=(r==0u))return 5u;
    return f==0u?1u:f;
}
// Nearest two-sided BSP sky intersection along the authored direction.
// Auxiliary skies win shared edges. A TLAS miss alone never admits sunlight.
uint ULA06Sky(float3 origin,out float closest,bool accelerate){
    float3 L=gSunDirection.xyz;
    uint world=min(gIndependentAlbedoPad.y&65535u,2048u);
    uint count=min((uint)gSunDirection.w,2048u-world);
    closest=131072.0;
    uint hit=0;
    [loop] for(uint j=0;j<count;++j){
        Light sky=gLights[1121u+world+j];
        if(accelerate && !(j&15u)){
            float2 q2=origin.xy*L.z-origin.z*L.xy;
            if(any(q2<sky.color.xy) || any(q2>sky.normal.xy)){j+=15u;continue;}
        }
        float3 p=cross(L,sky.axisV);
        float det=dot(sky.axisU,p);
        if(abs(det)<1e-7)continue;
        float3 s=origin-sky.position;
        float3 q=cross(s,sky.axisU);
        float u=dot(s,p)/det,v=dot(L,q)/det;
        if(u<0 || v<0 || u+v>1)continue;
        float t=dot(sky.axisV,q)/det;
        if(t<=0.01 || t>131072.0)continue;
        uint kind=sky.radius>0?1u:2u;
        if(t<closest-0.001 || (abs(t-closest)<=0.001 && kind>hit)){
            closest=t;
            hit=kind;
        }
    }
    return hit;
}
uint ULA05Solar(float3 origin,float3 N){
    float3 L=gSunDirection.xyz;
    float closest;
    uint hit=ULA06Sky(origin,closest,false);
    uint flags=4u|(hit<<4);
    if(TraceVisibility(origin,L,closest-0.002)>0){
        flags|=8u;
        if(hit==1u)flags|=((uint)round(saturate(dot(N,L))*255.0))<<6;
    }
    return flags;
}
    // ULA05_END
    // ULA06_BEGIN
uint4 ULA06Word(Light cell,uint n){
    if(n==0)return asuint(float4(cell.position,cell.radius));
    if(n==1)return asuint(float4(cell.color,cell.intensity));
    if(n==2)return uint4(asuint(cell.normal),cell.type);
    return asuint(float4(cell.axisU,cell.halfWidth));
}
float ULA06Gain(uint shift){
    return float(((uint)gSunColor.w>>shift)&63u)/30.0;
}
// cameraPos.w is a one-minute game-time clock. Integer cycles wrap cleanly.
float ULA06Pulse(float seed,float clock){
    float phase=frac(seed*.618034);
    float2 wave=sin(6.2831853*(clock*float2(109,233)+phase*float2(1,3)));
    return dot(wave,float2(.105,.045));
}
float ULA06Cone(float cosine,float outer,bool flame){
    // A paired flame has diffuse spill around its authored directional lobe.
    float t=smoothstep(max(-1.0,outer-.16),lerp(outer,1.0,.36),cosine);
    return lerp(flame?.8:0,1,t);
}
float ULA06Weight(float dd,float rr,float power,float cosine,float facing){
    float u=saturate(dd/rr),t=1-u;
    return t*t*(1+1.4*u)*power*saturate(cosine)*saturate(facing);
}
float ULA06Local(float3 p,float3 N,int2 pixel,float4 samplePos,inout float3 face,
                 float headroom,inout uint kinds){
    uint3 c=asuint((int3)floor(p/64.0))&255u;
    Light x=gLights[3169u+c.x],y=gLights[3425u+c.y],z=gLights[3681u+c.z];
    uint words=asuint(x.axisV.x)&asuint(y.axisV.x)&asuint(z.axisV.x);
    if(!words)return 0;
    float4 top=0;
    uint4 ids=0;
    [loop] while(words){
        uint index=firstbitlow(words);words&=words-1u;
        uint g=index>>2;
        uint4 group=ULA06Word(x,g)&ULA06Word(y,g)&ULA06Word(z,g);
        uint mask=group[index&3u];
        [loop] while(mask){
            uint j=32u*index+firstbitlow(mask);mask&=mask-1u;
            Light s=gLights[3937u+j];
            float3 delta=s.position-p;
            float dd=dot(delta,delta),rr=s.radius*s.radius;
            if(dd<4 || dd>=rr)continue;
            uint kind=s.type?2u:1u;
            kinds|=kind<<5;
            float3 L=delta*rsqrt(dd);
            float facing=any(s.normal)?-dot(L,s.normal):1;
            float w=ULA06Weight(dd,rr,s.intensity,dot(N,L),facing);
            if(w<.002)continue;
            kinds|=kind<<7;
            if(w>top.x){top=float4(w,top.xyz);ids=uint4(j,ids.xyz);}
            else if(w>top.y){top.yzw=float3(w,top.yz);ids.yzw=uint3(j,ids.yz);}
            else if(w>top.z){top.zw=float2(w,top.z);ids.zw=uint2(j,ids.z);}
            else if(w>top.w){top.w=w;ids.w=j;}
        }
    }
    if(!top.x)return 0;
    if(!any(face))face=ULA06Normal(pixel,samplePos,N);
    float3 a=p+.025*face;
    float loss=0;
    // Keep comparable fourth lights. Fade weak tails before skipping the ray.
    top.w*=p04Pass==19u?0:smoothstep(.125*top.x,.35*top.x,top.w);
    [loop] for(uint i=0;i<4u;++i){
        if(top[i]<=0)break;
        Light s=gLights[3937u+ids[i]];
        bool noShadow=p04Pass==6u || (p04Pass==7u && !s.type) || (p04Pass==8u && s.type);
        bool liveFire=s.type!=0 && headroom>0 && p04Pass!=17u;
        float gain=ULA06Gain(s.type?12u:6u);
        if(!liveFire && (gain<=0 || noShadow))continue;
        float3 v=s.position-a;
        float len=length(v);
        float3 L=v/len;
        float stop=len-.1;
        // 16 opaque map props, 32 structural BSP. Both retain static bit 1.
        // Include structural BSP on the first fire query. Only a clear
        // segment can modulate the bright part of a baked receiver.
        uint mask=liveFire?190u:158u;
        [branch] if(!TraceShadowHit(a,L,stop,false,mask&ULA06Mask(p04Pass))){
            if(liveFire)loss-=top[i]*headroom*ULA06Pulse(ids[i]+1,gCameraPos.w);
            continue;
        }
        if(noShadow || gain<=0)continue;
        [branch] if(TraceShadowHit(a,L,stop,false,32u))continue;
        float share=1;
        if(TraceShadowHit(a,L,stop,false,16u)){
            // Leave baked darks alone. Only estimate residual direct light
            // on bright receivers, never apply a second dynamic reduction.
            share=p04Pass==18u?0:.65*headroom;
        }
        if(share>0){loss+=top[i]*share*gain;kinds|=s.type?8u:4u;}
    }
    return min(.82,.78*loss/max(.16,top.x+top.y+top.z+top.w));
}
// Only a new occlusion between the receiver and the authored sky can
// remove the estimated directional share. No new flux on a clear ray.
bool ULA06SunBlocked(float3 p,float3 face,float3 L){
    float bias=clamp(max(max(abs(p.x),abs(p.y)),abs(p.z))*1.e-6,.012,.05);
    float3 origin=p+face*bias;
    // A miss is the common path. Avoid the sky triangle walk on misses.
    if(!TraceShadowHit(origin,L,131072.0,false,142u&ULA06Mask(p04Pass)))return false;
    float stop;
    if(ULA06Sky(origin,stop,true)!=1u)return false;
    stop-=.002;
    if(TraceShadowHit(origin,L,stop,false,1u))return false;
    return TraceShadowHit(origin,L,stop,false,142u&ULA06Mask(p04Pass))!=0u;
}
    // ULA06_END
)DXRHLSL",
R"DXRHLSL(float ULA03DWeight(Light l,float3 p,float3 n){
    float3 d=l.position-p;
    float r=max(l.radius*max(gDynamicLightRadiusScale,.01),.01);
    float dd=dot(d,d);
    if(dd>=r*r || dd<=1e-6)return 0;
    float distanceToLight=sqrt(dd);
    float cosine=saturate((dot(n,d/distanceToLight)+.35)/1.35);
    float falloff=saturate(1-distanceToLight/r);
    return dot(max(l.color,0.0),float3(.2126,.7152,.0722))*falloff*falloff*cosine*max(gDynamicLightIntensityScale,0.0);
}
uint ULA03DPick(float3 p,float3 n,out float best){
    best=0;
    uint chosen=0;
    if((gIndependentAlbedoPad.y&0x40000000u)==0u || !all(isfinite(p)))return 0;
    uint count=min(gIndependentAlbedoPad.y&65535u,2048u);
    uint3 cell=(uint3)clamp(floor(p/128.0)+16.0,0.0,31.0);
    [loop] for(uint base=0;base<count;base+=256u){
        uint row=96u+(base>>8u)*96u;
        Light x=gLights[257u+row+cell.x];
        uint4 lo=uint4(asuint(x.normal),x.type),hi=asuint(float4(x.axisU,x.halfWidth));
        if(!any(lo) && !any(hi))continue;
        uint4 a,b,c,d;
        ULA03Mask(row+32u+cell.y,a,b);
        ULA03Mask(row+64u+cell.z,c,d);
        lo&=a&c;hi&=b&d;
        if(!any(lo) && !any(hi))continue;
        [loop] for(uint w=0;w<8u;++w){
            uint bits=w<4u?lo[w&3u]:hi[w&3u];
            [loop] while(bits!=0u){
                uint slot=base+32u*w+firstbitlow(bits);bits&=bits-1u;
                if(slot>=count)continue;
                float score=ULA03DWeight(gLights[1121u+slot],p,n);
                if(score>best){best=score;chosen=slot+1u;}
            }
        }
    }
    return chosen;
}
// One finite centre segment, independent of global point/contact shadow switches.
// FORCE_OPAQUE follows the normal geometry policy. No P04 diagnostic texture reads.
uint ULA03EVisibility(float3 p,float3 n,float3 centre,bool ready,float bias,float limit){
    if(!ready)return 8u;
    float3 to=centre-p;
    float dist=length(to);
    if(!all(isfinite(n)) || !isfinite(dist) || dist<=max(.004,4.0*bias))return 7u;
    if(dist>max(1.0,limit))return 6u;
    float3 dir=to/dist;
    float b=max(.001,bias)*lerp(3.0,.65,saturate(dot(n,dir)));
    float3 origin=p+n*b+dir*(.35*bias);
    float3 segment=centre-origin;
    float len=length(segment);
    float stop=len-max(.002,bias);
    if(!isfinite(len) || stop<=.001 || dot(segment,dir)<=0.0)return 7u;
    return TraceShadowHit(origin,segment/len,stop,false,255u)==0u?1u:2u;
}
float ULA03EFactor(uint state,float weight,float energy,float baseVisibility){
    if(state!=1u && state!=2u)return 1.0;
    float share=weight/max(energy+weight,.001);
    float visibility=state==1u?1.0:0.0;
    return 1.0+clamp((visibility-baseVisibility)*share,-.008,.008);
}
float3 ULA03DExchange(float3 linearRGB,float factor){
    // No extra peak above display white and no amplification of existing over-range channels.
    float cap=max(1.0,max(linearRGB.x,max(linearRGB.y,linearRGB.z)));
    return min(linearRGB*clamp(factor,.992,1.008),cap);
}
float3 ULA03DDisplay(float3 rgb,bool compat){
    float3 rounded=f16tof32(f32tof16(clamp(rgb,0.0,65504.0)));
    return compat?saturate(ApplyOutputPost(P02EncodeLinearRGB(rounded))):P02HDRToSDR(rounded);
}
float3 ULA03DApply(float3 rgb,float factor,bool compat,float3 reference,inout uint applied){
    if(factor==1.0)return rgb;
    float3 trial=ULA03DExchange(rgb,factor);
    float3 display=ULA03DDisplay(trial,compat);
    if(all(isfinite(trial)) && all(abs(display-reference)<=1.5/255.0) &&
       all(abs(display-ULA03DDisplay(rgb,compat))<=1.5/255.0)){
        applied=1u;return trial;
    }
    return rgb;
}
)DXRHLSL",
R"DXRHLSL(uint ULA03CNext(float3 p,uint count,inout uint cursor,inout uint pending){
    uint3 cell=(uint3)clamp(floor(p/128.0)+16.0,0.0,31.0);
    [loop] while(pending==0u && cursor<count){
        uint row=96u+(cursor>>8u)*96u;
        uint4 a,b,c,d,e,f;
        ULA03Mask(row+cell.x,a,b);
        ULA03Mask(row+32u+cell.y,c,d);
        ULA03Mask(row+64u+cell.z,e,f);
        uint k=(cursor>>5u)&3u;
        pending=(cursor&128u)==0u?(a[k]&c[k]&e[k]):(b[k]&d[k]&f[k]);
        cursor+=32u;
    }
    if(pending==0u)return count;
    uint index=cursor-32u+firstbitlow(pending);
    pending&=pending-1u;
    return min(index,count);
}
)DXRHLSL",
R"DXRHLSL(// Only probe lanes traverse every overlapping source. Never extend the scene loop.
uint4 ULA03EReference(float3 p,float3 n){
    uint4 extra=0;
    if(!all(isfinite(p)))return extra;
    uint count=min(gIndependentAlbedoPad.y&65535u,2048u);
    float best=0;
    uint cursor=0u,pendingBits=0u;
    [loop] for(uint i=0;i<count;i++){
        uint slot=ULA03CNext(p,count,cursor,pendingBits);
        if(slot>=count)break;
        Light l=gLights[1121u+slot];
        float3 delta=l.position-p;
        float radius=max(l.radius*max(gDynamicLightRadiusScale,.01),.01);
        if(dot(delta,delta)>=radius*radius)continue;
        bool present=false;
        [loop] for(uint j=0;j<min(gLightCount,256u);++j){
            if(j==gCameraFillIndex)continue;
            float3 d=gLights[j].position-l.position;
            if(dot(d,d)<=.0625){present=true;break;}
        }
        if(present)continue;
        extra.x++;
        float score=ULA03DWeight(l,p,n);
        uint state=5u;
        if(score>.0001){
            state=ULA03EVisibility(p,n,l.position,(gIndependentAlbedoPad.y&0x20000000u)!=0u,gShadowBias,gShadowMaxDistance);
            if(state==1u)extra.y++;
            if(state==2u)extra.z++;
        }
        if(score>best){best=score;extra.w=(slot+1u)|(state<<16u);}
    }
    return extra;
}
uint4 ULA03ADense(float3 p){
    uint4 counts=0;
    uint n=min(gIndependentAlbedoPad.y&65535u,2048u);
    uint3 cell=(uint3)clamp(floor(p/128.0)+16.0,0.0,31.0);
    [loop] for(uint base=0;base<n;base+=256u){
        uint row=96u+(base>>8u)*96u;
        uint4 x0,x1,y0,y1,z0,z1;
        ULA03Mask(row+cell.x,x0,x1);
        ULA03Mask(row+32u+cell.y,y0,y1);
        ULA03Mask(row+64u+cell.z,z0,z1);
        x0 &= y0 & z0;x1 &= y1 & z1;
        [loop] for(uint i=base;i<min(base+256u,n);++i){
            Light l=gLights[1121u+i];
            float r=max(l.radius*max(gDynamicLightRadiusScale,0.01),0.01);
            float3 delta=l.position-p;
            if(dot(delta,delta)>=r*r)continue;
            counts.x++;
            if(i>=256u)counts.y++;
            uint k=(i>>5u)&3u;
            uint word=(i&128u)==0u?x0[k]:x1[k];
            if((word&(1u<<(i&31u)))==0u)counts.z++;
            bool found=false;
            [loop] for(uint j=0;j<min(gLightCount,256u);++j){
                if(j==gCameraFillIndex)continue;
                float3 d=gLights[j].position-l.position;
                if(dot(d,d)<=0.0625){found=true;break;}
            }
            if(!found){
                if(counts.w==0u)counts.w=(i+1u)<<16u;
                counts.w++;
            }
        }
    }
    return counts;
}
        // ULA03A_END
[shader("raygeneration")]
void RayGen()
{
    if(p04Pass!=0u && p04Probe!=0u){
        uint2 lane=DispatchRaysIndex().xy;
        P04TraceSegment(lane.y*32u+lane.x);
        return;
    }
    uint2 pixel = DispatchRaysIndex().xy;
        // ULA03A_BEGIN
    bool auditPair=p04Pass>=3u && p04Pass<=5u;
    // ULA06_BEGIN
    if(p04Pass>=6u)auditPair=true;
    // ULA06_END
    uint ticket=gIndependentAlbedoPad.z;
    uint dstPair=(pixel.y*32u+pixel.x)*128u;
    // ULA05_BEGIN
    bool probeDirect=(p04Pass==3u || p04Pass==4u) && (gIndependentAlbedoPad.y&0x10000000u)!=0u;
    [branch] if(p04Pass==3u && (gIndependentAlbedoPad.y&0x20600000u)==0x20600000u && dstPair<8192u)
        ULA06Target(dstPair/128u,ticket);
    uint directOffset=73728u+80u*(dstPair/128u)+(p04Pass==4u?16u:0u);
    float3 nativeRGB=0;
    uint evidence=0;
    bool probeSpot=(gIndependentAlbedoPad.y&0x04000000u)!=0u;
    bool probeFire=(gIndependentAlbedoPad.y&0x08000000u)!=0u;
    float3 lampRGB=0;
    uint lampFace=0;
    float3 hPos=0;bool hardOK=false;
    float3 hardFace=0;
    uint runtimeBits=0,blockedKinds=0,firstOwner=0;
    float3 directDiffuse=0;
    if(probeDirect){
        if(p04Pass==3u)p04Result.Store(directOffset+44u,0u);
        p04Result.Store4(directOffset,uint4(0,0,0,ticket));
        p04Result.Store4(directOffset+48u,uint4(0,0,0,0));
    }
    // ULA05_END
    uint dstRGB=dstPair+(p04Pass==5u?112u:(p04Pass==4u?16u:0u));
    uint dstDisplay=dstPair+(p04Pass==5u?80u:64u);
    // ULA06_BEGIN
    if(p04Pass>=9u && p04Pass!=14u){
        dstRGB=167424u+32u*(dstPair/128u);
        dstDisplay=dstRGB+16u;
    }else if(p04Pass>=7u){
        dstRGB=148992u+32u*(dstPair/128u);
        dstDisplay=dstRGB+16u;
    }else if(p04Pass==6u){
        dstRGB=121344u+48u*(dstPair/128u);
        p04Result.Store4(dstRGB+32u,uint4(0,0,0,ticket));
        dstDisplay=dstRGB+16u;
    }
    // ULA06_END
    uint4 selection=uint4(0,0,0,ticket);
    if(p04Pass==3u)p04Result.Store4(dstPair+112u,selection);
    if(p04Pass>=4u)p04Result.Store4(dstDisplay,uint4(0,0,0,ticket));
    if(auditPair){
        uint seed=ticket>>1;
    // ULA06_BEGIN
    if((gIndependentAlbedoPad.y&0x400000u)!=0)seed=1;
    // ULA06_END
        uint2 offset=uint2((seed*13u)%31u,(seed*17u)%29u);
        pixel=((pixel*32u+offset+1u)*uint2(gScreenSize.xy))/uint2(1024u,576u);
    }
        // ULA03A_END
    if (pixel.x >= (uint)gScreenSize.x || pixel.y >= (uint)gScreenSize.y)
        return;

    if (gPassMode != 0)
    {
        gOutputTex[pixel] = ResolveLabPixel(pixel);
        return;
    }

    float4 albedoSample = gAlbedoTex.Load(int3(pixel, 0));
    float depthSample = gDepthTex.Load(int3(pixel, 0));
    if(p04Probe!=0u && gDebugMode==6u){
        if(pixel.y==0u && pixel.x<64u && pixel.x<p04Data.Load(60)){
            uint ptr=64u+pixel.x*32u;
            RayDesc targetRay;
            targetRay.Origin=asfloat(p04Data.Load3(ptr));
            targetRay.Direction=asfloat(p04Data.Load3(ptr+16));
            targetRay.TMin=0.0001;targetRay.TMax=0.1;
            ShadowPayload testHit;testHit.hit=0x80000000u|pixel.x;
            TraceRay(gSceneBVH,RAY_FLAG_FORCE_OPAQUE,0x7f,0,1,0,targetRay,testHit);
            p04Result.Store4((576u+pixel.x)*96u,uint4(testHit.hit==0?2u:testHit.hit+2u,p04Data.Load(ptr+12),asuint(0.05),p04Probe));
        }
        uint2 size=uint2(gScreenSize.xy);
        uint2 grid=uint2(32,18);
        uint2 cell=pixel*grid/size;
        if(all(pixel==((2u*cell+1u)*size)/(2u*grid))){
            uint seg=84480u+(P04Offset(pixel)/96u)*64u;
            p04Result.Store4(seg+32,uint4(0,0,0,0));
            p04Result.Store4(seg+48,uint4(0,0,0,0));
            float4 s=gPositionTex.Load(int3(pixel,0));
            uint raw=asuint(s.w)-0x90000000u;
            uint raster=raw<0x40000000u?1u+(raw>>19u):0u;
            float3 v=s.xyz-gCameraPos.xyz;
            float dist=length(v);
            uint state=0u;
            if(depthSample>0 && depthSample<1 && raster!=0u && dist>0.01 && isfinite(dist)){
                if((raw&0x4000u)!=0u)state=1u; // independent first-person projection
                else{
                    RayDesc query;
                    query.Origin=gCameraPos.xyz;
                    query.Direction=v/dist;
                    query.TMin=0.001;
                    query.TMax=dist+max(1.0,dist*0.002);
                    ShadowPayload probe;
                    probe.hit=0xffffffffu;
                    TraceRay(gSceneBVH,RAY_FLAG_FORCE_OPAQUE,0x7f,0,1,0,query,probe);
                    state=probe.hit==0u?2u:probe.hit+2u;
                    ShadowPayload resolved;resolved.hit=0xc0000000u;
                    TraceRay(gSceneBVH,RAY_FLAG_FORCE_NON_OPAQUE,0x7f,0,1,0,query,resolved);
                    uint dst=61440u+(P04Offset(pixel)/96u)*40u;
                    p04Result.Store(dst,resolved.hit);
                    p04Result.Store(dst+20,p04Probe);
                    p04Result.Store4(dst+24,P04LightPair(s.xyz,pixel));
                }
            }
            p04Result.Store4(P04Offset(pixel),uint4(state,raster,asuint(dist),p04Probe));
        }
    }
)DXRHLSL",
R"DXRHLSL(    uint route=0u;
    if(p04Pass==3u){
        float3 pos=gPositionTex.Load(int3(pixel,0)).xyz;
        uint4 dense=0;
        if(depthSample>0.0 && depthSample<1.0){
            route=1u;
            if(all(isfinite(pos))){dense=ULA03ADense(pos);route=2u;}
        }
        p04Result.Store4(dstPair+32u,dense);
        p04Result.Store4(dstPair+48u,uint4(ticket,route,0,0));
    }
    if (depthSample <= 0.0 || depthSample >= 1.0)
    {
        // ULA03A_BEGIN
        if(auditPair){if(p04Pass!=5u)p04Result.Store4(dstRGB,uint4(0u,0u,0u,ticket));return;}
        // ULA03A_END
        float3 background = NeedsResolvePass() ? albedoSample.rgb : ApplyOutputPost(albedoSample.rgb);
        gOutputTex[pixel] = (gDebugEffect == 8) ? 0.0 : (gIndependentAlbedo!=0?float4(P02DecodeRGB(background),0.0):float4(background, albedoSample.a));
        return;
    }

    float3 baseAlbedo = albedoSample.rgb;
    float4 positionSample = gPositionTex.Load(int3(pixel, 0));
    float3 worldPos = positionSample.xyz;
    float3 N = normalize(gNormalTex.Load(int3(pixel, 0)).xyz);
    float3 V = normalize(gCameraPos.xyz - worldPos);
    // P04B unpack begin
    uint payload=asuint(positionSample.w)-0x90000000u;
    bool tagged=payload<0x40000000u;
    uint slotId=tagged ? 1u+(payload>>19u) : 0u;
    uint semantic=(payload>>15u)&15u;
    uint packedFlags=tagged ? (((payload>>8u)&127u)|((payload&255u)<<8u))
                            : (uint)max(0.0, floor(positionSample.w + 0.5));
    // P04B unpack end
    uint fogQ = (packedFlags >> 8u) & 255u;
    packedFlags &= 255u;
    uint geoFlag = packedFlags & 3u;
    uint materialClass = (packedFlags >> 2u) & 15u;
    bool firstPersonViewModel = (packedFlags & 64u) != 0u;
    // ULA06_BEGIN
    [branch] if(p04Pass==6u && !firstPersonViewModel && geoFlag!=GEOMETRY_FLAG_UNLIT && all(isfinite(worldPos)))
        p04Result.Store4(dstRGB+32u,ULA06Reach(worldPos,ticket));
    // ULA06_END
    bool fixedFog = fogQ!=0u && gIndependentAlbedo!=0 && gDebugMode==0 && gDebugEffect==0;
    float fogT = 1.0-float(fogQ)/255.0;
    // Fully opaque atmospheric pixels already have their map-authored raster
    // color. The DXR light response must converge to the same clear color.
    if(fixedFog && fogQ==255u){
        // ULA03A_BEGIN
        if(auditPair){if(p04Pass!=5u)p04Result.Store4(dstRGB,uint4(0u,0u,0u,ticket));return;}
        // ULA03A_END
        gOutputTex[pixel]=float4(P02DecodeRGB(baseAlbedo),0.0);
        return;
    }
    // V2.7: display the actual packed material, not a guessed texture color.
    // P04B debug begin
    if(gDebugMode==6u){
        uint h=slotId*2654435761u;
        float3 tint=float3(h&255u,(h>>8u)&255u,(h>>16u)&255u)/255.0;
        gOutputTex[pixel]=float4(tagged ? 0.15+0.85*tint : float3(1,0,1),albedoSample.a);
        return;
    }
    if (gDebugMode == 5)
    {
        if(tagged)materialClass=semantic;
        // P04B debug end
        float3 c = float3(0.65, 0.05, 0.80); // missing / unknown
        if (geoFlag == GEOMETRY_FLAG_UNLIT) c = float3(1.0, 1.0, 1.0);
        else if ((!tagged && geoFlag == GEOMETRY_FLAG_METAL) || materialClass == 5u) c = float3(0.05, 0.55, 1.0);
        else if (materialClass == 2u) c = float3(0.55, 0.55, 0.55);
        else if (materialClass == 3u) c = float3(0.85, 0.18, 0.12);
        else if (materialClass == 4u) c = float3(0.65, 0.36, 0.10);
        else if (materialClass == 6u) c = float3(0.12, 0.72, 0.25);
        else if (materialClass == 7u) c = float3(1.0, 0.55, 0.12);
        else if (materialClass == 8u) c = float3(0.10, 1.0, 1.0);
        else if (materialClass == 9u) c = float3(0.80, 0.95, 1.0); // snow
        else if (materialClass == 10u) c = float3(0.05, 0.36, 0.08); // foliage
        else if (materialClass == 11u) c = float3(0.05, 0.65, 0.60); // glass
        else if (materialClass == 12u) c = float3(0.45, 0.70, 0.85); // snowy masonry
        else if (materialClass == 13u) c = float3(0.34, 0.18, 0.06); // bark
        else if (materialClass == 14u) c = float3(0.15, 0.65, 0.95); // cutout metal
        else if (materialClass == 15u) c = float3(0.85, 0.75, 0.55); // polished dielectric
        gOutputTex[pixel] = float4(c, albedoSample.a);
        return;
    }
    bool metalSurface = geoFlag == GEOMETRY_FLAG_METAL;
    // V2.3.1: opt-in split. Preserve metallic/weapon specular while removing
    // position-dependent camera diffuse and nonmetal camera highlights.
    bool independentFill = gCameraSpecular.w >= 0.5;
    bool cutoutMetal = materialClass == 14u;
    bool classifiedMetal = metalSurface || materialClass == 5u || materialClass == 8u || cutoutMetal;
    bool boundedDielectric = gCameraSpecular.w >= 2.5 && !classifiedMetal;
    float mapSpecScale = 1.0;
    float mapSpecPower = 0.0;
    if (gCameraSpecular.w >= 1.5 && !classifiedMetal)
    {
        // Keep a subdued broad response for dielectrics; no global specular disable.
        mapSpecScale = 0.12;
        mapSpecPower = 12.0;
        switch (materialClass)
        {
            case 3u: mapSpecScale = 0.18; mapSpecPower = 16.0; break;
            case 4u: mapSpecScale = 0.30; mapSpecPower = 24.0; break;
            case 6u: mapSpecScale = 0.18; mapSpecPower = 16.0; break;
            case 7u: mapSpecScale = 0.45; mapSpecPower = 32.0; break;
            case 15u: mapSpecScale = 0.35; mapSpecPower = 32.0; break; // polished dielectric; actual scene lights only
        }
    }

    // Mode 4 isolates nonmetal scene specular without affecting metal or diffuse.
    if (gCameraSpecular.w >= 3.5 && !classifiedMetal)
        mapSpecScale = 0.0;
    bool hdrPixel=false;
    bool expCandidate=false;
    float3 foggedCode=0;
    float baseDelta=0.0;
    if(route==2u)route=geoFlag==GEOMETRY_FLAG_UNLIT?3u:4u;
    // ULA06_BEGIN
    bool replaceDiffuse=false;
    float3 surfaceCode=0;
    // ULA06_END
    float3 materialAlbedo=baseAlbedo,calibratedBase=baseAlbedo;
    [branch] if(gIndependentAlbedo!=0 && geoFlag!=GEOMETRY_FLAG_UNLIT){
        float4 source=gIndependentAlbedoTex.Load(int3(pixel,0));
        float4 bake=gBakedRadianceTex.Load(int3(pixel,0));
        hdrPixel=source.a==1.0 && (bake.a==1.0||bake.a==2.0) &&
            all(isfinite(source.rgb)) && all(source.rgb>=0.0) && all(source.rgb<=1.001) &&
            all(isfinite(bake.rgb)) && all(bake.rgb>=0.0);
        bool sourceOK=source.a==1.0 && all(isfinite(source.rgb)) && all(source.rgb>=0.0) && all(source.rgb<=1.001);
        if(route>=2u)route=hdrPixel?7u:(sourceOK?6u:5u);
        // No diagnostic/terrain tags. EXP has already been composed in
        // the accepted base, so apply transmittance once, before lighting.
        if((gIndependentAlbedoPad.y&0x80000000u)!=0u && !fixedFog && sourceOK &&
           (bake.a==-1.0 || bake.a==-2.0) && all(isfinite(bake.rgb)) && all(bake.rgb>=0.0)){
            float4 layer=gAtmosphereTex.Load(int3(pixel,0));
            foggedCode=saturate(P02AcceptedLook(bake.rgb)*layer.a+layer.rgb);
            float3 err=abs(foggedCode-baseAlbedo);
            baseDelta=max(err.x,max(err.y,err.z));
            expCandidate=baseDelta<=2.0/255.0;
            if(route>=2u)route=9u;
        }
        if(hdrPixel){
            materialAlbedo=source.rgb;
            float4 atmosphere=gAtmosphereTex.Load(int3(pixel,0));
            // Exactly the accepted order: material look, then accumulated
            // pre-DXR source-alpha overlays, then the calibrated light response.
            calibratedBase=fixedFog?P02AcceptedLook(bake.rgb):saturate(P02AcceptedLook(bake.rgb)*atmosphere.a+atmosphere.rgb);
        }
    }
)DXRHLSL",
R"DXRHLSL(    float cavity = ComputeCavity(pixel, worldPos, N);
    float microShadow = lerp(0.90, 1.0, cavity);
    float3 albedo = lerp(baseAlbedo, baseAlbedo * cavity, 0.35) * microShadow;
    float ao = ComputeAmbientOcclusion(worldPos, N, pixel);
    float skyVisibility = ComputeSkyVisibility(worldPos, N, pixel);
    float3 lightingAccum = gAmbientColor.rgb * gAmbientColor.a;
    // ULA06_BEGIN
    bool runtimeProfile=(gIndependentAlbedoPad.y&0x30100000u)==0x30100000u &&
        !firstPersonViewModel && geoFlag!=GEOMETRY_FLAG_UNLIT &&
        (gShadowsEnabled==0 || gDynamicLightShadows==0);
    if(runtimeProfile && (hdrPixel || expCandidate)){
        float4 src=gIndependentAlbedoTex.Load(int3(pixel,0));
        replaceDiffuse=src.a==1 && all(isfinite(src.rgb)) && all(src.rgb>=0) && all(src.rgb<=1.001);
        if(replaceDiffuse){
            surfaceCode=P02EncodeLinearRGB(src.rgb);
            if(!fixedFog)surfaceCode*=saturate(gAtmosphereTex.Load(int3(pixel,0)).a);
        }
    }
    // ULA06_END
    float3 ambientFill = 0.0;
    float3 specularAccum = 0.0;
    float debugShadow = 1.0;
    uint pointLightBlockers = 0u;
    const float3 luminance = float3(0.2126, 0.7152, 0.0722);
    float mapLightEnergy = 0.0;
    float mapShadowLoss = 0.0;
    float pointFillEnergy = 0.0;
    float pointFillVisibility = 0.0;

    if (gSkyEnabled != 0)
    {
        float upness = saturate(N.z * 0.5 + 0.5);
        float3 classicSkyColor = float3(0.5, 0.5, 0.5) * (0.35 + 0.65 * upness);
        lightingAccum += classicSkyColor * (gSkyStrength * skyVisibility);
    }

    if (geoFlag == GEOMETRY_FLAG_SKELETAL)
        lightingAccum += 0.15;

    if (gSunEnabled != 0)
    {
        float3 L = normalize(gSunDirection.xyz);
        float ndl = (gEnableHalfLambert != 0) ? saturate((dot(N, L) + 0.25) / 1.25) : saturate(dot(N, L));
        if (ndl > 0.0)
        {
            float shadow = SunShadow(worldPos, N, pixel);
            debugShadow = min(debugShadow, shadow);
            lightingAccum += gSunColor.rgb * (gSunIntensity * ndl * shadow);
            specularAccum += ComputeSpecular(N, V, L, gSunColor.rgb, gSunIntensity, 1.0, shadow, calibratedBase, metalSurface, mapSpecPower, boundedDielectric,false) * mapSpecScale;
        }
    }

    if (gDynamicLightsEnabled != 0)
    {
        uint lightLimit = min(gLightCount, min(gMaxLights, 257u));
        // ULA03_BEGIN
        uint4 lowMask=0xffffffffu,highMask=0xffffffffu;
        uint clusterMode=gIndependentAlbedoPad.x;
        // ULA03A_BEGIN
        if(p04Pass>=4u)clusterMode=0u;
        // ULA03A_END
        if(clusterMode!=0 && all(isfinite(worldPos)) && all(isfinite(gCameraPos.xyz))){
            uint3 cell=(uint3)clamp(floor((worldPos-gCameraPos.xyz)/128.0)+16.0,0.0,31.0);
            uint4 yl,yh,zl,zh;
            ULA03Mask(cell.x,lowMask,highMask);
            ULA03Mask(32u+cell.y,yl,yh);
            ULA03Mask(64u+cell.z,zl,zh);
            lowMask &= yl & zl;
            highMask &= yh & zh;
        }
        uint remaining=0;
        // ULA03_END
        [loop]
        for (uint i = 0; i < lightLimit; ++i)
        {
            // ULA03_BEGIN
            if(clusterMode==1 && i<256u){
                [loop] while(i<256u && i<lightLimit){
                    uint wordIndex=i>>5;
                    if((i&31u)==0u)remaining=wordIndex<4u?lowMask[wordIndex&3u]:highMask[wordIndex&3u];
                    if(remaining!=0u){
                        i=(i&~31u)+(uint)firstbitlow(remaining);
                        remaining &= remaining-1u;
                        break;
                    }
                    i=(i&~31u)+32u;
                }
                if(i>=lightLimit)break;
            }
            // ULA03_END
            Light light = gLights[i];
            // ULA03_BEGIN
            if(clusterMode==2u && i<256u){
                uint k=(i>>5)&3u;
                uint maskWord=i<128u?lowMask[k]:highMask[k];
                float3 delta=worldPos-light.position;
                float support=max(light.radius*max(gDynamicLightRadiusScale,0.01),0.01);
                if((maskWord&(1u<<(i&31u)))==0u && (i==gCameraFillIndex ||
                   light.type==GL_RAYTRACING_LIGHT_TYPE_AMBIENT_FILL || dot(delta,delta)<support*support)){
)DXRHLSL",
R"DXRHLSL(                    gOutputTex[pixel]=float4(1,0,1,1);return;
                }
            }
            // ULA03_END
            float intensity = light.intensity * max(gDynamicLightIntensityScale, 0.0);
            if (light.type == GL_RAYTRACING_LIGHT_TYPE_AMBIENT_FILL)
            {
                ambientFill += light.color * intensity;
                continue;
            }

            // Keep visibility and diagnostic energy in the original units.
            float sceneGain = light.skipLegacyShadow == 0.0 ? gSceneLightGain : 1.0;
            // Apply the existing scene gain to map diffuse, not to specular in the split modes.
            float sceneSpecGain = independentFill ? 1.0 : sceneGain;
            bool splitCamera = independentFill && i == gCameraFillIndex &&
                light.type == GL_RAYTRACING_LIGHT_TYPE_POINT;
            if (splitCamera)
            {
                // No radius cutoff or normal/light-direction dependence for this diffuse term.
                // 0.4 * 8 reproduces the previously tested ambient level 3.2;
                // local map diffuse is separately strengthened in F2/F3.
                ambientFill += light.color * (intensity * 0.40);
                // Restore the exact accepted point response for opaque metal.
                // Cutout world geometry has a flat proxy normal: a point at the
                // viewer would paint a disk over the whole decorative grille.
                if (!classifiedMetal)
                    continue;
                if (cutoutMetal && !firstPersonViewModel)
                {
                    if (gEnableSpecular != 0 && gSpecularEnabled != 0 && gSpecularStrength > 0.0 && gCameraSpecular.x > 0.0)
                    {
                        float NoV = saturate(dot(N,V));
                        float3 R = reflect(-V,N);
                        float band = pow(saturate(abs(dot(R,float3(0.76249285,0.45749571,0.45749571)))),8.0);
                        float angular = (0.12+0.88*max(band,pow(1.0-NoV,3.0)))*(0.15+0.85*(1.0-NoV));
                        float3 tint = lerp(float3(0.16,0.16,0.16),saturate(calibratedBase),0.65);
                        float3 envSpec=tint*light.color*(intensity*0.40*gCameraSpecular.x*gSpecularStrength*angular);
                        float peak=max(envSpec.r,max(envSpec.g,envSpec.b));
                        specularAccum+=envSpec*min(1.0,0.22/max(peak,1e-5));
                    }
                    continue;
                }
            }
            float radius = max(light.radius * max(gDynamicLightRadiusScale, 0.01), 0.01);
    // ULA06_BEGIN
    bool arc=runtimeProfile && light.type==GL_RAYTRACING_LIGHT_TYPE_POINT &&
        light.halfWidth>0 && light.twoSided==0x40000000u && i!=gCameraFillIndex;
    if(arc && p04Pass==15u)continue;
    if(arc)intensity*=1.35;
    float nativeRadius=radius;
    bool linked=runtimeProfile && light.type==GL_RAYTRACING_LIGHT_TYPE_POINT &&
        light.halfWidth>0 && light.normal.x>0 && i!=gCameraFillIndex && p04Pass!=12u;
    if(linked && p04Pass!=13u)radius=max(radius,light.normal.x*max(gDynamicLightRadiusScale,.01));
    // ULA06_END
            float3 toCenter = light.position - worldPos;
            float distanceSq = dot(toCenter, toCenter);
            if (distanceSq >= radius * radius)
                continue;
            float dist = sqrt(distanceSq);

            if (light.type == GL_RAYTRACING_LIGHT_TYPE_POINT)
            {
                float3 L = toCenter / max(dist, 1e-5);
                float atten = saturate((radius - dist) / radius);
                atten *= atten;
    // ULA06_BEGIN
    if(linked){
        float original=saturate((nativeRadius-dist)/nativeRadius);
        atten=ULA06Falloff(original*original,distanceSq,radius,light.halfHeight>=1?.16:.22);
    }
    // ULA06_END
                float ndl = saturate((dot(N, L) + 0.35) / 1.35);
                float shadow = 1.0;
                // An eye-mounted emitter can be inside the local player's head.
                // Other lights still trace the player's world-model shadow.
                uint mask = (i == gCameraFillIndex) ? 0x7Fu : 0xFFu;
                float rawVisibility=-1;
                if (ndl > 0.0001 && atten > 0.0)
                    shadow = PointLightShadow(worldPos, N, light, toCenter, dist, pixel, mask, pointLightBlockers,rawVisibility);
    // ULA06_BEGIN
    bool spotPoint=light.halfHeight>0 && light.halfHeight<1;
    bool flamePoint=light.halfHeight<0 || (spotPoint && light.twoSided!=0);
    if(runtimeProfile && light.halfWidth>0 && i!=gCameraFillIndex){
        if(spotPoint && probeSpot && p04Pass!=16u)
            atten*=ULA06Cone(dot(-L,light.axisV),light.halfHeight,flamePoint);
        if(flamePoint && p04Pass!=17u)
            intensity*=1+ULA06Pulse(spotPoint?float(light.twoSided):-light.halfHeight,gCameraPos.w);
    }
    if(p04Pass==3u && light.halfWidth>0 && !firstPersonViewModel && geoFlag!=GEOMETRY_FLAG_UNLIT){
        uint group=light.halfHeight>=1?1u:flamePoint?2u:0u;
        blockedKinds|=group<<5;
        if(ndl>0 && atten>0 && intensity>0)blockedKinds|=group<<7;
    }
    bool isolate=(arc && p04Pass==14u) || (p04Pass==7u && light.halfHeight>=1) || (p04Pass==8u && flamePoint);
    bool hard=p04Pass!=6u && (p04Pass<12u || p04Pass>=14u) && !isolate && (gIndependentAlbedoPad.y&0x30100000u)==0x30100000u &&
        (light.halfWidth>0 || (light.skipLegacyShadow==0 && light.persistant==0 && all(light.color>=0) && any(light.color>0))) &&
        i!=gCameraFillIndex && !firstPersonViewModel && geoFlag!=GEOMETRY_FLAG_UNLIT &&
        (gShadowsEnabled==0 || gDynamicLightShadows==0);
    [branch] if(hard && ndl>0 && atten>0 && intensity>0)
    {
        shadow=ULA06Runtime(pixel,positionSample,N,light.position,geoFlag,hardFace,runtimeBits);
        float gain=ULA06Gain(arc?18u:light.halfHeight>=1?6u:flamePoint?12u:0u);
        // A fully occluded direct term cannot lose more than its full energy.
        shadow=lerp(1,shadow,saturate(gain));
    }
    // ULA06_END
                debugShadow = min(debugShadow, shadow);
)DXRHLSL",
R"DXRHLSL(                float pointWeight = intensity * atten * ndl;
                if (!splitCamera){
                    // ULA05_BEGIN
                    // Native diffuse.
                    // Passes 4 and 6 share submitted color.
                    bool nativePoint=(gIndependentAlbedoPad.y&0x10000000u)!=0u &&
                        i!=gCameraFillIndex && light.halfWidth>0.0;
                    float3 submittedRGB=light.color;
                    if(nativePoint && p04Pass!=4u && p04Pass<6u)light.color=light.axisU;
                    else if(nativePoint && probeFire && light.halfHeight<0.0)light.color*=light.axisV;
                    bool spot=nativePoint && probeSpot && light.halfHeight>0 && light.halfHeight<1;
                    if(spot){
                        float outer=light.halfHeight;
                        float inner=lerp(outer,1.0,0.36);
                        float cosine=dot(-L,light.axisV);
                        float cone=smoothstep(outer,inner,cosine);
                        if(p04Pass==4u || p04Pass>=6u){
                            float t=saturate((dot(-toCenter,light.axisV)/max(dist,1e-5)-outer)/(inner-outer));
                            cone=t*t*(3-2*t);
                            evidence|=cosine>outer?3u:1u;
                        }
                        light.color*=lerp(0.98,1.0,cone);
                    }
                    if(probeDirect && p04Pass==4u && !probeSpot && probeFire && nativePoint && light.halfHeight<0)
                        evidence|=1u;
                    // ULA05_END
                    float3 contribution=light.color*(pointWeight*shadow*sceneGain);
                    // ULA06_BEGIN
                    // Reuse the emitter once. Its reflected diffuse must not
                    // be multiplied by the static lighting of the receiver.
                    if(nativePoint && replaceDiffuse)directDiffuse+=contribution;
                    else
                    // ULA06_END
                    lightingAccum+=contribution;
                    // ULA05_BEGIN
                    // Only tagged direct lights. The full pass bypasses the grid.
                    light.color=submittedRGB;
                    if(hard && shadow==0 && pointWeight>0 && any(submittedRGB>0)){
                        [branch] if(p04Pass==3u && geoFlag==GEOMETRY_FLAG_SKELETAL && !(blockedKinds&4096u)){
                            float bias=clamp(max(max(abs(worldPos.x),abs(worldPos.y)),abs(worldPos.z))*1.e-6,.012,.05);
                            float3 origin=worldPos+hardFace*bias;
                            float3 v=light.position-origin;
                            blockedKinds|=ULA06Witness(worldPos,origin,normalize(v),length(v)-bias,false);
                        }
                        uint owner=uint(light.halfWidth);
                        blockedKinds|=owner>2048u && owner<=4096u?2u:
                            (light.halfHeight>=1?4u:flamePoint?8u:16u);
                    }
                    if(probeDirect && nativePoint){
                        if(p04Pass==3u && !any(nativeRGB) && any(contribution>0.0))
                        {
                            hPos=light.position;hardOK=true;
                            firstOwner=(uint)light.halfWidth;
                            p04Result.Store3(directOffset+32u,asuint(contribution));
                        }
                        nativeRGB+=contribution;
                        // Event tickets reuse the same fenced RGB pair.
                        bool events=(gIndependentAlbedoPad.y&0x01000000u)!=0u;
                        bool impact=(gIndependentAlbedoPad.y&0x00800000u)!=0u;
                        if(impact ? light.halfWidth>4864.0 : (events ? light.halfWidth>2048.0 : (probeSpot ? spot : (probeFire ? light.halfHeight<0.0 : light.halfHeight>0.0)))){
                            if(!lampFace && any(contribution>0.0))lampFace=(events||spot)?(uint)light.halfWidth:(uint)abs(light.halfHeight);
                            lampRGB+=contribution;
                        }
                    }
                    // ULA05_END

                }
                if (light.skipLegacyShadow == 0.0)
                {
                    float energy = dot(max(light.color * pointWeight, 0.0), luminance);
                    mapLightEnergy += energy;
    // ULA06_BEGIN
    if(!hard)
    // ULA06_END
                    mapShadowLoss += energy * (1.0 - shadow);
                }
                else if (gDebugEffect == 8 && i == gCameraFillIndex)
                {
                    pointFillEnergy = dot(max(light.color * pointWeight, 0.0), luminance);
                    pointFillVisibility = shadow;
                }
                // Only the auxiliary point fill has independent specular controls.
)DXRHLSL",
R"DXRHLSL(                // Diffuse, map light energy, visibility and scene-light specular are unchanged.
                bool cameraFill = (i == gCameraFillIndex);
                float cameraScale = cameraFill ? gCameraSpecular.x : mapSpecScale;
                float cameraPower = cameraFill ? gCameraSpecular.y : mapSpecPower;
                if (cameraFill && gCameraSpecular.z > 0.5)
                {
                    // CPU material classes 1..8. Unknowns are conservative; skeletal bits remain independent.
                    float strength = 0.15;
                    float power = 12.0;
                    switch (materialClass)
                    {
                        case 3u: strength = 0.20; power = 16.0; break; // brick
                        case 4u: strength = 0.35; power = 24.0; break; // wood
                        case 5u: case 8u: case 14u: strength = 1.0; power = 48.0; break; // metal / weapon / cutout metal
                        case 6u: strength = 0.20; power = 16.0; break; // fabric
                        case 7u: strength = 0.50; power = 32.0; break; // leather
                        default:
                            if (geoFlag == GEOMETRY_FLAG_SKELETAL) { strength = 0.20; power = 16.0; }
                            break;
                    }
                    if (geoFlag == GEOMETRY_FLAG_METAL) { strength = 1.0; power = 48.0; }
                    cameraScale *= strength;
                    cameraPower = power;
                }
                if (cameraScale > 0.0)
                    specularAccum += ComputeSpecular(N, V, L, light.color, intensity * sceneSpecGain, atten, shadow, calibratedBase, metalSurface, cameraPower, boundedDielectric && !cameraFill,false) * cameraScale;
            }
            else if (light.type == GL_RAYTRACING_LIGHT_TYPE_RECT)
            {
                float atten = saturate((radius - dist) / radius);
                atten = atten * atten * atten * atten;
                float shadow = (atten > 0.0) ? RectLightShadow(worldPos, N, light, pixel) : 1.0;
                debugShadow = min(debugShadow, shadow);

                uint lightSamples = clamp(light.samples, 1u, 16u);
                float3 rectDiffuseAccum = 0.0;
                float3 rectSpecAccum = 0.0;
                float seed = SamplingSeed(pixel, worldPos + light.position);
                [loop]
                for (uint sampleIndex = 0; sampleIndex < lightSamples; ++sampleIndex)
                {
                    float2 xi = (lightSamples == 1) ? float2(0.5, 0.5) : Hammersley2D(sampleIndex, lightSamples, seed);
                    float2 uv = xi * 2.0 - 1.0;
                    float3 samplePos = light.position + light.axisU * (uv.x * light.halfWidth) + light.axisV * (uv.y * light.halfHeight);
                    float3 sampleVec = samplePos - worldPos;
                    float sampleDist = length(sampleVec);
                    float3 L = sampleVec / max(sampleDist, 1e-5);
                    float ndl = saturate(dot(N, L));
                    float face = (light.twoSided != 0) ? abs(dot(light.normal, -L)) : saturate(dot(light.normal, -L));
                    rectDiffuseAccum += light.color * (intensity * ndl * face);
                    rectSpecAccum += ComputeSpecular(N, V, L, light.color, intensity * face, 1.0, 1.0, calibratedBase, metalSurface, mapSpecPower, boundedDielectric,false) * mapSpecScale;
                }
                rectDiffuseAccum /= (float)lightSamples;
                rectSpecAccum /= (float)lightSamples;
                float3 rectDiffuse = rectDiffuseAccum * atten;
                float3 shadowedDiffuse = clamp(rectDiffuse * shadow, 0.0, 4.0);
                lightingAccum += shadowedDiffuse * sceneGain;
                if (light.skipLegacyShadow == 0.0)
                {
                    float3 unshadowedDiffuse = clamp(rectDiffuse, 0.0, 4.0);
                    mapLightEnergy += dot(unshadowedDiffuse, luminance);
                    mapShadowLoss += dot(max(unshadowedDiffuse - shadowedDiffuse, 0.0), luminance);
                }
                specularAccum += rectSpecAccum * atten * shadow * sceneSpecGain;
            }
        }
    }

)DXRHLSL",
R"DXRHLSL(    float ambientEnergy = dot(max(gAmbientColor.rgb * gAmbientColor.a, 0.0), luminance);
    // ULA05_BEGIN
    if(probeDirect){
        // Only sparse full-loop lanes. A clear TLAS ray is not proof of a sky hit.
        if(p04Pass==4u && (gIndependentAlbedoPad.y&0x02000000u)!=0u &&
           !firstPersonViewModel && geoFlag!=GEOMETRY_FLAG_UNLIT && all(isfinite(worldPos)) && dot(N,gSunDirection.xyz)>0){
            float3 origin=worldPos+N*max(gShadowBias,0.002);
            evidence|=ULA05Solar(origin,N);
        }
        [branch] if(p04Pass==3u && hardOK && !firstPersonViewModel && geoFlag!=GEOMETRY_FLAG_UNLIT &&
                    (gIndependentAlbedoPad.y&0x20400000u)==0x20400000u)
            evidence=ULA06Hard(worldPos,N,hPos);
        if(p04Pass==3u)lampFace|=runtimeBits<<27;
        lampFace|=evidence<<18;
        p04Result.Store4(directOffset,uint4(asuint(nativeRGB),ticket));
        p04Result.Store4(directOffset+48u,uint4(asuint(lampRGB),lampFace));
    }
    // ULA05_END
    float3 mapVisibility = 1.0 - saturate(mapShadowLoss / max(mapLightEnergy + ambientEnergy, 0.001));
    if (gDebugEffect == 8)
    {
        // Raw diagnostic channels. Zero energy identifies a pixel with no coverage.
        float ambientFillEnergy = dot(max(ambientFill, 0.0), luminance);
        float fillEnergy = pointFillEnergy + ambientFillEnergy;
        float fillVisibility = (ambientFillEnergy > 0.0) ? mapVisibility.x : pointFillVisibility;
        float shadowMask = (mapLightEnergy > 0.0) ? saturate(1.0 - mapShadowLoss / mapLightEnergy) : 0.0;
        gOutputTex[pixel] = float4(mapLightEnergy / (1.0 + mapLightEnergy), shadowMask,
                                  fillEnergy / (1.0 + fillEnergy), fillVisibility);
        return;
    }
    [branch] if(p04Pass==5u)p04Result.Store4(dstPair+96u,ULA03EReference(worldPos,N));
    float exchange=1.0;
    [branch] if(p04Pass!=5u && (gIndependentAlbedoPad.y&0x40000000u)!=0u && geoFlag!=GEOMETRY_FLAG_UNLIT &&
        (auditPair || ((hdrPixel || expCandidate) && !firstPersonViewModel))){
        float best;
        selection.x=ULA03DPick(worldPos,N,best);
        if(selection.x!=0u){
            if(!hdrPixel && !expCandidate)selection.y=3u;
            else if(firstPersonViewModel)selection.y=4u;
            else if(best<=.0001)selection.y=5u;
            else {
                selection.y=ULA03EVisibility(worldPos,N,gLights[1120u+selection.x].position,
                    (gIndependentAlbedoPad.y&0x20000000u)!=0u,gShadowBias,gShadowMaxDistance);
                exchange=ULA03EFactor(selection.y,best,mapLightEnergy+ambientEnergy,mapVisibility.x);
            }
        }
        if(p04Pass==3u)p04Result.Store4(dstPair+112u,selection);
    }
    // Fill brightens the existing shading and uses the map's RT visibility.
    // A camera-relative emitter must not produce its own moving shadows here.
    lightingAccum += ambientFill * mapVisibility;
    lightingAccum *= ao;
    specularAccum *= lerp(1.0, ao, 0.5);
    if (geoFlag == GEOMETRY_FLAG_SKELETAL)
    {
        lightingAccum *= 1.05;
        specularAccum *= 1.05;
    }
    // ULA06_BEGIN
    // The calibrated composition takes its additive reflected term here,
    // after specular AO. Apply diffuse cavity and AO exactly once.
    if(replaceDiffuse){
        specularAccum+=surfaceCode*directDiffuse*(lerp(1.0,cavity,.35)*microShadow*ao*
            (geoFlag==GEOMETRY_FLAG_SKELETAL?1.05:1.0));
    }
    // Tagged opaque animated surfaces can lack an independent texture
    // companion. Use only their own raster response as a conservative
    // proxy. No fallback for glass, cutouts, fog layers or the view gun.
    bool modelProxy=false;
    [branch] if(runtimeProfile && !replaceDiffuse && tagged && !fixedFog &&
                gIndependentAlbedo!=0 && (geoFlag==GEOMETRY_FLAG_SKELETAL || geoFlag==GEOMETRY_FLAG_METAL) &&
                (gIndependentAlbedoPad.y&0x02010000u) && gSunEnabled==0)
        modelProxy=ULA06ProxySurface(semantic,materialClass,baseAlbedo,gAtmosphereTex.Load(int3(pixel,0)));
    if(modelProxy){surfaceCode=baseAlbedo;blockedKinds|=16384u;}
    if(replaceDiffuse || modelProxy){
        float cosine=saturate(dot(N,gSunDirection.xyz));
        [branch] if(p04Pass!=6u && (p04Pass<12u || p04Pass>=14u) && (gIndependentAlbedoPad.y&0x02000000u) &&
                    gSunEnabled==0 && cosine>0 && all(mapVisibility==1) && all(isfinite(worldPos))){
            if(!any(hardFace))hardFace=ULA06Normal(int2(pixel),positionSample,N);
            [branch] if(ULA06SunBlocked(worldPos,hardFace,gSunDirection.xyz)){
                // Limit removal independently per channel. A warm sun
                // must not remove the same fraction of cool indirect light.
                float3 predicted=surfaceCode*gSunColor.rgb*cosine;
                float3 baseline=expCandidate?foggedCode:calibratedBase;
                float3 share=clamp(predicted/max(baseline,1.0/255.0),0,.6);
                mapVisibility=1.0-share;
                if(any(share>0))blockedKinds|=1u;
                if(modelProxy)blockedKinds|=32768u;
                [branch] if(p04Pass==3u && geoFlag==GEOMETRY_FLAG_SKELETAL){
                    float bias=clamp(max(max(abs(worldPos.x),abs(worldPos.y)),abs(worldPos.z))*1.e-6,.012,.05);
                    blockedKinds|=ULA06Witness(worldPos,worldPos+hardFace*bias,gSunDirection.xyz,131072,true);
                }
            }
        }
        [branch] if((p04Pass<12u || p04Pass>=14u) && (hdrPixel || !fixedFog || modelProxy) &&
            (gIndependentAlbedoPad.y&0x10000u) && exchange==1 && all(mapVisibility==1) &&
            all(abs(worldPos)<66000)){
            float3 baseCode=expCandidate?foggedCode:calibratedBase;
            float3 luma=float3(.2126,.7152,.0722);
            float lit=dot(baseCode,luma)/max(.05,dot(surfaceCode,luma));
            float spare=replaceDiffuse?smoothstep(.45,1.0,lit):0;
            mapVisibility=1-ULA06Local(worldPos,N,int2(pixel),positionSample,hardFace,spare,blockedKinds);
        }
    }
    if(p04Pass==3u && probeDirect)
        p04Result.Store(directOffset+44u,firstOwner|(blockedKinds<<16));
    // ULA06_END
    float3 reflection = ComputeReflection(worldPos, N, V, pixel);
    float3 gi = ComputeGI(worldPos, N, materialAlbedo, pixel);
)DXRHLSL",
R"DXRHLSL(
    // Match the accepted specular response and bound the display change.
    // The calibrated path is selected only after comparing both outputs.
    if(expCandidate){
        float3 radiance=P02CalibratedRadiance(foggedCode,lightingAccum,specularAccum,
            lerp(1.0,cavity,0.35)*microShadow,mapVisibility,gLegacyBlend);
        float3 rt=max(albedo*lightingAccum+specularAccum+reflection+gi,baseAlbedo*0.15);
        float3 reference=lerp(rt,baseAlbedo*mapVisibility,saturate(gLegacyBlend))*max(gExposure,0.001);
        // Compare what the FP16 target and the accepted fallback actually resolve.
        float3 rounded=f16tof32(f32tof16(clamp(radiance,0.0,65504.0)));
        float3 oldLinear=f16tof32(f32tof16(min(P02DecodeRGB(reference),65504.0)));
        float3 target=saturate(ApplyOutputPost(P02EncodeLinearRGB(oldLinear)));
        float3 resolved=P02HDRToSDR(rounded);
        float3 err=abs(resolved-target);
        float delta=max(err.x,max(err.y,err.z));
        // Preserve the FP16 radiance. When the shoulder alone changes the look,
        // compare the original transfer instead. Neither error budget changes.
        bool compatible=delta>1.5/255.0;
        [branch] if(compatible){
            resolved=saturate(ApplyOutputPost(P02EncodeLinearRGB(rounded)));
            err=abs(resolved-target);
            delta=max(err.x,max(err.y,err.z));
        }
        bool reconstructed=false;
        [branch] if(delta>1.5/255.0 && all(isfinite(radiance)) && all(radiance<=65504.0)){
            // Retain a quarter of the reconstructed base after raster quantization.
            // Match the original cavity order and include GI/reflection exactly once.
            float3 corrected=lerp(foggedCode,baseAlbedo,.75);
            float3 local=lerp(corrected,corrected*cavity,.35)*microShadow;
            float3 rt2=max(local*lightingAccum+specularAccum+reflection+gi,corrected*.15);
            radiance=P02DecodeRGB(lerp(rt2,corrected*mapVisibility,saturate(gLegacyBlend))*max(gExposure,.001));
            resolved=ULA03DDisplay(radiance,true);
            err=abs(resolved-target);
            delta=max(err.x,max(err.y,err.z));
            compatible=true;reconstructed=true;
        }
        if(all(isfinite(radiance)) && all(radiance<=65504.0) && delta<=1.5/255.0){
            [branch] if(exchange!=1.0){
                radiance=ULA03DApply(radiance,exchange,compatible,target,selection.z);
                resolved=ULA03DDisplay(radiance,compatible);
                err=abs(resolved-target);delta=max(err.x,max(err.y,err.z));
                if(p04Pass==3u)p04Result.Store4(dstPair+112u,selection);
            }
            if(p04Pass>=4u)p04Result.Store4(dstDisplay,uint4(asuint(resolved),ticket|1u));
            if(auditPair){
                if(p04Pass!=5u)p04Result.Store4(dstRGB,uint4(asuint(radiance),ticket|1u));
                if(p04Pass==3u && route>=2u)
                    p04Result.Store4(dstPair+48u,uint4(ticket,reconstructed?11u:(compatible?10u:8u),asuint(baseDelta),asuint(delta)));
            }else gOutputTex[pixel]=float4(radiance,compatible?3.0:1.0);
            return;
        }
    }
    if(p04Pass==3u)p04Result.Store4(dstPair+48u,uint4(ticket,route,asuint(baseDelta),0u));
    // ULA08A_AUDIT_BEGIN
    [branch] if(p04Pass==3u && route==5u){
        float4 rawSource=gIndependentAlbedoTex.Load(int3(pixel,0));
        float tagBake=gBakedRadianceTex.Load(int3(pixel,0)).a;
        uint cause=0u;
        if(rawSource.a<=-33.0 && rawSource.a>=-57.0 && floor(rawSource.a)==rawSource.a){
            cause=uint(-32.0-rawSource.a);
            rawSource.a=0.0;
        }
        p04Result.Store(dstPair+56u,asuint(float((slotId<<5u)|cause)));
        uint why=!all(isfinite(rawSource))?4u:
            rawSource.a==0.0?1u:(rawSource.a>0.0 && rawSource.a<1.0)?2u:
            rawSource.a!=1.0?3u:any(rawSource.rgb<0.0)?5u:any(rawSource.rgb>1.001)?6u:7u;
        uint evidenceWord=4096u|why|(materialClass<<3u)|(geoFlag<<7u)|
            (firstPersonViewModel?512u:0u)|(fixedFog?1024u:0u)|
            ((abs(tagBake)==1.0 || abs(tagBake)==2.0)?2048u:0u);
        p04Result.Store(dstPair+60u,asuint(float(evidenceWord)));
    }
    // ULA08A_AUDIT_END
        // ULA03A_BEGIN
        if(auditPair && !hdrPixel)if(p04Pass!=5u)p04Result.Store4(dstRGB,uint4(0u,0u,0u,ticket));
        // ULA03A_END
)DXRHLSL",
R"DXRHLSL(    float3 finalColor;
    if (geoFlag == GEOMETRY_FLAG_UNLIT)
    {
        finalColor = baseAlbedo;
    }
    else
    {
        if(hdrPixel){
            float cavityFactor=lerp(1.0,cavity,0.35)*microShadow;
            float3 radiance=P02CalibratedRadiance(calibratedBase,lightingAccum,
                specularAccum,cavityFactor,mapVisibility,gLegacyBlend);
            if(exchange!=1.0 && all(isfinite(radiance)) && all(radiance<=65504.0)){
                radiance=ULA03DApply(radiance,exchange,false,ULA03DDisplay(radiance,false),selection.z);
                if(p04Pass==3u)p04Result.Store4(dstPair+112u,selection);
            }
        // ULA03A_BEGIN
            if(auditPair){
                if(p04Pass!=5u)p04Result.Store4(dstRGB,uint4(asuint(radiance),ticket|1u));
                if(p04Pass>=4u){
                    float3 outRGB=P02HDRToSDR(f16tof32(f32tof16(clamp(radiance,0.0,65504.0))));
                    if(fixedFog){
                        float4 layer=gAtmosphereTex.Load(int3(pixel,0));
                        outRGB=saturate(outRGB*layer.a+layer.rgb);
                    }
                    p04Result.Store4(dstDisplay,uint4(asuint(outRGB),ticket|1u));
                }
                return;
            }
        // ULA03A_END
            // GI/reflection/sun/sky are gated until their own overlap contract.
            if(all(isfinite(radiance))){
                gOutputTex[pixel]=float4(clamp(radiance,0.0,65504.0),fixedFog?2.0:1.0);
                return;
            }
            // A nonfinite candidate must never pollute the linear target.
            // Recompute via the reference baked color; unsafe extreme data
            // receives no auxiliary specular in this exceptional path.
            gOutputTex[pixel]=float4(P02DecodeRGB(baseAlbedo),0.0);
            return;
        }
        float3 diffuse = albedo * lightingAccum;
        float3 rtLitColor = diffuse + specularAccum + reflection + gi;
        rtLitColor = max(rtLitColor, baseAlbedo * 0.15);
        // Preserve the original blend ratio and the already-shadowed RT term.
        // Apply only the local map-light occlusion to the baked contribution.
        float3 legacyColor = baseAlbedo;
        if (gDebugEffect != 7)
            legacyColor *= mapVisibility;
        finalColor = lerp(rtLitColor, legacyColor, saturate(gLegacyBlend));
        finalColor *= max(gExposure, 0.001);

        if (gDebugMode == 1)
            finalColor = rtLitColor;
        else if (gDebugMode == 2)
            finalColor = (ao * skyVisibility).xxx;
        else if (gDebugMode == 3)
            finalColor = baseAlbedo;
        else if (gDebugMode == 4)
            finalColor = lightingAccum / (1.0 + lightingAccum);

        if (gDebugEffect == 1)
            finalColor = debugShadow.xxx;
        else if (gDebugEffect == 2)
            finalColor = ao.xxx;
        else if (gDebugEffect == 3)
            finalColor = (gSunEnabled != 0 ? gSunColor.rgb * gSunIntensity : 0.0);
        else if (gDebugEffect == 4)
            finalColor = reflection;
        else if (gDebugEffect == 5)
            finalColor = gi;
        else if (gDebugEffect == 6)
            finalColor = (pointLightBlockers & 32u) != 0u ? float3(1.0,0.1,0.65) : (pointLightBlockers & 16u) != 0u ? float3(1.0,0.5,0.0) : float3((pointLightBlockers & 2u) != 0u,
                                (pointLightBlockers & 4u) != 0u,
                                (pointLightBlockers & 1u) != 0u);
    }

    // Unsupported material/overlay composition has no trusted unfogged base.
    // Keep its original raster fog and attenuate only the DXR residual.
    if(fixedFog && geoFlag!=GEOMETRY_FLAG_UNLIT)
        finalColor=lerp(baseAlbedo,finalColor,fogT);
    if (!NeedsResolvePass())
        finalColor = ApplyOutputPost(finalColor);
    if(auditPair){
        if(p04Pass>=4u && geoFlag!=GEOMETRY_FLAG_UNLIT){
            float3 raw=f16tof32(f32tof16(min(P02DecodeRGB(finalColor),65504.0)));
            float3 outRGB=gIndependentAlbedo!=0?saturate(ApplyOutputPost(P02EncodeLinearRGB(raw))):saturate(finalColor);
            p04Result.Store4(dstDisplay,uint4(asuint(outRGB),ticket|1u));
        }
        return;
    }
    gOutputTex[pixel] = gIndependentAlbedo!=0?float4(min(P02DecodeRGB(finalColor),65504.0),0.0):float4(finalColor, albedoSample.a);
})DXRHLSL",
};

static std::string glRaytracingBuildLightingHlslSource()
{
	std::string source;
	size_t totalSize = 0;
	for (size_t i = 0; i < _countof(g_glRaytracingLightingHlslParts); ++i)
		totalSize += strlen(g_glRaytracingLightingHlslParts[i]);
	source.reserve(totalSize);
	for (size_t i = 0; i < _countof(g_glRaytracingLightingHlslParts); ++i)
		source.append(g_glRaytracingLightingHlslParts[i]);
	return source;
}

static ComPtr<IDxcBlob> glRaytracingLightingCompileLibrary(const char* src, size_t srcSize)
{
	QD3D12CpuTimer timer("cpu_shader_compile_ms");
	ComPtr<IDxcUtils> utils;
	ComPtr<IDxcCompiler3> compiler;
	ComPtr<IDxcIncludeHandler> includeHandler;

	HRESULT hr = DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&utils));
	if (FAILED(hr))
	{
		glRaytracingFatal("DxcCreateInstance utils failed 0x%08X", (unsigned)hr);
		return nullptr;
	}

	hr = DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler));
	if (FAILED(hr))
	{
		glRaytracingFatal("DxcCreateInstance compiler failed 0x%08X", (unsigned)hr);
		return nullptr;
	}

	hr = utils->CreateDefaultIncludeHandler(&includeHandler);
	if (FAILED(hr))
	{
		glRaytracingFatal("CreateDefaultIncludeHandler failed 0x%08X", (unsigned)hr);
		return nullptr;
	}

	DxcBuffer source = {};
	source.Ptr = src;
	source.Size = srcSize;
	source.Encoding = DXC_CP_UTF8;

	const wchar_t* args[] =
	{
		L"-T", L"lib_6_3",
		L"-Zi",
		L"-Qembed_debug",
		L"-O3",
		L"-all_resources_bound"
	};

	ComPtr<IDxcResult> result;
	hr = compiler->Compile(&source, args, _countof(args), includeHandler.Get(), IID_PPV_ARGS(&result));
	if (FAILED(hr))
	{
		glRaytracingFatal("DXC compile failed 0x%08X", (unsigned)hr);
		return nullptr;
	}

	ComPtr<IDxcBlobUtf8> errors;
	result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr);
	if (errors && errors->GetStringLength() > 0)
	{
		OutputDebugStringA(errors->GetStringPointer());
		OutputDebugStringA("\n");
	}

	HRESULT status = S_OK;
	result->GetStatus(&status);
	if (FAILED(status))
	{
		glRaytracingFatal("DXIL compile status failed 0x%08X", (unsigned)status);
		return nullptr;
	}

	ComPtr<IDxcBlob> dxil;
	result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&dxil), nullptr);
	return dxil;
}


static std::string glRaytracingBuildP02ComputeResolveSource(const std::string& source)
{
    std::string result;
    auto appendRange=[&](const char* begin,const char* end)->bool{
        const auto a=source.find(begin);
        if(a==std::string::npos)return false;
        const auto b=source.find(end,a+1);
        if(b==std::string::npos)return false;
        result.append(source,a,b-a);
        return true;
    };
    if(!appendRange("cbuffer LightingCB : register(b0)","StructuredBuffer<Light> gLights"))return {};
    result+="Texture2D<float4> gAlbedoTex : register(t1);\n"
            "Texture2D<float4> gRawLightingTex : register(t6);\n"
            "Texture2D<float4> gAtmosphereTex : register(t10);\n"
            "RWTexture2D<float4> gOutputTex : register(u0);\n";
    if(!appendRange("float3 ApplyOutputPost(float3 color)","bool NeedsResolvePass()") ||
       !appendRange("float P02EncodeLinear(float x)","float P02DecodeCode(float x)") ||
       !appendRange("float3 P02HDRToSDR(float3 radiance)","float centerDepth = gDepthTex.Load"))return {};
    result+="return float4(0,0,0,0);\n}\n"
            "[numthreads(8,8,1)]\n"
            "void P02ComputeResolve(uint3 tid : SV_DispatchThreadID) {\n"
            "  if(tid.x < (uint)gScreenSize.x && tid.y < (uint)gScreenSize.y)\n"
            "    gOutputTex[tid.xy] = ResolveLabPixel(tid.xy);\n"
            "}\n";
    return result;
}

static bool glRaytracingLightingCreateP02ComputeResolve()
{
    auto& lighting=g_glRaytracingLighting;
    const auto sourceText=glRaytracingBuildP02ComputeResolveSource(glRaytracingBuildLightingHlslSource());
    if(sourceText.empty()){Com_Printf("P02B6E1_COMPUTE_PSO status=unavailable reason=source_contract\n");return false;}
    ComPtr<IDxcCompiler3> compiler;
    HRESULT hr=DxcCreateInstance(CLSID_DxcCompiler,IID_PPV_ARGS(&compiler));
    if(FAILED(hr)){Com_Printf("P02B6E1_COMPUTE_PSO status=unavailable reason=compiler hr=0x%08X\n",(unsigned)hr);return false;}
    DxcBuffer source={};source.Ptr=sourceText.data();source.Size=sourceText.size();source.Encoding=DXC_CP_UTF8;
    const wchar_t* args[]={L"-T",L"cs_6_0",L"-E",L"P02ComputeResolve",L"-O3",L"-all_resources_bound"};
    ComPtr<IDxcResult> result;
    hr=compiler->Compile(&source,args,_countof(args),nullptr,IID_PPV_ARGS(&result));
    if(FAILED(hr)||!result){Com_Printf("P02B6E1_COMPUTE_PSO status=unavailable reason=compile_call hr=0x%08X\n",(unsigned)hr);return false;}
    HRESULT status=E_FAIL;
    if(FAILED(result->GetStatus(&status))||FAILED(status)){
        ComPtr<IDxcBlobUtf8> errors;result->GetOutput(DXC_OUT_ERRORS,IID_PPV_ARGS(&errors),nullptr);
        Com_Printf("P02B6E1_COMPUTE_PSO status=unavailable reason=compile_status hr=0x%08X errors=%s\n",(unsigned)status,errors?errors->GetStringPointer():"none");return false;
    }
    ComPtr<IDxcBlob> blob;
    if(FAILED(result->GetOutput(DXC_OUT_OBJECT,IID_PPV_ARGS(&blob),nullptr))||!blob){Com_Printf("P02B6E1_COMPUTE_PSO status=unavailable reason=object\n");return false;}
    D3D12_COMPUTE_PIPELINE_STATE_DESC desc={};
    desc.pRootSignature=lighting.globalRootSig.Get();
    desc.CS.pShaderBytecode=blob->GetBufferPointer();desc.CS.BytecodeLength=blob->GetBufferSize();
    hr=g_glRaytracingCmd.device->CreateComputePipelineState(&desc,IID_PPV_ARGS(&lighting.p02ComputeResolvePSO));
    if(FAILED(hr)){Com_Printf("P02B6E1_COMPUTE_PSO status=unavailable reason=pso hr=0x%08X\n",(unsigned)hr);return false;}
    if (QD3D12_P01Enabled()) Com_Printf("P02B6E1_COMPUTE_PSO status=ready threads=8x8 shared_hdr_math=1\n");
    return true;
}

static int glRaytracingLightingCreateDescriptorHeap(void)
{
	D3D12_DESCRIPTOR_HEAP_DESC hd = {};
	hd.NumDescriptors = GL_RAYTRACING_LAB_DESCRIPTORS_PER_PASS * GL_RAYTRACING_LAB_PASS_COUNT+2048;
	hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;

	GLR_CHECK(g_glRaytracingCmd.device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&g_glRaytracingLighting.descriptorHeap)));
	g_glRaytracingLighting.descriptorStride =
		g_glRaytracingCmd.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    for(unsigned n=0;n<2048;n++)P04DNull(n);
    return 1;
}

static int glRaytracingLightingCreateRootSignatures(void)
{
	{
		D3D12_DESCRIPTOR_RANGE ranges[2] = {};

		ranges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
		ranges[0].NumDescriptors = 11;
		ranges[0].BaseShaderRegister = 0;
		ranges[0].RegisterSpace = 0;
		ranges[0].OffsetInDescriptorsFromTableStart = 0;

		ranges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
		ranges[1].NumDescriptors = 1;
		ranges[1].BaseShaderRegister = 0;
		ranges[1].RegisterSpace = 0;
		ranges[1].OffsetInDescriptorsFromTableStart = 0;

		D3D12_ROOT_PARAMETER params[7] = {};
        params[5].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
        params[5].Descriptor.ShaderRegister=11;
        D3D12_DESCRIPTOR_RANGE images{};
        images.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;images.BaseShaderRegister=12;images.NumDescriptors=2048;
        params[6].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[6].DescriptorTable.NumDescriptorRanges=1;params[6].DescriptorTable.pDescriptorRanges=&images;
        D3D12_STATIC_SAMPLER_DESC samplers[5]{};
        for(unsigned j=0;j<4;j++){
            auto& sm=samplers[j];sm.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            sm.AddressU=(j&1)?D3D12_TEXTURE_ADDRESS_MODE_CLAMP:D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            sm.AddressV=(j&2)?D3D12_TEXTURE_ADDRESS_MODE_CLAMP:D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            sm.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;sm.MaxAnisotropy=1;
            sm.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;sm.MaxLOD=D3D12_FLOAT32_MAX;sm.ShaderRegister=j;
        }
        params[3].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
        params[3].Descriptor.ShaderRegister=1;
        params[4].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[4].Constants.ShaderRegister=1;
        params[4].Constants.Num32BitValues=2;

		params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
		params[0].DescriptorTable.NumDescriptorRanges = 1;
		params[0].DescriptorTable.pDescriptorRanges = &ranges[0];
		params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

		params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
		params[1].DescriptorTable.NumDescriptorRanges = 1;
		params[1].DescriptorTable.pDescriptorRanges = &ranges[1];
		params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

		params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
		params[2].Descriptor.ShaderRegister = 0;
		params[2].Descriptor.RegisterSpace = 0;
		params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

		D3D12_ROOT_SIGNATURE_DESC rsd = {};
		rsd.NumParameters = _countof(params);
        samplers[4]=samplers[0];samplers[4].Filter=D3D12_FILTER_ANISOTROPIC;
        samplers[4].MaxAnisotropy=16;samplers[4].ShaderRegister=4;
        rsd.NumStaticSamplers=5;rsd.pStaticSamplers=samplers;
		rsd.pParameters = params;
		rsd.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

		ComPtr<ID3DBlob> sig;
		ComPtr<ID3DBlob> err;
		GLR_CHECK(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err));
		GLR_CHECK(g_glRaytracingCmd.device->CreateRootSignature(
			0, sig->GetBufferPointer(), sig->GetBufferSize(),
			IID_PPV_ARGS(&g_glRaytracingLighting.globalRootSig)));
	}

	{
		D3D12_ROOT_SIGNATURE_DESC rsd = {};
		rsd.Flags = D3D12_ROOT_SIGNATURE_FLAG_LOCAL_ROOT_SIGNATURE;

		ComPtr<ID3DBlob> sig;
		ComPtr<ID3DBlob> err;
		GLR_CHECK(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err));
		GLR_CHECK(g_glRaytracingCmd.device->CreateRootSignature(
			0, sig->GetBufferPointer(), sig->GetBufferSize(),
			IID_PPV_ARGS(&g_glRaytracingLighting.localRootSig)));
	}

	return 1;
}

static int glRaytracingLightingCreateBuffers(void)
{
    g_glRaytracingLighting.residentRows=0;
    DW_Temporal::device().fetch_add(1,std::memory_order_relaxed);
	const UINT64 constantsSize = glRaytracingAlignUp(sizeof(glRaytracingLightingConstants_t), 256);
	g_glRaytracingLighting.constantBuffer = glRaytracingCreateBuffer(
		g_glRaytracingCmd.device.Get(),
		constantsSize,
		D3D12_HEAP_TYPE_UPLOAD,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		D3D12_RESOURCE_FLAG_NONE);

	g_glRaytracingLighting.resolveConstantBuffer = glRaytracingCreateBuffer(
		g_glRaytracingCmd.device.Get(),
		constantsSize,
		D3D12_HEAP_TYPE_UPLOAD,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		D3D12_RESOURCE_FLAG_NONE);

	g_glRaytracingLighting.lightBuffer = glRaytracingCreateBuffer(
		g_glRaytracingCmd.device.Get(),
		sizeof(glRaytracingLight_t) * storageRows,
		D3D12_HEAP_TYPE_UPLOAD,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		D3D12_RESOURCE_FLAG_NONE);

	return g_glRaytracingLighting.constantBuffer.resource &&
		g_glRaytracingLighting.resolveConstantBuffer.resource &&
		g_glRaytracingLighting.lightBuffer.resource;
}

static bool glRaytracingLightingUploadConstants(void)
{
	glRaytracingLightingConstants_t upload = g_glRaytracingLighting.constants;
	upload.lightCount = g_glRaytracingLighting.selectedLightCount;
	upload.effects.maxLights = upload.lightCount;
	const uint32_t sceneLights = g_glRaytracingLighting.selectedSceneLightCount;
	upload.cameraFillIndex = upload.lightCount > sceneLights ? sceneLights : UINT32_MAX;
	upload.passMode = 0;
    const auto& density=DW_Direct::batch().density;
    if(DW_Direct::hardActive(upload.independentAlbedoPad[1]))
    {
        upload.effects.sunColor[3]=float(density.pack());
        const auto* frame=DW_Direct::batch().frame;
        upload.cameraPos[3]=frame?float((std::max)(frame->time,0)%60000)/60000.f:0.f;
    }
    if(upload.independentAlbedoPad[1]&0x02000000u){
        const auto& axis=DW_Direct::batch().solarAxis;
        std::memcpy(upload.effects.sunDirection,axis.data(),3*sizeof(float));
        const auto& sky=*DW_Direct::batch().sky;
        upload.effects.sunDirection[3]=float(sky.triangles.size());
        for(int k=0;k<3;++k)upload.effects.sunColor[k]=sky.rgb[k]*(sky.strength/255.f)*density.gain(density.sun);
    }
	upload.historyValid = g_glRaytracingLighting.historyValid ? 1u : 0u;
    const bool copied=glRaytracingMapCopy(g_glRaytracingLighting.constantBuffer.resource.Get(),
        &upload,sizeof(upload));
    if(!copied)QD3D12_P01Sample("ula06b_constants_failed",1);
    if(QD3D12_P01Enabled() && DW_Direct::batch().directed && !upload.debugMode && !upload.effects.debugEffect){
        const unsigned flags=upload.independentAlbedoPad[1];
        const bool active=copied && DW_Direct::hardActive(flags);
        QD3D12_P01Sample("ula06b_active",active);
        QD3D12_P01Sample("ula06b_solar_active",active && (flags&0x02000000u));
        QD3D12_P01Sample("ula06b_compact",!(flags&65535u));
        QD3D12_P01Sample("ula06b_audit",upload.independentAlbedoPad[2]!=0);
        QD3D12_P01Sample("ula06b_mask_missing",(flags&0x00100000u) && !active);
    }
    return copied;
}

static void glRaytracingLightingUploadResolveConstants(void)
{
	glRaytracingLightingConstants_t upload = g_glRaytracingLighting.constants;
	upload.lightCount = g_glRaytracingLighting.selectedLightCount;
	upload.effects.maxLights = upload.lightCount;
	const uint32_t sceneLights = g_glRaytracingLighting.selectedSceneLightCount;
	upload.cameraFillIndex = upload.lightCount > sceneLights ? sceneLights : UINT32_MAX;
	upload.passMode = 1;
	upload.historyValid = g_glRaytracingLighting.historyValid ? 1u : 0u;
	glRaytracingMapCopy(
		g_glRaytracingLighting.resolveConstantBuffer.resource.Get(),
		&upload,
		sizeof(upload));
}

static void glRaytracingLightingSelectSceneIndices(glRaytracingLightingState_t& lighting)
{
	const uint32_t count = uint32_t(lighting.cpuLights.size());
	const uint32_t selectedCount = lighting.selectedSceneLightCount;
	if (!lighting.localLightSelection || selectedCount == count)
	{
		for (uint32_t i = 0; i < selectedCount; ++i)
			lighting.selectedSceneIndices[i] = i;
		return;
	}

	struct Candidate { uint32_t index; float score; float distanceInRadii; };
	Candidate candidates[GL_RAYTRACING_MAX_LIGHTS];
	const auto& camera = lighting.constants.cameraPos;
	const float radiusScale = (std::max)(lighting.constants.effects.dynamicLightRadiusScale, 0.01f);
	// Rank the potential contribution near the player. Camera axes must not
	// change the set. Geometry and the final per-pixel tests stay in world space.
	const float neighborhoodRadius = 128.0f;
	for (uint32_t i = 0; i < count; ++i)
	{
		const auto& light = lighting.cpuLights[i];
		const float dx = light.position.x - camera[0];
		const float dy = light.position.y - camera[1];
		const float dz = light.position.z - camera[2];
		const float distance = sqrtf(dx * dx + dy * dy + dz * dz);
		const float radius = (std::max)(light.radius * radiusScale, 0.01f);
		const float nearest = (std::max)(distance - neighborhoodRadius, 0.0f);
		const float linear = (std::max)(1.0f - nearest / radius, 0.0f);
		const float falloff = linear * linear;
		const float luma = light.color.x * 0.2126f + light.color.y * 0.7152f + light.color.z * 0.0722f;
		const float score = light.intensity * luma * (light.type == GL_RAYTRACING_LIGHT_TYPE_RECT ? falloff * falloff : falloff);
		const float distanceInRadii = distance / radius;
		candidates[i] = {i, std::isfinite(score) ? score : 0.0f,
			std::isfinite(distanceInRadii) ? distanceInRadii : HUGE_VALF};
	}
	std::partial_sort(candidates, candidates + selectedCount, candidates + count,
		[](const Candidate& a, const Candidate& b) {
			if (a.score != b.score) return a.score > b.score;
			if (a.distanceInRadii != b.distanceInRadii) return a.distanceInRadii < b.distanceInRadii;
			return a.index < b.index;
		});
	for (uint32_t i = 0; i < selectedCount; ++i)
		lighting.selectedSceneIndices[i] = candidates[i].index;
}

static bool DW_UploadCurrentLights(bool allowDirect)
{
	auto& lighting = g_glRaytracingLighting;
	const auto& effects = lighting.constants.effects;
	auto& pad=lighting.constants.independentAlbedoPad;
    pad[0]=pad[1]=pad[2]=0;
	lighting.selectedSceneLightCount = 0;
	lighting.selectedLightCount = 0;
	if (!effects.dynamicLightsEnabled || !effects.maxLights)
		return true;

	// Scene lights share a fixed budget. The fill keeps its dedicated slot.
	lighting.selectedSceneLightCount = (std::min)(uint32_t(lighting.cpuLights.size()), effects.maxLights);
	glRaytracingLightingSelectSceneIndices(lighting);
	for (uint32_t i = 0; i < lighting.selectedSceneLightCount; ++i)
		lighting.selectedLights[i] = lighting.cpuLights[lighting.selectedSceneIndices[i]];
    const unsigned nativeCount=lighting.selectedSceneLightCount;
    const auto& batch=DW_Direct::batch();
    const bool allowImpacts=allowDirect && batch.directed && batch.frame && batch.events &&
        DW_Spatial::mode()==1 && DW_Spatial::recover() &&
        !lighting.constants.debugMode && !effects.debugEffect;
    unsigned added=allowImpacts?batch.impacts.append(lighting.selectedLights,nativeCount,
        effects.maxLights,GL_RAYTRACING_LIGHT_TYPE_POINT):0;
    lighting.selectedSceneLightCount+=added;
	lighting.selectedLightCount = lighting.selectedSceneLightCount;
	if (lighting.hasCameraFill)
		lighting.selectedLights[lighting.selectedLightCount++] = lighting.cameraFill;

    const int spatial=DW_Spatial::mode();
    const bool cluster=(spatial==1 || spatial==2) && lighting.selectedSceneLightCount>=16;
    // Coverage uses depth and world position even if HDR inputs are absent.
    if(DW_Spatial::recover())pad[1]=0x80000000u;
    auto& auditState=lighting.audit;
    const auto& worldSnapshot=DW_Spatial::snapshot();
    const bool registered=worldSnapshot.count || batch.needsRuntimeScene(0,effects.shadowsEnabled && effects.dynamicLightShadows);
    const bool auditEnabled=spatial==1 && QD3D12_P01Enabled() && registered &&
        !lighting.constants.debugMode && !effects.debugEffect;
    const bool scheduled=auditEnabled && lighting.probeSchedule.due(
        DW_Temporal::history().view.epoch,DW_Temporal::history().budget.stride());
    const bool hardCapture=auditEnabled && allowDirect && DW_Spatial::recover() &&
        batch.needsHardScene(worldSnapshot.count,QD3D12_IsFinalCaptureRequested());
    if(hardCapture){
        QD3D12_P01Sample("ula06_as_ready",lighting.worldReady);
        QD3D12_P01Sample("ula06_instances",g_glRaytracingScene.activeInstanceCount);
    }
    const bool solarCapture=auditEnabled && allowDirect && DW_Spatial::recover() &&
        batch.needsSolarScene(worldSnapshot.count,QD3D12_IsFinalCaptureRequested(),effects.sunEnabled!=0);
    const DW_Events::Impact* firstImpact=nullptr;
    if(added){
        const unsigned lane=unsigned(lighting.selectedLights[nativeCount].halfWidth);
        firstImpact=&batch.impacts.rows[lane-DW_Events::limit-1];
    }
    const bool impactDue=auditEnabled && firstImpact &&
        lighting.impactAudit.sample(*batch.frame,firstImpact->id,scheduled || solarCapture);
    const bool eventDue=auditEnabled && batch.runtimeHard && DW_Direct::evidenceState().eventDue(
        QD3D12_CurrentProfileStamp().frame,added || batch.acceptedEvents);
    const auto auditFrame=QD3D12_CurrentProfileStamp().frame;
    const bool doorDue=auditEnabled && batch.runtimeHard && DW_Direct::evidenceState().doorDue(
        auditFrame,DW_DoorProbe::motion().active(auditFrame));
    const bool arcDue=auditEnabled && batch.runtimeHard &&
        DW_Direct::evidenceState().arcDue(auditFrame,batch.acceptedArcs!=0);
    const bool due=arcDue || scheduled || solarCapture || impactDue || hardCapture || eventDue || doorDue;
    if(due)++auditState.phase;
    DW_Direct::Routing direct{};
    if(allowDirect && batch.enabled && spatial==1 && DW_Spatial::recover() && !lighting.constants.debugMode && !effects.debugEffect){
        for(unsigned i=0;i<nativeCount;++i){
            auto& row=lighting.selectedLights[i];
            if(row.type==GL_RAYTRACING_LIGHT_TYPE_POINT)
                direct.bind(batch,lighting.selectedSceneIndices[i],row);
        }
        QD3D12_P01Sample("ula05_bound",direct.bound);
        QD3D12_P01Sample("ula05_duplicate",direct.duplicates);
        QD3D12_P01Sample("ula05_fallback",direct.fallback);
        const bool hasEvents=direct.flashes || direct.blasts || added;
        if(added)pad[1]|=0x00800000u;
        if(allowImpacts){
            QD3D12_P01Sample("ula05_impact_candidates",batch.impacts.count);
            QD3D12_P01Sample("ula05_impact_blocked",batch.impacts.blocked+batch.impacts.count-added);
            QD3D12_P01Sample("ula05_impact_overflow",batch.impacts.overflow);
            QD3D12_P01Sample("ula05_impact_extra_probe",impactDue);
        }
        if(batch.directed){
            QD3D12_P01Sample("ula05_event_reported",batch.reported);
            QD3D12_P01Sample("ula05_event_accepted",batch.acceptedEvents);
            QD3D12_P01Sample("ula05_event_fallback",direct.eventFallback);
        }
        if(hasEvents)pad[1]|=0x01000000u;
        if(direct.bound || direct.styles || direct.moving || direct.rockets || direct.arcs || hasEvents)pad[1]|=0x10000000u;
        const bool runtime=batch.needsRuntimeScene(worldSnapshot.count,effects.shadowsEnabled && effects.dynamicLightShadows);
        // Solar ownership does not depend on a point surviving clustering.
        if(runtime && lighting.worldReady && !effects.sunEnabled && batch.solarReady(worldSnapshot.count))
            pad[1]|=0x12000000u;
        if(runtime && lighting.worldReady && batch.sky && !batch.sky->panels.empty())pad[1]|=0x10010000u;
        pad[1]=DW_Direct::runtimeFlags(pad[1],runtime,lighting.worldReady);
        QD3D12_P01Sample("ula06b_requested",batch.runtimeHard);
        if(hardCapture && lighting.worldReady && (pad[1]&0x10000000u))pad[1]|=0x00400000u;
        if(direct.bound && batch.fire)pad[1]|=0x08000000u;
        if(batch.directed && (direct.bound || due)){
            pad[1]|=0x04000000u;
            if(due){
                const bool ready=batch.solarReady(worldSnapshot.count);
                const bool solar=ready && !effects.sunEnabled && lighting.worldReady;
                // Global source, independent of selected point owners.
                if(solar)pad[1]|=0x12000000u;
                QD3D12_P01Sample("ula05_sun_capture",solarCapture);
                QD3D12_P01Sample("ula05_sun_ready",ready);
                QD3D12_P01Sample("ula05_sun_triangles",solar?double(batch.sky->triangles.size()):0.);
                QD3D12_P01Sample("ula05_sun_probe",solar);
                QD3D12_P01Sample("ula05_spot_owner_plus1",direct.firstSpot);
            }
        }
        if(due && direct.fires){
            QD3D12_P01Sample("ula05_fire_owner_plus1",direct.firstFire);
            QD3D12_P01Sample("ula05_fire_first_surface_plus1",direct.fireFace);
            QD3D12_P01Sample("ula05_fire_seed",double(direct.fireSeed));
            QD3D12_P01Sample("ula05_fire_gain_r",direct.fireGain[0]);
            QD3D12_P01Sample("ula05_fire_gain_g",direct.fireGain[1]);
            QD3D12_P01Sample("ula05_fire_gain_b",direct.fireGain[2]);
        }
        if(due && direct.lamps){
            QD3D12_P01Sample("ula05_lamp_owner_plus1",direct.firstLamp);
            QD3D12_P01Sample("ula05_lamp_first_surface_plus1",direct.firstSurface);
        }
        if(due && direct.bound){
            QD3D12_P01Sample("ula05_first_owner",direct.first.owner);
            QD3D12_P01Sample("ula05_first_generation",double(direct.first.generation));
            QD3D12_P01Sample("ula05_game_time",batch.frame->time);
        }
    }
    // The POINT normal is unused. Carry a conservative support bound in X.
    // Keep radius unchanged for membership, fallback and the original control.
    if((pad[1]&0x30100000u)==0x30100000u){
        QD3D12_P01Sample("ula06b_arcs",direct.arcs);
        QD3D12_P01Sample("ula06b_arc_accepted",batch.acceptedArcs);
        if(due){
            const auto& s=batch.density;
            QD3D12_P01Sample("ula06b_density",s.gain(1));
            QD3D12_P01Sample("ula06b_density_sun",s.gain(s.sun));
            QD3D12_P01Sample("ula06b_density_lamp",s.gain(s.lamp));
            QD3D12_P01Sample("ula06b_density_fire",s.gain(s.fire));
            QD3D12_P01Sample("ula06b_density_arc",s.gain(s.electric));
        }
        unsigned expanded=0;
        for(unsigned i=0;i<nativeCount;++i){
            auto& l=lighting.selectedLights[i];
            if(l.type!=GL_RAYTRACING_LIGHT_TYPE_POINT || l.halfWidth<=0 || l.intensity<=0)continue;
            if(l.twoSided==DW_Direct::arcMarker){
                l.normal.x=(std::max)(l.radius,256.f);
                if(due){
                    QD3D12_P01Sample("ula06b_arc_entity",l.halfWidth-1);
                    QD3D12_P01Sample("ula06b_arc_radius",l.normal.x);
                }
            }else if(l.halfHeight>=1 || l.halfHeight<0 || (l.halfHeight>0 && l.twoSided)){
                l.normal.x=DW_Direct::fixtureReach(l.radius,l.halfHeight,l.twoSided);
                expanded+=l.normal.x>l.radius;
            }
        }
        if(due)QD3D12_P01Sample("ula06b_expanded",expanded);
    }
    if(cluster){
        static DW_Spatial::Scene grid;
        grid.dirty=0;
        const auto& eye=lighting.constants.cameraPos;
        const float scale=(std::max)(effects.dynamicLightRadiusScale,.01f);
        for(unsigned i=0;i<lighting.selectedLightCount && i<256;++i){
            const auto& l=lighting.selectedLights[i];
            const float pos[]={l.position.x-eye[0],l.position.y-eye[1],l.position.z-eye[2]};
            const float reach=l.type==GL_RAYTRACING_LIGHT_TYPE_POINT && l.halfWidth>0 ?
                (std::max)(l.radius,l.normal.x):l.radius;
            grid.set(i,pos,(std::max)(reach*scale,.01f),
                i>=lighting.selectedSceneLightCount || l.type==GL_RAYTRACING_LIGHT_TYPE_AMBIENT_FILL);
        }
        grid.finish(int((std::min)(lighting.selectedLightCount,256u)));
        for(int a=0;a<3;++a)for(int j=0;j<32;++j)
            std::memcpy(&lighting.selectedLights[257+a*32+j],grid.axis[a][j].bits,32);
        lighting.constants.independentAlbedoPad[0]=unsigned(spatial);
        QD3D12_P01Sample("ula03_gpu_dirty",grid.dirty);
    }
    if(QD3D12_P01Enabled()){
        QD3D12_P01Sample("ula03_gpu_mode",lighting.constants.independentAlbedoPad[0]);
        QD3D12_P01Sample("ula03_precluster_rejected",ula03Rejected);
        QD3D12_P01Sample("ula03_precluster_budget",double(lighting.cpuLights.size()-nativeCount));
    }
    // One mirror for every writer of the light SRV. Never read upload memory.
    static glRaytracingLight_t prior[storageRows]{};
    auto sendRows=[&](glRaytracingLight_t* data,unsigned count,bool extended){
        const auto& h=DW_Temporal::history();
        const unsigned minimum=h.budget.level?0u:(extended?ULA03Storage:count);
        unsigned written=DW_Temporal::prefix(data,prior,count,lighting.residentRows,minimum);
        const bool audit=QD3D12_P01Enabled();
        const bool check=audit && (due || (h.serial%61)==0);
        bool mismatch=false;
        if(check && written<count){
            mismatch=std::memcmp(data+written,prior+written,(count-written)*sizeof(*data))!=0;
            if(mismatch)written=count;
        }
        if(written && !glRaytracingMapCopy(lighting.lightBuffer.resource.Get(),data,written*sizeof(*data))){
            lighting.residentRows=0;
            if(audit)QD3D12_P01Sample("ula04a_upload_failed",1);
            // No draw may consume an old SRV after a failed copy. Retry
            // the original selected rows once, preserving masks and world data.
            if(!(direct.bound || direct.styles || direct.moving || direct.rockets || direct.flashes || direct.blasts || added) || glRaytracingShouldAbortWork())return false;
            for(unsigned i=0;i<nativeCount;++i)
                data[i]=lighting.selectedLights[i]=lighting.cpuLights[lighting.selectedSceneIndices[i]];
            // Keep the camera index and cluster masks stable on retry.
            for(unsigned i=nativeCount;i<lighting.selectedSceneLightCount;++i)
                data[i].intensity=lighting.selectedLights[i].intensity=0.f;
            added=0;
            pad[1]&=~0x1ff10000u;
            direct.flashes=direct.blasts=0;
            direct.moving=direct.attached=direct.rockets=direct.bridged=0;
            direct.redStyles=direct.styles=direct.spots=0;
            direct.bound=direct.lamps=direct.fires=direct.directedFires=0;
            written=count;
            if(!glRaytracingMapCopy(lighting.lightBuffer.resource.Get(),data,count*sizeof(*data)))return false;
            QD3D12_P01Sample("ula05_retry_original",1);
        }
        if(audit){
            if(batch.directed){
                if(direct.moving || direct.rockets || direct.motionFallback){
                    QD3D12_P01Sample("ula05_mobile_uploaded",direct.moving);
                    QD3D12_P01Sample("ula05_attached_uploaded",direct.attached);
                    QD3D12_P01Sample("ula05_rocket_uploaded",direct.rockets);
                    QD3D12_P01Sample("ula05_rocket_bridged",direct.bridged);
                    QD3D12_P01Sample("ula05_motion_fallback",direct.motionFallback);
                    if(direct.moving || direct.rockets){
                        QD3D12_P01Sample("ula05_motion_owner",direct.motionOwner);
                        QD3D12_P01Sample("ula05_motion_x",direct.motionPosition[0]);
                        QD3D12_P01Sample("ula05_motion_y",direct.motionPosition[1]);
                        QD3D12_P01Sample("ula05_motion_z",direct.motionPosition[2]);
                        QD3D12_P01Sample("ula05_motion_generation",double(direct.motionGeneration));
                    }
                }
                QD3D12_P01Sample("ula05_style_uploaded",direct.styles);
                QD3D12_P01Sample("ula05_style_red",direct.redStyles);
                QD3D12_P01Sample("ula05_style_fallback",direct.styleFallback);
                if(direct.styles){
                    QD3D12_P01Sample("ula05_style_owner",direct.styleOwner);
                    QD3D12_P01Sample("ula05_style_generation",double(direct.styleGeneration));
                    QD3D12_P01Sample("ula05_style_radius",direct.styleRadius);
                }
                QD3D12_P01Sample("ula05_impact_uploaded",added);
                if(added){
                    QD3D12_P01Sample("ula05_impact_id",double(firstImpact->id));
                    QD3D12_P01Sample("ula05_impact_weight",firstImpact->weight);
                }
                QD3D12_P01Sample("ula05_flash_uploaded",direct.flashes);
                QD3D12_P01Sample("ula05_blast_uploaded",direct.blasts);
                if(direct.flashes || direct.blasts)
                    QD3D12_P01Sample("ula05_event_generation",double(direct.firstEvent));
            }
            QD3D12_P01Sample("ula05_uploaded",direct.bound);
            QD3D12_P01Sample("ula05_lamp_uploaded",direct.lamps);
            QD3D12_P01Sample("ula05_spot_uploaded",direct.spots);
            QD3D12_P01Sample("ula05_fire_uploaded",direct.fires);
            QD3D12_P01Sample("ula06b_flame_spots",direct.directedFires);
        }
        if(written)std::memcpy(prior,data,written*sizeof(*data));
        lighting.residentRows=(std::max)(lighting.residentRows,count);
        if(audit){
            QD3D12_P01Sample("ula04a_extended",extended);
            QD3D12_P01Sample("ula04a_full_upload",written==count);
            QD3D12_P01Sample("ula04a_check",check);
            QD3D12_P01Sample("ula04_upload_bytes",double(written*sizeof(*data)));
            QD3D12_P01Sample("ula04_reused_bytes",double((count-written)*sizeof(*data)));
            QD3D12_P01Sample("ula04_resource_mismatch",mismatch);
        }
        return true;
    };
    const bool integrate=DW_Spatial::recover() && registered && !lighting.constants.debugMode && !effects.debugEffect;
    if(due || (integrate && lighting.worldReady)){
        const unsigned ticket=due?((auditState.phase&0x3fffffffu)+1u)*2u:0u;
        const auto& world=DW_Spatial::snapshot();
        static DW_Spatial::Pages pages{};
        static glRaytracingLight_t rows[storageRows]{};
        DW_Spatial::Sphere scene[256];
        for(unsigned j=0;j<nativeCount;++j){
            const auto& v=lighting.selectedLights[j];
            scene[j]={{v.position.x,v.position.y,v.position.z},v.radius};
        }
        DW_Spatial::Word missing[64]{};
        static DW_Temporal::Membership selected{};
        const auto& temporal=DW_Temporal::history();
        const unsigned eligible=selected.resolve(world,scene,nativeCount,
            temporal.era,temporal.budget.level,due,missing);
        if(QD3D12_P01Enabled()){
            QD3D12_P01Sample("ula04a_selected_hit",selected.hit);
            QD3D12_P01Sample("ula04a_selected_checked",due);
            QD3D12_P01Sample("ula04a_selected_error",selected.errors);
            QD3D12_P01Sample("ula04a_selected_fast",selected.fast);
            QD3D12_P01Sample("ula04a_selected_scans",selected.scans);
        }
        if(!due && !eligible && !(pad[1]&0x02010000u)){
            return !lighting.selectedLightCount ||
                sendRows(lighting.selectedLights,cluster?ULA03Storage:lighting.selectedLightCount,false);
        }
        if(due){
        QD3D12_P01Sample("ula03e_legacy_shadows",effects.shadowsEnabled);
        QD3D12_P01Sample("ula03e_legacy_dynamic",effects.dynamicLightShadows);
        QD3D12_P01Sample("ula03e_missing_as",eligible && !lighting.worldReady?1.0:0.0);
        QD3D12_P01Sample("ula03d_missing",eligible);
        QD3D12_P01Sample("ula03c_world_count",world.count);
        QD3D12_P01Sample("ula03c_submitted",nativeCount);
        }
        pages.build(world,(std::max)(effects.dynamicLightRadiusScale,.01f));
        std::memcpy(rows,lighting.selectedLights,sizeof(lighting.selectedLights));
        for(unsigned j=0;j<(world.count+255)/256;++j)
            for(int a=0;a<3;++a)for(int k=0;k<32;++k)
            {
                auto& row=rows[ULA03Storage+j*96+a*32+k];
                const auto& mask=pages.page[j].axis[a][k];
                std::memcpy(&row,mask.bits,32);
                // Second 32 bytes in each X row exclude already submitted lights.
                if(!a){
                    DW_Spatial::Scene::Mask active{};
                    for(unsigned w=0;w<8;++w)active.bits[w]=mask.bits[w]&missing[j*8+w];
                    std::memcpy(reinterpret_cast<unsigned char*>(&row)+32,active.bits,32);
                }
            }
        for(unsigned i=0;i<world.count;++i){
            auto& l=rows[auditWorld+i];
            const auto& p=world.lights[i];
            l.position.x=p.xyz[0];l.position.y=p.xyz[1];l.position.z=p.xyz[2];
            l.radius=p.radius;l.intensity=1.f;l.type=GL_RAYTRACING_LIGHT_TYPE_POINT;
            l.color.x=world.rgb[i][0];l.color.y=world.rgb[i][1];l.color.z=world.rgb[i][2];
        }
        // Eligibility excludes submitted lights. Per-receiver HDR and weapon
        // checks remain in the shader, before any visibility modulation.
        const auto ownerRoute=DW_Composition::resolve(DW_Composition::Policy::Hybrid,
            DW_Composition::Receiver::World,!eligible,lighting.worldReady,integrate);
        const bool allowHybrid=ownerRoute==DW_Composition::Route::Modulate;
        if(due){
            QD3D12_P01Sample("ula08a_hybrid_allowed",allowHybrid);
            QD3D12_P01Sample("ula08a_already_native",world.count-eligible);
            QD3D12_P01Sample("ula08a_unready",eligible && integrate && !lighting.worldReady);
        }
        pad[1]|=world.count | (lighting.worldReady?0x20000000u:0u) | (allowHybrid?0x40000000u:0u);pad[2]=ticket;
        unsigned end=auditWorld+world.count;
        if(pad[1]&0x02000000u){
            // The runtime sky uses the SRV tail outside all cluster masks.
            const auto& tris=batch.sky->triangles;
            for(unsigned i=0;i<tris.size();i+=16){
                DW_Direct::SkyBounds b;
                for(unsigned j=i;j<i+16 && j<tris.size();++j){
                    b.include(tris[j].a,batch.solarAxis);
                    b.include(tris[j].b,batch.solarAxis);
                    b.include(tris[j].c,batch.solarAxis);
                }
                rows[end+i].color={b.x0,b.y0,0};
                rows[end+i].normal={b.x1,b.y1,0};
            }
            for(const auto& tri:tris){
                auto& dst=rows[end++];
                dst.position={tri.a[0],tri.a[1],tri.a[2]};
                dst.axisU={tri.b[0]-tri.a[0],tri.b[1]-tri.a[1],tri.b[2]-tri.a[2]};
                dst.axisV={tri.c[0]-tri.a[0],tri.c[1]-tri.a[1],tri.c[2]-tri.a[2]};
                dst.radius=tri.emitter?1.f:0.f;
            }
        }
        // Reserve only unused rows. Never overwrite a world or solar record.
        if(pad[1]&0x00400000u){
            constexpr unsigned first=auditRows-64;
            static_assert(first==3105,"ULA06 target SRV base");
            const auto& sc=g_glRaytracingScene;
            const bool valid=end<=first && sc.activeInstanceCount==sc.activeInstanceIndices.size() &&
                sc.activeInstanceCount==sc.cpuInstanceDescs.size() && sc.activeInstanceCount<(1u<<26);
            QD3D12_P01Sample("ula06_target_ready",valid);
            if(valid){
                std::memset(rows+first,0,64*sizeof(*rows));
                unsigned used[2]{},available[2]{},scanned=0,inRange=0;
                DW_Direct::PairRanks ranks;
                for(unsigned i=0;i<sc.activeInstanceCount;++i){
                    const auto& desc=sc.cpuInstanceDescs[i];
                    const unsigned tag=desc.InstanceID&63u;
                    if(tag!=16 && tag!=32)continue;
                    const unsigned group=tag==32;
                    ++available[group];
                    if(!(desc.InstanceMask&127) || (group ? scanned>=1024 : used[0]>=32))continue;
                    if(group)++scanned;
                    const int index=sc.activeInstanceIndices[i];
                    if(index<0 || size_t(index)>=sc.instances.size())continue;
                    const auto& inst=sc.instances[index];
                    const auto* mesh=glRaytracingFindMeshConst(inst.descCpu.meshHandle);
                    if(!mesh || !mesh->blasBuilt || !inst.cachedActive || inst.cachedBlasGpuVA!=desc.AccelerationStructure)continue;
                    P04DTarget t{};
                    DW_Direct::PairLights best;
                    bool found=false;
                    for(unsigned k=0;k<(group?8u:1u);++k){
                        P04DTarget probe{};
                        if(!DW_P04D::aim(probe,*mesh,desc.Transform[0],k))continue;
                        DW_Direct::PairLights lights;
                        for(unsigned j=0;j<nativeCount;++j){
                            const auto& l=rows[j];
                            if(l.type!=GL_RAYTRACING_LIGHT_TYPE_POINT || !(l.halfWidth>0 && l.intensity>0) ||
                               !(l.color.x>0 || l.color.y>0 || l.color.z>0))continue;
                            const float x=probe.origin[0]+.05f*probe.direction[0]-l.position.x;
                            const float y=probe.origin[1]+.05f*probe.direction[1]-l.position.y;
                            const float z=probe.origin[2]+.05f*probe.direction[2]-l.position.z;
                            lights.consider(j,x*x+y*y+z*z,(std::max)(l.radius,l.normal.x)*effects.dynamicLightRadiusScale);
                        }
                        if(!found || lights.score[0]<best.score[0]){t=probe;best=lights;found=true;}
                    }
                    if(!found)continue;
                    if(group && best.count)++inRange;
                    const int slot=group?ranks.admit(best.score[0]):int(used[0]++);
                    if(slot<0)continue;
                    auto& dst=rows[first+32*group+slot];
                    dst={};
                    dst.position={t.origin[0],t.origin[1],t.origin[2]};
                    dst.axisU={t.direction[0],t.direction[1],t.direction[2]};
                    dst.samples=((i+1)<<6)|tag;
                    // F12-only rows. Unused fields carry two alternative tagged sources.
                    if(best.count){const auto& l=rows[best.index[0]];dst.axisV=l.position;dst.twoSided=unsigned(l.halfWidth);}
                    if(group && best.count>1){const auto& l=rows[best.index[1]];dst.color=l.position;dst.radius=l.halfWidth;}
                    if(group && best.count>2){const auto& l=rows[best.index[2]];dst.normal=l.position;dst.intensity=l.halfWidth;}
                }
                used[1]=ranks.count;
                QD3D12_P01Sample("ula06_npc_scanned",scanned);
                QD3D12_P01Sample("ula06_npc_candidates",inRange);
                QD3D12_P01Sample("ula06_brush_available",available[0]);
                QD3D12_P01Sample("ula06_npc_available",available[1]);
                QD3D12_P01Sample("ula06_targets_issued",used[0]+used[1]);
                pad[1]|=0x00200000u;
                end=auditRows;
            }
        }
        if(pad[1]&0x10000u){
            const auto& s=*batch.sky;
            if(s.cells.size()!=768 || s.panels.size()>512)return false;
            static DW_ALDR::U era=0;
            static const DW_ALDR::Solar* last=nullptr;
            if(era!=batch.frame->epoch || last!=batch.sky || !lighting.residentRows){
                for(unsigned i=0;i<768;++i)
                    std::memcpy(&rows[auditRows+i],s.cells[i].data(),17*sizeof(unsigned));
                for(unsigned i=0;i<s.panels.size();++i){
                    const auto& a=s.panels[i];
                    auto& row=rows[localBase+i];
                    row.position={a.p[0]+a.axis[0],a.p[1]+a.axis[1],a.p[2]+a.axis[2]};
                    row.normal={a.axis[0],a.axis[1],a.axis[2]};
                    row.type=a.fire;row.intensity=a.power;row.radius=a.radius;
                }
                era=batch.frame->epoch;last=batch.sky;
            }
            end=localBase+unsigned(s.panels.size());
            if(due){
                QD3D12_P01Sample("ula06b_panels",double(s.panels.size()-s.flames));
                QD3D12_P01Sample("ula06b_local_fire",s.flames);
            }
        }
        return sendRows(rows,end,true);
    }
    return !lighting.selectedLightCount ||
        sendRows(lighting.selectedLights,cluster?ULA03Storage:lighting.selectedLightCount,false);
}

static bool glRaytracingLightingUploadLights(bool allowDirect)
    {
        LARGE_INTEGER start{},end{},freq{};
        const bool timed=QD3D12_P01Enabled() && QueryPerformanceFrequency(&freq) && QueryPerformanceCounter(&start);
        const bool cold=!g_glRaytracingLighting.residentRows;
        const bool ready=DW_UploadCurrentLights(allowDirect);
        if(timed && QueryPerformanceCounter(&end)){
            QD3D12_P01Sample("ula04a_cpu_lights_ms",1000.0*double(end.QuadPart-start.QuadPart)/double(freq.QuadPart));
            QD3D12_P01Sample("ula04a_buffer_cold",cold);
            QD3D12_P01Sample("ula04a_device_generation",double(DW_Temporal::device().load()));
        }
        return ready;
    }

static void glRaytracingLightingCreatePersistentLightSRV(void)
{
	D3D12_SHADER_RESOURCE_VIEW_DESC srv = {};
	srv.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
	srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srv.Format = DXGI_FORMAT_UNKNOWN;
	srv.Buffer.FirstElement = 0;
	srv.Buffer.NumElements = storageRows;
	srv.Buffer.StructureByteStride = sizeof(glRaytracingLight_t);
	srv.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;

	D3D12_CPU_DESCRIPTOR_HANDLE base = g_glRaytracingLighting.descriptorHeap->GetCPUDescriptorHandleForHeapStart();
	for (UINT passIndex = 0; passIndex < GL_RAYTRACING_LAB_PASS_COUNT; ++passIndex)
	{
		const UINT descriptorBase = passIndex * GL_RAYTRACING_LAB_DESCRIPTORS_PER_PASS;
		g_glRaytracingCmd.device->CreateShaderResourceView(
			g_glRaytracingLighting.lightBuffer.resource.Get(),
			&srv,
			glRaytracingOffsetCpu(base, g_glRaytracingLighting.descriptorStride, descriptorBase));
	}
}

static int glRaytracingLightingCreateStateObject(void)
{
	const std::string hlslSource = glRaytracingBuildLightingHlslSource();
	ComPtr<IDxcBlob> dxil = glRaytracingLightingCompileLibrary(hlslSource.c_str(), hlslSource.size());
	if (!dxil)
		return 0;

	D3D12_EXPORT_DESC exports[4] = {};
	exports[0].Name = L"RayGen";
	exports[1].Name = L"ShadowMiss";
	exports[2].Name = L"ShadowClosestHit";
    exports[3].Name = L"P04Any";

	D3D12_DXIL_LIBRARY_DESC libDesc = {};
	D3D12_SHADER_BYTECODE libBytecode = {};
	libBytecode.pShaderBytecode = dxil->GetBufferPointer();
	libBytecode.BytecodeLength = dxil->GetBufferSize();
	libDesc.DXILLibrary = libBytecode;
	libDesc.NumExports = _countof(exports);
	libDesc.pExports = exports;

	D3D12_HIT_GROUP_DESC hitGroup = {};
	hitGroup.HitGroupExport = L"ShadowHitGroup";
	hitGroup.ClosestHitShaderImport = L"ShadowClosestHit";
    hitGroup.AnyHitShaderImport = L"P04Any";
	hitGroup.Type = D3D12_HIT_GROUP_TYPE_TRIANGLES;

	D3D12_RAYTRACING_SHADER_CONFIG shaderConfig = {};
	shaderConfig.MaxPayloadSizeInBytes = sizeof(uint32_t);
	shaderConfig.MaxAttributeSizeInBytes = 8;

	D3D12_GLOBAL_ROOT_SIGNATURE globalRS = {};
	globalRS.pGlobalRootSignature = g_glRaytracingLighting.globalRootSig.Get();

	D3D12_LOCAL_ROOT_SIGNATURE localRS = {};
	localRS.pLocalRootSignature = g_glRaytracingLighting.localRootSig.Get();

	D3D12_STATE_SUBOBJECT subobjects[8] = {};
	UINT sub = 0;

	subobjects[sub].Type = D3D12_STATE_SUBOBJECT_TYPE_DXIL_LIBRARY;
	subobjects[sub].pDesc = &libDesc;
	++sub;

	subobjects[sub].Type = D3D12_STATE_SUBOBJECT_TYPE_HIT_GROUP;
	subobjects[sub].pDesc = &hitGroup;
	++sub;

	subobjects[sub].Type = D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_SHADER_CONFIG;
	subobjects[sub].pDesc = &shaderConfig;
	++sub;

	subobjects[sub].Type = D3D12_STATE_SUBOBJECT_TYPE_GLOBAL_ROOT_SIGNATURE;
	subobjects[sub].pDesc = &globalRS;
	++sub;

	subobjects[sub].Type = D3D12_STATE_SUBOBJECT_TYPE_LOCAL_ROOT_SIGNATURE;
	subobjects[sub].pDesc = &localRS;
	++sub;

	LPCWSTR localExports[] = { L"RayGen", L"ShadowMiss", L"ShadowHitGroup" };
	D3D12_SUBOBJECT_TO_EXPORTS_ASSOCIATION assoc = {};
	assoc.pSubobjectToAssociate = &subobjects[4];
	assoc.NumExports = _countof(localExports);
	assoc.pExports = localExports;

	subobjects[sub].Type = D3D12_STATE_SUBOBJECT_TYPE_SUBOBJECT_TO_EXPORTS_ASSOCIATION;
	subobjects[sub].pDesc = &assoc;
	++sub;

	D3D12_RAYTRACING_PIPELINE_CONFIG pipeConfig = {};
	pipeConfig.MaxTraceRecursionDepth = 1;

	subobjects[sub].Type = D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_PIPELINE_CONFIG;
	subobjects[sub].pDesc = &pipeConfig;
	++sub;

	D3D12_STATE_OBJECT_DESC soDesc = {};
	soDesc.Type = D3D12_STATE_OBJECT_TYPE_RAYTRACING_PIPELINE;
	soDesc.NumSubobjects = sub;
	soDesc.pSubobjects = subobjects;

	GLR_CHECK(g_glRaytracingCmd.device->CreateStateObject(&soDesc, IID_PPV_ARGS(&g_glRaytracingLighting.rtStateObject)));
	GLR_CHECK(g_glRaytracingLighting.rtStateObject.As(&g_glRaytracingLighting.rtStateProps));
	return 1;
}

static int glRaytracingLightingCreateShaderTables(void)
{
	void* raygenId = g_glRaytracingLighting.rtStateProps->GetShaderIdentifier(L"RayGen");
	void* missId = g_glRaytracingLighting.rtStateProps->GetShaderIdentifier(L"ShadowMiss");
	void* hitId = g_glRaytracingLighting.rtStateProps->GetShaderIdentifier(L"ShadowHitGroup");

	if (!raygenId || !missId || !hitId)
	{
		glRaytracingFatal("Failed to fetch shader identifiers");
		return 0;
	}

	const UINT shaderIdSize = D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES;
	const UINT recordSize = (UINT)glRaytracingAlignUp(shaderIdSize, D3D12_RAYTRACING_SHADER_RECORD_BYTE_ALIGNMENT);

	g_glRaytracingLighting.raygenTable = glRaytracingCreateBuffer(
		g_glRaytracingCmd.device.Get(),
		recordSize,
		D3D12_HEAP_TYPE_UPLOAD,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		D3D12_RESOURCE_FLAG_NONE);

	g_glRaytracingLighting.missTable = glRaytracingCreateBuffer(
		g_glRaytracingCmd.device.Get(),
		recordSize,
		D3D12_HEAP_TYPE_UPLOAD,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		D3D12_RESOURCE_FLAG_NONE);

	g_glRaytracingLighting.hitTable = glRaytracingCreateBuffer(
		g_glRaytracingCmd.device.Get(),
		recordSize,
		D3D12_HEAP_TYPE_UPLOAD,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		D3D12_RESOURCE_FLAG_NONE);

	if (!g_glRaytracingLighting.raygenTable.resource ||
		!g_glRaytracingLighting.missTable.resource ||
		!g_glRaytracingLighting.hitTable.resource)
	{
		return 0;
	}

	uint8_t temp[256] = {};

	memset(temp, 0, sizeof(temp));
	memcpy(temp, raygenId, shaderIdSize);
	glRaytracingMapCopy(g_glRaytracingLighting.raygenTable.resource.Get(), temp, recordSize);

	memset(temp, 0, sizeof(temp));
	memcpy(temp, missId, shaderIdSize);
	glRaytracingMapCopy(g_glRaytracingLighting.missTable.resource.Get(), temp, recordSize);

	memset(temp, 0, sizeof(temp));
	memcpy(temp, hitId, shaderIdSize);
	glRaytracingMapCopy(g_glRaytracingLighting.hitTable.resource.Get(), temp, recordSize);

	return 1;
}

static void glRaytracingLightingCreatePerPassDescriptors(
	const glRaytracingLightingPassDesc_t* pass,
	UINT descriptorBase,
	ID3D12Resource* outputTexture,
	ID3D12Resource* rawTexture,
	ID3D12Resource* historyTexture)
{
	D3D12_CPU_DESCRIPTOR_HANDLE base = g_glRaytracingLighting.descriptorHeap->GetCPUDescriptorHandleForHeapStart();

	D3D12_SHADER_RESOURCE_VIEW_DESC albedoSrv = {};
	albedoSrv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	albedoSrv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	albedoSrv.Format = pass->albedoFormat;
	albedoSrv.Texture2D.MipLevels = 1;
	g_glRaytracingCmd.device->CreateShaderResourceView(
		pass->albedoTexture, &albedoSrv,
		glRaytracingOffsetCpu(base, g_glRaytracingLighting.descriptorStride, descriptorBase + 1));

	D3D12_SHADER_RESOURCE_VIEW_DESC depthSrv = {};
	depthSrv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	depthSrv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	depthSrv.Format = glRaytracingGetSrvFormatForDepth(pass->depthFormat);
	depthSrv.Texture2D.MipLevels = 1;
	g_glRaytracingCmd.device->CreateShaderResourceView(
		pass->depthTexture, &depthSrv,
		glRaytracingOffsetCpu(base, g_glRaytracingLighting.descriptorStride, descriptorBase + 2));

	D3D12_SHADER_RESOURCE_VIEW_DESC normalSrv = {};
	normalSrv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	normalSrv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	normalSrv.Format = pass->normalFormat;
	normalSrv.Texture2D.MipLevels = 1;
	g_glRaytracingCmd.device->CreateShaderResourceView(
		pass->normalTexture, &normalSrv,
		glRaytracingOffsetCpu(base, g_glRaytracingLighting.descriptorStride, descriptorBase + 3));

	D3D12_SHADER_RESOURCE_VIEW_DESC positionSrv = {};
	positionSrv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	positionSrv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	positionSrv.Format = pass->positionFormat;
	positionSrv.Texture2D.MipLevels = 1;
	g_glRaytracingCmd.device->CreateShaderResourceView(
		pass->positionTexture, &positionSrv,
		glRaytracingOffsetCpu(base, g_glRaytracingLighting.descriptorStride, descriptorBase + 4));

	D3D12_SHADER_RESOURCE_VIEW_DESC tlasSrv = {};
	tlasSrv.ViewDimension = D3D12_SRV_DIMENSION_RAYTRACING_ACCELERATION_STRUCTURE;
	tlasSrv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	tlasSrv.RaytracingAccelerationStructure.Location = pass->topLevelAS->GetGPUVirtualAddress();
	g_glRaytracingCmd.device->CreateShaderResourceView(
		nullptr, &tlasSrv,
		glRaytracingOffsetCpu(base, g_glRaytracingLighting.descriptorStride, descriptorBase + 5));

	D3D12_SHADER_RESOURCE_VIEW_DESC lightingSrv = {};
	lightingSrv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	lightingSrv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	lightingSrv.Format = pass->outputFormat;
	lightingSrv.Texture2D.MipLevels = 1;
	g_glRaytracingCmd.device->CreateShaderResourceView(
		rawTexture, &lightingSrv,
		glRaytracingOffsetCpu(base, g_glRaytracingLighting.descriptorStride, descriptorBase + 6));
	g_glRaytracingCmd.device->CreateShaderResourceView(
		historyTexture, &lightingSrv,
		glRaytracingOffsetCpu(base, g_glRaytracingLighting.descriptorStride, descriptorBase + 7));

	D3D12_SHADER_RESOURCE_VIEW_DESC independentSrv = {};
	independentSrv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	independentSrv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
	independentSrv.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
	independentSrv.Texture2D.MipLevels=1;
	g_glRaytracingCmd.device->CreateShaderResourceView(
		g_glRaytracingLighting.constants.independentAlbedo ? pass->independentAlbedoTexture : nullptr,
		&independentSrv,glRaytracingOffsetCpu(base,g_glRaytracingLighting.descriptorStride,descriptorBase+8));
	independentSrv.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
	g_glRaytracingCmd.device->CreateShaderResourceView(g_glRaytracingLighting.constants.independentAlbedo?pass->bakedRadianceTexture:nullptr,&independentSrv,glRaytracingOffsetCpu(base,g_glRaytracingLighting.descriptorStride,descriptorBase+9));
	independentSrv.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
	g_glRaytracingCmd.device->CreateShaderResourceView(g_glRaytracingLighting.constants.independentAlbedo?pass->atmosphereTexture:nullptr,&independentSrv,glRaytracingOffsetCpu(base,g_glRaytracingLighting.descriptorStride,descriptorBase+10));
	D3D12_UNORDERED_ACCESS_VIEW_DESC outputUav = {};
	outputUav.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
	outputUav.Format = pass->outputFormat;
	g_glRaytracingCmd.device->CreateUnorderedAccessView(
		outputTexture, nullptr, &outputUav,
		glRaytracingOffsetCpu(base, g_glRaytracingLighting.descriptorStride, descriptorBase + 11));
}

static ComPtr<ID3D12Resource> glRaytracingLightingCreateLabTexture(
	uint32_t width,
	uint32_t height,
	DXGI_FORMAT format,
	D3D12_RESOURCE_FLAGS flags,
	D3D12_RESOURCE_STATES initialState)
{
	ComPtr<ID3D12Resource> texture;
	D3D12_HEAP_PROPERTIES heap = {};
	heap.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_RESOURCE_DESC desc = {};
	desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	desc.Width = width;
	desc.Height = height;
	desc.DepthOrArraySize = 1;
	desc.MipLevels = 1;
	desc.Format = format;
	desc.SampleDesc.Count = 1;
	desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
	desc.Flags = flags;

	HRESULT hr = g_glRaytracingCmd.device->CreateCommittedResource(
		&heap,
		D3D12_HEAP_FLAG_NONE,
		&desc,
		initialState,
		nullptr,
		IID_PPV_ARGS(&texture));
	if (FAILED(hr))
	{
		glRaytracingHandleFailure(hr, "CreateCommittedResource(lab texture)", __FILE__, __LINE__);
		texture.Reset();
	}
	return texture;
}

static int glRaytracingLightingEnsureLabTextures(const glRaytracingLightingPassDesc_t* pass)
{
	if (g_glRaytracingLighting.labRawTexture &&
		g_glRaytracingLighting.labHistoryTexture &&
		g_glRaytracingLighting.labWidth == pass->width &&
		g_glRaytracingLighting.labHeight == pass->height &&
		g_glRaytracingLighting.labFormat == pass->outputFormat)
	{
		return 1;
	}

	if (!glRaytracingWaitFenceValue(g_glRaytracingCmd.cmdLastFenceValue, "resolve texture replacement"))
		return 0;

	g_glRaytracingLighting.labRawTexture.Reset();
	g_glRaytracingLighting.labHistoryTexture.Reset();
	g_glRaytracingLighting.labWidth = pass->width;
	g_glRaytracingLighting.labHeight = pass->height;
	g_glRaytracingLighting.labFormat = pass->outputFormat;
	g_glRaytracingLighting.labRawState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
	g_glRaytracingLighting.labHistoryState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
	g_glRaytracingLighting.historyValid = 0;

	g_glRaytracingLighting.labRawTexture = glRaytracingLightingCreateLabTexture(
		pass->width, pass->height, pass->outputFormat,
		D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
		g_glRaytracingLighting.labRawState);
	g_glRaytracingLighting.labHistoryTexture = glRaytracingLightingCreateLabTexture(
		pass->width, pass->height, pass->outputFormat,
		D3D12_RESOURCE_FLAG_NONE,
		g_glRaytracingLighting.labHistoryState);

	return g_glRaytracingLighting.labRawTexture && g_glRaytracingLighting.labHistoryTexture;
}

static glRaytracingEffectsOptions_t glRaytracingLightingDefaultEffectsOptions(void)
{
	glRaytracingEffectsOptions_t o = {};
	o.shadowsEnabled = 1;
	o.shadowStrength = 1.0f;
	o.shadowSamples = 4;
	o.shadowSoftness = 1.0f;
	o.shadowMaxDistance = 4096.0f;
	o.shadowCullMode = 0;
	o.contactShadows = 1;
	o.contactShadowLength = 96.0f;
	o.sunEnabled = 0;
	o.sunIntensity = 1.25f;
	o.sunAngularRadius = 0.35f;
	o.sunSamples = 4;
	o.sunDirection[0] = -0.45f;
	o.sunDirection[1] = 0.25f;
	o.sunDirection[2] = 0.86f;
	o.sunDirection[3] = 0.0f;
	o.sunColor[0] = 1.0f;
	o.sunColor[1] = 0.93f;
	o.sunColor[2] = 0.82f;
	o.sunColor[3] = 1.0f;
	o.dynamicLightsEnabled = 1;
	o.dynamicLightShadows = 1;
	o.maxLights = 16;
	o.dynamicLightIntensityScale = 1.0f;
	o.dynamicLightRadiusScale = 1.0f;
	o.aoEnabled = 0;
	o.aoSamples = 4;
	o.aoRadius = 24.0f;
	o.aoStrength = 0.45f;
	o.reflectionsEnabled = 0;
	o.reflectionSamples = 1;
	o.reflectionStrength = 0.18f;
	o.reflectionMaxDistance = 1536.0f;
	o.reflectionRoughness = 0.35f;
	o.giEnabled = 0;
	o.giSamples = 1;
	o.giStrength = 0.12f;
	o.giMaxDistance = 256.0f;
	o.denoiserEnabled = 0;
	o.denoiserRadius = 1;
	o.denoiserStrength = 0.55f;
	o.denoiserDepthSigma = 160.0f;
	o.denoiserNormalSigma = 24.0f;
	o.temporalEnabled = 0;
	o.temporalWeight = 0.72f;
	o.temporalClamp = 0.12f;
	o.temporalResetThreshold = 0.02f;
	o.skyEnabled = 0;
	o.skyStrength = 0.45f;
	o.skySamples = 2;
	o.skyMaxDistance = 8192.0f;
	o.specularEnabled = 1;
	o.specularStrength = 1.0f;
	o.specularPower = 48.0f;
	o.shadowMinVisibility = 0.04f;
	o.tonemapMode = 0;
	o.hdrWhitePoint = 2.0f;
	o.bloomStrength = 0.0f;
	o.bloomThreshold = 1.1f;
	o.saturation = 1.0f;
	o.contrast = 1.0f;
	o.outputGamma = 1.0f;
	o.frameIndex = 0;
	o.debugEffect = 0;
	return o;
}

// ============================================================
// Lighting public API
// ============================================================

bool glRaytracingLightingInit(void)
{
	if (g_glRaytracingLighting.initialized)
		return true;

	if (!glRaytracingInitCmdContext())
		return false;

	if (!glRaytracingLightingCreateDescriptorHeap())
		return false;

	if (!glRaytracingLightingCreateRootSignatures())
		return false;

	if (!glRaytracingLightingCreateBuffers())
		return false;

	glRaytracingLightingCreatePersistentLightSRV();

	if (!glRaytracingLightingCreateStateObject())
		return false;

    auto& capture=g_glRaytracingLighting.audit;
    capture.gpu=glRaytracingCreateBuffer(g_glRaytracingCmd.device.Get(),controlBytes,D3D12_HEAP_TYPE_DEFAULT,
        D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    capture.cpu=glRaytracingCreateBuffer(g_glRaytracingCmd.device.Get(),controlBytes,D3D12_HEAP_TYPE_READBACK,
        D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_FLAG_NONE);
    capture.geometry=glRaytracingCreateBuffer(g_glRaytracingCmd.device.Get(),256,D3D12_HEAP_TYPE_UPLOAD,
        D3D12_RESOURCE_STATE_GENERIC_READ,D3D12_RESOURCE_FLAG_NONE);
    if(!capture.cpu.resource || !capture.gpu.resource || !capture.geometry.resource)return false;
    if (!glRaytracingLightingCreateShaderTables())
		return false;

	// Optional path; failure leaves the accepted DXR resolve available.
	glRaytracingLightingCreateP02ComputeResolve();

	memset(&g_glRaytracingLighting.constants, 0, sizeof(g_glRaytracingLighting.constants));
	g_glRaytracingLighting.constants.ambientColor[0] = 0.08f;
	g_glRaytracingLighting.constants.ambientColor[1] = 0.08f;
	g_glRaytracingLighting.constants.ambientColor[2] = 0.09f;
	g_glRaytracingLighting.constants.ambientColor[3] = 1.0f;
	g_glRaytracingLighting.constants.enableSpecular = 1;
	g_glRaytracingLighting.constants.enableHalfLambert = 1;
	g_glRaytracingLighting.constants.normalReconstructZ = 1.0f;
	g_glRaytracingLighting.constants.shadowBias = 0.05f;
	g_glRaytracingLighting.constants.exposure = 1.15f;
	g_glRaytracingLighting.constants.legacyBlend = 0.65f;
	g_glRaytracingLighting.constants.sceneLightGain = 1.0f;
	g_glRaytracingLighting.constants.cameraSpecular[0] = 1.0f;
	g_glRaytracingLighting.constants.cameraSpecular[1] = 0.0f;
	g_glRaytracingLighting.constants.cameraSpecular[3] = 0.0f;
	g_glRaytracingLighting.constants.debugMode = 0u;
	g_glRaytracingLighting.constants.effects = glRaytracingLightingDefaultEffectsOptions();
	g_glRaytracingLighting.historyValid = 0;
	g_glRaytracingLighting.havePreviousView = 0;

	g_glRaytracingLighting.initialized = true;
	glRaytracingLog("glRaytracingLightingInit ok");
	return true;
}

void glRaytracingLightingShutdown(void)
{
	g_glRaytracingLighting = glRaytracingLightingState_t();
}

bool glRaytracingLightingIsInitialized(void)
{
	return g_glRaytracingLighting.initialized;
}

// These setters stage CPU data. Only LightingExecute uploads it after the previous dispatch fence.
void glRaytracingLightingClearLights(bool clearPersistant)
{
	ula03Rejected=0;
	g_glRaytracingLighting.hasCameraFill = false;
	if (clearPersistant)
	{
		g_glRaytracingLighting.cpuLights.clear();
	}
	else
	{
		size_t writeIndex = 0;

		for (size_t i = 0; i < g_glRaytracingLighting.cpuLights.size(); ++i)
		{
			if (g_glRaytracingLighting.cpuLights[i].persistant)
			{
				if (writeIndex != i)
				{
					g_glRaytracingLighting.cpuLights[writeIndex] = g_glRaytracingLighting.cpuLights[i];
				}
				++writeIndex;
			}
		}

		g_glRaytracingLighting.cpuLights.resize(writeIndex);
	}
}

void glRaytracingLightingSetCameraFill(const glRaytracingLight_t& light)
{
	g_glRaytracingLighting.cameraFill = light;
	g_glRaytracingLighting.hasCameraFill = true;
}

void glRaytracingLightingSetLocalLightSelection(bool enabled)
{
	g_glRaytracingLighting.localLightSelection = enabled;
}

bool glRaytracingLightingAddLight(const glRaytracingLight_t* light)
{
	if (!g_glRaytracingLighting.initialized || !light)
		return false;

	if (g_glRaytracingLighting.cpuLights.size() >= GL_RAYTRACING_MAX_LIGHTS){++ula03Rejected;return false;}

	g_glRaytracingLighting.cpuLights.push_back(*light);
    DW_Direct::batch().accepted(unsigned(g_glRaytracingLighting.cpuLights.size()-1));

	return true;
}

void glRaytracingLightingSetAmbient(float r, float g, float b, float intensity)
{
	g_glRaytracingLighting.constants.ambientColor[0] = r;
	g_glRaytracingLighting.constants.ambientColor[1] = g;
	g_glRaytracingLighting.constants.ambientColor[2] = b;
	g_glRaytracingLighting.constants.ambientColor[3] = intensity;
}

void glRaytracingLightingSetCameraPosition(float x, float y, float z)
{
	g_glRaytracingLighting.constants.cameraPos[0] = x;
	g_glRaytracingLighting.constants.cameraPos[1] = y;
	g_glRaytracingLighting.constants.cameraPos[2] = z;
	g_glRaytracingLighting.constants.cameraPos[3] = 1.0f;
}

void glRaytracingLightingSetInvViewProjMatrix(const float* m16)
{
	if (!m16)
		return;

	memcpy(g_glRaytracingLighting.constants.invViewProj, m16, sizeof(float) * 16);
}

void glRaytracingLightingSetInvViewMatrix(const float* m16)
{
	if (!m16)
		return;

	if (g_glRaytracingLighting.havePreviousView &&
		g_glRaytracingLighting.constants.effects.temporalEnabled)
	{
		float maxDelta = 0.0f;
		for (int i = 0; i < 16; ++i)
		{
			const float delta = fabsf(m16[i] - g_glRaytracingLighting.previousView[i]);
			if (delta > maxDelta)
				maxDelta = delta;
		}
		if (maxDelta > g_glRaytracingLighting.constants.effects.temporalResetThreshold)
			g_glRaytracingLighting.historyValid = 0;
	}

	memcpy(g_glRaytracingLighting.previousView, m16, sizeof(float) * 16);
	g_glRaytracingLighting.havePreviousView = 1;
	memcpy(g_glRaytracingLighting.constants.invViewMatrix, m16, sizeof(float) * 16);
}

void glRaytracingLightingSetEffectsOptions(const glRaytracingEffectsOptions_t* options)
{
	if (!options)
		return;

	const uint32_t oldTemporal = g_glRaytracingLighting.constants.effects.temporalEnabled;
	glRaytracingEffectsOptions_t o = *options;

	o.shadowsEnabled = o.shadowsEnabled ? 1u : 0u;
	o.shadowStrength = glRaytracingClamp(o.shadowStrength, 0.0f, 2.0f);
	o.shadowSamples = glRaytracingClamp(o.shadowSamples, 1u, 16u);
	o.shadowSoftness = glRaytracingClamp(o.shadowSoftness, 0.0f, 4.0f);
	o.shadowMaxDistance = glRaytracingClamp(o.shadowMaxDistance, 1.0f, 65536.0f);
	o.shadowCullMode = glRaytracingClamp(o.shadowCullMode, 0u, 2u);
	o.contactShadows = o.contactShadows ? 1u : 0u;
	o.contactShadowLength = glRaytracingClamp(o.contactShadowLength, 0.0f, 4096.0f);
	o.sunEnabled = o.sunEnabled ? 1u : 0u;
	o.sunIntensity = glRaytracingClamp(o.sunIntensity, 0.0f, 32.0f);
	o.sunAngularRadius = glRaytracingClamp(o.sunAngularRadius, 0.0f, 10.0f);
	o.sunSamples = glRaytracingClamp(o.sunSamples, 1u, 16u);
	glRaytracingNormalize3(o.sunDirection[0], o.sunDirection[1], o.sunDirection[2]);
	o.sunDirection[3] = 0.0f;
	o.sunColor[0] = glRaytracingClamp(o.sunColor[0], 0.0f, 8.0f);
	o.sunColor[1] = glRaytracingClamp(o.sunColor[1], 0.0f, 8.0f);
	o.sunColor[2] = glRaytracingClamp(o.sunColor[2], 0.0f, 8.0f);
	o.sunColor[3] = 1.0f;
	o.dynamicLightsEnabled = o.dynamicLightsEnabled ? 1u : 0u;
	o.dynamicLightShadows = o.dynamicLightShadows ? 1u : 0u;
	o.maxLights = glRaytracingClamp(o.maxLights, 0u, (uint32_t)GL_RAYTRACING_MAX_LIGHTS);
	o.dynamicLightIntensityScale = glRaytracingClamp(o.dynamicLightIntensityScale, 0.0f, 16.0f);
	o.dynamicLightRadiusScale = glRaytracingClamp(o.dynamicLightRadiusScale, 0.05f, 8.0f);
	o.aoEnabled = o.aoEnabled ? 1u : 0u;
	o.aoSamples = glRaytracingClamp(o.aoSamples, 1u, 32u);
	o.aoRadius = glRaytracingClamp(o.aoRadius, 1.0f, 2048.0f);
	o.aoStrength = glRaytracingClamp(o.aoStrength, 0.0f, 1.0f);
	o.reflectionsEnabled = o.reflectionsEnabled ? 1u : 0u;
	o.reflectionSamples = glRaytracingClamp(o.reflectionSamples, 1u, 8u);
	o.reflectionStrength = glRaytracingClamp(o.reflectionStrength, 0.0f, 4.0f);
	o.reflectionMaxDistance = glRaytracingClamp(o.reflectionMaxDistance, 1.0f, 65536.0f);
	o.reflectionRoughness = glRaytracingClamp(o.reflectionRoughness, 0.0f, 1.0f);
	o.giEnabled = o.giEnabled ? 1u : 0u;
	o.giSamples = glRaytracingClamp(o.giSamples, 1u, 8u);
	o.giStrength = glRaytracingClamp(o.giStrength, 0.0f, 4.0f);
	o.giMaxDistance = glRaytracingClamp(o.giMaxDistance, 1.0f, 8192.0f);
	o.denoiserEnabled = o.denoiserEnabled ? 1u : 0u;
	o.denoiserRadius = glRaytracingClamp(o.denoiserRadius, 0u, 3u);
	o.denoiserStrength = glRaytracingClamp(o.denoiserStrength, 0.0f, 1.0f);
	o.denoiserDepthSigma = glRaytracingClamp(o.denoiserDepthSigma, 0.0f, 4096.0f);
	o.denoiserNormalSigma = glRaytracingClamp(o.denoiserNormalSigma, 1.0f, 128.0f);
	o.temporalEnabled = o.temporalEnabled ? 1u : 0u;
	o.temporalWeight = glRaytracingClamp(o.temporalWeight, 0.0f, 0.95f);
	o.temporalClamp = glRaytracingClamp(o.temporalClamp, 0.0f, 4.0f);
	o.temporalResetThreshold = glRaytracingClamp(o.temporalResetThreshold, 0.0001f, 2.0f);
	o.skyEnabled = o.skyEnabled ? 1u : 0u;
	o.skyStrength = glRaytracingClamp(o.skyStrength, 0.0f, 8.0f);
	o.skySamples = glRaytracingClamp(o.skySamples, 1u, 16u);
	o.skyMaxDistance = glRaytracingClamp(o.skyMaxDistance, 1.0f, 65536.0f);
	o.specularEnabled = o.specularEnabled ? 1u : 0u;
	o.specularStrength = glRaytracingClamp(o.specularStrength, 0.0f, 8.0f);
	o.specularPower = glRaytracingClamp(o.specularPower, 2.0f, 256.0f);
	o.shadowMinVisibility = glRaytracingClamp(o.shadowMinVisibility, 0.0f, 1.0f);
	o.tonemapMode = glRaytracingClamp(o.tonemapMode, 0u, 2u);
	o.hdrWhitePoint = glRaytracingClamp(o.hdrWhitePoint, 0.1f, 32.0f);
	o.bloomStrength = glRaytracingClamp(o.bloomStrength, 0.0f, 4.0f);
	o.bloomThreshold = glRaytracingClamp(o.bloomThreshold, 0.0f, 32.0f);
	o.saturation = glRaytracingClamp(o.saturation, 0.0f, 4.0f);
	o.contrast = glRaytracingClamp(o.contrast, 0.0f, 4.0f);
	o.outputGamma = glRaytracingClamp(o.outputGamma, 0.1f, 4.0f);
	o.debugEffect = glRaytracingClamp(o.debugEffect, 0u, 7u);

	g_glRaytracingLighting.constants.effects = o;
	if (!o.temporalEnabled || oldTemporal != o.temporalEnabled)
		g_glRaytracingLighting.historyValid = 0;
}

void glRaytracingLightingResetHistory(void)
{
	g_glRaytracingLighting.historyValid = 0;
	g_glRaytracingLighting.havePreviousView = 0;
	memset(g_glRaytracingLighting.previousView, 0, sizeof(g_glRaytracingLighting.previousView));
}

void glRaytracingLightingInvalidateOutput(void)
{
	g_glRaytracingCleanVisualDispatchFrame = 0;
	g_glRaytracingCleanVisualHasOutput = 0;
	g_glRaytracingCleanVisualLastOutput = nullptr;
	glRaytracingLightingResetHistory();
}

void glRaytracingLightingSetNormalReconstructSign(float signValue)
{
	g_glRaytracingLighting.constants.normalReconstructZ = signValue;
}

void glRaytracingLightingEnableSpecular(int enable)
{
	g_glRaytracingLighting.constants.enableSpecular = enable ? 1u : 0u;
}

void glRaytracingLightingEnableHalfLambert(int enable)
{
	g_glRaytracingLighting.constants.enableHalfLambert = enable ? 1u : 0u;
}

void glRaytracingLightingSetShadowBias(float bias)
{
	g_glRaytracingLighting.constants.shadowBias = bias;
}

void glRaytracingLightingSetExposure(float exposure)
{
	g_glRaytracingLighting.constants.exposure = exposure;
}

void glRaytracingLightingSetLegacyBlend(float legacyBlend)
{
	g_glRaytracingLighting.constants.legacyBlend = legacyBlend;
}

void glRaytracingLightingSetSceneLightGain(float gain)
{
	g_glRaytracingLighting.constants.sceneLightGain = glRaytracingClamp(gain, 1.0f, 4.0f);
}

void glRaytracingLightingSetCameraSpecular(float strength, float power, bool materialAware)
{
	g_glRaytracingLighting.constants.cameraSpecular[0] = glRaytracingClamp(strength, 0.0f, 1.0f);
	g_glRaytracingLighting.constants.cameraSpecular[1] = power > 0.0f ? glRaytracingClamp(power, 2.0f, 256.0f) : 0.0f;
	g_glRaytracingLighting.constants.cameraSpecular[2] = materialAware ? 1.0f : 0.0f;
}

void glRaytracingLightingSetIndependentMode(uint32_t mode)
{
	g_glRaytracingLighting.constants.cameraSpecular[3] = mode <= 4u ? (float)mode : 0.0f;
}

void glRaytracingLightingSetDebugMode(uint32_t mode)
{
	g_glRaytracingLighting.constants.debugMode = mode;
}

bool glRaytracingLightingExecute(const glRaytracingLightingPassDesc_t* pass, bool diagnostic)
{
	if (glRaytracingShouldAbortWork())
		return false;

	if (!g_glRaytracingLighting.initialized || !pass)
		return false;

	// First integration is deliberately limited to non-temporal, non-spatial
	// filtering and per-frame dispatch. Other modes retain the reference path.
	const auto& currentEffects=g_glRaytracingLighting.constants.effects;
	uint32_t independentMode=0;
	const char* integrationGate="reference_or_untrusted";
	if(pass->independentAlbedoTexture && pass->bakedRadianceTexture && pass->atmosphereTexture && !diagnostic){
		const auto desc=pass->independentAlbedoTexture->GetDesc();
		const auto rawDesc=pass->bakedRadianceTexture->GetDesc();
		const auto atmosDesc=pass->atmosphereTexture->GetDesc();
		integrationGate="incompatible_resolve_or_dispatch";
		if(!currentEffects.denoiserEnabled && !currentEffects.temporalEnabled &&
           !currentEffects.giEnabled && !currentEffects.reflectionsEnabled && !currentEffects.skyEnabled && !currentEffects.sunEnabled &&
           !currentEffects.tonemapMode && currentEffects.bloomStrength<=0.0f &&
           fabsf(currentEffects.saturation-1.0f)<0.001f && fabsf(currentEffects.contrast-1.0f)<0.001f &&
           fabsf(currentEffects.outputGamma-1.0f)<0.001f &&
           !g_glRaytracingLighting.constants.debugMode && !currentEffects.debugEffect &&
           pass->outputFormat==DXGI_FORMAT_R16G16B16A16_FLOAT &&
		   g_glRaytracingCleanVisualPerformance.dispatchInterval==1 &&
		   desc.Format==DXGI_FORMAT_R16G16B16A16_FLOAT &&
		   desc.Width==pass->width && desc.Height==pass->height && rawDesc.Format==DXGI_FORMAT_R16G16B16A16_FLOAT && rawDesc.Width==pass->width && rawDesc.Height==pass->height &&
           atmosDesc.Format==DXGI_FORMAT_R8G8B8A8_UNORM && atmosDesc.Width==pass->width && atmosDesc.Height==pass->height){
			independentMode=pass->p02HDRMode==2?2u:1u;integrationGate=independentMode==2?"calibration_clip":"calibrated_linear_hdr";
		}
	}
	const uint32_t previousMode=g_glRaytracingLighting.constants.independentAlbedo;
	if(previousMode!=independentMode && !diagnostic)glRaytracingLightingInvalidateOutput();
	g_glRaytracingLighting.constants.independentAlbedo=independentMode;
	if(!diagnostic && QD3D12_P01Enabled() && (previousMode!=independentMode || QD3D12_IsFinalCaptureRequested()))
		Com_Printf("P02B6D2_DXR active=%u gate=%s previous=%u bakedCodeSeparate=1 hdrFP16=1 atmosphere=1 exposureInRaw=1\n",independentMode,integrationGate,previousMode);
	if(!diagnostic && QD3D12_P01Enabled())
		QD3D12_P01Sample("p02b6e_effective_hdr_mode",double(independentMode));
	if(!diagnostic && QD3D12_IsFinalCaptureRequested()){
		Com_Printf("P02B6E_GATE frame=%llu active=%u denoiser=%u temporal=%u gi=%u reflections=%u sky=%u sun=%u tonemap=%u bloom=%g sat=%g contrast=%g gamma=%g debug=%u effect=%u interval=%u format=%u\n",
			(unsigned long long)QD3D12_CurrentProfileStamp().frame,independentMode,(unsigned)currentEffects.denoiserEnabled,(unsigned)currentEffects.temporalEnabled,
			(unsigned)currentEffects.giEnabled,(unsigned)currentEffects.reflectionsEnabled,(unsigned)currentEffects.skyEnabled,(unsigned)currentEffects.sunEnabled,
			(unsigned)currentEffects.tonemapMode,currentEffects.bloomStrength,currentEffects.saturation,currentEffects.contrast,currentEffects.outputGamma,
			(unsigned)g_glRaytracingLighting.constants.debugMode,(unsigned)currentEffects.debugEffect,(unsigned)g_glRaytracingCleanVisualPerformance.dispatchInterval,(unsigned)pass->outputFormat);
		if(pass->independentAlbedoTexture&&pass->bakedRadianceTexture&&pass->atmosphereTexture){
			const auto a=pass->independentAlbedoTexture->GetDesc(),b=pass->bakedRadianceTexture->GetDesc(),c=pass->atmosphereTexture->GetDesc();
			Com_Printf("P02B6E_INPUT_ABI frame=%llu expected=%ux%u albedo=%llux%u/%u baked=%llux%u/%u atmos=%llux%u/%u\n",
				(unsigned long long)QD3D12_CurrentProfileStamp().frame,pass->width,pass->height,(unsigned long long)a.Width,a.Height,(unsigned)a.Format,
				(unsigned long long)b.Width,b.Height,(unsigned)b.Format,(unsigned long long)c.Width,c.Height,(unsigned)c.Format);
		}
	}
	// Re-use the previous full-resolution DXR lighting texture on optional
	// interval frames. No low-resolution upscale or block composite is used.
	if (!diagnostic && pass->outputTexture != g_glRaytracingCleanVisualLastOutput)
	{
		g_glRaytracingCleanVisualLastOutput = pass->outputTexture;
		g_glRaytracingCleanVisualDispatchFrame = 0;
		g_glRaytracingCleanVisualHasOutput = 0;
		g_glRaytracingLighting.historyValid = 0;
	}
	if (!diagnostic && g_glRaytracingCleanVisualHasOutput &&
		g_glRaytracingCleanVisualPerformance.dispatchInterval > 1)
	{
		++g_glRaytracingCleanVisualDispatchFrame;
		if ((g_glRaytracingCleanVisualDispatchFrame % g_glRaytracingCleanVisualPerformance.dispatchInterval) != 0)
			return true;
	}

	if (!pass->albedoTexture ||
		!pass->depthTexture ||
		!pass->normalTexture ||
		!pass->positionTexture ||
		!pass->outputTexture ||
		!pass->topLevelAS)
	{
		return false;
	}

	if (pass->width == 0 || pass->height == 0)
		return false;

	const glRaytracingEffectsOptions_t& effects = g_glRaytracingLighting.constants.effects;
	const bool needsResolve =
		independentMode!=0 || effects.denoiserEnabled != 0 ||
		effects.temporalEnabled != 0 ||
		effects.tonemapMode != 0 ||
		effects.bloomStrength > 0.0f ||
		fabsf(effects.saturation - 1.0f) > 0.001f ||
		fabsf(effects.contrast - 1.0f) > 0.001f ||
		fabsf(effects.outputGamma - 1.0f) > 0.001f;

	const bool useComputeResolve=!diagnostic && independentMode==1 && pass->p02HDRMode==3 && needsResolve &&
		g_glRaytracingLighting.p02ComputeResolvePSO.Get()!=nullptr;
	if(!diagnostic && QD3D12_P01Enabled())
		QD3D12_P01Sample("p02b6e1_compute_resolve",useComputeResolve?1.0:0.0);
	if(!diagnostic && QD3D12_IsFinalCaptureRequested())
		Com_Printf("P02B6E1_RESOLVE frame=%llu requested=%u hdr=%u compute=%u reason=%s\n",
			(unsigned long long)QD3D12_CurrentProfileStamp().frame,pass->p02HDRMode,independentMode,(unsigned)useComputeResolve,
			useComputeResolve?"compute_active":pass->p02HDRMode!=3?"reference_requested":independentMode!=1?"hdr_gate":"compute_pso_unavailable");

	if (diagnostic && (needsResolve || !effects.dynamicLightsEnabled || !effects.maxLights))
		return false;

	if (needsResolve && !glRaytracingLightingEnsureLabTextures(pass))
		return false;

	g_glRaytracingLighting.constants.screenSize[0] = (float)pass->width;
	g_glRaytracingLighting.constants.screenSize[1] = (float)pass->height;
	g_glRaytracingLighting.constants.screenSize[2] = 1.0f / (float)pass->width;
	g_glRaytracingLighting.constants.screenSize[3] = 1.0f / (float)pass->height;

	ID3D12Resource* primaryOutput = needsResolve
		? g_glRaytracingLighting.labRawTexture.Get()
		: pass->outputTexture;

	// Wait for the previous DXR command list before rewriting upload buffers or
	// shader-visible descriptors. Performance v2 already waits here to recycle
	// its single command allocator; moving the wait before CPU writes closes a
	// resource-lifetime race without adding another fence wait.
	if (!glRaytracingBeginCmd())
		return false;

	if(!glRaytracingLightingUploadLights(!diagnostic)){
        // BeginCmd reset an empty list. Do not execute a stale frame.
        GLR_CHECK(g_glRaytracingCmd.cmdList->Close());
        return false;
    }
    if(!glRaytracingLightingUploadConstants()){
        GLR_CHECK(g_glRaytracingCmd.cmdList->Close());
        return false;
    }
	if (needsResolve)
		glRaytracingLightingUploadResolveConstants();

    const unsigned ticket=g_glRaytracingLighting.constants.independentAlbedoPad[2];
    const bool directProbe=(g_glRaytracingLighting.constants.independentAlbedoPad[1]&0x10000000u)!=0;
    const bool control=ticket && DW_Direct::hardActive(g_glRaytracingLighting.constants.independentAlbedoPad[1]);
    // The existing BeginCmd fence protects both readback and allocator reuse.
    P04Collect();
    auto& p04=g_glRaytracingLighting.audit;
    P04DRetire();
    bool sampleP04=!diagnostic && QD3D12_P01Enabled() && g_glRaytracingLighting.constants.debugMode==6 &&
        pass->width>=64 && pass->height>=36 && (p04.interval++%16)==0;
    if(sampleP04){
        QD3D12_P01Sample("p04e2_game_shadows",effects.shadowsEnabled);
        QD3D12_P01Sample("p04e2_game_dynamic_shadows",effects.dynamicLightShadows);
        QD3D12_P01Sample("p04e2_scene_count",g_glRaytracingLighting.selectedSceneLightCount);
        P04Snapshot(p04);
        if(!P04DUpload(p04)){QD3D12_P01Sample("p04d_upload_error",1);sampleP04=false;}
    }


	glRaytracingLightingCreatePerPassDescriptors(
		pass,
		0,
		primaryOutput,
		nullptr,
		nullptr);
	if (needsResolve)
	{
		glRaytracingLightingCreatePerPassDescriptors(
			pass,
			GL_RAYTRACING_LAB_DESCRIPTORS_PER_PASS,
			pass->outputTexture,
			g_glRaytracingLighting.labRawTexture.Get(),
			effects.temporalEnabled ? g_glRaytracingLighting.labHistoryTexture.Get() : nullptr);
	}

	if (needsResolve)
	{
		glRaytracingTransition(
			g_glRaytracingCmd.cmdList.Get(),
			g_glRaytracingLighting.labRawTexture.Get(),
			g_glRaytracingLighting.labRawState,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		g_glRaytracingLighting.labRawState = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
	}
	else
	{
		glRaytracingTransition(
			g_glRaytracingCmd.cmdList.Get(),
			pass->outputTexture,
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
	}

	ID3D12DescriptorHeap* heaps[] = { g_glRaytracingLighting.descriptorHeap.Get() };
	g_glRaytracingCmd.cmdList->SetDescriptorHeaps(_countof(heaps), heaps);
	g_glRaytracingCmd.cmdList->SetComputeRootSignature(g_glRaytracingLighting.globalRootSig.Get());
	g_glRaytracingCmd.cmdList->SetPipelineState1(g_glRaytracingLighting.rtStateObject.Get());

	const UINT shaderRecordSize =
		(UINT)glRaytracingAlignUp(
			D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES,
			D3D12_RAYTRACING_SHADER_RECORD_BYTE_ALIGNMENT);

	D3D12_DISPATCH_RAYS_DESC rays = {};
	rays.RayGenerationShaderRecord.StartAddress = g_glRaytracingLighting.raygenTable.gpuVA;
	rays.RayGenerationShaderRecord.SizeInBytes = shaderRecordSize;
	rays.MissShaderTable.StartAddress = g_glRaytracingLighting.missTable.gpuVA;
	rays.MissShaderTable.SizeInBytes = shaderRecordSize;
	rays.MissShaderTable.StrideInBytes = shaderRecordSize;
	rays.HitGroupTable.StartAddress = g_glRaytracingLighting.hitTable.gpuVA;
	rays.HitGroupTable.SizeInBytes = shaderRecordSize;
	rays.HitGroupTable.StrideInBytes = shaderRecordSize;
	rays.Width = pass->width;
	rays.Height = pass->height;
	rays.Depth = 1;

	D3D12_GPU_DESCRIPTOR_HANDLE gpuBase = g_glRaytracingLighting.descriptorHeap->GetGPUDescriptorHandleForHeapStart();
	g_glRaytracingCmd.cmdList->SetComputeRootDescriptorTable(
		0,
		glRaytracingOffsetGpu(gpuBase, g_glRaytracingLighting.descriptorStride, 0));
	g_glRaytracingCmd.cmdList->SetComputeRootDescriptorTable(
		1,
		glRaytracingOffsetGpu(gpuBase, g_glRaytracingLighting.descriptorStride, 11));
	g_glRaytracingCmd.cmdList->SetComputeRootConstantBufferView(
		2,
		g_glRaytracingLighting.constantBuffer.gpuVA);
    auto* p04cl=g_glRaytracingCmd.cmdList.Get();
    if(sampleP04 && !p04.transitions.empty())
        p04cl->ResourceBarrier(UINT(p04.transitions.size()),p04.transitions.data());
    p04cl->SetComputeRootShaderResourceView(5,p04.geometry.gpuVA);
    p04cl->SetComputeRootDescriptorTable(6,glRaytracingOffsetGpu(gpuBase,g_glRaytracingLighting.descriptorStride,p04Heap));
    p04cl->SetComputeRootUnorderedAccessView(3,p04.gpu.gpuVA);
    const UINT probeParams[2]={sampleP04?p04.serial:0u,0u};
    p04cl->SetComputeRoot32BitConstants(4,2,probeParams,0);
    if (!diagnostic)
        g_glRaytracingCmd.profile.Begin(g_glRaytracingCmd.cmdList.Get(), P01_DISPATCH);
	g_glRaytracingCmd.cmdList->DispatchRays(&rays);
	if (!diagnostic)
		g_glRaytracingCmd.profile.End(g_glRaytracingCmd.cmdList.Get(), P01_DISPATCH);

    unsigned available=0;
    p04.fixture=p04.checkPass=0;
    if(control){
        available=(g_glRaytracingLighting.constants.independentAlbedoPad[1]&0x02000000u)?1u:0u;
        const auto* sky=DW_Direct::batch().sky;
        if(sky && (g_glRaytracingLighting.constants.independentAlbedoPad[1]&0x10000u)){
            if(sky->panels.size()>sky->flames)available|=4u;
            if(sky->flames)available|=8u;
        }
        for(unsigned i=0;i<g_glRaytracingLighting.selectedSceneLightCount;++i){
            const auto& row=g_glRaytracingLighting.selectedLights[i];
            if(row.twoSided==DW_Direct::arcMarker && row.intensity>0)available|=32u;
            if(row.halfWidth>0 && row.intensity>0 && row.type==GL_RAYTRACING_LIGHT_TYPE_POINT)
                available|=(row.halfWidth>2048 && row.halfWidth<=4096)?2u:row.halfHeight>=1?4u:(row.halfHeight<0 || (row.halfHeight>0 && row.twoSided))?8u:16u;
        }
        static unsigned mixedSerial=0,checks=0;
        const auto frame=QD3D12_CurrentProfileStamp().frame;
        const bool door=DW_DoorProbe::motion().active(frame);
        p04.checkPass=door && DW_Direct::evidenceState().lastDoor==frame ?
            9u:DW_Direct::checkPass(checks++,(available&12u)!=0);
        p04.fixture=DW_Direct::fixturePass(available,mixedSerial);
        if((available&12u)==12u)++mixedSerial;
        // Reuse the existing control slots on active pulses. Ordinary
        // audits between pulses retain independent actor and fixture probes.
        if(DW_Direct::evidenceState().arcPair(frame,available)){
            p04.fixture=14;  // unoccluded Tesla
            p04.checkPass=15; // Tesla removed
        }
    }
    if(ticket){
        g_glRaytracingCmd.profile.Begin(p04cl,ULA03A_PROBE);
        auto probe=rays;probe.Width=32;probe.Height=18;
        // Disjoint stores to each pair. No diagnostic output to the frame.
        for(unsigned path=3;path<=(control?6u:5u);++path){
            p04cl->SetComputeRoot32BitConstant(4,path,1);
            p04cl->DispatchRays(&probe);
        }
        if(control){
            p04cl->SetComputeRoot32BitConstant(4,p04.checkPass,1);
            p04cl->DispatchRays(&probe);
        }
        if(p04.fixture){
            p04cl->SetComputeRoot32BitConstant(4,p04.fixture,1);
            p04cl->DispatchRays(&probe);
        }
        p04cl->SetComputeRoot32BitConstant(4,0u,1);
    }
    if(sampleP04){
        D3D12_RESOURCE_BARRIER sync{};
        sync.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;sync.UAV.pResource=p04.gpu.resource.Get();
        auto batch=rays;batch.Width=32;batch.Height=18;
        // Alternate order to distribute first-dispatch overhead across both measurements.
        for(unsigned j=0;j<2;++j){
            const bool alpha=((p04.serial+j)&1u)!=0;
            const unsigned query=alpha?P04_ALPHA:P04_OPAQUE;
            p04cl->ResourceBarrier(1,&sync);
            p04cl->SetComputeRoot32BitConstant(4,alpha?2u:1u,1);
            g_glRaytracingCmd.profile.Begin(p04cl,query);
            p04cl->DispatchRays(&batch);
            g_glRaytracingCmd.profile.End(p04cl,query);
        }
        p04cl->SetComputeRoot32BitConstant(4,0u,1);
        for(auto& x:p04.transitions)std::swap(x.Transition.StateBefore,x.Transition.StateAfter);
        if(!p04.transitions.empty())p04cl->ResourceBarrier(UINT(p04.transitions.size()),p04.transitions.data());
    }
    if(sampleP04 || ticket){
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource=p04.gpu.resource.Get();
        barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_COPY_SOURCE;
        p04cl->ResourceBarrier(1,&barrier);
        p04cl->CopyBufferRegion(p04.cpu.resource.Get(),0,p04.gpu.resource.Get(),0,control?controlBytes:ticket?(g_glRaytracingLighting.constants.independentAlbedoPad[1]&0x00200000u?targetBytes:directProbe?directBytes:auditBytes):p04Bytes);
        std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);
        p04cl->ResourceBarrier(1,&barrier);
    }
    if(ticket)g_glRaytracingCmd.profile.End(p04cl,ULA03A_PROBE);
    D3D12_RESOURCE_BARRIER uav = {};
    uav.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    uav.UAV.pResource = primaryOutput;
	g_glRaytracingCmd.cmdList->ResourceBarrier(1, &uav);

    // Capture only: inspect the actual FP16 radiance before SDR conversion.
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT hdrFp{};UINT64 hdrBytes=0;bool hdrCaptured=false;
    if(independentMode && QD3D12_IsFinalCaptureRequested()){
        auto& lighting=g_glRaytracingLighting;
        const auto desc=primaryOutput->GetDesc();
        g_glRaytracingCmd.device->GetCopyableFootprints(&desc,0,1,0,&hdrFp,nullptr,nullptr,&hdrBytes);
        if(lighting.hdrReadback.size<hdrBytes)
            lighting.hdrReadback=glRaytracingCreateBuffer(g_glRaytracingCmd.device.Get(),hdrBytes,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_FLAG_NONE);
        if(lighting.hdrReadback.resource){
            glRaytracingTransition(g_glRaytracingCmd.cmdList.Get(),primaryOutput,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
            D3D12_TEXTURE_COPY_LOCATION from{},to{};from.pResource=primaryOutput;from.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            to.pResource=lighting.hdrReadback.resource.Get();to.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;to.PlacedFootprint=hdrFp;
            g_glRaytracingCmd.cmdList->CopyTextureRegion(&to,0,0,0,&from,nullptr);
            glRaytracingTransition(g_glRaytracingCmd.cmdList.Get(),primaryOutput,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            hdrCaptured=true;
        }else Com_Printf("P02B6D_HDR status=readback_unavailable\n");
    }

	if (needsResolve)
	{
		glRaytracingTransition(
			g_glRaytracingCmd.cmdList.Get(),
			g_glRaytracingLighting.labRawTexture.Get(),
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
			D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		g_glRaytracingLighting.labRawState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;

		glRaytracingTransition(
			g_glRaytracingCmd.cmdList.Get(),
			pass->outputTexture,
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS);

		const UINT resolveBase = GL_RAYTRACING_LAB_DESCRIPTORS_PER_PASS;
		g_glRaytracingCmd.cmdList->SetComputeRootDescriptorTable(
			0,
			glRaytracingOffsetGpu(gpuBase, g_glRaytracingLighting.descriptorStride, resolveBase));
		g_glRaytracingCmd.cmdList->SetComputeRootDescriptorTable(
			1,
			glRaytracingOffsetGpu(gpuBase, g_glRaytracingLighting.descriptorStride, resolveBase + 11));
		g_glRaytracingCmd.cmdList->SetComputeRootConstantBufferView(
			2,
			g_glRaytracingLighting.resolveConstantBuffer.gpuVA);
		g_glRaytracingCmd.profile.Begin(g_glRaytracingCmd.cmdList.Get(), P01_RESOLVE);
		if(useComputeResolve){
			g_glRaytracingCmd.cmdList->SetPipelineState(g_glRaytracingLighting.p02ComputeResolvePSO.Get());
			g_glRaytracingCmd.cmdList->Dispatch((pass->width+7u)/8u,(pass->height+7u)/8u,1);
		}else{
			g_glRaytracingCmd.cmdList->DispatchRays(&rays);
		}
		g_glRaytracingCmd.profile.End(g_glRaytracingCmd.cmdList.Get(), P01_RESOLVE);

		uav.UAV.pResource = pass->outputTexture;
		g_glRaytracingCmd.cmdList->ResourceBarrier(1, &uav);

		glRaytracingTransition(
			g_glRaytracingCmd.cmdList.Get(),
			pass->outputTexture,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

		if (effects.temporalEnabled)
		{
			// Store the un-tonemapped full-resolution raw lighting history. This
			// keeps temporal accumulation in the same color domain on every frame.
			glRaytracingTransition(
				g_glRaytracingCmd.cmdList.Get(),
				g_glRaytracingLighting.labRawTexture.Get(),
				g_glRaytracingLighting.labRawState,
				D3D12_RESOURCE_STATE_COPY_SOURCE);
			g_glRaytracingLighting.labRawState = D3D12_RESOURCE_STATE_COPY_SOURCE;
			glRaytracingTransition(
				g_glRaytracingCmd.cmdList.Get(),
				g_glRaytracingLighting.labHistoryTexture.Get(),
				g_glRaytracingLighting.labHistoryState,
				D3D12_RESOURCE_STATE_COPY_DEST);
			g_glRaytracingLighting.labHistoryState = D3D12_RESOURCE_STATE_COPY_DEST;

			g_glRaytracingCmd.cmdList->CopyResource(
				g_glRaytracingLighting.labHistoryTexture.Get(),
				g_glRaytracingLighting.labRawTexture.Get());

			glRaytracingTransition(
				g_glRaytracingCmd.cmdList.Get(),
				g_glRaytracingLighting.labRawTexture.Get(),
				D3D12_RESOURCE_STATE_COPY_SOURCE,
				D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
			g_glRaytracingLighting.labRawState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
			glRaytracingTransition(
				g_glRaytracingCmd.cmdList.Get(),
				g_glRaytracingLighting.labHistoryTexture.Get(),
				D3D12_RESOURCE_STATE_COPY_DEST,
				D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
			g_glRaytracingLighting.labHistoryState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
			g_glRaytracingLighting.historyValid = 1;
		}
		else
		{
			g_glRaytracingLighting.historyValid = 0;
		}
	}
	else
	{
		// The shim composites the lighting texture later in glLightScene(). Do not
		// copy directly to the swapchain here; that would race the normal resolve.
		glRaytracingTransition(
			g_glRaytracingCmd.cmdList.Get(),
			pass->outputTexture,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
		if (!diagnostic)
			g_glRaytracingLighting.historyValid = 0;
	}

	static ULONGLONG nextProfileLog = 0;
	if (!diagnostic && QD3D12_P01Enabled()){
        QD3D12_P01Sample("p02b9_frame_mode",double(g_p02CombatPerfMode));
        QD3D12_P01Sample("p02b9_scene_lights",double(g_glRaytracingLighting.selectedSceneLightCount));
        if((QD3D12_CurrentProfileStamp().frame&15u)==0){
            const auto& state=g_glRaytracingLighting;
            const auto& opt=state.constants.effects;
            const auto* eye=state.constants.cameraPos;
            unsigned points=0,nearby=0;
            for(unsigned i=0;i<state.selectedSceneLightCount;i++){
                const auto& l=state.selectedLights[i];
                if(l.type!=GL_RAYTRACING_LIGHT_TYPE_POINT)continue;
                ++points;
                float dx=l.position.x-eye[0],dy=l.position.y-eye[1],dz=l.position.z-eye[2];
                float r=l.radius*opt.dynamicLightRadiusScale;
                nearby+=dx*dx+dy*dy+dz*dz<r*r;
            }
            QD3D12_P01Sample("p04e1_point_lights",points);
            QD3D12_P01Sample("p04e1_camera_in_radius",nearby);
            QD3D12_P01Sample("p04e1_shadow_samples",opt.shadowSamples);
            QD3D12_P01Sample("p04e1_eye_x",eye[0]);QD3D12_P01Sample("p04e1_eye_y",eye[1]);QD3D12_P01Sample("p04e1_eye_z",eye[2]);
        }
    }
    // All rows in a P01 snapshot refer to the same frame. Avoid hundreds
    // of synchronous console/file writes before submission on dense maps.
    static glRaytracingLight_t sampledLights[GL_RAYTRACING_LIGHT_UPLOAD_CAPACITY]{};
    static unsigned logEpoch=0,logCount=0,logCursor=0,logScene=0;
    static UINT64 logFrame=0;
    if(logEpoch!=g_p04Epoch){logEpoch=g_p04Epoch;logCount=logCursor=0;nextProfileLog=0;}
    if (!diagnostic && QD3D12_P01Enabled() && logCursor==logCount && GetTickCount64() >= nextProfileLog)
    {
        nextProfileLog = GetTickCount64() + 1000;
		const auto& lighting = g_glRaytracingLighting;
		const unsigned limit = lighting.selectedLightCount;
        logFrame=QD3D12_CurrentProfileStamp().frame;
        logScene=lighting.selectedSceneLightCount;logCount=limit;logCursor=0;
        std::copy_n(lighting.selectedLights,limit,sampledLights);
        Com_Printf("P01_DXR width=%u height=%u resolve=%u lights=%u selected=%u meshes=%u instances=%u sceneSelected=%u cameraSelected=%u frame=%llu\n",
            rays.Width, rays.Height, unsigned(needsResolve), glRaytracingLightingGetLightCount(), limit,
            glRaytracingGetMeshCount(), glRaytracingGetInstanceCount(),logScene,limit-logScene,(unsigned long long)logFrame);
    }
    if(!diagnostic && QD3D12_P01Enabled() && logCursor<logCount){
        QD3D12CpuTimer report("cpu_p04e2_light_log_ms");
        const unsigned end=DW_P04E2::batchEnd(logCursor,logCount);
        for(;logCursor<end;++logCursor){
            const auto& light=sampledLights[logCursor];
            Com_Printf("P01_LIGHT slot=%u type=%u origin=%.2f,%.2f,%.2f radius=%.2f intensity=%.2f camera=%u frame=%llu\n",
                logCursor,light.type,light.position.x,light.position.y,light.position.z,light.radius,light.intensity,
                unsigned(logCursor>=logScene),(unsigned long long)logFrame);
        }
        QD3D12_P01Sample("p04e2_log_remaining",logCount-logCursor);
    }

    if (!glRaytracingEndCmd())return false;
    if(ticket){
        p04.stamp=QD3D12_CurrentProfileStamp();p04.auditTicket=ticket;p04.directProbe=directProbe;
        p04.control=control;
        p04.combat=(g_glRaytracingLighting.constants.independentAlbedoPad[1]&0x01000000u)!=0;
        if(control){
            p04.auditWidth=pass->width;p04.auditHeight=pass->height;
            DW_Direct::evidenceState().map(DW_Temporal::history().view.epoch);
            DW_Direct::evidenceState().offer(p04.stamp.frame,available);
            const auto& c=g_glRaytracingLighting.constants;
            QD3D12_P01Sample("ula06b_legacy_blend",c.legacyBlend);
            QD3D12_P01Sample("ula06b_scene_gain",c.sceneLightGain);
            QD3D12_P01Sample("ula06b_radius_scale",c.effects.dynamicLightRadiusScale);
            QD3D12_P01Sample("ula06b_camera_x",c.cameraPos[0]);
            QD3D12_P01Sample("ula06b_camera_y",c.cameraPos[1]);
            QD3D12_P01Sample("ula06b_camera_z",c.cameraPos[2]);
            QD3D12_P01Sample("ula06b_light_count",g_glRaytracingLighting.selectedSceneLightCount);
        }
        p04.solarRGB={};
        if(g_glRaytracingLighting.constants.independentAlbedoPad[1]&0x02000000u){
            const auto& solar=*DW_Direct::batch().sky;
            for(int k=0;k<3;++k)p04.solarRGB[k]=solar.rgb[k]*solar.strength;
        }
        p04.targetProbe=(g_glRaytracingLighting.constants.independentAlbedoPad[1]&0x00200000u)!=0;
        p04.hardProbe=(g_glRaytracingLighting.constants.independentAlbedoPad[1]&0x00400000u)!=0;
        p04.impactProbe=(g_glRaytracingLighting.constants.independentAlbedoPad[1]&0x00800000u)!=0;
        p04.eventProbe=(g_glRaytracingLighting.constants.independentAlbedoPad[1]&0x01000000u)!=0;
        p04.spotProbe=(g_glRaytracingLighting.constants.independentAlbedoPad[1]&0x04000000u)!=0;
        p04.fireProbe=(g_glRaytracingLighting.constants.independentAlbedoPad[1]&0x08000000u)!=0;
        QD3D12_P01Sample("ula03a_issued",1);
        QD3D12_P01Sample("ula03a_ticket",ticket);
        QD3D12_P01Sample("ula03a_world",DW_Spatial::snapshot().count);
    }
    if(sampleP04){p04.pending=true;QD3D12_P01Sample("p04c_issued",1);}

	// The DXR and compatibility renderer command lists use the same D3D12
	// queue. Queue submission order provides the GPU dependency; an immediate
	// CPU fence wait only serializes every frame and destroys performance.
	if ((!g_glRaytracingCleanVisualPerformance.asyncSubmit || hdrCaptured) &&
		!glRaytracingWaitFenceValue(g_glRaytracingCmd.cmdLastFenceValue, "lighting list"))
		return false;
    if(hdrCaptured){
        auto* res=g_glRaytracingLighting.hdrReadback.resource.Get();void* ptr=nullptr;
        const D3D12_RANGE read={0,(SIZE_T)hdrBytes};
        if(SUCCEEDED(res->Map(0,&read,&ptr))){
            UINT64 linear=0,fallback=0,overOne=0,invalid=0,fogLinear=0;float peak=0.0f;double sumLuma=0,sumChroma=0;
            for(UINT y=0;y<pass->height;++y)for(UINT x=0;x<pass->width;++x){
                const auto* q=(const uint16_t*)((const uint8_t*)ptr+hdrFp.Offset+size_t(y)*hdrFp.Footprint.RowPitch+8*x);
                const float flag=DW_P02Half(q[3]);
                if(flag==0.0f){++fallback;continue;}
                if(flag!=1.0f && flag!=2.0f && flag!=3.0f){++invalid;continue;}
                if(flag==2.0f)++fogLinear;
                ++linear;float pixelPeak=0;bool valid=true;
                for(unsigned k=0;k<3;++k){const float value=DW_P02Half(q[k]);if(!std::isfinite(value)||value<0.0f)valid=false;else pixelPeak=(std::max)(pixelPeak,value);}
                if(!valid)++invalid;else {if(pixelPeak>1.0f)++overOne;peak=(std::max)(peak,pixelPeak);
                    const float rr=DW_P02Half(q[0]),gg=DW_P02Half(q[1]),bb=DW_P02Half(q[2]);
                    sumLuma+=0.2126*rr+0.7152*gg+0.0722*bb;
                    sumChroma+=pixelPeak-(std::min)(rr,(std::min)(gg,bb));}
            }
            const D3D12_RANGE noWrites={};res->Unmap(0,&noWrites);
            Com_Printf("P02B7G2_HDR_FOG frame=%llu pixels=%llu\n",(unsigned long long)QD3D12_CurrentProfileStamp().frame,(unsigned long long)fogLinear);
            Com_Printf("P02B6D2_HDR frame=%llu pixels=%llu linear=%llu fallback=%llu overOne=%llu invalid=%llu peak=%g meanLuma=%g meanChroma=%g outputMode=%u status=%s\n",
                QD3D12_CurrentProfileStamp().frame,(unsigned long long)((UINT64)pass->width*pass->height),(unsigned long long)linear,(unsigned long long)fallback,(unsigned long long)overOne,(unsigned long long)invalid,peak,linear?sumLuma/linear:0.0,linear?sumChroma/linear:0.0,independentMode,invalid?"fail":"sampled");
        }else Com_Printf("P02B6D_HDR status=map_failed\n");
    }

	if (!diagnostic && !g_glRaytracingCmd.loggedFirstDispatch && (QD3D12_P00DiagnosticsEnabled() || QD3D12_P01Enabled()))
	{
		const LUID luid = g_glRaytracingCmd.device->GetAdapterLuid();
		Com_Printf("P00 DXR first dispatch: %ux%u resolve=%u\n", rays.Width, rays.Height, unsigned(needsResolve));
		Com_Printf("P02_DXR_SUBMIT frame=%llu fence=%llu adapter=%08X:%08X\n",
			QD3D12_CurrentProfileStamp().frame, g_glRaytracingCmd.cmdLastFenceValue,
			unsigned(luid.HighPart), unsigned(luid.LowPart));
		g_glRaytracingCmd.loggedFirstDispatch = true;
	}

	if (!diagnostic)
		g_glRaytracingCleanVisualHasOutput = 1;
	return true;
}

bool glRaytracingLightingExecuteCapture(const glRaytracingLightingPassDesc_t& pass,
	const glP02LightCaptureMode_t& mode, bool diagnostics, uint64_t frame)
{
	auto& lighting = g_glRaytracingLighting;
	const auto previousFill = lighting.cameraFill;
	const bool hadFill = lighting.hasCameraFill;
	const bool previousSelection = lighting.localLightSelection;
	const uint32_t previousEffect = lighting.constants.effects.debugEffect;
	const uint32_t previousMode = lighting.constants.debugMode;
	const float previousGain = lighting.constants.sceneLightGain;
	glRaytracingLightingSetCameraFill(mode.fill);
	glRaytracingLightingSetLocalLightSelection(mode.localLightSelection);
	glRaytracingLightingSetSceneLightGain(mode.sceneLightGain);
	lighting.constants.effects.debugEffect = diagnostics ? 8u : 0u;
	lighting.constants.debugMode = 0;
	const bool executed = glRaytracingLightingExecute(&pass, true);
	lighting.constants.sceneLightGain = previousGain;
	lighting.constants.debugMode = previousMode;
	lighting.constants.effects.debugEffect = previousEffect;
	lighting.cameraFill = previousFill;
	lighting.hasCameraFill = hadFill;
	lighting.localLightSelection = previousSelection;

	if (executed && diagnostics)
	{
		Com_Printf("P02_CAPTURE_GAIN frame=%llu mode=%s gain=%.2f\n", frame, mode.name,
			glRaytracingClamp(mode.sceneLightGain, 1.0f, 4.0f));
		const auto logLight = [=](const glRaytracingLight_t& light, unsigned index, bool selected, bool camera) {
			Com_Printf("P02_CAPTURE_LIGHT frame=%llu mode=%s index=%u selected=%u fill=%u type=%u origin=%.4f,%.4f,%.4f radius=%.4f intensity=%.4f color=%.4f,%.4f,%.4f\n",
				frame, mode.name, index, unsigned(selected), unsigned(camera), light.type,
				light.position.x, light.position.y, light.position.z, light.radius, light.intensity,
				light.color.x, light.color.y, light.color.z);
		};
		const auto* begin = lighting.selectedSceneIndices;
		const auto* end = begin + lighting.selectedSceneLightCount;
		for (unsigned i = 0; i < lighting.cpuLights.size(); ++i)
			logLight(lighting.cpuLights[i], i, std::find(begin, end, i) != end, false);
		logLight(mode.fill, lighting.selectedSceneLightCount, true, true);
	}
	return executed;
}

glRaytracingLight_t glRaytracingLightingMakePointLight(
	float px, float py, float pz,
	float radius,
	float r, float g, float b,
	float intensity)
{
	glRaytracingLight_t l = {};
	l.position.x = px;
	l.position.y = py;
	l.position.z = pz;
	l.radius = radius;

	l.color.x = r;
	l.color.y = g;
	l.color.z = b;
	l.intensity = intensity;

	l.normal.x = 0.0f;
	l.normal.y = 0.0f;
	l.normal.z = 1.0f;
	l.type = GL_RAYTRACING_LIGHT_TYPE_POINT;

	l.axisU.x = 1.0f;
	l.axisU.y = 0.0f;
	l.axisU.z = 0.0f;
	l.halfWidth = 0.0f;

	l.axisV.x = 0.0f;
	l.axisV.y = 1.0f;
	l.axisV.z = 0.0f;
	l.halfHeight = 0.0f;

	l.samples = 1;
	l.twoSided = 0;
	l.persistant = 0.0f;
	l.skipLegacyShadow = 0.0f;
	return l;
}

glRaytracingLight_t glRaytracingLightingMakeRectLight(
	float px, float py, float pz,
	float nx, float ny, float nz,
	float ux, float uy, float uz,
	float vx, float vy, float vz,
	float halfWidth, float halfHeight,
	float r, float g, float b,
	float intensity,
	uint32_t samples,
	uint32_t twoSided)
{
	glRaytracingLight_t l = {};

	glRaytracingNormalize3(nx, ny, nz);
	glRaytracingNormalize3(ux, uy, uz);
	glRaytracingNormalize3(vx, vy, vz);

	if ((nx == 0.0f && ny == 0.0f && nz == 0.0f) &&
		!((ux == 0.0f && uy == 0.0f && uz == 0.0f) ||
			(vx == 0.0f && vy == 0.0f && vz == 0.0f)))
	{
		glRaytracingCross3(ux, uy, uz, vx, vy, vz, nx, ny, nz);
		glRaytracingNormalize3(nx, ny, nz);
	}

	l.position.x = px;
	l.position.y = py;
	l.position.z = pz;

	// Reuse radius as influence/falloff range for the rect light.
	l.radius = (halfWidth > halfHeight ? halfWidth : halfHeight) * 6.0f;

	l.color.x = r;
	l.color.y = g;
	l.color.z = b;
	l.intensity = intensity;

	l.normal.x = nx;
	l.normal.y = ny;
	l.normal.z = nz;
	l.type = GL_RAYTRACING_LIGHT_TYPE_RECT;

	l.axisU.x = ux;
	l.axisU.y = uy;
	l.axisU.z = uz;
	l.halfWidth = halfWidth;

	l.axisV.x = vx;
	l.axisV.y = vy;
	l.axisV.z = vz;
	l.halfHeight = halfHeight;

	l.samples = samples ? samples : 4u;
	l.twoSided = twoSided ? 1u : 0u;
	l.persistant = 0.0f;
	l.skipLegacyShadow = 0.0f;

	return l;
}

uint32_t glRaytracingLightingGetLightCount(void)
{
	return uint32_t(g_glRaytracingLighting.cpuLights.size()) + unsigned(g_glRaytracingLighting.hasCameraFill);
}


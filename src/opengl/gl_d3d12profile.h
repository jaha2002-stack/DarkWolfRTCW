#pragma once

#include <cstdint>
#include <d3d12.h>
#include <wrl/client.h>

struct QD3D12ProfileStamp
{
	UINT64 frame = 0;
	bool replay = false;
};

bool QD3D12_P01Enabled();
QD3D12ProfileStamp QD3D12_CurrentProfileStamp();
void QD3D12_P01SampleAt(const char* metric, double value, QD3D12ProfileStamp stamp);
void QD3D12_P01Sample(const char* metric, double value);

class QD3D12CpuTimer
{
public:
	explicit QD3D12CpuTimer(const char* name) : metric(name)
	{
		if (QD3D12_P01Enabled())
		{
			stamp = QD3D12_CurrentProfileStamp();
			QueryPerformanceCounter(&start);
		}
	}

	~QD3D12CpuTimer()
	{
		Finish();
	}

	void Finish()
	{
		if (!start.QuadPart)
			return;
		static const LONGLONG frequency = []()
		{
			LARGE_INTEGER result = {};
			QueryPerformanceFrequency(&result);
			return result.QuadPart;
		}();

		LARGE_INTEGER end = {};
		QueryPerformanceCounter(&end);
		QD3D12_P01SampleAt(metric, 1000.0 * (end.QuadPart - start.QuadPart) / frequency, stamp);
		start.QuadPart = 0;
	}

private:
	const char* metric;
	QD3D12ProfileStamp stamp;
	LARGE_INTEGER start = {};
};

template<UINT PassCount>
class QD3D12TimestampQueries
{
public:
	void Init(ID3D12Device* device, ID3D12CommandQueue* queue)
	{
		if (!QD3D12_P01Enabled() ||
			FAILED(queue->GetTimestampFrequency(&frequency)) || !frequency)
			return;

		D3D12_QUERY_HEAP_DESC queries = {};
		queries.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
		queries.Count = PassCount * 2;
		HRESULT hr = device->CreateQueryHeap(&queries, IID_PPV_ARGS(&heap));
		if (FAILED(hr))
		{
			QD3D12_P01Sample("timestamp_init_hresult", unsigned(hr));
			return;
		}

		D3D12_HEAP_PROPERTIES properties = {};
		properties.Type = D3D12_HEAP_TYPE_READBACK;
		properties.CreationNodeMask = properties.VisibleNodeMask = 1;
		D3D12_RESOURCE_DESC buffer = {};
		buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		buffer.Width = PassCount * 2 * sizeof(UINT64);
		buffer.Height = buffer.DepthOrArraySize = buffer.MipLevels = 1;
		buffer.SampleDesc.Count = 1;
		buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		hr = device->CreateCommittedResource(&properties, D3D12_HEAP_FLAG_NONE, &buffer,
			D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readback));
		if (FAILED(hr))
			QD3D12_P01Sample("timestamp_init_hresult", unsigned(hr));
	}

	void Begin(ID3D12GraphicsCommandList* list, UINT pass)
	{
		if (readback)
		{
			stamps[pass] = QD3D12_CurrentProfileStamp();
			list->EndQuery(heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, pass * 2);
		}
	}

	void End(ID3D12GraphicsCommandList* list, UINT pass)
	{
		if (!readback)
			return;

		const UINT index = pass * 2;
		list->EndQuery(heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, index + 1);
		list->ResolveQueryData(heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, index, 2,
			readback.Get(), index * sizeof(UINT64));
		pending[pass] = true;
	}

	// The caller supplies the fence protecting the list that resolved these queries.
	void Collect(UINT pass, const char* metric, ID3D12Fence* fence, UINT64 submission)
	{
		if (!pending[pass] || !submission)
			return;

		const UINT64 completed = fence->GetCompletedValue();
		if (completed == UINT64_MAX || completed < submission)
			return;

		pending[pass] = false;
		const SIZE_T offset = pass * 2 * sizeof(UINT64);
		const D3D12_RANGE read = { offset, offset + 2 * sizeof(UINT64) };
		void* mapped = nullptr;
		if (FAILED(readback->Map(0, &read, &mapped)))
			return;

		const UINT64* ticks = static_cast<const UINT64*>(mapped) + pass * 2;
		if (ticks[1] >= ticks[0])
			QD3D12_P01SampleAt(metric, 1000.0 * (ticks[1] - ticks[0]) / frequency, stamps[pass]);
		const D3D12_RANGE written = { 0, 0 };
		readback->Unmap(0, &written);
	}

private:
	Microsoft::WRL::ComPtr<ID3D12QueryHeap> heap;
	Microsoft::WRL::ComPtr<ID3D12Resource> readback;
	UINT64 frequency = 0;
	bool pending[PassCount] = {};
	QD3D12ProfileStamp stamps[PassCount];
};

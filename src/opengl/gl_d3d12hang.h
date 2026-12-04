#pragma once

struct QD3D12HangLane;
enum class QD3D12HangThread { Renderer, Game };

class QD3D12HangScope
{
public:
	explicit QD3D12HangScope(const char* stage, QD3D12HangThread thread = QD3D12HangThread::Renderer);
	~QD3D12HangScope();

	QD3D12HangScope(const QD3D12HangScope&) = delete;
	QD3D12HangScope& operator=(const QD3D12HangScope&) = delete;

private:
	QD3D12HangLane* lane = nullptr;
	const char* previous = nullptr;
};

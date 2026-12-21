#pragma once
struct P04Audit {
    unsigned channels[2048]{};
    struct Stage { unsigned pre=0,post=0,alpha=0,plus=0,other=0,depth=0,rejected=0; };
    Stage stages[DW_P04F::Routes]{};
    bool afterDXR=false,track=false;
    unsigned char expected[2048]{};
    struct Slot {
        unsigned channels[2048]{};
        unsigned char expected[2048]{};
        ComPtr<ID3D12DescriptorHeap> heap;
        ComPtr<ID3D12Resource> gpu,cpu;
        QD3D12ProfileStamp stamp{};
        UINT64 fenceTarget=0;
        UINT width=0,height=0;
        DW_P04A::ViewRect rect{}; float matrix[16]{};
        bool pending=false;
    } slots[QD3D12_FrameCount];
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pso;
    UINT64 frame=0,logged=0;
    DW_P04A::ViewRect rect{}; float matrix[16]{};
    bool requested=false,ready=false,view=false;
};

// Included only by the D3D12 shim. Descriptors, output and readback belong to
// the same window/allocator slot. No waits beyond the existing slot fence.
#include "dw_p04a_shader.h"
namespace DW_P04A {
constexpr UINT bytes=sizeof(Pixel)*count;
static bool enabled(){
    static const bool optIn=QD3D12_EnvFlag("DARKWOLF_P04A");
    return optIn && QD3D12_P01Enabled();
}
static bool setup(QD3D12Window& w){
    auto* dev=g_gl.device.Get();
    if(!dev)return false;
    auto& a=w.audit;
    ComPtr<ID3DBlob> shader,sig,err;
    if(FAILED(D3DCompile(dwP04Shader,sizeof(dwP04Shader)-1,nullptr,nullptr,nullptr,
        "CSMain","cs_5_0",D3DCOMPILE_ENABLE_STRICTNESS,0,&shader,&err)))return false;
    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;range.NumDescriptors=8;
    D3D12_ROOT_PARAMETER roots[3]{};
    roots[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    roots[0].DescriptorTable.NumDescriptorRanges=1;roots[0].DescriptorTable.pDescriptorRanges=&range;
    roots[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
    roots[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;roots[2].Constants.Num32BitValues=1;
    D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=3;desc.pParameters=roots;
    err.Reset();
    if(FAILED(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&sig,&err)))return false;
    if(FAILED(dev->CreateRootSignature(0,sig->GetBufferPointer(),sig->GetBufferSize(),IID_PPV_ARGS(&a.root))))return false;
    D3D12_COMPUTE_PIPELINE_STATE_DESC cs{};cs.pRootSignature=a.root.Get();
    cs.CS.pShaderBytecode=shader->GetBufferPointer();cs.CS.BytecodeLength=shader->GetBufferSize();
    if(FAILED(dev->CreateComputePipelineState(&cs,IID_PPV_ARGS(&a.pso))))return false;
    for(auto& slot:a.slots){
        D3D12_DESCRIPTOR_HEAP_DESC heap{};
        heap.NumDescriptors=8;heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heap.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if(FAILED(dev->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&slot.heap))))return false;
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;hp.CreationNodeMask=hp.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC buf{};buf.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        buf.Width=bytes;buf.Height=1;buf.DepthOrArraySize=1;buf.MipLevels=1;
        buf.SampleDesc.Count=1;buf.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;buf.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        if(FAILED(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&buf,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
            nullptr,IID_PPV_ARGS(&slot.gpu))))return false;
        hp.Type=D3D12_HEAP_TYPE_READBACK;buf.Flags=D3D12_RESOURCE_FLAG_NONE;
        if(FAILED(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&buf,D3D12_RESOURCE_STATE_COPY_DEST,
            nullptr,IID_PPV_ARGS(&slot.cpu))))return false;
    }
    return true;
}
static void collect(QD3D12Window& w){
    auto& slot=w.audit.slots[w.frameIndex];
    if(!slot.pending || !g_gl.fence)return;
    const auto completed=g_gl.fence->GetCompletedValue();
    if(completed==UINT64(-1) || completed<slot.fenceTarget)return;
    slot.pending=false;
    auto log=[&](const char* key,double v){QD3D12_P01SampleAt(key,v,slot.stamp);};
    D3D12_RANGE read{0,bytes};void* data=nullptr;
    if(FAILED(slot.cpu->Map(0,&read,&data))){log("p04a_map_error",1);return;}
    Metrics m{},full{};
    const auto& r=slot.rect;
    const bool valid=r.valid(slot.width,slot.height);
    const bool partial=valid && (r.w!=slot.width || r.h!=slot.height);
    log("p04b1_rect_valid",valid);log("p04b1_rect_x",r.x);log("p04b1_rect_y",r.y);
    log("p04b1_rect_w",r.w);log("p04b1_rect_h",r.h);
    for(unsigned i=0;i<count;++i){
        Pixel pixel;
        memcpy(&pixel,static_cast<const unsigned char*>(data)+i*sizeof(Pixel),sizeof(Pixel));
        if(partial)full.add(pixel,slot.matrix,slot.width,slot.height,slot.expected);
        m.add(pixel,slot.matrix,slot.width,slot.height,slot.expected,partial?&r:nullptr,slot.channels);
    }
    D3D12_RANGE empty{0,0};slot.cpu->Unmap(0,&empty);
    log("p04b1_outside",m.outside);log("p04b1_inside",count-m.outside);
    log("p04b1_full_missing",partial?full.missing:m.missing);
    log("p04b1_full_xy",partial?full.xyBad:m.xyBad);
    log("p04b1_stone_to_grass",m.rockToGrass);
    for(unsigned id=1;id<=2048;++id)if(m.hits[id-1]){
        char key[32];snprintf(key,sizeof(key),"p04b1_id_%04u",id);log(key,m.hits[id-1]);
        if(m.noSource[id-1]){snprintf(key,sizeof(key),"p04f_noBase_%04u",id);log(key,m.noSource[id-1]);}
        if(m.noResponse[id-1]){snprintf(key,sizeof(key),"p04f_noBake_%04u",id);log(key,m.noResponse[id-1]);}
    }
    log("p04b_identified",m.identified);
    log("p04f_bad",m.channels.bad);
    log("p04f_noBase",m.channels.noBase);
    log("p04f_noBake",m.channels.noBake);
    log("p04f1_preFog",m.channels.preFog);
    log("p04f1_preFogUnlit",m.channels.preFogUnlit);
    log("p04f1_blocked",m.channels.blocked);
    log("p04f1_combine",m.channels.combine);
    log("p04f1_terrain",m.channels.terrain);
    log("p04f2_terrain_stack",m.channels.terrainStack);
    log("p04f2_terrain_invalid",m.channels.terrainInvalid);
    log("p04f1_absent",m.channels.absent);
    log("p04f1_malformed",m.channels.malformed);
    log("p04f1_coverage",m.channels.coverage);
    log("p04f_baked",m.channels.baked);
    log("p04f_unbaked",m.channels.unbaked);
    log("p04f_unlit",m.channels.unlit);
    log("p04f_metal",m.channels.metal);
    log("p04f_unknownAlpha",m.channels.unknownAlpha);
    log("p04f_normalFallback",m.channels.normalFallback);
    log("p04f_emissionHint",m.channels.emissionHint);
    log("p04f_overlay",m.channels.overlay);
    log("p04f_invalidTransmission",m.channels.invalidTransmission);log("p04b_missing",m.missing);
    log("p04b_mismatch",m.mismatch);log("p04b_unique",m.unique);
    log("p04b_unknown",m.unknown);log("p04b_refined",m.refined);
    for(unsigned c=0;c<16;c++){
        char key[40];snprintf(key,sizeof(key),"p04b_semantic_%02u",c);log(key,m.semanticCounts[c]);
    }
    log("p04a_samples",count);log("p04a_width",slot.width);log("p04a_height",slot.height);
    log("p04a_foreground",m.foreground);log("p04a_nonfinite",m.invalid);log("p04a_depth_range",m.range);
    log("p04a_flag_fraction",m.fraction);log("p04a_flag_range",m.outOfRange);
    log("p04a_bad_flags",m.flagError);log("p04a_weapon",m.weapon);log("p04a_zero_normal",m.zeroNormal);
    log("p04a_nonunit",m.nonUnit);log("p04a_base_valid",m.validBase);log("p04a_hdr",m.hdr);log("p04a_fog",m.fog);
    log("p04a_moving",m.moving);log("p04a_motion_px_sum",m.motionPixels);log("p04a_motion_z",m.depthMotion);
    log("p04a_quiet_xy",m.quiet);log("p04a_quiet_z_delta",m.quietZ);
    log("p04a_projected",m.projected);log("p04a_xy_outliers",m.xyBad);log("p04a_x_mirror_matches",m.mirrorBetter);
    log("p04a_z_outliers",m.zBad);log("p04a_z_abs_sum",m.depthAbs);
    for(unsigned i=0;i<16;++i){char key[32];snprintf(key,sizeof(key),"p04a_class_%02u",i);log(key,m.packed[i]);}
}
static void record(QD3D12Window& w,ID3D12GraphicsCommandList* cl,bool valid){
    auto& a=w.audit;
    if(!a.requested || !a.view || a.logged==w.profileFrame)return;
    // Scoped by P04Finish. A lazy BeginFrame can advance once after view setup.
    if(a.frame!=w.profileFrame){
        QD3D12_P01Sample("p04a_frame_rebind",1);
        if(w.profileFrame!=a.frame+1)return;
        a.frame=w.profileFrame;
    }
    a.logged=w.profileFrame;
    QD3D12_P01Sample("p04a_ready",a.ready?1:0);
    QD3D12_P01Sample("p04a_eligible",valid?1:0);
    if(!a.ready || !valid || w.profileFrame%31!=1)return;
    UINT i=w.frameIndex;auto& slot=a.slots[i];
    if(slot.pending){QD3D12_P01Sample("p04a_busy",1);return;}
    ID3D12Resource* src[]={w.positionBuffers[i].Get(),w.normalBuffers[i].Get(),w.velocityBuffers[i].Get(),
        w.sceneColorBuffers[i].Get(),w.p02BaseBuffers[i].Get(),w.p02BakedBuffers[i].Get(),w.p02AtmosBuffers[i].Get(),w.depthBuffer.Get()};
    DXGI_FORMAT formats[]={QD3D12_PositionFormat,DXGI_FORMAT_R16G16B16A16_FLOAT,QD3D12_VelocityFormat,
        QD3D12_SceneColorFormat,DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT,
        DXGI_FORMAT_R8G8B8A8_UNORM,QD3D12_DepthSrvFormat};
    auto handle=slot.heap->GetCPUDescriptorHandleForHeapStart();
    auto* dev=g_gl.device.Get();
    for(UINT n=0;n<8;++n){
        if(!src[n])return;
        const auto d=src[n]->GetDesc();
        if(d.Width!=w.renderWidth || d.Height!=w.renderHeight || d.SampleDesc.Count!=1 ||
            (n!=7 && d.Format!=formats[n]) || (n==7 && d.Format!=QD3D12_DepthResourceFormat)){
            QD3D12_P01Sample("p04a_format_error",n+1);return;
        }
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.Format=formats[n];srv.Texture2D.MipLevels=1;
        dev->CreateShaderResourceView(src[n],&srv,handle);
        handle.ptr+=dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    }
    D3D12_RESOURCE_STATES* states[]={&w.positionBufferState[i],&w.normalBufferState[i],
        &w.velocityBufferState[i],&w.sceneColorState[i],&w.p02BaseState[i],
        &w.p02BakedState[i],&w.p02AtmosState[i],&w.depthState};
    D3D12_RESOURCE_STATES saved[8];
    for(unsigned n=0;n<8;n++){
        saved[n]=*states[n];
        QD3D12_TransitionResource(cl,src[n],*states[n],D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    }
    ID3D12DescriptorHeap* heap=slot.heap.Get();cl->SetDescriptorHeaps(1,&heap);
    cl->SetComputeRootSignature(a.root.Get());cl->SetPipelineState(a.pso.Get());
    cl->SetComputeRootDescriptorTable(0,heap->GetGPUDescriptorHandleForHeapStart());
    cl->SetComputeRootUnorderedAccessView(1,slot.gpu->GetGPUVirtualAddress());
    cl->SetComputeRoot32BitConstant(2,UINT(w.profileFrame/31),0);
    cl->Dispatch(4,3,1);
    D3D12_RESOURCE_STATES state=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    QD3D12_TransitionResource(cl,slot.gpu.Get(),state,D3D12_RESOURCE_STATE_COPY_SOURCE);
    cl->CopyBufferRegion(slot.cpu.Get(),0,slot.gpu.Get(),0,bytes);
    QD3D12_TransitionResource(cl,slot.gpu.Get(),state,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    for(unsigned n=0;n<8;n++)QD3D12_TransitionResource(cl,src[n],*states[n],saved[n]);
    heap=g_gl.srvHeap.Get();cl->SetDescriptorHeaps(1,&heap);
    slot.width=w.renderWidth;slot.height=w.renderHeight;slot.stamp=QD3D12_CurrentProfileStamp();
    slot.rect=a.rect;
    memcpy(slot.matrix,a.matrix,sizeof(slot.matrix));
    memcpy(slot.channels,a.channels,sizeof(slot.channels));
    memcpy(slot.expected,a.expected,sizeof(slot.expected));
    slot.fenceTarget=QD3D12_CurrentSubmissionFenceValue();slot.pending=true;
    QD3D12_P01Sample("p04a_issued",1);
}
}
void QD3D12_P04Bind(unsigned id,unsigned semantic,unsigned channels){
    if(g_currentWindow && g_currentWindow->audit.view && id>0 && id<=2048){
        g_currentWindow->audit.expected[id-1]=static_cast<unsigned char>(semantic);
        g_currentWindow->audit.channels[id-1]=channels;
    }
}
void QD3D12_P04View(const float* matrix,bool active,bool rayAudit){
    if(!g_currentWindow || !g_currentWindow->audit.requested)return;
    auto& a=g_currentWindow->audit;
    a.rayAudit=active && rayAudit; a.view=active;a.frame=g_currentWindow->profileFrame;
    if(active){
        const auto& vp=g_currentWindow->viewport;
        a.rect={vp.TopLeftX,vp.TopLeftY,vp.Width,vp.Height};
        memset(a.channels,0,sizeof(a.channels));
        memcpy(a.matrix,matrix,sizeof(a.matrix));memset(a.expected,0,sizeof(a.expected));}
}

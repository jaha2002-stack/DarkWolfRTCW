// Isolated explicit-capture GPU test. No live material SRV changes.
// Caller has submitted and flushed the opaque scene. Local resources live
// until the main-list fence completes. Restore all three input states.
static bool QD3D12_P02GpuColorProbe(QD3D12Window& w,uint64_t frame,
    const uint8_t* sourceBytes,UINT sourcePitch,bool trust)
{
    constexpr UINT samples=256,outputs=2*samples+4;
    auto* dev=g_gl.device.Get();if(!dev)return false;
    auto& source=w.p02BaseBuffers[w.frameIndex];auto& legacy=w.sceneColorBuffers[w.frameIndex];
    if(!source || !legacy || !w.depthBuffer)return false;
    // Synthetic checker with known sRGB code values, independently linear alpha.
    // Mips encode the CPU linear average, not an average of sRGB code values.
    const double green=DW_P02SRGBToLinear(128.0/255.0)*0.5;
    const uint8_t redMip=(uint8_t)std::floor(DW_P02LinearToSRGB(0.5)*255.0+0.5);
    const uint8_t greenMip=(uint8_t)std::floor(DW_P02LinearToSRGB(green)*255.0+0.5);
    D3D12_RESOURCE_DESC td{};td.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    td.Width=4;td.Height=4;td.DepthOrArraySize=1;td.MipLevels=3;
    td.Format=DXGI_FORMAT_R8G8B8A8_TYPELESS;td.SampleDesc.Count=1;td.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT tf[3]{};UINT64 tb=0;dev->GetCopyableFootprints(&td,0,3,0,tf,nullptr,nullptr,&tb);
    auto buffer=[&](UINT64 bytes,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state,D3D12_RESOURCE_FLAGS flags,ComPtr<ID3D12Resource>& out){
        D3D12_HEAP_PROPERTIES hp{};hp.Type=type;
        D3D12_RESOURCE_DESC bd{};bd.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;bd.Width=bytes;bd.Height=1;bd.DepthOrArraySize=1;bd.MipLevels=1;bd.SampleDesc.Count=1;bd.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;bd.Flags=flags;
        return SUCCEEDED(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&bd,state,nullptr,IID_PPV_ARGS(&out)));
    };
    ComPtr<ID3D12Resource> fixture,upload,result,readback,legacyRb;
    D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
    if(FAILED(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&td,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&fixture))))return false;
    const auto ld=legacy->GetDesc();D3D12_PLACED_SUBRESOURCE_FOOTPRINT lf{};UINT64 lb=0;
    dev->GetCopyableFootprints(&ld,0,1,0,&lf,nullptr,nullptr,&lb);
    const UINT64 resultBytes=outputs*16;
    if(!buffer(tb,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,D3D12_RESOURCE_FLAG_NONE,upload) ||
       !buffer(resultBytes,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,result) ||
       !buffer(resultBytes,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_FLAG_NONE,readback) ||
       !buffer(lb,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_FLAG_NONE,legacyRb))return false;
    void* u=nullptr;const D3D12_RANGE noRead={};if(FAILED(upload->Map(0,&noRead,&u)))return false;
    memset(u,0,(size_t)tb);
    for(UINT m=0;m<3;++m)for(UINT y=0;y<(4u>>m);++y)for(UINT x=0;x<(4u>>m);++x){
        auto* p=(uint8_t*)u+tf[m].Offset+size_t(y)*tf[m].Footprint.RowPitch+x*4;
        const bool white=((x+y)&1)!=0;
        p[0]=m?redMip:white?255:0;p[1]=m?greenMip:white?128:0;p[2]=0;p[3]=m?128:white?192:64;
    }
    const D3D12_RANGE writes={0,(SIZE_T)tb};upload->Unmap(0,&writes);
    static const char shader[]=R"HLSL(
Texture2D<float4> src : register(t0);
Texture2D<float4> oldColor : register(t1);
Texture2D<float> depth : register(t2);
Texture2D<float4> srgbTex : register(t3);
Texture2D<float4> rawTex : register(t4);
RWStructuredBuffer<float4> result : register(u0);
SamplerState samp : register(s0);
cbuffer Config : register(b0) {uint width;uint height;uint trust;};
float linearChannel(float x){return x<=0.04045?x/12.92:pow((x+0.055)/1.055,2.4);}
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID){
 uint i=tid.x;
 if(i<256){
  uint2 p=min(uint2(width-1,height-1),uint2(((i%16)*2+1)*width/32,((i/16)*2+1)*height/32));
  float4 a=src.Load(int3(p,0));float d=depth.Load(int3(p,0));
  bool ok=trust!=0 && a.a==1.0 && d>0.0 && d<1.0;
  float3 raw=oldColor.Load(int3(p,0)).rgb;
  result[i]=ok?float4(a.rgb,1):float4(raw,0); // already scene-linear; never decode twice
  result[i+256]=float4(a.a,d,0,0);
 } else if(i==256){
  result[512]=srgbTex.SampleLevel(samp,float2(.25,.25),0);
  result[513]=srgbTex.SampleLevel(samp,float2(.25,.25),1);
  result[514]=srgbTex.SampleLevel(samp,float2(.25,.25),.5);
  result[515]=rawTex.SampleLevel(samp,float2(.25,.25),0);
 }
}
)HLSL";
    ComPtr<ID3DBlob> cs,err,sig;
    if(FAILED(D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","cs_5_0",D3DCOMPILE_ENABLE_STRICTNESS,0,&cs,&err))){
        Com_Printf("P02B6_GPU_COMPILE_FAIL %s\n",err?(const char*)err->GetBufferPointer():"unknown");return false;
    }
    D3D12_DESCRIPTOR_RANGE range{};range.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;range.NumDescriptors=5;range.BaseShaderRegister=0;
    D3D12_ROOT_PARAMETER rp[3]{};rp[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;rp[0].DescriptorTable.NumDescriptorRanges=1;rp[0].DescriptorTable.pDescriptorRanges=&range;
    rp[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;rp[1].Descriptor.ShaderRegister=0;
    rp[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;rp[2].Constants.ShaderRegister=0;rp[2].Constants.Num32BitValues=3;
    D3D12_STATIC_SAMPLER_DESC sd{};sd.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;sd.AddressU=sd.AddressV=sd.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;sd.MaxAnisotropy=1;sd.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;sd.MaxLOD=3;sd.ShaderRegister=0;
    D3D12_ROOT_SIGNATURE_DESC rsd{};rsd.NumParameters=3;rsd.pParameters=rp;rsd.NumStaticSamplers=1;rsd.pStaticSamplers=&sd;
    ComPtr<ID3D12RootSignature> root;ComPtr<ID3D12PipelineState> pso;
    if(FAILED(D3D12SerializeRootSignature(&rsd,D3D_ROOT_SIGNATURE_VERSION_1,&sig,&err)) ||
       FAILED(dev->CreateRootSignature(0,sig->GetBufferPointer(),sig->GetBufferSize(),IID_PPV_ARGS(&root))))return false;
    D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};pd.pRootSignature=root.Get();pd.CS={cs->GetBufferPointer(),cs->GetBufferSize()};
    if(FAILED(dev->CreateComputePipelineState(&pd,IID_PPV_ARGS(&pso))))return false;
    D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;hd.NumDescriptors=5;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    ComPtr<ID3D12DescriptorHeap> heap;if(FAILED(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&heap))))return false;
    auto cpu=heap->GetCPUDescriptorHandleForHeapStart();const UINT stride=dev->GetDescriptorHandleIncrementSize(hd.Type);
    auto srv=[&](ID3D12Resource* res,DXGI_FORMAT fmt,UINT mips){
        D3D12_SHADER_RESOURCE_VIEW_DESC v{};v.Format=fmt;v.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;v.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;v.Texture2D.MipLevels=mips;
        dev->CreateShaderResourceView(res,&v,cpu);cpu.ptr+=stride;
    };
    srv(source.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT,1);srv(legacy.Get(),DXGI_FORMAT_R8G8B8A8_UNORM,1);srv(w.depthBuffer.Get(),QD3D12_DepthSrvFormat,1);
    srv(fixture.Get(),DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,3);srv(fixture.Get(),DXGI_FORMAT_R8G8B8A8_UNORM,3);
    auto* cl=g_gl.cmdList.Get();
    for(UINT m=0;m<3;++m){
        D3D12_TEXTURE_COPY_LOCATION from{},to{};from.pResource=upload.Get();from.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;from.PlacedFootprint=tf[m];to.pResource=fixture.Get();to.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;to.SubresourceIndex=m;cl->CopyTextureRegion(&to,0,0,0,&from,nullptr);
    }
    D3D12_RESOURCE_STATES fixtureState=D3D12_RESOURCE_STATE_COPY_DEST,resultState=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    QD3D12_TransitionResource(cl,fixture.Get(),fixtureState,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    auto& ss=w.p02BaseState[w.frameIndex];auto& ls=w.sceneColorState[w.frameIndex];auto& ds=w.depthState;
    const auto os=ss,ol=ls,od=ds;
    QD3D12_TransitionResource(cl,legacy.Get(),ls,D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION from{},to{};from.pResource=legacy.Get();from.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;to.pResource=legacyRb.Get();to.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;to.PlacedFootprint=lf;cl->CopyTextureRegion(&to,0,0,0,&from,nullptr);
    QD3D12_TransitionResource(cl,source.Get(),ss,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    QD3D12_TransitionResource(cl,legacy.Get(),ls,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    QD3D12_TransitionResource(cl,w.depthBuffer.Get(),ds,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    ID3D12DescriptorHeap* heaps[]={heap.Get()};cl->SetDescriptorHeaps(1,heaps);cl->SetComputeRootSignature(root.Get());cl->SetPipelineState(pso.Get());
    cl->SetComputeRootDescriptorTable(0,heap->GetGPUDescriptorHandleForHeapStart());cl->SetComputeRootUnorderedAccessView(1,result->GetGPUVirtualAddress());
    const UINT constants[]={w.renderWidth,w.renderHeight,trust?1u:0u};cl->SetComputeRoot32BitConstants(2,3,constants,0);cl->Dispatch(5,1,1);
    QD3D12_TransitionResource(cl,result.Get(),resultState,D3D12_RESOURCE_STATE_COPY_SOURCE);
    cl->CopyBufferRegion(readback.Get(),0,result.Get(),0,resultBytes);
    QD3D12_TransitionResource(cl,source.Get(),ss,os);QD3D12_TransitionResource(cl,legacy.Get(),ls,ol);QD3D12_TransitionResource(cl,w.depthBuffer.Get(),ds,od);
    QD3D12_ExecuteMainCommandListAndWait(w);
    void* data=nullptr;void* old=nullptr;D3D12_RANGE rr={0,(SIZE_T)resultBytes},lr={0,(SIZE_T)lb};
    if(FAILED(readback->Map(0,&rr,&data)))return false;
    if(FAILED(legacyRb->Map(0,&lr,&old))){readback->Unmap(0,&noRead);return false;}
    const float* values=(const float*)data;
    UINT valid=0,fallback=0,failed=0,backgroundWithMask=0;double maxError=0;
    for(UINT i=0;i<samples;++i){
        const UINT x=(std::min)(w.renderWidth-1,((i%16)*2+1)*w.renderWidth/32),y=(std::min)(w.renderHeight-1,((i/16)*2+1)*w.renderHeight/32);
        const uint16_t* a=(const uint16_t*)(sourceBytes+size_t(y)*sourcePitch+8*x);const uint8_t* b=(const uint8_t*)old+lf.Offset+size_t(y)*lf.Footprint.RowPitch+4*x;
        const float depthValue=values[4*(i+samples)+1];const bool geometry=depthValue>0 && depthValue<1;
        const bool ok=trust && DW_P02Half(a[3])==1.0f && geometry;
        if(DW_P02Half(a[3])==1.0f&&!geometry)++backgroundWithMask;
        if(ok)++valid;else ++fallback;
        bool match=values[4*i+3]==(ok?1.0f:0.0f) && std::abs(values[4*(i+samples)]-DW_P02Half(a[3]))<0.00001;
        for(UINT k=0;k<3;++k){const double expected=ok?DW_P02Half(a[k]):b[k]/255.0;const double e=std::abs(values[4*i+k]-expected);maxError=(std::max)(maxError,e);if(!(e<=0.00002) || (ok&&(!std::isfinite(expected)||expected<0||expected>1.001)))match=false;}
        if(!match)++failed;
    }
    const double r1=DW_P02SRGBToLinear(redMip/255.0),g1=DW_P02SRGBToLinear(greenMip/255.0);
    const double expected[4][4]={{0.5,green,0,128.0/255.0},{r1,g1,0,128.0/255.0},{(0.5+r1)*0.5,(green+g1)*0.5,0,128.0/255.0},{0.5,64.0/255.0,0,128.0/255.0}};
    UINT fixturePassed=0;
    for(UINT k=0;k<4;++k){
        bool ok=true;double emax=0;for(UINT j=0;j<4;++j){const double e=std::abs(values[4*(512+k)+j]-expected[k][j]);emax=(std::max)(emax,e);if(!(e<=0.004))ok=false;}
        if(ok)++fixturePassed;
        Com_Printf("P02B6_GPU_FILTER frame=%llu test=%u rgb=%g,%g,%g alpha=%g maxError=%g status=%s\n",(unsigned long long)frame,k,values[4*(512+k)],values[4*(512+k)+1],values[4*(512+k)+2],values[4*(512+k)+3],emax,ok?"pass":"fail");
    }
    legacyRb->Unmap(0,&noRead);readback->Unmap(0,&noRead);
    Com_Printf("P02B6_GPU_COLOR frame=%llu samples=%u candidate=%u fallback=%u failed=%u maxError=%g backgroundWithMask=%u fixturePassed=%u fixtureTotal=4 status=%s\n",(unsigned long long)frame,samples,valid,fallback,failed,maxError,backgroundWithMask,fixturePassed,failed==0&&fixturePassed==4?"pass":"fail");
    return failed==0&&fixturePassed==4;
}

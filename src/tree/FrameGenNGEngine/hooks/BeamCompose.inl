// BeamFG v1.0.0-beta. Included inside beamcef. FrameGenNG 1.07 x64 FidelityFX API ABI.
// No COM calls, allocations or dynamic loading at static initialization.
using State12=D3D12_RESOURCE_STATES;
constexpr auto CD=D3D12_RESOURCE_STATE_COPY_DEST;
constexpr auto CS=D3D12_RESOURCE_STATE_COPY_SOURCE;
constexpr auto PS=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
constexpr auto RT=D3D12_RESOURCE_STATE_RENDER_TARGET;
struct Surface {Res* texture; UINT info[8]; UINT state,pad;};
struct Event {UINT64 header[2];Device* device;Cmd* list;Surface input,ui,output;UINT8 generated;UINT8 unused[7];UINT64 frame;};
static_assert(sizeof(Surface)==48 && offsetof(Event,output)==0x80 && offsetof(Event,frame)==0xb8);
struct Slot {Word frame,token,clean,full,paired,image;};
static Slot frames[4];
static Word pendingImage,dispatchImage,shaderStatus,meter;
static constexpr Key captureShift=3;
// Worker thread only, initially and after a directory change. The independent
// display marker has no part in decoding, enabling or configuring interpolation.
static wchar_t meterPath[32768];
extern "C" void BeamMeterFolder(const wchar_t* dir){
    static constexpr wchar_t leaf[]=L"\\optifg31.meter";
    const UINT cap=sizeof(meterPath)/sizeof(wchar_t);
    const UINT len=sizeof(leaf)/sizeof(wchar_t);
    meterPath[0]=0;
    if(!dir||!*dir)return;
    UINT i=0;
    while(dir[i]&&i<cap-len){meterPath[i]=dir[i];++i;}
    if(dir[i]){meterPath[0]=0;return;}
    for(UINT j=0;j<len;++j)meterPath[i+j]=leaf[j];
}
extern "C" void BeamCounter(UINT active){
    WIN32_FILE_ATTRIBUTE_DATA a{};
    const bool show=meterPath[0]&&GetFileAttributesExW(meterPath,GetFileExInfoStandard,&a)&&
        !(a.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY);
    const Key state=(active?2u:0u)|(show?1u:0u);
    const Key old=meter.get();
    if((old&3)!=state)meter.set(((old&~Key(3))+4)|state);
}
static Pipe* digits;
static UINT64 frequency;
// Two disjoint sampling sessions prevent queued callbacks from contaminating
// the first half-second after a switch. Publish only at real-frame boundaries.
struct Samples {Word count,extras,start,last,session,rates;};
static Samples callbacks,baseOnly;
static UINT currentRates(bool generated,bool active=true){
    const Key version=meter.get();
    if((version&3)!=(active?3u:1u)||!digits||!frequency)return 0;
    Samples& m=active?callbacks:baseOnly;
    if(generated){
        if(m.session.get()!=version)return 0;
        _InterlockedIncrement64(&m.extras.v);
        return UINT(m.rates.get());
    }
    LARGE_INTEGER tick;
    if(!QueryPerformanceCounter(&tick))return 0;
    const UINT64 now=UINT64(tick.QuadPart);
    if(m.session.get()!=version||now-m.last.get()>frequency){
        m.start.set(now);m.last.set(now);m.count.set(0);m.extras.set(0);
        m.rates.set(0);m.session.set(version);return 0;
    }
    m.last.set(now);
    const UINT64 elapsed=now-m.start.get();
    const UINT64 count=m.count.get()+1;
    if(elapsed>=(frequency+1)/2){
        const UINT64 added=UINT64(_InterlockedExchange64(&m.extras.v,0));
        const UINT64 base=(count*frequency+elapsed/2)/elapsed;
        // GEN is combined output while enabled. Count actual callbacks, never 2x base.
        const UINT64 gen=active?((count+added)*frequency+elapsed/2)/elapsed:0;
        m.count.set(0);m.start.set(now);
        m.rates.set(base<=999&&gen<=999?(base|(gen<<16)):0);
    }else m.count.set(count);
    return UINT(m.rates.get());
}
static Device* gpu;
static Pipe* blend;
static ID3D12RootSignature* signature;
static ID3D12DescriptorHeap *srvs,*rtvs;
static UINT srvStep,rtvStep;
static constexpr GUID signatureID={0xc54a6b66,0x72df,0x4ee8,{0x8b,0xe5,0xa9,0x46,0xa1,0x42,0x92,0x14}};
static constexpr GUID heapID={0x8efb471d,0x616c,0x4f49,{0x90,0xf7,0x12,0x7b,0xb7,0x63,0xfa,0x51}};
static constexpr GUID pipeID={0x765a30f3,0xf624,0x4c6f,{0xa8,0x28,0xac,0xe9,0x48,0x62,0x24,0x45}};
static constexpr char shader[]=R"shader(
cbuffer Options:register(b0) { uint rates; };
Texture2D<float4> cleanScene:register(t0);
Texture2D<float4> withUI:register(t1);
Texture2D<float4> interpolated:register(t2);
float4 vs(uint id:SV_VertexID):SV_Position {
    return float4(id==1 ? 3.0 : -1.0, id==2 ? -3.0 : 1.0, 0.0,1.0);
}
float4 ps(float4 pos:SV_Position):SV_Target {
    int3 p=int3(int2(pos.xy),0);
    float4 a=cleanScene.Load(p);
    float4 b=withUI.Load(p);
    bool ui=any(a.rgb!=b.rgb);
    return ui ? b : interpolated.Load(p);
}
static const uint2 glyphs[17] = {uint2(2744831534u,3u),uint2(2286031236u,3u),uint2(3493922350u,7u),uint2(2182546494u,7u),uint2(2247698626u,0u),uint2(2183086623u,7u),uint2(2736734470u,3u),uint2(276957247u,2u),uint2(2736211502u,3u),uint2(68666926u,3u),uint2(0u,0u),uint2(2736735806u,7u),uint2(1663026734u,4u),uint2(2182562319u,7u),uint2(3775873567u,7u),uint2(3810247214u,3u),uint2(1731913521u,4u)};
static const uint legend[17] = {11,12,13,14,10,0,0,0,10,10,15,14,16,10,0,0,0};
uint number(uint v,uint i){
    if(i==0)return v<100?10:v/100;
    if(i==1)return v<10?10:(v/10)%10;
    return v%10;
}
float4 counterPS(float4 pos:SV_Position):SV_Target {
    int2 at=int2(pos.xy)-int2(21,19);
    float4 bg=float4(0.045,0.073,0.113,1);
    if(any(at<0)||at.x>=204||at.y>=14)return bg;
    uint x=(uint)at.x/2u,y=(uint)at.y/2u;
    uint cell=x/6u;
    if(x%6u==5u)return bg;
    uint base=rates&65535u,gen=rates>>16;
    uint g=legend[cell];
    if(cell>=5&&cell<8)g=number(base,cell-5);
    if(cell>=14)g=number(gen,cell-14);
    uint bit=y*5u+4u-x%6u;
    uint2 mask=glyphs[g];
    if((((bit<32?mask.x:mask.y)>>(bit&31u))&1u)==0)return bg;
    return cell>=10?float4(0.29,1,0.77,1):float4(0.9,0.94,1,1);
}
)shader";
using Compiler=HRESULT(WINAPI*)(const void*,SIZE_T,LPCSTR,const void*,void*,LPCSTR,LPCSTR,UINT,UINT,ID3DBlob**,ID3DBlob**);
using Serializer=HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*,D3D_ROOT_SIGNATURE_VERSION,ID3DBlob**,ID3DBlob**);
static bool prepare(Device* d,Compiler compile,Serializer serialize) {
    if(!compile||!serialize)return false;
    shaderStatus.set(2);
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,3,0,0,0};
    D3D12_ROOT_PARAMETER params[2]{};auto& param=params[0];
    param.ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    param.DescriptorTable={1,&range};param.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
    params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[1].Constants={0,0,1};params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC desc{2,params,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ID3DBlob* blob=nullptr;
    if(FAILED(serialize(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr)))return false;
    HRESULT hr=d->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),signatureID,(void**)&signature);
    blob->Release();
    if(FAILED(hr))return false;
    shaderStatus.set(3);
    ID3DBlob *vs=nullptr,*ps=nullptr;
    if(FAILED(compile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"vs","vs_5_0",0,0,&vs,nullptr)))return false;
    if(FAILED(compile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"ps","ps_5_0",0,0,&ps,nullptr))){vs->Release();return false;}
    shaderStatus.set(4);
    Gfx p{};
    p.pRootSignature=signature;
    p.VS={vs->GetBufferPointer(),vs->GetBufferSize()};p.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
    p.BlendState.RenderTarget[0]={FALSE,FALSE,D3D12_BLEND_ONE,D3D12_BLEND_ZERO,D3D12_BLEND_OP_ADD,
        D3D12_BLEND_ONE,D3D12_BLEND_ZERO,D3D12_BLEND_OP_ADD,D3D12_LOGIC_OP_NOOP,D3D12_COLOR_WRITE_ENABLE_ALL};
    p.SampleMask=~0u;p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
    p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;p.RasterizerState.DepthClipEnable=TRUE;
    p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;
    p.DepthStencilState.FrontFace={D3D12_STENCIL_OP_KEEP,D3D12_STENCIL_OP_KEEP,D3D12_STENCIL_OP_KEEP,D3D12_COMPARISON_FUNC_ALWAYS};
    p.DepthStencilState.BackFace=p.DepthStencilState.FrontFace;
    p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    p.NumRenderTargets=1;p.RTVFormats[0]=rgba;p.SampleDesc.Count=1;
    hr=d->CreateGraphicsPipelineState(&p,pipeID,(void**)&blend);ps->Release();
    LARGE_INTEGER freq{};
    ID3DBlob* meterPS=nullptr;
    if(SUCCEEDED(hr)&&QueryPerformanceFrequency(&freq)&&freq.QuadPart>0&&
       SUCCEEDED(compile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"counterPS","ps_5_0",0,0,&meterPS,nullptr))){
        p.PS={meterPS->GetBufferPointer(),meterPS->GetBufferSize()};
        if(SUCCEEDED(d->CreateGraphicsPipelineState(&p,pipeID,(void**)&digits)))frequency=UINT64(freq.QuadPart);
        meterPS->Release();
    }
    vs->Release();
    if(FAILED(hr))return false;
    shaderStatus.set(5);
    D3D12_DESCRIPTOR_HEAP_DESC h{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,12,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,0};
    if(FAILED(d->CreateDescriptorHeap(&h,heapID,(void**)&srvs)))return false;
    srvStep=d->GetDescriptorHandleIncrementSize(h.Type);
    h={D3D12_DESCRIPTOR_HEAP_TYPE_RTV,12,D3D12_DESCRIPTOR_HEAP_FLAG_NONE,0};
    if(FAILED(d->CreateDescriptorHeap(&h,heapID,(void**)&rtvs)))return false;
    rtvStep=d->GetDescriptorHandleIncrementSize(h.Type);
    gpu=d;return true;
}
static void initCompose(Device* d){
    shaderStatus.set(1);
    auto lib=LoadLibraryExW(L"d3dcompiler_47.dll",nullptr,0x800);
    if(!lib)return;
    auto compiler=reinterpret_cast<Compiler>(GetProcAddress(lib,"D3DCompile"));
    auto serializer=reinterpret_cast<Serializer>(GetProcAddress(GetModuleHandleW(L"d3d12.dll"),"D3D12SerializeRootSignature"));
    if(prepare(d,compiler,serializer))shaderStatus.set(6);
    else {
        if(srvs)srvs->Release();
        if(digits){digits->Release();digits=nullptr;}
        if(blend)blend->Release();
        if(signature)signature->Release();
    }
    FreeLibrary(lib);
}
static State12 stateOf(UINT n) {
    switch(n){
    case 2:return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    case 4:return D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    case 8:return PS;
    case 12:return State12(192);
    case 16:return CS;
    case 20:return D3D12_RESOURCE_STATE_GENERIC_READ;
    case 32:return CD;
    case 64:return D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;
    case 256:return RT;
    default:return D3D12_RESOURCE_STATE_COMMON;
    }
}
static void transition(Cmd* c,Res* t,State12 before,State12 after){
    if(before==after)return;
    D3D12_RESOURCE_BARRIER b{};
    b.Transition={t,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,before,after};c->ResourceBarrier(1,&b);
}
static bool compatible(Res* t,UINT64 width,UINT height){
    if(!t)return false;
    auto d=t->GetDesc();
    return d.Dimension==D3D12_RESOURCE_DIMENSION_TEXTURE2D&&d.Width==width&&d.Height==height&&
        d.DepthOrArraySize==1&&d.MipLevels==1&&d.SampleDesc.Count==1&&
        (d.Format==rgba||d.Format==DXGI_FORMAT_R8G8B8A8_TYPELESS)&&!(d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE);
}
static void blit(Cmd* c,Res* from,State12 a,Res* to,State12 b){
    if(from==to)return;
    transition(c,from,a,CS);transition(c,to,b,CD);
    c->CopyResource(to,from);
    transition(c,to,CD,b);transition(c,from,CS,a);
}
// Only the counter rectangle is rasterized. No display-sized extra copy.
static void drawCounter(Cmd* c,Res* out,State12 state,UINT index,UINT value){
    if(!value||c->GetType()!=D3D12_COMMAND_LIST_TYPE_DIRECT)return;
    const auto d=out->GetDesc();
    if(d.Format!=rgba||!(d.Flags&D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)||d.Width<234||d.Height<40)return;
    auto target=rtvs->GetCPUDescriptorHandleForHeapStart();target.ptr+=index*rtvStep;
    gpu->CreateRenderTargetView(out,nullptr,target);
    transition(c,out,state,RT);
    D3D12_VIEWPORT vp{12,12,222,28,0,1};
    D3D12_RECT rect{12,12,234,40};
    c->SetGraphicsRootSignature(signature);c->SetPipelineState(digits);
    c->SetGraphicsRoot32BitConstant(1,value,0);
    c->RSSetViewports(1,&vp);c->RSSetScissorRects(1,&rect);
    c->OMSetRenderTargets(1,&target,FALSE,nullptr);
    c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->DrawInstanced(3,1,0,0);
    transition(c,out,RT,state);
}
static UINT WINAPI present(Event* event,void* context){
    if(!event||!event->list||!event->input.texture||!event->output.texture)return 1;
    auto c=event->list;auto in=event->input.texture;auto out=event->output.texture;
    auto a=stateOf(event->input.state),b=stateOf(event->output.state);
    UINT index=UINT(event->frame&3);auto& s=frames[index];
    const UINT value=currentRates(event->generated!=0);
    auto full=(Res*)s.full.get();auto clean=(Res*)s.clean.get();
    if(!context||s.token.get()!=Key(context)||s.frame.get()!=event->frame||!s.paired.get()||!full||!clean){
        blit(c,in,a,out,b);drawCounter(c,out,b,index+(event->generated?0:4),value);return 0;
    }
    if(!event->generated){
        blit(c,full,CD,out,b);drawCounter(c,out,b,index+4,value);s.paired.set(0);return 0;
    }
    auto d=out->GetDesc();
    if(in==out||in==full||in==clean||c->GetType()!=D3D12_COMMAND_LIST_TYPE_DIRECT||
       d.Format!=rgba||!(d.Flags&D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)||
       !compatible(in,d.Width,d.Height)||!compatible(full,d.Width,d.Height)||!compatible(clean,d.Width,d.Height)){
        blit(c,in,a,out,b);drawCounter(c,out,b,index,value);return 0;
    }
    auto cpu=srvs->GetCPUDescriptorHandleForHeapStart();
    auto table=srvs->GetGPUDescriptorHandleForHeapStart();
    auto target=rtvs->GetCPUDescriptorHandleForHeapStart();
    cpu.ptr+=index*3*srvStep;table.ptr+=index*3*srvStep;target.ptr+=index*rtvStep;
    D3D12_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format=rgba;view.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
    view.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;view.Texture2D.MipLevels=1;
    gpu->CreateShaderResourceView(clean,&view,cpu);cpu.ptr+=srvStep;
    gpu->CreateShaderResourceView(full,&view,cpu);cpu.ptr+=srvStep;
    gpu->CreateShaderResourceView(in,&view,cpu);
    gpu->CreateRenderTargetView(out,nullptr,target);
    transition(c,clean,CD,PS);transition(c,full,CD,PS);transition(c,in,a,PS);transition(c,out,b,RT);
    D3D12_VIEWPORT vp{0,0,float(d.Width),float(d.Height),0,1};
    D3D12_RECT rect{0,0,LONG(d.Width),LONG(d.Height)};
    c->SetDescriptorHeaps(1,&srvs);c->SetGraphicsRootSignature(signature);
    c->SetPipelineState(blend);c->SetGraphicsRootDescriptorTable(0,table);

    c->RSSetViewports(1,&vp);c->RSSetScissorRects(1,&rect);
    c->OMSetRenderTargets(1,&target,FALSE,nullptr);
    c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->DrawInstanced(3,1,0,0);
    drawCounter(c,out,RT,index,value);
    transition(c,out,RT,b);transition(c,in,PS,a);transition(c,full,PS,CD);transition(c,clean,PS,CD);
    return 0;
}
struct Configuration {
    UINT64 header[2]; void* chain;
    UINT (WINAPI* callback)(Event*,void*); void* user;
    void* dispatch; void* feature; UINT64 flags;
    Surface hud; UINT32 other[6]; UINT64 frame;
};
static_assert(offsetof(Configuration,hud)==0x40&&offsetof(Configuration,frame)==0x88);
struct Generation {
    UINT64 header[2];Cmd* list;Surface color;Surface generated[4];UINT count;UINT padding[9];UINT64 frame;
};
static_assert(offsetof(Generation,frame)==0x130);
static void setupFrame(Configuration* config){
    auto& s=frames[config->frame&3];
    s.token.set(0);s.paired.set(0);s.full.set(0);s.clean.set(0);
    if(config->callback||shaderStatus.get()!=6||!config->feature)return;
    // The presentation route is invariant across both counter settings.
    if(config->hud.texture&&config->hud.state!=32)return;
    s.image.set(dispatchImage.get());
    s.frame.set(config->frame);s.clean.set(Key(config->hud.texture));
    s.token.set(Key(config->feature));
    config->callback=present;
    config->user=config->feature;
    // Manual composition owns the UI. Do not also ask AMD to derive its own mask.
    config->hud={};
    
}
#ifdef BEAM_PORT
extern "C" UINT BeamOriginalConfigure(void*,void*);
extern "C" UINT BeamConfigure(void* context,void* raw){
    auto cfg=static_cast<Configuration*>(raw);
    setupFrame(cfg);
    return BeamOriginalConfigure(context,raw);
}
#else
extern "C" void BeamConfigureSource(void* raw){setupFrame(static_cast<Configuration*>(raw));}
#endif
extern "C" bool BeamNeed(void* raw,void* feature){
    auto g=static_cast<Generation*>(raw);
    auto& s=frames[g->frame&3];
    if(!feature||s.token.get()!=Key(feature)||s.frame.get()!=g->frame||!g->list||
       !g->color.texture||!g->count||!s.clean.get()||s.paired.get())return false;
    if(s.image.get()){
        if(s.image.get()!=Key(g->color.texture)){return false;}
        
    }
    auto d=g->color.texture->GetDesc();
    return d.Format==rgba&&d.SampleDesc.Count==1&&d.DepthOrArraySize==1&&d.MipLevels==1&&
        compatible((Res*)s.clean.get(),d.Width,d.Height);
}
extern "C" bool BeamRestore(void* raw,void* feature,Res* full){
    auto g=static_cast<Generation*>(raw);
    auto& s=frames[g->frame&3];
    if(!feature||s.token.get()!=Key(feature)||s.frame.get()!=g->frame||!full)return false;
    auto clean=(Res*)s.clean.get();
    auto d=g->color.texture->GetDesc();
    if(!clean||clean==full||clean==g->color.texture||full==g->color.texture||
       !compatible(full,d.Width,d.Height))return false;
    const auto listType=g->list->GetType();
    if(listType!=D3D12_COMMAND_LIST_TYPE_DIRECT&&listType!=D3D12_COMMAND_LIST_TYPE_COMPUTE)return false;
    // The full image is now in the renderer's per-slot Color copy. Replace
    // presentColor only on the FSR command list, immediately before dispatch.
    blit(g->list,clean,CD,g->color.texture,stateOf(g->color.state));
    s.full.set(Key(full));s.paired.set(1);return true;
}

// FrameGenNG DX12: learn the final Chromium pass and validate it on every frame.
// The renderer owns the texture copy. We never keep a reference to a swapchain image.
#ifndef BEAM_PORT
#include "pch.h"
#include <State.h>
#include <Config.h>
#include <framegen/IFGFeature_Dx12.h>
#include <detours/detours.h>
#else
#define WIDL_EXPLICIT_AGGREGATE_RETURNS
#include <windows.h>
#include <dxgi1_4.h>
extern "C" long DetourTransactionBegin();
extern "C" long DetourTransactionCommit();
extern "C" long DetourUpdateThread(void*);
extern "C" long DetourAttach(void**,void*);
extern "C" unsigned char* BeamState();
#endif
#include "BeamCef.h"
#include <stddef.h>

namespace beamcef {
using Cmd=ID3D12GraphicsCommandList;
using Res=ID3D12Resource;
using Pipe=ID3D12PipelineState;
using Device=ID3D12Device;
using Handle=D3D12_CPU_DESCRIPTOR_HANDLE;
using Key=UINT_PTR;
using Gfx=D3D12_GRAPHICS_PIPELINE_STATE_DESC;
using Stream=D3D12_PIPELINE_STATE_STREAM_DESC;
using View=D3D12_RENDER_TARGET_VIEW_DESC;
using VB=D3D12_VERTEX_BUFFER_VIEW;
constexpr auto rgba=DXGI_FORMAT_R8G8B8A8_UNORM;
static constexpr GUID devId={0x189819f1,0x1db6,0x4b57,{0xbe,0x54,0x18,0x21,0x33,0x9b,0x85,0xf7}};
static constexpr GUID dev2Id={0x30baa41e,0xb15b,0x475c,{0xa0,0xbb,0x1a,0xf5,0xc5,0xb6,0x43,0x28}};
static constexpr GUID chainId={0x94d99bdb,0xf1f8,0x4ab0,{0xb2,0x36,0x7d,0xa0,0x17,0x0e,0xda,0xb1}};
static constexpr GUID resId={0x696442be,0xa72e,0x4059,{0xbc,0x79,0x5b,0x5c,0x98,0x04,0x0f,0xad}};

// Aligned x64 words. Readers never wait on other command-list recording threads.
struct Word {
    volatile LONG64 v;
    Key get() const {
#ifdef BEAM_PORT
        return __atomic_load_n(&v,__ATOMIC_ACQUIRE);
#else
        auto x=v; _ReadWriteBarrier(); return x;
#endif
    }
    void set(Key k) {
#ifdef BEAM_PORT
        __atomic_store_n(&v,(LONG64)k,__ATOMIC_RELEASE);
#else
        _ReadWriteBarrier(); v=k;
#endif
    }
    bool claim(Key before,Key after) {
        return Key(_InterlockedCompareExchange64(&v,after,before))==before;
    }
};
struct Binding { Word key,value; };
struct List {
    Word key;
    Pipe* pso;
    Res* target;
    Res* lastColor;
    UINT stride,bytes,topology;
    Key epoch;
    Pipe* last;
    Res* finalTarget;
    UINT ordinal;
    bool tagged;
    Key passEpoch;
    Res* bound;
    Pipe* firstPipe;
    UINT sequence;
    Key ticket,bindNumber;

};
// DX12 requires single-threaded recording of a given command list.
static Binding targets[16384], pipelines[16384];
// Per-source learning handles rotating render targets without retaining them.
// Never dereference a remembered address. Only use a fresh, resolved OM binding.
struct Pattern {Word key,sequence,firstPipe,stable,progress,total;};
// Count every bind of this specific final color target, including the first
// bind of each group. Retain the epoch in the same word as the ordinal.
static Key countBind(Pattern* r,Key e){
    const Key tag=e<<32;
    for(unsigned tries=0;tries<4;++tries){
        Key old=r->progress.get();
        if((old>>32)>(tag>>32))return 0;
        Key next=(old>>32)==(tag>>32)?old+1:tag+1;
        if(r->progress.claim(old,next))return UINT(next);
    }
    return 0;
}
static Pattern patterns[256];
// Each ticket identifies one specific rebind within this armed frame, across
// all lists and all previously observed final color sources. Only the ticket
// active at the final swapchain copy is learned for subsequent frames.
static Word serial,wanted,taken,takenList,recent;
static Binding predictions[64];
static List lists[4096];
template<class T,UINT N> static T* lookup(T (&slots)[N],Key key,bool insert) {
    if(!key) return nullptr;
    auto h=(UINT)((key>>4)*0x9e3779b97f4a7c15ull>>32);
    for(UINT i=0;i!=12;++i) {
        T* t=&slots[(h+i)&(N-1)];
        Key k=t->key.get();
        if(k==key) return t;
        if(!k) {
            if(!insert) return nullptr;
            if(t->key.claim(0,key)||t->key.get()==key) return t;
        }
    }
    return nullptr;
}
template<UINT N> static void store(Binding (&slots)[N],Key key,Key value){
    auto t=lookup(slots,key,value!=0); if(t) t->value.set(value);
}
static bool semantic(const char* x,const char* expected){
    if(!x) return false;
    while(*expected) {
        char c=*x++;
        if(c>='a'&&c<='z') c-=32;
        if(c!=*expected++) return false;
    }
    return !*x;
}
static bool layout(const D3D12_INPUT_LAYOUT_DESC& input) {
    if(input.NumElements!=3||!input.pInputElementDescs) return false;
    for(UINT i=0;i<3;i++) {
        const auto& e=input.pInputElementDescs[i];
        if(e.InputSlot||e.SemanticIndex||e.InputSlotClass!=D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA||
           e.InstanceDataStepRate||!semantic(e.SemanticName,i==0?"POSITION":i==1?"COLOR":"TEXCOORD")||
           e.Format!=(i==0?DXGI_FORMAT_R32G32B32_FLOAT:i==1?rgba:DXGI_FORMAT_R32G32_FLOAT)||
           (e.AlignedByteOffset!=D3D12_APPEND_ALIGNED_ELEMENT&&e.AlignedByteOffset!=(i==0?0u:i==1?12u:16u)))
           return false;
    }
    return true;
}
static bool psomatch(const Gfx& p){
    return p.PrimitiveTopologyType==D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE &&
        p.NumRenderTargets==1 && p.RTVFormats[0]==rgba && p.SampleDesc.Count==1 && layout(p.InputLayout);
}
static int streammatch(const Stream& stream) {
    auto p=(const BYTE*)stream.pPipelineStateSubobjectStream;
    size_t n=stream.SizeInBytes;
    bool ia=false,tri=false,rt=false;
    if(!p||n>65536) return false;
    while(n>=8){
        auto kind=*(const UINT*)p;
        size_t bytes=0;
        switch(kind){
        case 0:bytes=16;break;
        case 1:case 2:case 3:case 4:case 5:case 24:case 25:bytes=24;break;
        case 7:bytes=8+sizeof(D3D12_STREAM_OUTPUT_DESC);break;
        case 8:bytes=4+sizeof(D3D12_BLEND_DESC);break;
        case 9:case 13:case 16:case 18:case 20:bytes=8;break;
        case 10:bytes=4+sizeof(D3D12_RASTERIZER_DESC);break;
        case 11:bytes=4+sizeof(D3D12_DEPTH_STENCIL_DESC);break;
        case 12:
            bytes=8+sizeof(D3D12_INPUT_LAYOUT_DESC);
            if(n<bytes)return false;
            ia=layout(*(const D3D12_INPUT_LAYOUT_DESC*)(p+8));break;
        case 14:tri=*(const UINT*)(p+4)==D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;bytes=8;break;
        case 15:
            bytes=4+sizeof(D3D12_RT_FORMAT_ARRAY);
            if(n<bytes)return false;
            rt=*(const UINT*)(p+4)==rgba&&*(const UINT*)(p+36)==1;break;
        case 17:if(*(const UINT*)(p+4)!=1)return false;bytes=16;break;
        case 19:bytes=8+sizeof(D3D12_CACHED_PIPELINE_STATE);break;
        case 21:bytes=4+sizeof(D3D12_DEPTH_STENCIL_DESC1);break;
        case 22:bytes=8+sizeof(D3D12_VIEW_INSTANCING_DESC);break;
        default:return -1;
        }
        bytes=(bytes+7)&~size_t(7);
        if(bytes>n)return false;
        n-=bytes;p+=bytes;
    }
    return !n&&ia&&tri&&rt;
}
static Word installed,epoch,owner,back,extent,learned,order,claimed,confirmed,source;
#include "BeamCompose.inl"
static void* originals[16];
using Reset=HRESULT(*)(Cmd*,ID3D12CommandAllocator*,Pipe*);
using SetPSO=void(*)(Cmd*,Pipe*);
using SetVB=void(*)(Cmd*,UINT,UINT,const VB*);
using Top=void(*)(Cmd*,D3D12_PRIMITIVE_TOPOLOGY);
using OM=void(*)(Cmd*,UINT,const Handle*,BOOL,const Handle*);
using Copy=void(*)(Cmd*,Res*,Res*);
using Draw=void(*)(Cmd*,UINT,UINT,UINT,UINT);
using NewRT=void(*)(Device*,Res*,const View*,Handle);
using NewPSO=HRESULT(*)(Device*,const Gfx*,REFIID,void**);
using NewStream=HRESULT(*)(ID3D12Device2*,const Stream*,REFIID,void**);
using Clear=void(*)(Cmd*,Pipe*);
using CopySimple=void(*)(Device*,UINT,Handle,Handle,D3D12_DESCRIPTOR_HEAP_TYPE);
using CopyMany=void(*)(Device*,UINT,const Handle*,const UINT*,UINT,const Handle*,const UINT*,D3D12_DESCRIPTOR_HEAP_TYPE);
static HRESULT create(Device* dev,const Gfx* d,REFIID id,void** out){
    HRESULT h=reinterpret_cast<NewPSO>(originals[0])(dev,d,id,out);
    if(SUCCEEDED(h)&&out&&*out)store(pipelines,Key(*out),d&&psomatch(*d)?1:2);
    return h;
}
static HRESULT stream(ID3D12Device2* dev,const Stream* d,REFIID id,void** out){
    HRESULT h=reinterpret_cast<NewStream>(originals[1])(dev,d,id,out);
    if(SUCCEEDED(h)&&out&&*out){int result=d?streammatch(*d):0;store(pipelines,Key(*out),result<0?0:result?1:2);}
    return h;
}
static void rtv(Device* dev,Res* r,const View* v,Handle dst){
    reinterpret_cast<NewRT>(originals[2])(dev,r,v,dst);
    bool valid=!v||(v->ViewDimension==D3D12_RTV_DIMENSION_TEXTURE2D&&!v->Texture2D.MipSlice&&
        !v->Texture2D.PlaneSlice&&(v->Format==rgba||v->Format==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB||v->Format==DXGI_FORMAT_UNKNOWN));
    store(targets,dst.ptr,valid?Key(r):0);
}
static Res* resolve(Key ptr){
    auto t=lookup(targets,ptr,false);
    return t?(Res*)t->value.get():nullptr;
}
static void simple(Device* d,UINT count,Handle dst,Handle src,D3D12_DESCRIPTOR_HEAP_TYPE type){
    reinterpret_cast<CopySimple>(originals[13])(d,count,dst,src,type);
    if(type!=D3D12_DESCRIPTOR_HEAP_TYPE_RTV)return;
    const auto step=d->GetDescriptorHandleIncrementSize(type);
    for(UINT i=0;i<count;++i) store(targets,dst.ptr+i*step,Key(resolve(src.ptr+i*step)));
}
static void many(Device* d,UINT nd,const Handle* ds,const UINT* dn,UINT ns,const Handle* ss,const UINT* sn,D3D12_DESCRIPTOR_HEAP_TYPE type){
    reinterpret_cast<CopyMany>(originals[14])(d,nd,ds,dn,ns,ss,sn,type);
    if(type!=D3D12_DESCRIPTOR_HEAP_TYPE_RTV)return;
    const auto step=d->GetDescriptorHandleIncrementSize(type);
    UINT a=0,b=0;
    for(UINT i=0;i<nd;i++)for(UINT j=0;j<(dn?dn[i]:1);j++){
        while(a<ns&&b>=(sn?sn[a]:1)){a++;b=0;}
        if(a==ns)return;
        store(targets,ds[i].ptr+j*step,Key(resolve(ss[a].ptr+(b++)*step)));
    }
}
static List* list(Cmd* c){return lookup(lists,Key(c),true);}
static void resetList(Cmd* c,Pipe* p){
    if(auto l=list(c)){
        l->pso=p;l->target=l->lastColor=nullptr;l->stride=l->bytes=l->topology=0;
        l->last=nullptr;l->ordinal=0;l->epoch=0;l->tagged=false;l->finalTarget=nullptr;
        l->passEpoch=0;l->bound=nullptr;l->firstPipe=nullptr;l->sequence=l->ticket=l->bindNumber=0;
    }
}
static HRESULT reset(Cmd* c,ID3D12CommandAllocator* a,Pipe* p){
    auto h=reinterpret_cast<Reset>(originals[3])(c,a,p);
    if(SUCCEEDED(h))resetList(c,p);
    return h;
}
static void clear(Cmd* c,Pipe* p){reinterpret_cast<Clear>(originals[11])(c,p);resetList(c,p);}
static bool snapshot(Cmd*,Res*,Key);
static void pipeline(Cmd* c,Pipe* p){
    if(auto l=list(c)){
        l->pso=p;
        if(p&&back.get()&&l->bound&&l->target==l->bound&&l->passEpoch==epoch.get()&&!l->firstPipe){
            l->firstPipe=p;
            // A single OM bind is not evidence that the scene has already been
            // drawn. Only take this route for an independently matched layout.
            if(l->sequence==1&&!wanted.get()&&!claimed.get()){
                auto rule=lookup(patterns,Key(l->bound),false);
                if(rule&&rule->stable.get()&&rule->sequence.get()==1&&rule->firstPipe.get()==Key(p)){
                    auto b=lookup(pipelines,Key(p),false);
                    if(b&&b->value.get()==1){
                        if(snapshot(c,l->bound,l->passEpoch)){
                            takenList.set(Key(c));taken.set(~Key(0));l->ticket=~Key(0);
                        }
                    }
                }
            }
        }
    }
    reinterpret_cast<SetPSO>(originals[4])(c,p);
}
static void vertices(Cmd* c,UINT start,UINT n,const VB* v){
    if(!start&&n)if(auto l=list(c)){
        l->stride=v?v->StrideInBytes:0;l->bytes=v?v->SizeInBytes:0;
    }
    reinterpret_cast<SetVB>(originals[5])(c,start,n,v);
}
static void topology(Cmd* c,D3D12_PRIMITIVE_TOPOLOGY t){
    if(auto l=list(c))l->topology=t;
    reinterpret_cast<Top>(originals[6])(c,t);
}
static void bindRtv(Cmd* c,UINT n,const Handle* v,BOOL span,const Handle* dep){
    reinterpret_cast<OM>(originals[7])(c,n,v,span,dep);
    auto l=list(c);
    if(!l)return;
    l->target=(n==1&&v)?resolve(v->ptr):nullptr;
    if(n)l->lastColor=l->target;
    if(!back.get()||!n)return;
    const auto e=epoch.get();
    if(l->passEpoch!=e){
        l->passEpoch=e;l->bound=nullptr;l->sequence=0;
    }
    l->ticket=l->bindNumber=0;l->firstPipe=nullptr;
    auto t=l->target;
    l->sequence=t&&t==l->bound?l->sequence+1:1;
    l->bound=t;
    if(!t)return;
    auto rule=lookup(patterns,Key(t),false);
    if(!rule)return;
    if(l->sequence>=2)l->ticket=Key(_InterlockedIncrement64(&serial.v));
    const Key number=countBind(rule,e);
    l->bindNumber=number;
    const Key total=rule->total.get();
    const Key offset=captureShift;
    // Never use an ordinal from another surface. Confirm the final count
    // and the learned final rebind independently at the game copy.
    if(!number||total<=offset||number!=total-offset||claimed.get()||
       !rule->stable.get()||!wanted.get()||epoch.get()!=e)return;
    
    if(snapshot(c,t,e)){
        takenList.set(Key(c));taken.set(number);
    }
}
#ifdef BEAM_PORT
struct Tag {
    UINT type; Res* resource; UINT top,left; UINT64 width; UINT height;
    Cmd* list; UINT state,validity; Res* copy; int frameIndex; bool waiting;
};
static_assert(sizeof(Tag)==72);
#else
using Tag=Dx12Resource;
#endif
static bool snapshot(Cmd* c,Res* target,Key e){
    auto fg=(void*)owner.get();
    if(!fg||!back.get()||Key(target)==back.get()||!e||e!=epoch.get())return false;
#ifdef BEAM_PORT
    auto st=BeamState();
    if(*(void**)(st+0xaa0)!=fg||st[0x9fc]||*(UINT*)(st+0x9c)!=1)return false;
#else
    if(State::Instance().currentFG!=fg||State::Instance().isShuttingDown||
       State::Instance().activeFgOutput!=FGOutput::FSRFG)return false;
#endif
    const auto d=target->GetDesc();
    if(d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D||d.SampleDesc.Count!=1||
       d.DepthOrArraySize!=1||d.MipLevels!=1||(d.Format!=rgba&&d.Format!=DXGI_FORMAT_R8G8B8A8_TYPELESS)||
       !(d.Flags&D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)||(d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE)||
       (d.Width|(Key(d.Height)<<32))!=extent.get())return false;
    if(!claimed.claim(0,e))return false;
    
    Tag tag{};
    tag.resource=target;tag.width=d.Width;tag.height=d.Height;tag.frameIndex=-1;
    tag.state=D3D12_RESOURCE_STATE_RENDER_TARGET;
#ifdef BEAM_PORT
    tag.type=2; tag.list=c; tag.validity=0;
    using Set=bool(*)(void*,Tag*);
    bool ok=reinterpret_cast<Set>((*(void***)fg)[10])(fg,&tag);
#else
    tag.type=FG_ResourceType::HudlessColor; tag.cmdList=c; tag.validity=FG_ResourceValidity::ValidNow;
    bool ok=static_cast<IFGFeature_Dx12*>(fg)->SetResource(&tag);
#endif
    if(ok){source.set(Key(target));}
    return ok;
}
static void draw(Cmd* c,UINT n,UINT m,UINT i,UINT j) {
    auto l=back.get()?lookup(lists,Key(c),false):nullptr;
    if(l){
        if(n==4&&m==1&&l->pso){
            auto meta=lookup(pipelines,Key(l->pso),false);
            const bool exact=meta&&meta->value.get()==1;
            const bool observed=l->stride==24&&l->bytes>=96&&l->topology==D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
            if(!observed&&!exact){
                reinterpret_cast<Draw>(originals[8])(c,n,m,i,j);return;
            }
            
            auto b=meta;
            // Exact vertex-buffer extent plus a previously confirmed final copy also
            // covers cached PSOs whose creation predated the device hook.
            if(l->target&&((b&&b->value.get()==1)||((!b||!b->value.get())&&l->bytes==96&&!i&&!j))){
                
                l->tagged=false;
                auto e=epoch.get();
                if(l->epoch!=e||l->finalTarget!=l->target) l->ordinal=0;
                l->epoch=e;l->finalTarget=l->target;
                ++l->ordinal;
                if(!wanted.get()&&learned.get()==Key(l->pso)&&order.get()==l->ordinal&&!claimed.get()){
                    auto rule=lookup(patterns,Key(l->target),false);
                    // Do not spend the one copy on an earlier scene quad.
                    if(!rule||!rule->stable.get()||rule->sequence.get()<=l->sequence)
                        l->tagged=snapshot(c,l->target,e);
                }
                l->last=l->pso;
            }
        }
    }
    reinterpret_cast<Draw>(originals[8])(c,n,m,i,j);
}
// No FSR callbacks run when FG is disabled. Meter only the game's final
// same-list scene copy to the CURRENT back buffer. Never draw on a guessed RT.
// The game has already placed dst in COPY_DEST and handles its next transition.
static void baseOverlay(Cmd* c,Res* dst,Res* src){
    auto l=lookup(lists,Key(c),false);
    if(!l||l->lastColor!=src||!src||dst==src||c->GetType()!=D3D12_COMMAND_LIST_TYPE_DIRECT)return;
#ifdef BEAM_PORT
    auto st=BeamState();
    if(!st||st[0x9fc]||*(UINT*)(st+0xb00)!=rgba)return;
    auto sc=*(IDXGISwapChain**)(st+0xab0);
    Key size=*(Key*)(st+0xaf0);
#else
    auto& st=State::Instance();
    const auto& desc=st.currentSwapchainDesc.BufferDesc;
    if(st.isShuttingDown||desc.Format!=rgba)return;
    auto sc=st.currentSwapchain;
    Key size=desc.Width|(Key(desc.Height)<<32);
#endif
    const auto d=dst->GetDesc();
    if(!sc||d.Format!=rgba||(d.Width|(Key(d.Height)<<32))!=size)return;
    IDXGISwapChain3* sc3=nullptr;
    if(FAILED(sc->QueryInterface(chainId,(void**)&sc3))||!sc3)return;
    const UINT index=sc3->GetCurrentBackBufferIndex();
    Res* image=nullptr;
    const HRESULT hr=sc3->GetBuffer(index,resId,(void**)&image);
    sc3->Release();
    if(FAILED(hr)||!image)return;
    const bool same=image==dst;
    image->Release();
    if(!same)return;
    l->lastColor=nullptr;
    drawCounter(c,dst,CD,8+(index&3),currentRates(false,false));
}
static void copy(Cmd* c,Res* dst,Res* src){
    auto l=back.get()?lookup(lists,Key(c),false):nullptr;
    auto e=epoch.get();
    if(!dst||!back.get()){
        reinterpret_cast<Copy>(originals[9])(c,dst,src);
        if(dst&&(meter.get()&3)==1&&shaderStatus.get()==6)baseOverlay(c,dst,src);
        return;
    }
    const bool predicted=Key(dst)==back.get();
    // An FSR callback can issue color copies while the next game frame is
    // recording. They are not evidence against a confirmed game pass.
    const bool fromPass=l&&l->passEpoch==e&&l->bound==src&&src&&src!=dst&&l->sequence>=2;
    const bool selected=fromPass&&taken.get()&&l->ticket==wanted.get()&&
        l->bindNumber==taken.get()+captureShift&&
        takenList.get()==Key(c)&&source.get()==Key(src)&&claimed.get()==e;
    if(predicted||selected){
        // Alternate destinations are provisional until the FSR dispatch
        // itself identifies the present color, with the same frame and feature.
        if(fromPass){confirmed.set(0);pendingImage.set(0);}
        if(l){
            if(l->passEpoch==e&&l->bound==src&&src&&src!=dst){
                auto rule=lookup(patterns,Key(src),true);
                if(rule){
                    const Key count=l->bindNumber;
                    const bool consistent=count&&rule->total.get()==count&&
                        rule->sequence.get()==l->sequence&&rule->firstPipe.get()==Key(l->firstPipe);
                    const Key finalTicket=l->ticket;
                    const Key prediction=wanted.get();
                    if(l->sequence>=2&&finalTicket){
                        store(predictions,back.get(),finalTicket);
                        recent.set(finalTicket);
                    }else if(l->sequence==1){
                        store(predictions,Key(dst),0);recent.set(0);
                    }
                    if(fromPass&&consistent&&rule->stable.get()&&taken.get()&&claimed.get()==e&&
                       source.get()==Key(src)&&takenList.get()==Key(c)&&finalTicket&&
                       prediction==finalTicket&&taken.get()+captureShift==count){
                        pendingImage.set(predicted?0:Key(dst));
                        confirmed.set(e);
                    }
                    rule->stable.set(0);rule->total.set(count);rule->sequence.set(l->sequence);rule->firstPipe.set(Key(l->firstPipe));
                    rule->stable.set(consistent);
                }
            }
            if(fromPass)l->ticket=0;
        }
        if(predicted&&l&&l->epoch==e&&l->last&&l->finalTarget==src&&src!=dst) {
            order.set(l->ordinal);learned.set(Key(l->last));
            if(!confirmed.get()&&l->tagged&&claimed.get()==e&&source.get()==Key(src)){confirmed.set(e);}
        }
        if(l){l->last=nullptr;l->tagged=false;}
    }
    reinterpret_cast<Copy>(originals[9])(c,dst,src);
}
static bool add(unsigned index,void* object,unsigned method,void* fn){
    originals[index]=(*(void***)object)[method];
    return originals[index]&&DetourAttach(&originals[index],fn)==0;
}
} // namespace beamcef

extern "C" void BeamInstall(ID3D12GraphicsCommandList* c){
    using namespace beamcef;
    if(!c||!installed.claim(0,1))return;
    Device* d=nullptr;
    if(FAILED(c->GetDevice(devId,(void**)&d))||!d)return;
    ID3D12Device2* d2=nullptr;
    d->QueryInterface(dev2Id,(void**)&d2);
    if(DetourTransactionBegin()==0) {
        bool ok=DetourUpdateThread((HANDLE)(LONG_PTR)-2)==0;
        ok=ok&&add(0,d,10,(void*)create)&&(!d2||add(1,d2,47,(void*)stream))&&
           add(2,d,20,(void*)rtv)&&add(3,c,10,(void*)reset)&&add(4,c,25,(void*)pipeline)&&
           add(5,c,44,(void*)vertices)&&add(6,c,20,(void*)topology)&&add(7,c,46,(void*)bindRtv)&&
           add(8,c,12,(void*)draw)&&add(9,c,17,(void*)copy)&&
           add(11,c,11,(void*)clear)&&
           add(13,d,24,(void*)simple)&&add(14,d,23,(void*)many);
        if(DetourTransactionCommit()==0&&ok){initCompose(d);installed.set(2);}
    }
    if(d2)d2->Release();
    d->Release();
}

#ifdef BEAM_PORT
// UpscaleEnd calls this even on the early return path (disabled, teardown or
// failed dispatch). A previous frame cannot stay armed after an aborted submit.
extern "C" unsigned char* BeamResetState(){
    beamcef::back.set(0);
    beamcef::confirmed.set(0);
    return BeamState();
}
#endif
extern "C" void BeamArm(void* feature){
    using namespace beamcef;
    back.set(0);confirmed.set(0);claimed.set(0);source.set(0);
    epoch.set(epoch.get()+1);
    pendingImage.set(0);serial.set(0);taken.set(0);takenList.set(0);wanted.set(0);
    if(!feature||installed.get()!=2)return;
#ifdef BEAM_PORT
    auto st=BeamState();
    if(st[0x9fc]||*(UINT*)(st+0x9c)!=1||*(UINT*)(st+0xb00)!=rgba)return;
    auto sc=*(IDXGISwapChain**)(st+0xab0);
    Key size=*(Key*)(st+0xaf0);
#else
    auto& st=State::Instance();
    const auto& d=st.currentSwapchainDesc.BufferDesc;
    if(st.isShuttingDown||st.activeFgOutput!=FGOutput::FSRFG||d.Format!=rgba)return;
    auto sc=st.currentSwapchain;
    Key size=d.Width|(Key(d.Height)<<32);
#endif
    IDXGISwapChain3* sc3=nullptr;
    if(!sc||!size||FAILED(sc->QueryInterface(chainId,(void**)&sc3))||!sc3)return;
    Res* image=nullptr;
    auto h=sc3->GetBuffer(sc3->GetCurrentBackBufferIndex(),resId,(void**)&image);
    sc3->Release();
    if(FAILED(h)||!image)return;
    const Key id=Key(image);
    image->Release();
    auto pred=lookup(predictions,id,false);
    wanted.set(pred?pred->value.get():recent.get());
    extent.set(size);owner.set(Key(feature));back.set(id);
}

extern "C" bool BeamConsume(void* resource){
    using namespace beamcef;
    auto tag=static_cast<Tag*>(resource);
    auto e=epoch.get();
    bool ok=back.get()&&e&&e==confirmed.get()&&tag&&tag->copy&&
        Key(tag->resource)==source.get()&&tag->state==D3D12_RESOURCE_STATE_COPY_DEST;
    // This hand-off happens in the synchronous Configure path, before the
    // frame-specific slot is published to the presentation thread.
    dispatchImage.set(ok?pendingImage.get():0);
    back.set(0);confirmed.set(0);
    return ok;
}

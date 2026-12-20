#include "thumbs.h"
#include <commctrl.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_set>
namespace thumbs {
namespace {
using Microsoft::WRL::ComPtr;
using Path=std::wstring;
constexpr int side=64,slots=96;
struct Request { mobile::Item item; unsigned generation; };
struct Result { Request job; std::array<DWORD,side*side> pixels{}; bool ok=false; };
struct Worker {
    HWND parent;
    ReaderFactory source;
    fc::Control control;
    std::mutex guard;
    std::condition_variable cv;
    bool quitting=false;
    unsigned generation=0;
    std::deque<Request> todo;
    std::deque<Result> done;
    std::unordered_set<Path> pending;
    std::thread thread;
};
std::unique_ptr<Worker> worker;
HWND view;
HIMAGELIST icons;
struct Slot {Path name; int index=0; uint64_t stamp=0;};
std::array<Slot,slots> cache;
uint64_t clockTick=0;
HBITMAP bitmap(const DWORD* data){
    BITMAPINFO info{};
    auto& hdr=info.bmiHeader;
    hdr.biSize=sizeof hdr;hdr.biWidth=side;hdr.biHeight=-side;
    hdr.biPlanes=1;hdr.biBitCount=32;hdr.biCompression=BI_RGB;
    void* bits=nullptr;
    auto result=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(result)memcpy(bits,data,side*side*sizeof(DWORD));
    return result;
}
bool render(IWICImagingFactory*,IWICBitmapDecoder*,Result&);
bool decode(IWICImagingFactory* factory,Result& result){
    if(!factory)return false;
    auto& path=result.job.item.id;
    auto start=path.starts_with(LR"(\\?\)")?4u:0u;
    if(path.size()<start+3||path[start+1]!=L':'||path[start+2]!=L'\\')return false;
    auto root=path.substr(start,3);
    auto type=GetDriveTypeW(root.c_str());
    if(type!=DRIVE_FIXED&&type!=DRIVE_REMOVABLE)return false;
    struct File {HANDLE h; ~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}};
    File f{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_OPEN_NO_RECALL,nullptr)};
    BY_HANDLE_FILE_INFORMATION meta{};
    if(f.h==INVALID_HANDLE_VALUE||!GetFileInformationByHandle(f.h,&meta)||
        (meta.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_ENCRYPTED)))return false;
    ComPtr<IWICBitmapDecoder> decoder;
    if(FAILED(factory->CreateDecoderFromFileHandle(reinterpret_cast<ULONG_PTR>(f.h),nullptr,WICDecodeMetadataCacheOnDemand,&decoder)))return false;
    return render(factory,decoder.Get(),result);
}
bool decodePhone(IWICImagingFactory* factory,Result& result,const mobile::Reader& reader){
    std::vector<BYTE> bytes;
    reader(result.job.item,[&](std::span<const char> chunk){
        if(chunk.size()>(16u<<20)-bytes.size())throw mobile::S(L"Preview too large");
        bytes.insert(bytes.end(),chunk.begin(),chunk.end());
    });
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    if(bytes.empty()||FAILED(factory->CreateStream(&stream))||
       FAILED(stream->InitializeFromMemory(bytes.data(),DWORD(bytes.size())))||
       FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder)))return false;
    return render(factory,decoder.Get(),result);
}
bool render(IWICImagingFactory* factory,IWICBitmapDecoder* decoder,Result& result){
    ComPtr<IWICBitmapSource> src;
    if(FAILED(decoder->GetThumbnail(&src))){
        ComPtr<IWICBitmapFrameDecode> frame;
        if(FAILED(decoder->GetFrame(0,&frame)))return false;
        if(FAILED(frame->GetThumbnail(&src)))src=frame;
    }
    UINT w=0,h=0;
    if(!src||FAILED(src->GetSize(&w,&h))||!w||!h||uint64_t(w)*h>48000000)return false;
    double scale=double(side)/std::max(w,h);
    UINT x=std::max(1u,UINT(w*scale)),y=std::max(1u,UINT(h*scale));
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> converter;
    if(FAILED(factory->CreateBitmapScaler(&scaler))||
        FAILED(scaler->Initialize(src.Get(),x,y,WICBitmapInterpolationModeLinear))||
        FAILED(factory->CreateFormatConverter(&converter))||
        FAILED(converter->Initialize(scaler.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
    auto offset=(side-y)/2*side+(side-x)/2;
    return SUCCEEDED(converter->CopyPixels(nullptr,side*4,(side*side-offset)*4,reinterpret_cast<BYTE*>(result.pixels.data()+offset)));
}
void run(Worker* w){
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ComPtr<IWICImagingFactory> factory;
    if(SUCCEEDED(hr))CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory));
    mobile::Reader reader;
    for(;;){
        Result result;
        std::unique_lock lock(w->guard);
        w->cv.wait(lock,[&]{return w->quitting||!w->todo.empty();});
        if(w->quitting)break;
        result.job=std::move(w->todo.front());w->todo.pop_front();
        lock.unlock();
        try{
            if(w->source&&factory){
                if(!reader)reader=w->source(w->control);
                result.ok=decodePhone(factory.Get(),result,reader);
            }else if(!w->source)result.ok=decode(factory.Get(),result);
        }catch(...){result.ok=false;}
        lock.lock();
        if(!w->quitting&&w->generation==result.job.generation){
            w->done.push_back(std::move(result));
            if(w->done.size()==1)PostMessage(w->parent,Ready,0,0);
        }
    }
    reader={};
    factory.Reset();
    if(SUCCEEDED(hr))CoUninitialize();
}
}
bool active(){return bool(worker);}
void reset(){
    if(!worker)return;
    auto& w=*worker;
    {std::lock_guard lock(w.guard);++w.generation;w.todo.clear();w.done.clear();w.pending.clear();}
    cache={};
    InvalidateRect(view,nullptr,FALSE);
}
void stop(){
    if(!worker)return;
    {std::lock_guard lock(worker->guard);worker->quitting=true;worker->control.cancel=true;}
    worker->cv.notify_all();
    if(worker->thread.joinable())worker->thread.join();
    worker.reset();
    if(IsWindow(view))ListView_SetImageList(view,nullptr,LVSIL_SMALL);
    ImageList_Destroy(icons);icons=nullptr;
    cache={};
}
void start(HWND list,ReaderFactory source){
    stop();
    view=list;
    icons=ImageList_Create(side,side,ILC_COLOR32,slots+1,1);
    if(!icons)return;
    Result blank;
    auto bmp=bitmap(blank.pixels.data());
    bool ready=bmp&&ImageList_Add(icons,bmp,nullptr)==0&&ImageList_SetImageCount(icons,slots+1);
    if(bmp)DeleteObject(bmp);
    if(!ready){ImageList_Destroy(icons);return;}
    worker=std::make_unique<Worker>();
    worker->source=std::move(source);
    worker->parent=GetParent(view);
    try{worker->thread=std::thread(run,worker.get());}
    catch(...){stop();return;}
    ListView_SetImageList(view,icons,LVSIL_SMALL);
    InvalidateRect(view,nullptr,FALSE);
}
int image(const mobile::Item& item){
    auto& path=item.id;
    if(!worker||path.empty())return 0;
    for(auto& slot:cache)if(slot.name==path){slot.stamp=++clockTick;return slot.index;}
    auto& w=*worker;
    std::lock_guard lock(w.guard);
    if(w.pending.size()<32&&w.pending.insert(path).second){
        w.todo.push_back({item,w.generation});w.cv.notify_one();
    }
    return 0;
}
void refresh(){
    if(!worker)return;
    auto& w=*worker;
    std::deque<Result> batch;
    {std::lock_guard lock(w.guard);batch.swap(w.done);for(auto& r:batch)w.pending.erase(r.job.item.id);}
    for(auto& r:batch){
        auto it=std::min_element(cache.begin(),cache.end(),[](auto& a,auto& b){return a.stamp<b.stamp;});
        *it={std::move(r.job.item.id),0,++clockTick};
        if(r.ok){
            auto bmp=bitmap(r.pixels.data());
            int idx=int(it-cache.begin())+1;
            if(bmp&&ImageList_Replace(icons,idx,bmp,nullptr))it->index=idx;
            if(bmp)DeleteObject(bmp);
        }
    }
    if(!batch.empty())InvalidateRect(view,nullptr,FALSE);
}
}

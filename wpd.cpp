#include "mobile.h"
#include <windows.h>
#include <oleauto.h>
#include <wrl/client.h>
#include <initguid.h>
#include <portabledeviceapi.h>
#include <portabledevice.h>
#include <algorithm>
#include <memory>
#include <unordered_set>

namespace mobile {
namespace {
using Microsoft::WRL::ComPtr;
using Values=ComPtr<IPortableDeviceValues>;
void check(HRESULT hr,const S& action){
    if(FAILED(hr)){
        wchar_t code[24];
        swprintf(code,24,L" (0x%08lX)",static_cast<unsigned long>(hr));
        throw action+code+L". Unlock and authorize the device, then reconnect and rescan if needed.";
    }
}
template<class T> ComPtr<T> make(REFCLSID cls){
    ComPtr<T> ptr;
    check(CoCreateInstance(cls,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(ptr.GetAddressOf())),L"Windows Portable Devices component unavailable");
    return ptr;
}
struct Strings {
    std::vector<PWSTR> ptrs;
    explicit Strings(size_t count):ptrs(count){}
    ~Strings(){for(auto p:ptrs)CoTaskMemFree(p);}
};
struct Variant: PROPVARIANT {
    Variant(){PropVariantInit(this);}
    ~Variant(){PropVariantClear(this);}
};
S stringValue(const Values& v,REFPROPERTYKEY key){
    PWSTR value=nullptr;
    auto hr=v->GetStringValue(key,&value);
    std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> holder(value,CoTaskMemFree);
    return SUCCEEDED(hr)&&value?value:L"";
}
S filename(const Values& v){
    S name=stringValue(v,WPD_OBJECT_ORIGINAL_FILE_NAME);
    if(name.empty())name=stringValue(v,WPD_OBJECT_NAME);
    if(name.empty()||name==L"."||name==L".."||name.find_first_of(L"/\\:")!=S::npos||
        std::any_of(name.begin(),name.end(),[](auto ch){return ch<32;}))
        throw S(L"Unsafe or missing device object name");
    return name;
}
uint64_t modified(const Values& v){
    Variant value;
    if(FAILED(v->GetValue(WPD_OBJECT_DATE_MODIFIED,&value)))return 0;
    FILETIME ft{};
    if(value.vt==VT_FILETIME)ft=value.filetime;
    else if(value.vt==VT_DATE){
        SYSTEMTIME local{},utc{};
        if(!VariantTimeToSystemTime(value.date,&local)||
           !TzSpecificLocalTimeToSystemTime(nullptr,&local,&utc)||!SystemTimeToFileTime(&utc,&ft))return 0;
    }else return 0;
    return uint64_t(ft.dwHighDateTime)<<32|ft.dwLowDateTime;
}
void gate(fc::Control& c){
    while(c.pause&&!c.cancel)Sleep(40);
    if(c.cancel)throw S(L"Device operation cancelled");
}
struct Session {
    ComPtr<IPortableDevice> device=make<IPortableDevice>(CLSID_PortableDevice);
    ComPtr<IPortableDeviceContent> content;
    ComPtr<IPortableDeviceProperties> props;
    ComPtr<IPortableDeviceKeyCollection> keys=make<IPortableDeviceKeyCollection>(CLSID_PortableDeviceKeyCollection);
    ComPtr<IPortableDeviceResources> resources;
    std::vector<char> buffer;
    explicit Session(const Device& d){
        auto client=make<IPortableDeviceValues>(CLSID_PortableDeviceValues);
        check(client->SetStringValue(WPD_CLIENT_NAME,L"FlashCopy"),L"Client name");
        check(client->SetUnsignedIntegerValue(WPD_CLIENT_DESIRED_ACCESS,GENERIC_READ),L"Read-only access");
        check(device->Open(d.id.c_str(),client.Get()),L"Cannot open device");
        check(device->Content(&content),L"Cannot access device content");
        check(content->Properties(&props),L"Cannot access metadata");
        for(auto& key:{WPD_OBJECT_NAME,WPD_OBJECT_ORIGINAL_FILE_NAME,WPD_OBJECT_SIZE,
            WPD_OBJECT_PERSISTENT_UNIQUE_ID,WPD_OBJECT_DATE_MODIFIED,WPD_OBJECT_CONTENT_TYPE})
            check(keys->Add(key),L"Request metadata");
    }
    ~Session(){resources.Reset();props.Reset();content.Reset();device->Close();}
    Values get(const S& id,bool all=false){
        Values v;
        check(props->GetValues(id.c_str(),all?nullptr:keys.Get(),&v),L"Cannot read object properties");
        if(!v)throw S(L"No device properties returned");
        return v;
    }
    S resolve(const S& pid){
        auto ids=make<IPortableDevicePropVariantCollection>(CLSID_PortableDevicePropVariantCollection);
        PROPVARIANT p{};p.vt=VT_LPWSTR;p.pwszVal=const_cast<PWSTR>(pid.c_str());
        check(ids->Add(&p),L"Prepare persistent ID");
        ComPtr<IPortableDevicePropVariantCollection> result;
        check(content->GetObjectIDsFromPersistentUniqueIDs(ids.Get(),&result),L"Resolve persistent ID");
        Variant value;
        check(result->GetAt(0,&value),L"Find persistent ID");
        if(value.vt!=VT_LPWSTR||!value.pwszVal||!*value.pwszVal)throw S(L"Object unavailable. Rescan device.");
        return value.pwszVal;
    }
};
}
std::vector<Device> devices(){
    auto manager=make<IPortableDeviceManager>(CLSID_PortableDeviceManager);
    check(manager->RefreshDeviceList(),L"Refresh portable devices");
    DWORD count=0;
    check(manager->GetDevices(nullptr,&count),L"Count portable devices");
    if(!count)return {};
    Strings ids(count);
    check(manager->GetDevices(ids.ptrs.data(),&count),L"List portable devices");
    std::vector<Device> out;
    for(auto id:ids.ptrs)if(id){
        auto info=[&](auto method)->S{
            DWORD n=0;
            (manager.Get()->*method)(id,nullptr,&n);
            if(!n||n>65536)return {};
            S s(n,0);
            if(FAILED((manager.Get()->*method)(id,s.data(),&n)))return {};
            s.resize(wcsnlen(s.data(),s.size()));
            return s;
        };
        auto name=info(&IPortableDeviceManager::GetDeviceFriendlyName);
        auto maker=info(&IPortableDeviceManager::GetDeviceManufacturer);
        auto desc=info(&IPortableDeviceManager::GetDeviceDescription);
        if(name.empty())name=desc.empty()?L"Portable device":desc;
        out.push_back({id,name,maker+(desc==name?S{}:L" "+desc)});
    }
    return out;
}
void scanWpd(const Device& d,fc::Control& c,Emit emit,Log log){
    gate(c);
    Session session(d);
    auto report=[&](const S& line){if(log)log(line);};
    try{
        auto v=session.get(WPD_DEVICE_OBJECT_ID,true);
        DWORD battery=0;
        S line=stringValue(v,WPD_DEVICE_MODEL)+L"  "+stringValue(v,WPD_DEVICE_PROTOCOL);
        if(SUCCEEDED(v->GetUnsignedIntegerValue(WPD_DEVICE_POWER_LEVEL,&battery))&&battery<=100)
            line+=L"  Power "+std::to_wstring(battery)+L"%";
        if(line.size()>2)report(line);
    }catch(const S& e){report(e);}
    std::vector<std::pair<S,S>> stack={{WPD_DEVICE_OBJECT_ID,L""}};
    std::unordered_set<S> seen{WPD_DEVICE_OBJECT_ID};
    while(!stack.empty()){
        gate(c);
        auto [parent,path]=std::move(stack.back());stack.pop_back();
        ComPtr<IEnumPortableDeviceObjectIDs> iter;
        auto hr=session.content->EnumObjects(0,parent.c_str(),nullptr,&iter);
        if(FAILED(hr)&&!path.empty()){report(L"Skipped inaccessible folder "+path);continue;}
        check(hr,L"List portable device contents");
        for(;;){
            gate(c);
            Strings batch(64);
            DWORD count=0;
            auto next=iter->Next(64,batch.ptrs.data(),&count);
            check(next,L"Read device folder");
            if(count>64)throw S(L"Invalid device enumeration");
            for(DWORD i=0;i<count;++i){
                gate(c);
                auto id=batch.ptrs[i];
                if(!id||!*id||!seen.insert(id).second)continue;
                Item item;
                try{
                    auto v=session.get(id);
                    GUID kind{};
                    check(v->GetGuidValue(WPD_OBJECT_CONTENT_TYPE,&kind),L"Missing type");
                    auto name=filename(v);
                    S relative=path.empty()?name:path+L"\\"+name;
                    if(relative.size()>32700)throw S(L"Path too long");
                    if(kind==WPD_CONTENT_TYPE_FOLDER||kind==WPD_CONTENT_TYPE_FUNCTIONAL_OBJECT){
                        stack.emplace_back(id,relative);
                        if(kind==WPD_CONTENT_TYPE_FUNCTIONAL_OBJECT){
                            auto storage=session.get(id,true);
                            ULONGLONG cap=0,space=0;
                            if(SUCCEEDED(storage->GetUnsignedLargeIntegerValue(WPD_STORAGE_CAPACITY,&cap))&&
                               SUCCEEDED(storage->GetUnsignedLargeIntegerValue(WPD_STORAGE_FREE_SPACE_IN_BYTES,&space))&&space<=cap)
                                report(name+L": "+std::to_wstring((cap-space)>>20)+L" MiB used, "+std::to_wstring(space>>20)+L" MiB free, "+std::to_wstring(cap>>20)+L" MiB total");
                        }
                        continue;
                    }
                    ULONGLONG bytes=0;
                    check(v->GetUnsignedLargeIntegerValue(WPD_OBJECT_SIZE,&bytes),L"Missing file size");
                    auto pid=stringValue(v,WPD_OBJECT_PERSISTENT_UNIQUE_ID);
                    if(pid.empty())throw S(L"Missing persistent ID");
                    item={S(id)+L'\n'+pid,relative,bytes,modified(v)};
                }catch(const S& e){report(L"Skipped object in "+path+L": "+e);continue;}
                emit(item);
            }
            if(next==S_FALSE||!count)break;
        }
    }
}
static Reader deviceReader(const Device& d,fc::Control& c,bool preview){
    gate(c);
    auto s=std::make_shared<Session>(d);
    check(s->content->Transfer(&s->resources),L"Open device resources");
    return [s,&c,preview](const Item& item,const Sink& sink){
        gate(c);
        auto split=item.id.find(L'\n');
        if(split==S::npos)throw S(L"Invalid device item");
        auto id=item.id.substr(0,split),pid=item.id.substr(split+1);
        auto matches=[&](){
            auto v=s->get(id);
            ULONGLONG size=0;
            return stringValue(v,WPD_OBJECT_PERSISTENT_UNIQUE_ID)==pid&&
                SUCCEEDED(v->GetUnsignedLargeIntegerValue(WPD_OBJECT_SIZE,&size))&&size==item.size&&
                filename(v)==item.relative.substr(item.relative.find_last_of(L'\\')+1)&&modified(v)==item.filetime;
        };
        bool valid=false;
        try{valid=matches();}catch(const S&){}
        if(!valid){
            id=s->resolve(pid);
            if(!matches())throw S(L"Device file changed. Rescan before import.");
        }
        DWORD hint=0;
        ComPtr<IStream> stream;
        constexpr uint64_t thumbnailLimit=2u<<20,photoLimit=16u<<20;
        bool thumbnail=preview&&SUCCEEDED(s->resources->GetStream(id.c_str(),WPD_RESOURCE_THUMBNAIL,STGM_READ,&hint,&stream))&&stream;
        if(!thumbnail){
            if(preview&&item.size>photoLimit)throw S(L"Photo too large for preview");
            stream.Reset();
            check(s->resources->GetStream(id.c_str(),WPD_RESOURCE_DEFAULT,STGM_READ,&hint,&stream),L"Cannot read device file");
        }
        auto limit=thumbnail?thumbnailLimit:item.size;
        DWORD block=hint?std::min<DWORD>(hint,4u<<20):256u<<10;
        s->buffer.resize(block);
        uint64_t total=0;
        for(;;){
            gate(c);
            ULONG n=0;
            auto hr=stream->Read(s->buffer.data(),block,&n);
            check(hr,L"Device read failed");
            if(n>block||n>limit-total)throw S(L"Unexpected device stream length");
            if(n)sink({s->buffer.data(),n});
            total+=n;
            if(!n||hr==S_FALSE)break;
        }
        if(!thumbnail&&total!=item.size)throw S(L"Incomplete device transfer");
        stream.Reset();
        if(!matches())throw S(L"Device file changed during import");
    };
}
Reader wpdReader(const Device& d,fc::Control& c){return deviceReader(d,c,false);}
Reader wpdPreviewReader(const Device& d,fc::Control& c){return deviceReader(d,c,true);}
}
#ifdef FLASHCOPY_WPD_TEST
#include <iostream>
int main(){
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return 1;
    try{
        auto list=mobile::devices();
        std::cout<<list.size()<<" portable endpoint(s). No files accessed.\n";
    }catch(const mobile::S& e){std::wcerr<<e;CoUninitialize();return 1;}
    CoUninitialize();
}
#endif

#include <mscoree.h>
#include <oleauto.h>
#include "translation_bytes.hpp"

// This entry point runs only in --translate mode. The normal UI never loads the CLR.
inline HRESULT callManaged(IDispatch* object, const wchar_t* method, VARIANT& arg, VARIANT& result){
    LPOLESTR name=const_cast<LPOLESTR>(method);
    DISPID id;
    HRESULT hr=object->GetIDsOfNames(IID_NULL,&name,1,LOCALE_INVARIANT,&id);
    if(FAILED(hr))return hr;
    DISPPARAMS params{&arg,nullptr,1,0};
    return object->Invoke(id,IID_NULL,LOCALE_INVARIANT,DISPATCH_METHOD,&params,&result,nullptr,nullptr);
}
inline int runEmbeddedTranslation(const wchar_t* handle){
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    HMODULE shim=LoadLibraryExW(L"mscoree.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!shim)return 10;
    using Bind=HRESULT(STDAPICALLTYPE*)(LPCWSTR,LPCWSTR,DWORD,REFCLSID,REFIID,LPVOID*);
    auto bind=reinterpret_cast<Bind>(GetProcAddress(shim,"CorBindToRuntimeEx"));
    const GUID hostClass={0xcb2f6723,0xab3a,0x11d2,{0x9c,0x40,0,0xc0,0x4f,0xa3,0x0a,0x3e}};
    ICorRuntimeHost* host=nullptr;
    if(!bind || FAILED(bind(L"v4.0.30319",L"wks",0,hostClass,__uuidof(ICorRuntimeHost),(void**)&host)))return 11;
    IUnknown* unknown=nullptr;
    if(FAILED(host->Start()) || FAILED(host->GetDefaultDomain(&unknown)))return 12;
    IUnknown* domain=nullptr;
    const GUID domainId={0x05f696dc,0x2b29,0x3663,{0xad,0x8b,0xc4,0x38,0x9c,0xf2,0xa7,0x13}};
    if(FAILED(unknown->QueryInterface(domainId,(void**)&domain)))return 13;
    VARIANT arg{},assembly{},worker{},result{};
    arg.vt=VT_ARRAY|VT_UI1;
    arg.parray=SafeArrayCreateVector(VT_UI1,0,sizeof(translationBytes));
    if(!arg.parray)return 14;
    void* dest=nullptr;
    if(FAILED(SafeArrayAccessData(arg.parray,&dest)))return 14;
    memcpy(dest,translationBytes,sizeof(translationBytes));SafeArrayUnaccessData(arg.parray);
    // Fixed COM slots of the .NET Framework _AppDomain and _Assembly interfaces.
    using Load=HRESULT(STDMETHODCALLTYPE*)(IUnknown*,SAFEARRAY*,IUnknown**);
    IUnknown* loaded=nullptr;
    auto load=reinterpret_cast<Load>((*reinterpret_cast<void***>(domain))[45]);
    HRESULT hr=load(domain,arg.parray,&loaded);
    VariantClear(&arg);
    int code=15;
    if(SUCCEEDED(hr) && loaded){
        arg.vt=VT_BSTR;arg.bstrVal=SysAllocString(L"TranslationEntry");
        using Create=HRESULT(STDMETHODCALLTYPE*)(IUnknown*,BSTR,VARIANT*);
        auto create=reinterpret_cast<Create>((*reinterpret_cast<void***>(loaded))[41]);
        hr=create(loaded,arg.bstrVal,&worker);loaded->Release();VariantClear(&arg);
        code=16;
        if(SUCCEEDED(hr) && worker.vt==VT_DISPATCH && worker.pdispVal){
            arg.vt=VT_BSTR;arg.bstrVal=SysAllocString(handle);
            hr=callManaged(worker.pdispVal,L"Run",arg,result);VariantClear(&arg);
            code=SUCCEEDED(hr) && result.vt==VT_I4?result.lVal:17;
        }
    }
    VariantClear(&result);VariantClear(&worker);VariantClear(&assembly);
    domain->Release();unknown->Release();host->Release();CoUninitialize();
    return code;
}

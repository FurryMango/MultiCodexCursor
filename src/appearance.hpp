#pragma once
// Optional adapter for Codex Desktop. Never copy a database, account ID,
// conversation, server setting or raw analytics record to our HTTP response.
namespace appearance {
struct Connection {
    HMODULE lib=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    void* db=nullptr;
    template<typename F> F api(const char* name){
        auto fn=lib?GetProcAddress(lib,name):nullptr;if(!fn)throw runtime_error("SQLite unavailable");
        return reinterpret_cast<F>(fn);
    }
    ~Connection(){
        if(db&&lib)api<int(*)(void*)>("sqlite3_close")(db);
        if(lib)FreeLibrary(lib);
    }
    J read(){
        wchar_t dir[32768]={};
        bool custom=GetEnvironmentVariableW(L"CODEX_HOME",dir,32768)>0;
        if(!custom)GetEnvironmentVariableW(L"USERPROFILE",dir,32768);
        auto path=filesystem::path(dir)/(custom?L"":L".codex")/L".codex-global-state.sqlite";
        if(api<int(*)(const char*,void**,int,const char*)>("sqlite3_open_v2")(path.u8string().c_str(),&db,1,nullptr))return {};
        J out=J::object();
        auto callback=[](void* ctx,int n,char** values,char**)->int{
            if(n!=2||!values[0]||!values[1])return 0;
            try{
                auto& o=*(J*)ctx;string k=values[0];auto v=J::parse(values[1]);
                if(k=="appearance-accents"){
                    for(auto m:{"light","dark"}){
                        auto a=v.value(m,"");if(local::valid(a)&&a.size()<=24)o[m]=a;
                    }
                }else if(k=="electron:window-zoom"&&v.is_number())o["zoom"]=clamp(v.get<double>(),.7,1.6);
                else if(k=="appearance-analytics-snapshots-v1"&&v.is_array()&&!v.empty()){
                    auto t=J::parse(v.back().at("fingerprint").get<string>());
                    auto mode=t.value("configuredMode","");
                    o["mode"]=mode.find("_DARK")!=string::npos?"dark":mode.find("_LIGHT")!=string::npos?"light":"system";
                    for(auto field:{"uiFontSizePx","codeFontSizePx","contentFontSizePx"})if(t.contains(field))o[field]=clamp(t.at(field).get<int>(),10,24);
                    for(string theme:{"darkTheme","lightTheme"})if(t.contains(theme)){
                        auto data=t.at(theme);
                        o[theme]={{"contrast",clamp(data.value("contrast",50),0,100)},{"opaque",data.value("opaqueWindows",false)}};
                    }
                    o["pointer"]=t.value("pointerCursors",true);
                    auto motion=t.value("reducedMotion","");
                    o["motion"]=motion.find("_SYSTEM")!=string::npos?"system":motion.find("_ON")!=string::npos?"reduce":"normal";
                }
            }catch(...){}
            return 0;
        };
        using Exec=int(*)(void*,const char*,int(*)(void*,int,char**,char**),void*,char**);
        api<Exec>("sqlite3_exec")(db,"SELECT key,value FROM settings WHERE key IN ('appearance-accents','electron:window-zoom','appearance-analytics-snapshots-v1') AND length(value)<1048576",callback,&out,nullptr);
        return out;
    }
};
inline J current(){
    static J data=J::object();static long long next=0;
    if(local::now()>=next){
        try{auto values=Connection().read();if(values.is_object())data=values;}catch(...){}
        next=local::now()+4000;
    }
    return data;
}
}

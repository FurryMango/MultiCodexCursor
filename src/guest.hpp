#pragma once
namespace guest {
inline wstring quote(const wstring& s){
    check(s.find_first_of(L"\"\n\r")==wstring::npos,"Invalid browser URL");
    return L"\""+s+L"\"";
}
inline void demo(const filesystem::path& file,bool chrome){
    ofstream out(file,ios::binary);check(bool(out),"Cannot create local demo page");
    string name=chrome?"Chrome":"Edge";
    out<<R"HTML(<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none';style-src 'unsafe-inline';script-src 'unsafe-inline'">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>MCC )HTML"<<name<<R"HTML( 0</title>
<style>
:root{--a:)HTML"<<(chrome?"#77acff":"#49ddba")<<R"HTML(}
*{box-sizing:border-box}body{background:#121417;color:#eff1f4;font:15px "Segoe UI","Microsoft YaHei UI",sans-serif;margin:0;display:grid;place-items:center;min-height:100vh}
main{width:min(85vw,620px);padding:4vh 0}.label{font:600 13px "Segoe UI";color:var(--a);letter-spacing:2px;display:flex;align-items:center;gap:12px}.label:before{content:"";width:10px;height:10px;background:var(--a);border-radius:50%}
h1{font-size:clamp(24px,5vw,48px);letter-spacing:-.03em;font-weight:560;margin:16px 0}
section{position:relative;border:1px solid #ffffff19;border-radius:24px;padding:32px;background:#1d2025;overflow:hidden;margin-bottom:24px}
svg{position:absolute;right:4%;height:80%;top:10%;width:47%}circle{fill:none;stroke:var(--a);stroke-width:2}#ring{stroke-width:9;stroke-linecap:round;transition:stroke-dashoffset .42s}#n{font:500 84px/1.1 "Segoe UI";letter-spacing:-4px;margin-bottom:12px}small{color:#b3bac6;font-size:15px}
button,input{padding:13px 18px;border-radius:14px;font-size:16px;font-weight:550;border:0}button{background:var(--a);color:#14191f;cursor:pointer}input{background:#22262c;color:white;width:43%;border:1px solid #ffffff24}footer{display:flex;gap:16px;align-items:center;justify-content:space-between}button:focus-visible,input:focus{outline:2px solid var(--a);outline-offset:4px}
</style>
<main><div class="label">MULTICODEXCURSOR &nbsp; / &nbsp; LOCAL DEMO</div><h1>)HTML"<<name<<R"HTML( · 独立桌面</h1>
<section><div id="n">0</div><small>已确认操作</small><svg viewBox="0 0 180 180" aria-hidden="true"><circle cx="90" cy="90" r="67" style="opacity:.16;stroke-width:9"/>
<circle id="ring" cx="90" cy="90" r="67" transform="rotate(-90 90 90)" stroke-dasharray="421" stroke-dashoffset="421"/>
<path fill="var(--a)" d="M66 52 124 92 97 96 82 119Z"/></svg></section>
<footer><button id="go">Test )HTML"<<name<<R"HTML(</button><input placeholder="接管后可试输入" aria-label="Local input" autocomplete="off"></footer></main>
<script>let i=0;document.querySelector('#go').onclick=()=>{i++;document.querySelector('#n').textContent=i;document.querySelector('#ring').style.strokeDashoffset=421*(1-((i-1)%6+1)/6);document.title='MCC )HTML"<<name<<" '+i}</script></html>";
    out.close();check(bool(out),"Cannot write local demo");
}
struct Profile{
    filesystem::path path;
    bool keep=false;
    wstring arguments(const string& app,const J& options){
        check(path.empty(),"Only one browser per isolated desktop");
        bool test=options.value("demo",false);
        string url=options.value("url","about:blank");
        check(url=="about:blank"||((url.rfind("https://",0)==0||url.rfind("http://",0)==0)&&url.size()<4096&&
            url.find_first_of(" \t\r\n\"\\")==string::npos),"Expected an HTTP(S) page");
        check(!test||url=="about:blank","Choose demo or URL");
        keep=options.value("keep_profile",false);
        auto base=local::root()/L"isolated"/L"guest";
        filesystem::create_directories(base);
        path=base/wide(local::token());
        check(filesystem::create_directory(path),"Cannot reserve guest directory");
        auto start=wide(url);
        if(test){
            auto file=path/L"index.html";demo(file,app=="chrome");start=file.wstring();
        }
        return wstring(L" --guest --disable-sync --no-first-run --no-default-browser-check --disable-background-mode")
            +L" --disable-background-networking --force-renderer-accessibility --window-size=900,720 --user-data-dir="+quote((path/L"profile").wstring())
            +(test?L" --proxy-server=http://127.0.0.1:9 ":L" ")+quote(start);
    }
    static bool removeGuestTree(const wstring& dir,unsigned depth=0){
        if(depth>64)return false;
        DWORD attrs=GetFileAttributesW(dir.c_str());
        if(attrs==INVALID_FILE_ATTRIBUTES)return GetLastError()==ERROR_FILE_NOT_FOUND;
        if(!(attrs&FILE_ATTRIBUTE_DIRECTORY)||(attrs&FILE_ATTRIBUTE_REPARSE_POINT))return false;
        WIN32_FIND_DATAW data{};
        HANDLE it=FindFirstFileW((dir+L"\\*").c_str(),&data);
        if(it==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND&&RemoveDirectoryW(dir.c_str());
        bool ok=true;
        do{
            if(!wcscmp(data.cFileName,L".")||!wcscmp(data.cFileName,L".."))continue;
            if(data.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT){ok=false;break;}
            auto next=dir+L"\\"+data.cFileName;
            if(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){
                if(!removeGuestTree(next,depth+1))ok=false;
            }else if(!DeleteFileW(next.c_str())&&GetLastError()!=ERROR_FILE_NOT_FOUND)ok=false;
        }while(FindNextFileW(it,&data));
        if(GetLastError()!=ERROR_NO_MORE_FILES)ok=false;
        FindClose(it);
        return ok&&RemoveDirectoryW(dir.c_str());
    }
    bool cleanup(){
        if(path.empty()||keep)return true;
        // Only delete our generated directory. Never follow a junction or a caller-supplied path.
        try{
            auto base=local::root()/L"isolated"/L"guest";
            auto id=path.filename().wstring();
            if(!base.is_absolute()||path.parent_path()!=base||id.size()!=32||
               id.find_first_not_of(L"0123456789abcdef")!=wstring::npos||
               filesystem::canonical(base)!=base)return false;
            // Chromium icon cache paths may exceed MAX_PATH even when the root is short.
            auto native=path.wstring();
            if(native.rfind(L"\\\\?\\",0)!=0){
                if(native.rfind(L"\\\\",0)==0)native=L"\\\\?\\UNC\\"+native.substr(2);
                else native=L"\\\\?\\"+native;
            }
            for(int i=0;i<12;i++){
                if(removeGuestTree(native)){path.clear();return true;}
                Sleep(100);
            }
        }catch(...){}
        return false;
    }
};
}

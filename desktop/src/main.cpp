// AOL Launcher / AOL Setup — nativo Win32, sem dependencias.
// Conectado em tempo real a https://launcher.adventureofliberty.com
//   GET /api/manifest  -> versao, exe, arquivos (path,size,sha256,parts[])
//   GET /api/news      -> titulos clicaveis das novidades do site oficial
// Atualiza SOMENTE os arquivos que mudaram (size+sha256), com cache local
// (tamanho+mtime em %TEMP% e na pasta do jogo) para leitura ultra rapida.
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <shlobj.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <cstdint>
#include <cstdio>
using namespace Gdiplus;

static const wchar_t* MANIFEST_URL = L"https://launcher.adventureofliberty.com/api/manifest";
static const wchar_t* NEWS_URL     = L"https://launcher.adventureofliberty.com/api/news";
static const wchar_t* STATUS_URL   = L"https://launcher.adventureofliberty.com/api/status";
static const wchar_t* SITE_URL     = L"https://www.adventureofliberty.com";
static const wchar_t* WIKI_URL     = L"https://wiki.adventureofliberty.com";
static const wchar_t* SHOP_URL     = L"https://www.adventureofliberty.com/loja";
static const wchar_t* SUPPORT_URL  = L"https://www.adventureofliberty.com/suporte";

// ---------- util ----------
static std::wstring U8toW(const std::string& s){
    if(s.empty()) return L"";
    int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);
    std::wstring w(n,0); MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),&w[0],n); return w;
}
static std::string WtoU8(const std::wstring& w){
    if(w.empty()) return "";
    int n=WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),nullptr,0,nullptr,nullptr);
    std::string s(n,0); WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),&s[0],n,nullptr,nullptr); return s;
}
static std::wstring ExeDir(){
    wchar_t buf[MAX_PATH]; GetModuleFileNameW(nullptr,buf,MAX_PATH);
    std::wstring p=buf; size_t i=p.find_last_of(L"\\/"); return i==std::wstring::npos?L".":p.substr(0,i);
}
static bool FileExists(const std::wstring& p){ DWORD a=GetFileAttributesW(p.c_str()); return a!=INVALID_FILE_ATTRIBUTES && !(a&FILE_ATTRIBUTE_DIRECTORY); }
static int64_t FileSizeOf(const std::wstring& p){
    WIN32_FILE_ATTRIBUTE_DATA d; if(!GetFileAttributesExW(p.c_str(),GetFileExInfoStandard,&d)) return -1;
    return ((int64_t)d.nFileSizeHigh<<32)|d.nFileSizeLow;
}
static int64_t FileMtime(const std::wstring& p){
    WIN32_FILE_ATTRIBUTE_DATA d; if(!GetFileAttributesExW(p.c_str(),GetFileExInfoStandard,&d)) return 0;
    return ((int64_t)d.ftLastWriteTime.dwHighDateTime<<32)|d.ftLastWriteTime.dwLowDateTime;
}
static void EnsureDirs(const std::wstring& filePath){
    std::wstring dir=filePath; size_t i=dir.find_last_of(L"\\/");
    if(i==std::wstring::npos) return; dir=dir.substr(0,i);
    for(size_t k=0;k<dir.size();k++) if(dir[k]==L'\\'||dir[k]==L'/'){ std::wstring part=dir.substr(0,k); if(part.size()>2) CreateDirectoryW(part.c_str(),nullptr); }
    CreateDirectoryW(dir.c_str(),nullptr);
}
static std::wstring ReadTextFile(const std::wstring& p){
    HANDLE h=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if(h==INVALID_HANDLE_VALUE) return L"";
    std::string s; char buf[8192]; DWORD r;
    while(ReadFile(h,buf,sizeof buf,&r,nullptr)&&r) s.append(buf,r);
    CloseHandle(h); return U8toW(s);
}
static void WriteTextFile(const std::wstring& p,const std::wstring& t){
    EnsureDirs(p);
    HANDLE h=CreateFileW(p.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr);
    if(h==INVALID_HANDLE_VALUE) return;
    std::string s=WtoU8(t); DWORD w; WriteFile(h,s.data(),(DWORD)s.size(),&w,nullptr); CloseHandle(h);
}
static std::wstring Trim(const std::wstring& s){
    size_t a=s.find_first_not_of(L" \t\r\n"), b=s.find_last_not_of(L" \t\r\n");
    return a==std::wstring::npos?L"":s.substr(a,b-a+1);
}
static std::wstring FmtBytes(int64_t b){
    wchar_t buf[64];
    if(b>=1<<30) swprintf(buf,64,L"%.2f GB",b/1073741824.0);
    else if(b>=1<<20) swprintf(buf,64,L"%.1f MB",b/1048576.0);
    else if(b>=1<<10) swprintf(buf,64,L"%.0f KB",b/1024.0);
    else swprintf(buf,64,L"%lld B",(long long)b);
    return buf;
}

// ---------- SHA-256 (implementacao propria) ----------
struct Sha256{
    uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    uint64_t len=0; uint8_t buf[64]; size_t buflen=0;
    static uint32_t rotr(uint32_t x,int n){ return (x>>n)|(x<<(32-n)); }
    void block(const uint8_t* p){
        static const uint32_t K[64]={0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
        uint32_t w[64];
        for(int i=0;i<16;i++) w[i]=(p[i*4]<<24)|(p[i*4+1]<<16)|(p[i*4+2]<<8)|p[i*4+3];
        for(int i=16;i<64;i++){ uint32_t s0=rotr(w[i-15],7)^rotr(w[i-15],18)^(w[i-15]>>3); uint32_t s1=rotr(w[i-2],17)^rotr(w[i-2],19)^(w[i-2]>>10); w[i]=w[i-16]+s0+w[i-7]+s1; }
        uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for(int i=0;i<64;i++){
            uint32_t S1=rotr(e,6)^rotr(e,11)^rotr(e,25), ch=(e&f)^(~e&g);
            uint32_t t1=hh+S1+ch+K[i]+w[i];
            uint32_t S0=rotr(a,2)^rotr(a,13)^rotr(a,22), mj=(a&b)^(a&c)^(b&c);
            uint32_t t2=S0+mj;
            hh=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
        }
        h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
    }
    void update(const uint8_t* p,size_t n){
        len+=n;
        while(n){ size_t take=std::min(n,64-buflen); memcpy(buf+buflen,p,take); buflen+=take;p+=take;n-=take;
            if(buflen==64){ block(buf); buflen=0; } }
    }
    std::string hex(){
        uint64_t bits=len*8; uint8_t pad=0x80; update(&pad,1); len-=1;
        uint8_t z=0; while(buflen!=56){ update(&z,1); len-=1; }
        uint8_t lb[8]; for(int i=0;i<8;i++) lb[i]=(bits>>(56-8*i))&0xff;
        // escreve comprimento sem passar por update (len ja fechado)
        memcpy(buf+56,lb,8); block(buf);
        char out[65]; for(int i=0;i<8;i++) sprintf(out+i*8,"%08x",h[i]); out[64]=0; return out;
    }
};
static std::string Sha256File(const std::wstring& path){
    HANDLE fh=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(fh==INVALID_HANDLE_VALUE) return "";
    Sha256 s; std::vector<uint8_t> buf(1<<20); DWORD r;
    while(ReadFile(fh,buf.data(),(DWORD)buf.size(),&r,nullptr)&&r) s.update(buf.data(),r);
    CloseHandle(fh); return s.hex();
}

static std::wstring g_lastDownloadError;
// ---------- HTTP (WinHTTP) ----------
struct HttpResult{ bool ok=false; std::string body; };
static bool HttpGet(const std::wstring& url, std::string* outBody,
                    HANDLE outFile=nullptr, int64_t* downloaded=nullptr,
                    volatile bool* cancel=nullptr){
    URL_COMPONENTS uc{}; uc.dwStructSize=sizeof uc;
    wchar_t host[512]={0},path[4096]={0},extra[4096]={0};
    uc.lpszHostName=host; uc.dwHostNameLength=512;
    uc.lpszUrlPath=path; uc.dwUrlPathLength=4096;
    uc.lpszExtraInfo=extra; uc.dwExtraInfoLength=4096;
    if(!WinHttpCrackUrl(url.c_str(),0,0,&uc)){ g_lastDownloadError=L"URL inválida"; return false; }
    std::wstring fullPath=std::wstring(path)+extra;
    if(fullPath.empty()) fullPath=L"/";
    HINTERNET ses=WinHttpOpen(L"AOL-Launcher/1.8",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0);
    if(!ses){ g_lastDownloadError=L"WinHTTP indisponível"; return false; }
    WinHttpSetTimeouts(ses,20000,20000,60000,180000);
    HINTERNET con=WinHttpConnect(ses,host,uc.nPort,0);
    bool ok=false;
    if(con){
        DWORD flags=(uc.nScheme==INTERNET_SCHEME_HTTPS)?WINHTTP_FLAG_SECURE:0;
        HINTERNET req=WinHttpOpenRequest(con,L"GET",fullPath.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,flags);
        if(req){
            DWORD redir=WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
            WinHttpSetOption(req,WINHTTP_OPTION_REDIRECT_POLICY,&redir,sizeof redir);
            const wchar_t* headers=L"Accept-Encoding: identity\r\nCache-Control: no-cache\r\n";
            if(WinHttpSendRequest(req,headers,(DWORD)-1,nullptr,0,0,0)&&WinHttpReceiveResponse(req,nullptr)){
                DWORD status=0,sz=sizeof status;
                WinHttpQueryHeaders(req,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&sz,nullptr);
                if(status>=200&&status<300){
                    ok=true; std::vector<char> buf(1<<18);
                    // Ler ate EOF real: QueryDataAvailable pode retornar 0 no meio
                    // de respostas chunked/grandes e truncava o download.
                    while(true){
                        if(cancel&&*cancel){ ok=false; g_lastDownloadError=L"cancelado"; break; }
                        DWORD got=0;
                        if(!WinHttpReadData(req,buf.data(),(DWORD)buf.size(),&got)){
                            ok=false; g_lastDownloadError=L"erro de leitura HTTP "+std::to_wstring(GetLastError()); break;
                        }
                        if(got==0) break;
                        if(outBody) outBody->append(buf.data(),got);
                        if(outFile){ DWORD w=0; if(!WriteFile(outFile,buf.data(),got,&w,nullptr)||w!=got){
                            ok=false; g_lastDownloadError=L"erro ao gravar no disco "+std::to_wstring(GetLastError()); break; } }
                        if(downloaded) *downloaded+=got;
                    }
                } else g_lastDownloadError=L"HTTP "+std::to_wstring(status);
            } else g_lastDownloadError=L"erro de conexão HTTP "+std::to_wstring(GetLastError());
            WinHttpCloseHandle(req);
        }
        WinHttpCloseHandle(con);
    } else g_lastDownloadError=L"erro ao conectar "+std::to_wstring(GetLastError());
    WinHttpCloseHandle(ses);
    return ok;
}

// ---------- JSON minimo (formato conhecido do manifesto/noticias) ----------
static std::string JsonStr(const std::string& j,const std::string& key,size_t from=0){
    std::string pat="\""+key+"\""; size_t p=j.find(pat,from); if(p==std::string::npos) return "";
    p=j.find(':',p+pat.size()); if(p==std::string::npos) return "";
    p=j.find('"',p); if(p==std::string::npos) return "";
    std::string out;
    for(size_t i=p+1;i<j.size();i++){
        char c=j[i];
        if(c=='\\'&&i+1<j.size()){
            char e=j[++i];
            if(e=='n')out+='\n'; else if(e=='t')out+='\t'; else if(e=='r')out+='\r';
            else if(e=='u'&&i+4<j.size()){ unsigned cp=strtoul(j.substr(i+1,4).c_str(),nullptr,16); i+=4;
                if(cp>=0xD800&&cp<=0xDBFF&&j.compare(i+1,2,"\\u")==0){ unsigned lo=strtoul(j.substr(i+3,4).c_str(),nullptr,16); i+=6; cp=0x10000+((cp-0xD800)<<10)+(lo-0xDC00); }
                out+=WtoU8(std::wstring(1,(wchar_t)cp)); if(cp>0xFFFF){ /* pares ja tratados acima de forma simples */ } }
            else out+=e;
        } else if(c=='"') break; else out+=c;
    }
    return out;
}
static int64_t JsonNum(const std::string& j,const std::string& key,size_t from=0){
    std::string pat="\""+key+"\""; size_t p=j.find(pat,from); if(p==std::string::npos) return 0;
    p=j.find(':',p+pat.size()); if(p==std::string::npos) return 0;
    return strtoll(j.c_str()+p+1,nullptr,10);
}
struct Part{ std::wstring url; int64_t size=0; };
struct MFile{ std::wstring path; int64_t size=0; std::string sha; std::vector<Part> parts; };
struct Manifest{ std::wstring version, exe, notes; int64_t total=0; std::vector<MFile> files; bool ok=false; };

static Manifest ParseManifest(const std::string& j){
    Manifest m;
    m.version=U8toW(JsonStr(j,"version"));
    m.exe=U8toW(JsonStr(j,"exe"));
    m.notes=U8toW(JsonStr(j,"notes"));
    m.total=JsonNum(j,"total_size");
    size_t pos=j.find("\"files\""); if(pos==std::string::npos) return m;
    while(true){
        size_t fp=j.find("\"path\"",pos); if(fp==std::string::npos) break;
        MFile f; f.path=U8toW(JsonStr(j,"path",fp));
        f.size=JsonNum(j,"size",fp);
        f.sha=JsonStr(j,"sha256",fp);
        size_t pp=j.find("\"parts\"",fp);
        size_t next=j.find("\"path\"",fp+6);
        if(pp!=std::string::npos&&(next==std::string::npos||pp<next)){
            size_t cur=pp;
            while(true){
                size_t up=j.find("\"url\"",cur); if(up==std::string::npos) break;
                if(next!=std::string::npos&&up>next) break;
                Part part; part.url=U8toW(JsonStr(j,"url",up)); part.size=JsonNum(j,"size",up);
                f.parts.push_back(part); cur=up+5;
            }
        }
        if(!f.path.empty()) m.files.push_back(f);
        pos=fp+6;
    }
    m.ok=!m.version.empty()&&!m.files.empty();
    return m;
}
struct NewsItem{ std::wstring title,url; };
static std::vector<NewsItem> ParseNews(const std::string& j){
    std::vector<NewsItem> v; size_t pos=0;
    while(true){
        size_t tp=j.find("\"title\"",pos); if(tp==std::string::npos) break;
        NewsItem n; n.title=U8toW(JsonStr(j,"title",tp)); n.url=U8toW(JsonStr(j,"url",tp));
        if(!n.title.empty()) v.push_back(n);
        pos=tp+7; if(v.size()>=6) break;
    }
    return v;
}

// ---------- cache local (leitura ultra rapida) ----------
// arquivo texto: versao \n versaoVerificada \n path|size|mtime|sha ...
struct Cache{
    std::wstring version, verifiedVersion;
    std::map<std::wstring,std::wstring> lines; // path -> "size|mtime|sha"
};
static std::wstring CachePath(const std::wstring& dir){ return dir+L"\\.aol-cache.txt"; }
static Cache LoadCache(const std::wstring& dir){
    Cache c; std::wstring t=ReadTextFile(CachePath(dir));
    size_t pos=0; int line=0;
    while(pos<t.size()){
        size_t e=t.find(L'\n',pos); if(e==std::wstring::npos) e=t.size();
        std::wstring ln=Trim(t.substr(pos,e-pos)); pos=e+1;
        if(ln.empty()) continue;
        if(line==0) c.version=ln;
        else if(line==1) c.verifiedVersion=ln;
        else { size_t b=ln.find(L'|'); if(b!=std::wstring::npos) c.lines[ln.substr(0,b)]=ln.substr(b+1); }
        line++;
    }
    return c;
}
static void SaveCache(const std::wstring& dir,const Manifest& m,const std::wstring& verified){
    std::wstring t=m.version+L"\n"+verified+L"\n";
    for(auto& f:m.files){
        std::wstring full=dir+L"\\"+f.path;
        wchar_t buf[128]; swprintf(buf,128,L"|%lld|%lld|",(long long)FileSizeOf(full),(long long)FileMtime(full));
        t+=f.path+buf+U8toW(f.sha)+L"\n";
    }
    WriteTextFile(CachePath(dir),t);
    // copia em %TEMP% para leitura rapida mesmo com pasta lenta
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH,tmp);
    WriteTextFile(std::wstring(tmp)+L"AOLLauncher-cache.txt",t);
}
static bool CacheHit(const Cache& c,const std::wstring& dir,const MFile& f){
    auto it=c.lines.find(f.path); if(it==c.lines.end()) return false;
    std::wstring full=dir+L"\\"+f.path;
    wchar_t buf[128]; swprintf(buf,128,L"%lld|%lld|",(long long)f.size,(long long)FileMtime(full));
    return FileSizeOf(full)==f.size && it->second.rfind(buf,0)==0;
}

// ---------- estado global ----------
enum { ID_VERIFY=101, ID_UPDATE, ID_PLAY, ID_SITE, ID_WIKI, ID_NEXT, ID_BACK, ID_BROWSE, ID_CANCEL,
       ID_SHOP, ID_SUPPORT, ID_CONFIG, ID_MIN, ID_CLOSE, ID_CFG_FOLDER, ID_CFG_CLOSE, ID_UNINSTALL,
       ID_LANG0, ID_LANG1, ID_LANG2, ID_LANG3, ID_LANG_OK, ID_SIZE_S, ID_SIZE_M, ID_SIZE_L };
static HWND g_hwnd=nullptr;
static Manifest g_man;
static std::vector<NewsItem> g_news;
// Pasta canonica do AOL: o jogo nao tem instalador proprio, entao Setup e
// Launcher SEMPRE usam C:\Adventure of Liberty (nunca Downloads/Program
// Files/pasta do exe). Todos os arquivos do manifesto vivem aqui dentro.
static const wchar_t* INSTALL_DIR = L"C:\\Adventure of Liberty";
static std::wstring g_dir = INSTALL_DIR;
static std::wstring g_status=L"Conectando ao servidor...";
static std::wstring g_detail;
static double g_progress=-1;            // 0..1, -1 oculto
static bool g_busy=false, g_online=false, g_hasUpdate=false, g_verified=false, g_cancel=false;
static std::wstring g_server=L"unknown"; // online | maintenance | offline
static RECT g_dotRect={0,0,0,0}; static bool g_dotHover=false;
static Bitmap* g_bg=nullptr; static Bitmap* g_logo=nullptr;
static std::vector<RECT> g_newsRects;
static std::vector<NewsItem> g_legal;
static int g_hoverBtn=0;
static bool g_showConfig=false;
static double g_scale=1,g_ox=0,g_oy=0;
#ifdef AOL_SETUP
static int g_step=-1; // -1 idioma 0 boas-vindas 1 termos 2 pasta/opcoes 3 instalando 4 concluir
static bool g_optNews=false, g_optData=false;
static bool g_optShortcut=true, g_optOpen=true;
static HWND g_editPath=nullptr;
#endif

// ---------- idiomas: PT-BR / English (American) / Espanol (Espana) / Filipino ----------
enum Lang{ LANG_PT=0, LANG_EN=1, LANG_ES=2, LANG_FIL=3 };
static int g_lang=LANG_PT;
static bool g_showLang=false; // seletor de idioma (setup: 1a tela; launcher: 1a abertura)
static const wchar_t* LangCode(int l){ return l==LANG_EN?L"en":l==LANG_ES?L"es":l==LANG_FIL?L"fil":L"pt"; }
static int LangFromCode(const std::wstring& c){
    if(c==L"en")return LANG_EN; if(c==L"es")return LANG_ES; if(c==L"fil")return LANG_FIL; return LANG_PT; }
static std::wstring Tr(const wchar_t* pt,const wchar_t* en,const wchar_t* es,const wchar_t* fil){
    return g_lang==LANG_EN?en:g_lang==LANG_ES?es:g_lang==LANG_FIL?fil:pt; }
static void SaveLang(const std::wstring& dir){ WriteTextFile(dir+L"\\.aol-lang.txt",LangCode(g_lang)); }
static bool LoadLang(const std::wstring& dir){
    std::wstring c=Trim(ReadTextFile(dir+L"\\.aol-lang.txt"));
    if(c.empty()) return false; g_lang=LangFromCode(c); return true; }
// Titulo da noticia: "NOVIDADES CHEGANDO! X" vira "Ultima novidade: X"
static std::wstring NewsTitle(const std::wstring& t){
    std::wstring up=t; for(auto& c:up) c=towupper(c);
    const wchar_t* pre=L"NOVIDADES CHEGANDO!";
    if(up.rfind(pre,0)==0){
        std::wstring rest=Trim(t.substr(wcslen(pre)));
        return Tr(L"Última novidade: ",L"Latest news: ",L"Última novedad: ",L"Pinakabagong balita: ")+rest;
    }
    return t;
}
static void SetStatus(const std::wstring& s,const std::wstring& d=L"",double prog=-2){
    g_status=s; g_detail=d; if(prog!=-2) g_progress=prog;
    if(g_hwnd) InvalidateRect(g_hwnd,nullptr,FALSE);
}
static std::wstring InstalledVersion(){
    Cache c=LoadCache(g_dir);
    if(!c.version.empty()) return c.version;
    return Trim(ReadTextFile(g_dir+L"\\.aol-version.txt"));
}

// baixa um arquivo do manifesto (partes em sequencia) para destino, com progresso
static bool DownloadFile(const MFile& f,const std::wstring& dest,int64_t doneBefore,int64_t totalWork){
    EnsureDirs(dest);
    std::wstring tmp=dest+L".aolpart";
    HANDLE fh=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(fh==INVALID_HANDLE_VALUE){
        wchar_t td[MAX_PATH]; GetTempPathW(MAX_PATH,td);
        tmp=std::wstring(td)+L"AOL-download-"+std::to_wstring(GetTickCount64())+L".tmp";
        fh=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(fh==INVALID_HANDLE_VALUE){ g_lastDownloadError=L"sem permissão para gravar em "+dest+L" ("+std::to_wstring(GetLastError())+L")"; return false; }
    }
    int64_t got=0; bool ok=true;
    if(f.parts.empty()){ ok=false; g_lastDownloadError=L"manifesto sem URL de download"; }
    for(auto& part:f.parts){
        int64_t before=got;
        ok=HttpGet(part.url,nullptr,fh,&got,&g_cancel);
        if(ok&&part.size>0&&(got-before)!=part.size){
            ok=false; g_lastDownloadError=L"download incompleto ("+std::to_wstring(got-before)+L"/"+std::to_wstring(part.size)+L" bytes)";
        }
        if(!ok) break;
        if(totalWork>0) SetStatus(g_status,f.path,(double)(doneBefore+got)/(double)totalWork);
    }
    if(ok) FlushFileBuffers(fh);
    CloseHandle(fh);
    if(!ok){ DeleteFileW(tmp.c_str()); return false; }
    if(FileSizeOf(tmp)!=f.size){
        g_lastDownloadError=L"tamanho divergente ("+std::to_wstring(FileSizeOf(tmp))+L"/"+std::to_wstring(f.size)+L" bytes)";
        DeleteFileW(tmp.c_str()); return false;
    }
    if(!f.sha.empty()&&Sha256File(tmp)!=f.sha){
        g_lastDownloadError=L"hash SHA-256 divergente"; DeleteFileW(tmp.c_str()); return false;
    }
    if(MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_COPY_ALLOWED|MOVEFILE_WRITE_THROUGH)) return true;
    // Destino travado (jogo/launcher aberto ou antivírus): renomeia o antigo e tenta de novo.
    std::wstring old=dest+L".old-"+std::to_wstring(GetTickCount64());
    if(FileExists(dest)&&MoveFileExW(dest.c_str(),old.c_str(),MOVEFILE_COPY_ALLOWED)){
        if(MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_COPY_ALLOWED|MOVEFILE_WRITE_THROUGH)){ DeleteFileW(old.c_str()); return true; }
        MoveFileExW(old.c_str(),dest.c_str(),MOVEFILE_COPY_ALLOWED);
    }
    g_lastDownloadError=L"não foi possível substituir o arquivo (código "+std::to_wstring(GetLastError())+L"); feche o jogo e tente de novo";
    DeleteFileW(tmp.c_str()); return false;
}

// nucleo: verificar (hash) e/ou atualizar somente o que mudou
struct WorkResult{ bool ok=false; int changed=0; int64_t bytes=0; std::wstring error; };
static WorkResult SyncGame(bool forceHash,bool download,bool askBeforeDownload,HWND hwnd){
    WorkResult r;
    std::string body;
    if(!HttpGet(MANIFEST_URL,&body)){ r.error=Tr(L"Sem conexão com o servidor do launcher.",L"No connection to the launcher server.",L"Sin conexión con el servidor del launcher.",L"Walang koneksyon sa launcher server."); return r; }
    Manifest man=ParseManifest(body);
    if(!man.ok){ r.error=Tr(L"Manifesto inválido recebido do servidor.",L"Invalid manifest received from the server.",L"Manifiesto inválido recibido del servidor.",L"Di-wastong manifest mula sa server."); return r; }
    g_man=man; g_online=true;
    Cache cache=LoadCache(g_dir);
    std::vector<const MFile*> todo; int64_t bytes=0;
    for(size_t i=0;i<man.files.size();i++){
        auto& f=man.files[i];
        std::wstring full=g_dir+L"\\"+f.path;
        bool good=false;
        if(FileSizeOf(full)==f.size){
            if(!forceHash&&cache.version==man.version&&CacheHit(cache,g_dir,f)) good=true; // ultra rapido
            else good=f.sha.empty()||Sha256File(full)==f.sha;
        }
        if(!good){ todo.push_back(&f); bytes+=f.size; }
        if((i&15)==0) SetStatus(forceHash?Tr(L"Verificando arquivos...",L"Verifying files...",L"Verificando archivos...",L"Sinusuri ang mga file..."):Tr(L"Lendo arquivos...",L"Reading files...",L"Leyendo archivos...",L"Binabasa ang mga file..."),
            f.path+L"  ("+std::to_wstring(i+1)+L"/"+std::to_wstring(man.files.size())+L")",
            man.files.empty()?0:(double)i/man.files.size());
        if(g_cancel){ r.error=Tr(L"Cancelado.",L"Canceled.",L"Cancelado.",L"Kinansela."); return r; }
    }
    r.changed=(int)todo.size(); r.bytes=bytes;
    if(todo.empty()){
        SaveCache(g_dir,man,man.version);
        WriteTextFile(g_dir+L"\\.aol-version.txt",man.version);
        r.ok=true; return r;
    }
    if(!download) return r; // so verificou: ha divergencia
    if(askBeforeDownload){
        std::wstring msg=L"Foram encontrados "+std::to_wstring(todo.size())+L" arquivo(s) divergente(s) ("+FmtBytes(bytes)+L").\n\nAtualizar agora somente o que mudou?";
        if(MessageBoxW(hwnd,msg.c_str(),L"Adventure of Liberty",MB_YESNO|MB_ICONQUESTION)!=IDYES){
            r.error=L"Atualização adiada."; return r;
        }
    }
    int64_t done=0;
    for(size_t i=0;i<todo.size();i++){
        auto& f=*todo[i];
        SetStatus(Tr(L"Baixando atualização...",L"Downloading update...",L"Descargando la actualización...",L"Ida-download ang update..."),f.path+L"  ("+std::to_wstring(i+1)+L"/"+std::to_wstring(todo.size())+L")",
                  bytes?(double)done/bytes:0);
        bool ok=false;
        for(int attempt=0;attempt<5&&!ok&&!g_cancel;attempt++){ if(attempt) Sleep(1000*attempt); ok=DownloadFile(f,g_dir+L"\\"+f.path,done,bytes); }
        if(!ok){ r.error=Tr(L"Falha ao baixar: ",L"Download failed: ",L"Error al descargar: ",L"Nabigo ang download: ")+f.path+(g_lastDownloadError.empty()?L"":L" — "+g_lastDownloadError); return r; }
        done+=f.size;
    }
    // verificacao obrigatoria 1x apos atualizar
    SetStatus(Tr(L"Verificando a atualização...",L"Verifying the update...",L"Verificando la actualización...",L"Sinusuri ang update..."),L"",0);
    for(size_t i=0;i<man.files.size();i++){
        auto& f=man.files[i];
        std::wstring full=g_dir+L"\\"+f.path;
        if(FileSizeOf(full)!=f.size||(!f.sha.empty()&&Sha256File(full)!=f.sha)){
            r.error=Tr(L"Verificação falhou em: ",L"Verification failed on: ",L"La verificación falló en: ",L"Nabigo ang pagsusuri sa: ")+f.path; return r;
        }
        if((i&15)==0) SetStatus(Tr(L"Verificando a atualização...",L"Verifying the update...",L"Verificando la actualización...",L"Sinusuri ang update..."),f.path,(double)i/man.files.size());
    }
    SaveCache(g_dir,man,man.version);
    WriteTextFile(g_dir+L"\\.aol-version.txt",man.version);
    r.ok=true; return r;
}

static DWORD WINAPI ThreadCheck(LPVOID){
    g_busy=true;
    std::string body;
    if(HttpGet(MANIFEST_URL,&body)){
        Manifest man=ParseManifest(body);
        if(man.ok){
            g_man=man; g_online=true;
            Cache cache=LoadCache(g_dir);
            std::wstring inst=InstalledVersion();
            bool missing=false;
            for(auto& f:man.files) if(FileSizeOf(g_dir+L"\\"+f.path)!=f.size){ missing=true; break; }
            g_hasUpdate=missing||inst!=man.version;
            g_verified=(cache.verifiedVersion==man.version)&&!g_hasUpdate;
            if(g_hasUpdate) SetStatus(Tr(L"Atualização disponível: versão ",L"Update available: version ",L"Actualización disponible: versión ",L"May update: bersyon ")+man.version,
                man.notes.empty()?Tr(L"Clique em ATUALIZAR — baixa só o que mudou.",L"Click UPDATE — only changed files are downloaded.",L"Haz clic en ACTUALIZAR: solo se descarga lo que cambió.",L"I-click ang I-UPDATE — ang nagbago lang ang ida-download."):man.notes,-1);
            else if(!g_verified) SetStatus(Tr(L"Versão ",L"Version ",L"Versión ",L"Bersyon ")+man.version+Tr(L" instalada.",L" installed.",L" instalada.",L" naka-install."),
                Tr(L"Clique em VERIFICAR uma vez para liberar o botão JOGAR.",L"Click VERIFY once to unlock the PLAY button.",L"Haz clic en VERIFICAR una vez para desbloquear el botón JUGAR.",L"I-click ang I-VERIFY nang isang beses para ma-unlock ang PLAY."),-1);
            else SetStatus(Tr(L"Tudo atualizado. Pronto para jogar!",L"Everything is up to date. Ready to play!",L"Todo actualizado. ¡Listo para jugar!",L"Updated lahat. Handa nang maglaro!"),Tr(L"Versão ",L"Version ",L"Versión ",L"Bersyon ")+man.version+Tr(L" verificada.",L" verified.",L" verificada.",L" nasuri na."),-1);
        } else SetStatus(Tr(L"Servidor respondeu algo inesperado.",L"The server sent an unexpected reply.",L"El servidor respondió algo inesperado.",L"May hindi inaasahang sagot ang server."),L"",-1);
    } else { g_online=false; SetStatus(Tr(L"Sem conexão com o servidor.",L"No connection to the server.",L"Sin conexión con el servidor.",L"Walang koneksyon sa server."),Tr(L"Verifique sua internet. Tentando de novo em instantes...",L"Check your internet. Retrying in a moment...",L"Revisa tu internet. Reintentando en unos instantes...",L"Suriin ang internet. Susubukan ulit maya-maya..."),-1); }
    std::string sb2;
    if(HttpGet(STATUS_URL,&sb2)){ std::string st=JsonStr(sb2,"status");
        if(st=="online"||st=="maintenance"||st=="offline") g_server=U8toW(st); }
    std::string nb;
    if(HttpGet(NEWS_URL,&nb)) g_news=ParseNews(nb);
    g_busy=false; InvalidateRect(g_hwnd,nullptr,FALSE);
    return 0;
}
static DWORD WINAPI ThreadVerify(LPVOID){
    g_busy=true; g_cancel=false;
    SetStatus(Tr(L"Verificando arquivos...",L"Verifying files...",L"Verificando archivos...",L"Sinusuri ang mga file..."),L"",0);
    WorkResult r=SyncGame(true,false,false,g_hwnd);
    if(r.ok){ g_verified=true; g_hasUpdate=false;
        SetStatus(Tr(L"Verificação concluída: tudo certo!",L"Verification complete: all good!",L"Verificación completa: ¡todo bien!",L"Tapos ang pagsusuri: ayos lahat!"),Tr(L"Versão ",L"Version ",L"Versión ",L"Bersyon ")+g_man.version+Tr(L" íntegra. Bom jogo!",L" intact. Have fun!",L" íntegra. ¡Buen juego!",L" buo. Enjoy!"),-1);
    } else if(r.changed>0){
        g_hasUpdate=true;
        SetStatus(Tr(L"Divergência encontrada em ",L"Mismatch found in ",L"Diferencia encontrada en ",L"May pagkakaiba sa ")+std::to_wstring(r.changed)+Tr(L" arquivo(s).",L" file(s).",L" archivo(s).",L" file."),
                  Tr(L"Atualizando somente o que mudou (",L"Updating only what changed (",L"Actualizando solo lo que cambió (",L"Ina-update lang ang nagbago (")+FmtBytes(r.bytes)+L")...",-1);
        WorkResult u=SyncGame(true,true,true,g_hwnd);
        if(u.ok){ g_verified=true; g_hasUpdate=false;
            SetStatus(Tr(L"Atualizado e verificado!",L"Updated and verified!",L"¡Actualizado y verificado!",L"Updated at nasuri na!"),Tr(L"Versão ",L"Version ",L"Versión ",L"Bersyon ")+g_man.version+Tr(L". Bom jogo!",L". Have fun!",L". ¡Buen juego!",L". Enjoy!"),-1);
        } else SetStatus(Tr(L"Atualização não concluída.",L"Update did not finish.",L"La actualización no terminó.",L"Hindi natapos ang update."),u.error,-1);
    } else SetStatus(Tr(L"Não foi possível verificar.",L"Could not verify.",L"No se pudo verificar.",L"Hindi masuri."),r.error,-1);
    g_busy=false; InvalidateRect(g_hwnd,nullptr,FALSE);
    return 0;
}
static DWORD WINAPI ThreadUpdate(LPVOID){
    g_busy=true; g_cancel=false;
    SetStatus(Tr(L"Preparando atualização...",L"Preparing update...",L"Preparando la actualización...",L"Inihahanda ang update..."),L"",0);
    WorkResult r=SyncGame(false,true,false,g_hwnd);
    if(r.ok){ g_verified=true; g_hasUpdate=false;
        SetStatus(r.changed?Tr(L"Atualizado e verificado!",L"Updated and verified!",L"¡Actualizado y verificado!",L"Updated at nasuri na!"):Tr(L"Você já está na versão mais recente.",L"You already have the latest version.",L"Ya tienes la versión más reciente.",L"Pinakabagong bersyon na ang sa iyo."),
                  Tr(L"Versão ",L"Version ",L"Versión ",L"Bersyon ")+g_man.version+Tr(L". Bom jogo!",L". Have fun!",L". ¡Buen juego!",L". Enjoy!"),-1);
    } else SetStatus(Tr(L"Atualização não concluída.",L"Update did not finish.",L"La actualización no terminó.",L"Hindi natapos ang update."),r.error,-1);
    g_busy=false; InvalidateRect(g_hwnd,nullptr,FALSE);
    return 0;
}
#ifdef AOL_SETUP
static bool CreateShortcut(const std::wstring& target,const std::wstring& linkPath){
    IShellLinkW* sl=nullptr;
    if(FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,(void**)&sl))) return false;
    sl->SetPath(target.c_str());
    std::wstring dir=target.substr(0,target.find_last_of(L"\\/"));
    sl->SetWorkingDirectory(dir.c_str());
    sl->SetDescription(L"Adventure of Liberty");
    sl->SetIconLocation(target.c_str(),0); // icone = logotipo nova inteira do launcher
    IPersistFile* pf=nullptr; bool ok=false;
    if(SUCCEEDED(sl->QueryInterface(IID_IPersistFile,(void**)&pf))){ ok=SUCCEEDED(pf->Save(linkPath.c_str(),TRUE)); pf->Release(); }
    sl->Release(); return ok;
}
static DWORD WINAPI ThreadInstall(LPVOID){
    g_busy=true; g_cancel=false;
    SetStatus(Tr(L"Preparando instalação...",L"Preparing installation...",L"Preparando la instalación...",L"Inihahanda ang pag-install..."),L"",0);
    g_dir=INSTALL_DIR; EnsureDirs(g_dir+L"\\.aol-version.txt");
    SaveLang(g_dir); // idioma escolhido fica instalado p/ o launcher
    WorkResult r=SyncGame(false,true,false,g_hwnd);
    if(r.ok){
        // launcher oficial embutido neste Setup (recurso 203, mesma arquitetura)
        std::wstring launcher=g_dir+L"\\AOL-Launcher.exe";
        HRSRC res=FindResourceW(nullptr,MAKEINTRESOURCEW(203),RT_RCDATA);
        bool extracted=false;
        if(res){
            HGLOBAL h=LoadResource(nullptr,res); DWORD sz=SizeofResource(nullptr,res);
            void* p=LockResource(h);
            HANDLE fh=CreateFileW(launcher.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr);
            if(fh!=INVALID_HANDLE_VALUE&&p){ DWORD w; extracted=WriteFile(fh,p,sz,&w,nullptr)&&w==sz; CloseHandle(fh); }
        }
        if(!extracted){ g_step=2; g_busy=false;
            MessageBoxW(g_hwnd,Tr(L"Não foi possível extrair o launcher.",L"Could not extract the launcher.",L"No se pudo extraer el launcher.",L"Hindi ma-extract ang launcher.").c_str(),L"AOL Setup",MB_OK|MB_ICONERROR);
            InvalidateRect(g_hwnd,nullptr,FALSE); return 0; }
        { // atalho sempre: aponta pro launcher na pasta canonica
            wchar_t desk[MAX_PATH];
            if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_DESKTOPDIRECTORY,nullptr,0,desk)))
                if(CreateShortcut(launcher,std::wstring(desk)+L"\\Adventure of Liberty.lnk"))
                    SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
        }
        g_step=4;
        SetStatus(Tr(L"Instalação concluída!",L"Installation complete!",L"¡Instalación completada!",L"Tapos na ang pag-install!"),L"",-1);
    } else {
        g_step=2;
        SetStatus(Tr(L"Instalação não concluída.",L"Installation did not finish.",L"La instalación no terminó.",L"Hindi natapos ang pag-install."),r.error,-1);
        MessageBoxW(g_hwnd,r.error.c_str(),L"AOL Setup",MB_OK|MB_ICONWARNING);
    }
    g_busy=false; InvalidateRect(g_hwnd,nullptr,FALSE);
    return 0;
}
#endif


// ---------- desinstalar (apaga tudo) ----------
static bool DeleteTree(const std::wstring& dir){
    WIN32_FIND_DATAW fd; HANDLE h=FindFirstFileW((dir+L"\\*").c_str(),&fd);
    if(h!=INVALID_HANDLE_VALUE){
        do{ std::wstring name=fd.cFileName;
            if(name==L"."||name==L"..") continue;
            std::wstring full=dir+L"\\"+name;
            SetFileAttributesW(full.c_str(),FILE_ATTRIBUTE_NORMAL);
            if(fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) DeleteTree(full);
            else DeleteFileW(full.c_str());
        }while(FindNextFileW(h,&fd));
        FindClose(h);
    }
    return RemoveDirectoryW(dir.c_str())!=0;
}
static bool SafeInstallDir(const std::wstring& dir){
    if(dir.size()<8) return false;                       // nunca raiz/curta
    if(dir.find(L":\\")==std::wstring::npos) return false;
    std::wstring low=dir; for(auto& c:low) c=towlower(c);
    if(low.find(L"\\windows")!=std::wstring::npos) return false;
    if(low==L"c:\\program files"||low==L"c:\\program files (x86)") return false;
    // marcador: pasta de instalacao do AOL de verdade
    return FileExists(dir+L"\\AOL-Launcher.exe")||FileExists(dir+L"\\Adventure Of Liberty.exe")
        ||FileExists(dir+L"\\.aol-version.txt");
}
static int RunUninstall(const std::wstring& dir){
    if(!SafeInstallDir(dir)){
        MessageBoxW(nullptr,(L"Pasta de instalação não reconhecida, nada foi apagado:\n"+dir).c_str(),
                    L"Adventure of Liberty — Desinstalar",MB_OK|MB_ICONWARNING);
        return 1;
    }
    Sleep(600); // espera o launcher fechar e soltar os arquivos
    wchar_t desk[MAX_PATH];
    if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_DESKTOPDIRECTORY,nullptr,0,desk)))
        DeleteFileW((std::wstring(desk)+L"\\Adventure of Liberty.lnk").c_str());
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH,tmp);
    DeleteFileW((std::wstring(tmp)+L"AOLLauncher-cache.txt").c_str());
    bool ok=false;
    for(int i=0;i<10&&!ok;i++){ ok=DeleteTree(dir); if(!ok) Sleep(500); }
    SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
    MessageBoxW(nullptr,(ok?std::wstring(L"Adventure of Liberty foi desinstalado. Todos os arquivos do jogo, do launcher, o atalho e o cache foram apagados.")
                           :std::wstring(L"Quase tudo foi apagado, mas algum arquivo estava em uso. Apague a pasta manualmente:\n")+dir).c_str(),
                L"Adventure of Liberty — Desinstalar",MB_OK|(ok?MB_ICONINFORMATION:MB_ICONWARNING));
    // apaga a si mesmo (%TEMP%\AOL-Uninstall.exe)
    wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr,self,MAX_PATH);
    std::wstring cmd=L"/c ping -n 3 127.0.0.1 >nul & del /f /q \""+std::wstring(self)+L"\"";
    ShellExecuteW(nullptr,L"open",L"cmd.exe",cmd.c_str(),nullptr,SW_HIDE);
    return ok?0:1;
}
static void StartUninstall(HWND hwnd){
    std::wstring msg=L"Desinstalar o Adventure of Liberty?\n\nIsto apaga TUDO:\n• a pasta do jogo e do launcher:\n  "+g_dir+
        L"\n• o atalho da Área de Trabalho\n• o cache de atualização\n\nEsta ação não pode ser desfeita.";
    if(MessageBoxW(hwnd,msg.c_str(),L"Adventure of Liberty — Desinstalar",
                   MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES) return;
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH,tmp);
    std::wstring un=std::wstring(tmp)+L"AOL-Uninstall.exe";
    wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr,self,MAX_PATH);
    if(!CopyFileW(self,un.c_str(),FALSE)){
        MessageBoxW(hwnd,L"Não foi possível iniciar o desinstalador.",L"Adventure of Liberty",MB_OK|MB_ICONERROR); return;
    }
    std::wstring args=L"--uninstall \""+g_dir+L"\"";
    ShellExecuteW(nullptr,L"open",un.c_str(),args.c_str(),nullptr,SW_SHOWNORMAL);
    DestroyWindow(hwnd); // fecha o launcher p/ liberar os arquivos
}

// ---------- desenho ----------
static Bitmap* LoadResBitmap(int id){
    HRSRC r=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
    if(!r) return nullptr;
    HGLOBAL h=LoadResource(nullptr,r); DWORD sz=SizeofResource(nullptr,r);
    void* p=LockResource(h); if(!p) return nullptr;
    HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,sz); void* dst=GlobalLock(mem);
    memcpy(dst,p,sz); GlobalUnlock(mem);
    IStream* st=nullptr; CreateStreamOnHGlobal(mem,TRUE,&st);
    Bitmap* b=st?Bitmap::FromStream(st):nullptr;
    if(st) st->Release();
    return b;
}
struct Btn{ int id; RECT rc; std::wstring text; bool enabled=true; bool primary=false; bool painted=false; };
static std::vector<Btn> g_btns;
static void DrawFlag(Graphics& g,RectF r,int lang){
    g.SetClip(r);
    if(lang==LANG_PT){ // Brasil
        SolidBrush gr(Color(255,0,151,57)); g.FillRectangle(&gr,r);
        PointF d[4]={{r.X+r.Width/2,r.Y+2},{r.GetRight()-3,r.Y+r.Height/2},{r.X+r.Width/2,r.GetBottom()-2},{r.X+3,r.Y+r.Height/2}};
        SolidBrush ye(Color(255,255,223,0)); g.FillPolygon(&ye,d,4);
        SolidBrush bl(Color(255,0,39,118));
        g.FillEllipse(&bl,r.X+r.Width/2-r.Height*0.30f,r.Y+r.Height*0.20f,r.Height*0.60f,r.Height*0.60f);
    } else if(lang==LANG_EN){ // EUA
        for(int i=0;i<7;i++){ SolidBrush st(i%2?Color(255,255,255,255):Color(255,179,34,52));
            g.FillRectangle(&st,r.X,r.Y+r.Height*i/7,r.Width,r.Height/7+1); }
        SolidBrush bl(Color(255,60,59,110)); g.FillRectangle(&bl,r.X,r.Y,r.Width*0.45f,r.Height*4/7);
        SolidBrush wh(Color(255,255,255,255));
        for(int i=0;i<4;i++) for(int j=0;j<3;j++)
            g.FillEllipse(&wh,r.X+3+i*r.Width*0.11f,r.Y+3+j*r.Height*0.17f,2.6f,2.6f);
    } else if(lang==LANG_ES){ // Espanha
        SolidBrush rd(Color(255,170,21,27)); g.FillRectangle(&rd,r);
        SolidBrush ye(Color(255,241,191,0)); g.FillRectangle(&ye,r.X,r.Y+r.Height*0.25f,r.Width,r.Height*0.5f);
    } else { // Filipinas
        SolidBrush bl(Color(255,0,56,168)); g.FillRectangle(&bl,r.X,r.Y,r.Width,r.Height/2);
        SolidBrush rd(Color(255,206,17,38)); g.FillRectangle(&rd,r.X,r.Y+r.Height/2,r.Width,r.Height/2);
        PointF t[3]={{r.X,r.Y},{r.X+r.Width*0.45f,r.Y+r.Height/2},{r.X,r.GetBottom()}};
        SolidBrush wh(Color(255,255,255,255)); g.FillPolygon(&wh,t,3);
        SolidBrush ye(Color(255,252,209,22));
        g.FillEllipse(&ye,r.X+r.Width*0.10f,r.Y+r.Height*0.38f,r.Height*0.24f,r.Height*0.24f);
    }
    g.ResetClip();
    Pen fp(Color(160,0,0,0),1.0f); g.DrawRectangle(&fp,r.X,r.Y,r.Width,r.Height);
}
static const wchar_t* LangName(int l){
    return l==LANG_EN?L"English (American)":l==LANG_ES?L"Español (España)":
           l==LANG_FIL?L"Filipino":L"Português (Brasileiro)"; }
static void DrawBtn(Graphics& g,const Btn& b){
    RectF r((REAL)b.rc.left,(REAL)b.rc.top,(REAL)(b.rc.right-b.rc.left),(REAL)(b.rc.bottom-b.rc.top));
    if(b.id>=ID_LANG0&&b.id<=ID_LANG3&&b.text.empty()){
        int lang=b.id-ID_LANG0; bool sel=(g_lang==lang);
        SolidBrush bg(sel?Color(255,38,52,92):Color(255,22,28,48)); g.FillRectangle(&bg,r);
        Pen pen(sel?Color(255,255,214,110):Color(255,120,110,90),sel?2.4f:1.2f);
        g.DrawRectangle(&pen,r.X,r.Y,r.Width,r.Height);
        if(g_hoverBtn==b.id&&!sel){ SolidBrush hl(Color(40,255,230,150)); g.FillRectangle(&hl,r); }
        DrawFlag(g,RectF(r.X+16,r.Y+r.Height/2-15,46,30),lang);
        FontFamily ff(L"Georgia"); Font font(&ff,21.0f,FontStyleBold,UnitPixel);
        SolidBrush tx(Color(255,255,242,208));
        StringFormat sf; sf.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(LangName(lang),-1,&font,RectF(r.X+78,r.Y,r.Width-130,r.Height),&sf,&tx);
        if(sel){ Pen ck(Color(255,255,214,110),4.0f); ck.SetStartCap(LineCapRound); ck.SetEndCap(LineCapRound);
            REAL cx=r.GetRight()-34, cy=r.Y+r.Height/2;
            g.DrawLine(&ck,cx-11,cy,cx-3,cy+9); g.DrawLine(&ck,cx-3,cy+9,cx+13,cy-11); }
        return;
    }
    if(b.painted){ // arte ja traz o botao: hover suave, sem quadrado/moldura
        GraphicsPath hp; REAL rad=std::min(26.0f,r.Height/2);
        hp.AddArc(r.X,r.Y,rad*2,rad*2,180,90); hp.AddArc(r.GetRight()-rad*2,r.Y,rad*2,rad*2,270,90);
        hp.AddArc(r.GetRight()-rad*2,r.GetBottom()-rad*2,rad*2,rad*2,0,90); hp.AddArc(r.X,r.GetBottom()-rad*2,rad*2,rad*2,90,90);
        hp.CloseFigure();
        if(!b.enabled){ SolidBrush dim(Color(125,8,14,34)); g.FillPath(&dim,&hp); }
        else if(g_hoverBtn==b.id){ SolidBrush hl(Color(46,255,230,150)); g.FillPath(&hl,&hp); }
        return;
    }
    Color top=b.enabled?Color(255,255,248,232):Color(255,205,198,184);
    Color bot=b.enabled?Color(255,238,220,184):Color(255,176,168,150);
    
    if(g_hoverBtn==b.id&&b.enabled){ top=Color(255,255,255,246); bot=Color(255,246,226,188); }
    LinearGradientBrush br(r,top,bot,LinearGradientModeVertical);
    GraphicsPath path; REAL cut=std::min(18.0f,r.Height*0.32f); // paralelogramo creme/dourado
    path.AddLine(r.X+cut,r.Y,r.GetRight(),r.Y); path.AddLine(r.GetRight(),r.Y,r.GetRight()-cut,r.GetBottom());
    path.AddLine(r.GetRight()-cut,r.GetBottom(),r.X,r.GetBottom()); path.AddLine(r.X,r.GetBottom(),r.X+cut,r.Y);
    path.CloseFigure();
    g.FillPath(&br,&path);
    Pen pen(b.enabled?Color(255,190,145,72):Color(255,140,132,116),1.6f); g.DrawPath(&pen,&path);
    FontFamily ff(L"Georgia"); Font font(&ff,b.primary?20.0f:15.0f,FontStyleBold,UnitPixel);
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
    SolidBrush tx(Color(255,43,32,18));
    if(!b.enabled) tx.SetColor(Color(255,116,108,94));
    g.DrawString(b.text.c_str(),-1,&font,r,&sf,&tx);
}
static void PushLangRows(int x,int y,int w,int rowH,int gap){
    for(int i=0;i<4;i++)
        g_btns.push_back({ID_LANG0+i,{x,y+i*(rowH+gap),x+w,y+i*(rowH+gap)+rowH},L"",true,false,false});
}
static void DrawPanel(Graphics& g,RectF r,int alpha=215){
    SolidBrush fill(Color(alpha,24,17,10)); g.FillRectangle(&fill,r);
    Pen pen(Color(255,201,162,75),1.5f); g.DrawRectangle(&pen,r.X,r.Y,r.Width,r.Height);
    Pen inner(Color(120,201,162,75),1.0f); g.DrawRectangle(&inner,r.X+4,r.Y+4,r.Width-8,r.Height-8);
}
static void DrawTextW(Graphics& g,const std::wstring& t,RectF r,REAL size,Color c,bool bold=false,bool center=false){
    FontFamily ff(L"Georgia"); Font f(&ff,size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
    StringFormat sf; sf.SetAlignment(center?StringAlignmentCenter:StringAlignmentNear);
    sf.SetLineAlignment(StringAlignmentNear); sf.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush br(c); g.DrawString(t.c_str(),-1,&f,r,&sf,&br);
}
// Escurece SOMENTE a silhueta da arte (alfa suave), sem retangulo e sem magenta.
static void DrawArtDim(Graphics& g,float alpha){
    if(!g_bg) return;
    ColorMatrix cm={}; cm.m[3][3]=alpha;
    cm.m[4][0]=0.015f; cm.m[4][1]=0.03f; cm.m[4][2]=0.08f; cm.m[4][4]=1.0f;
    ImageAttributes ia; ia.SetColorMatrix(&cm,ColorMatrixFlagsDefault,ColorAdjustTypeBitmap);
    g.DrawImage(g_bg,Rect(0,0,1536,1024),0,0,(INT)g_bg->GetWidth(),(INT)g_bg->GetHeight(),UnitPixel,&ia);
}
static void Paint(HWND hwnd){
    PAINTSTRUCT ps; HDC hdc=BeginPaint(hwnd,&ps);
#ifdef AOL_SETUP
    RECT rc; GetClientRect(hwnd,&rc);
    int W=std::max(1,(int)rc.right),H=std::max(1,(int)rc.bottom);
#else
    // Launcher: usar o tamanho TOTAL da janela, nunca o da area cliente.
    // WS_THICKFRAME faz a area cliente ser menor que a janela; passar esse
    // tamanho menor ao UpdateLayeredWindow REDIMENSIONA a janela pra ele,
    // entao cada repaint (hover do mouse) encolhia a janela sem parar.
    RECT rc; GetWindowRect(hwnd,&rc);
    int W=std::max(1,(int)(rc.right-rc.left)),H=std::max(1,(int)(rc.bottom-rc.top));
#endif
#ifdef AOL_SETUP
    HDC mem=CreateCompatibleDC(hdc); HBITMAP bmp=CreateCompatibleBitmap(hdc,W,H);
    HGDIOBJ old=SelectObject(mem,bmp);
    Graphics g(mem);
#else
    // Launcher: alfa POR PIXEL (UpdateLayeredWindow), render 2x e reduz com
    // bicubico de alta qualidade -> borda suave, sem rosa, sem pixelado.
    const int SS=2;
    Bitmap canvas(W*SS,H*SS,PixelFormat32bppPARGB);
    Graphics g(&canvas);
    g.Clear(Color(0,0,0,0));
    g.ScaleTransform((REAL)SS,(REAL)SS);
#endif
    g.SetSmoothingMode(SmoothingModeHighQuality);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    g.SetCompositingQuality(CompositingQualityHighQuality);
#ifdef AOL_SETUP
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
#else
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
#endif
#ifdef AOL_SETUP
    if(g_bg) g.DrawImage(g_bg,Rect(0,0,W,H),0,0,g_bg->GetWidth(),g_bg->GetHeight(),UnitPixel);
    else { SolidBrush bg(Color(255,16,12,8)); g.FillRectangle(&bg,0,0,W,H); }
#endif
#ifdef AOL_SETUP
    if(g_logo){
        int lw=370,lh=(int)(370.0*g_logo->GetHeight()/g_logo->GetWidth());
        g.DrawImage(g_logo,Rect((W-lw)/2,6,lw,lh),0,0,g_logo->GetWidth(),g_logo->GetHeight(),UnitPixel);
    }
#endif
    g_btns.clear(); g_newsRects.clear(); g_legal.clear();
#ifndef AOL_SETUP
    // Arte oficial 1536x1024, escalavel pelas bordas (proporcao travada).
    g_scale=std::min(W/1536.0,H/1024.0); g_ox=(W-1536*g_scale)/2; g_oy=(H-1024*g_scale)/2;
    g.TranslateTransform((REAL)g_ox,(REAL)g_oy); g.ScaleTransform((REAL)g_scale,(REAL)g_scale);
    if(g_bg) g.DrawImage(g_bg,Rect(0,0,1536,1024),0,0,g_bg->GetWidth(),g_bg->GetHeight(),UnitPixel);
    g_btns.push_back({ID_MIN,{1368,122,1438,188},L"",true,false,true});
    g_btns.push_back({ID_CLOSE,{1438,122,1512,188},L"",true,false,true});
    g_btns.push_back({ID_SITE,{92,300,356,376},L"",true,false,true});
    g_btns.push_back({ID_SHOP,{356,300,576,376},L"",true,false,true});
    g_btns.push_back({ID_SUPPORT,{576,300,792,376},L"",true,false,true});
    // Novidades: placa ESCURA p/ ler bem, texto alinhado na reta do "A" de
    // "Acompanhe as novidades..." (x=111 na arte). Titulos clicaveis.
    {
        RectF plaque(98,538,662,64);
        GraphicsPath pp; REAL prad=12;
        pp.AddArc(plaque.X,plaque.Y,prad*2,prad*2,180,90);
        pp.AddArc(plaque.GetRight()-prad*2,plaque.Y,prad*2,prad*2,270,90);
        pp.AddArc(plaque.GetRight()-prad*2,plaque.GetBottom()-prad*2,prad*2,prad*2,0,90);
        pp.AddArc(plaque.X,plaque.GetBottom()-prad*2,prad*2,prad*2,90,90); pp.CloseFigure();
        SolidBrush pb(Color(225,10,22,48)); g.FillPath(&pb,&pp);
        Pen ppen(Color(200,201,162,75),1.3f); g.DrawPath(&ppen,&pp);
        int y=544;
        if(g_news.empty())
            DrawTextW(g,Tr(L"Carregando novidades do site oficial...",L"Loading news from the official site...",
                           L"Cargando novedades del sitio oficial...",L"Kinakarga ang balita mula sa opisyal na site..."),
                      RectF(113,(REAL)y,620,28),19,Color(255,255,240,214));
        for(auto& n:g_news){
            if(y>572) break;
            RECT nr={113,y,748,y+27}; g_newsRects.push_back(nr);
            DrawTextW(g,L"▸ "+NewsTitle(n.title),RectF(113,(REAL)y,635,27),19.5f,Color(255,255,242,208),true);
            y+=28;
        }
    }
    // Versao ao lado do texto VERSAO pintado; barra exatamente a vazia da imagem.
    {
        std::wstring inst=InstalledVersion();
        std::wstring ver=inst.empty()?(g_man.version.empty()?std::wstring(L"..."):g_man.version):inst;
        DrawTextW(g,ver,RectF(258,632,300,34),23,Color(255,24,48,92),true);
        if(g_hasUpdate&&!g_man.version.empty())
            DrawTextW(g,L"→ "+g_man.version+Tr(L" disponível",L" available",L" disponible",L" available"),RectF(430,636,320,30),19,Color(255,150,92,8),true);
        RectF bar(132,677,626,21); // interior da barra vazia pintada
        double frac=g_progress>=0?std::min(1.0,std::max(0.0,g_progress)):((g_verified&&!g_hasUpdate)?1.0:0.0);
        if(frac>0){
            RectF fill=bar; fill.Width=bar.Width*(REAL)frac;
            GraphicsPath fp; REAL rad=10;
            fp.AddArc(fill.X,fill.Y,rad*2,rad*2,180,90);
            fp.AddArc(fill.GetRight()-rad*2,fill.Y,rad*2,rad*2,270,90);
            fp.AddArc(fill.GetRight()-rad*2,fill.GetBottom()-rad*2,rad*2,rad*2,0,90);
            fp.AddArc(fill.X,fill.GetBottom()-rad*2,rad*2,rad*2,90,90); fp.CloseFigure();
            LinearGradientBrush fb(bar,Color(255,255,214,110),Color(255,224,132,18),LinearGradientModeHorizontal);
            if(g_verified&&!g_hasUpdate&&g_progress<0){ fb.SetLinearColors(Color(255,130,226,160),Color(255,42,168,96)); }
            g.FillPath(&fb,&fp);
        }
        if(g_progress>=0){
            wchar_t pct[32]; swprintf(pct,32,L"%d%%",(int)(g_progress*100));
            DrawTextW(g,pct,RectF(bar.X,bar.Y-1,bar.Width,24),16,Color(255,255,250,236),true,true);
        }
    }
    if(g_busy) g_btns.push_back({ID_CANCEL,{596,624,756,666},Tr(L"CANCELAR",L"CANCEL",L"CANCELAR",L"KANSELAHIN"),true,false,false});
    else if(g_hasUpdate) g_btns.push_back({ID_UPDATE,{596,624,756,666},Tr(L"ATUALIZAR",L"UPDATE",L"ACTUALIZAR",L"I-UPDATE"),true,true,false});
    // Bolinha de status; hover revela o nome.
    {
        std::wstring label; Color dot;
        if(!g_online||g_server==L"offline"){ label=L"Offline"; dot=Color(255,231,76,60); }
        else if(g_server==L"maintenance"){ label=Tr(L"Manutenção",L"Maintenance",L"Mantenimiento",L"Pagpapanatili"); dot=Color(255,241,196,15); }
        else if(g_server==L"online"){ label=L"Online"; dot=Color(255,46,204,113); }
        else { label=Tr(L"Verificando...",L"Checking...",L"Verificando...",L"Sinusuri..."); dot=Color(255,170,170,170); }
        int cx=724, cy=646; if(g_hasUpdate||g_busy) cx=574;
        g_dotRect={cx-16,cy-16,cx+16,cy+16};
        SolidBrush glow(Color(90,dot.GetR(),dot.GetG(),dot.GetB())); g.FillEllipse(&glow,cx-16,cy-16,32,32);
        SolidBrush db(dot); g.FillEllipse(&db,cx-11,cy-11,22,22);
        Pen dp(Color(220,255,240,200),1.6f); g.DrawEllipse(&dp,cx-11,cy-11,22,22);
        if(g_dotHover){
            RectF tip((REAL)cx-260,(REAL)cy-58,250,36);
            SolidBrush tb(Color(242,16,28,58)); g.FillRectangle(&tb,tip);
            Pen tp(Color(255,201,162,75),1.2f); g.DrawRectangle(&tp,tip.X,tip.Y,tip.Width,tip.Height);
            DrawTextW(g,Tr(L"Servidor: ",L"Server: ",L"Servidor: ",L"Server: ")+label,RectF(tip.X,tip.Y+6,tip.Width,26),18,Color(255,255,240,214),true,true);
        }
    }
    g_btns.push_back({ID_VERIFY,{108,714,432,782},L"",!g_busy,false,true});
    g_btns.push_back({ID_CONFIG,{448,714,792,782},L"",true,false,true});
    g_btns.push_back({ID_PLAY,{88,794,794,918},L"",
        !g_busy&&g_verified&&!g_hasUpdate&&g_online&&g_server==L"online",true,true});
    {
        // Placa de status opaca (sem alfa: nada de magenta vazando) e dentro
        // alfa por pixel da janela.
        RectF strip(125,924,632,42);
        GraphicsPath spp; REAL srad=14;
        spp.AddArc(strip.X,strip.Y,srad*2,srad*2,180,90);
        spp.AddArc(strip.GetRight()-srad*2,strip.Y,srad*2,srad*2,270,90);
        spp.AddArc(strip.GetRight()-srad*2,strip.GetBottom()-srad*2,srad*2,srad*2,0,90);
        spp.AddArc(strip.X,strip.GetBottom()-srad*2,srad*2,srad*2,90,90); spp.CloseFigure();
        SolidBrush sb(Color(255,12,22,48)); g.FillPath(&sb,&spp);
        Pen sp(Color(255,201,162,75),1.6f); g.DrawPath(&sp,&spp);
        std::wstring line=g_status; if(!g_detail.empty()) line+=L" — "+g_detail;
        DrawTextW(g,line,RectF(141,935,600,26),15,Color(255,255,236,200),true,true);
    }
    if(g_showConfig){
        // MODAL: escurece tudo atras; clique nao vaza p/ noticia/botoes (WndProc)
        DrawArtDim(g,0.62f);
        RectF cfg(250,160,560,660);
        SolidBrush cb(Color(255,14,26,54)); g.FillRectangle(&cb,cfg);
        Pen cp(Color(255,201,162,75),2.0f); g.DrawRectangle(&cp,cfg.X,cfg.Y,cfg.Width,cfg.Height);
        DrawTextW(g,Tr(L"CONFIGURAÇÕES",L"SETTINGS",L"CONFIGURACIÓN",L"MGA SETTING"),RectF(280,186,500,38),25,Color(255,255,214,120),true,true);
        std::wstring inst=InstalledVersion();
        DrawTextW(g,Tr(L"Pasta do jogo:\n",L"Game folder:\n",L"Carpeta del juego:\n",L"Folder ng laro:\n")+g_dir+
                    Tr(L"\n\nVersão instalada: ",L"\n\nInstalled version: ",L"\n\nVersión instalada: ",L"\n\nNaka-install na bersyon: ")+(inst.empty()?std::wstring(L"—"):inst)+
                    Tr(L"\nVersão do servidor: ",L"\nServer version: ",L"\nVersión del servidor: ",L"\nBersyon ng server: ")+(g_man.version.empty()?std::wstring(L"..."):g_man.version)+
                    Tr(L"\nStatus do servidor: ",L"\nServer status: ",L"\nEstado del servidor: ",L"\nStatus ng server: ")+(g_server==L"online"?std::wstring(L"Online"):
                        g_server==L"maintenance"?Tr(L"Manutenção",L"Maintenance",L"Mantenimiento",L"Pagpapanatili"):
                        g_server==L"offline"?std::wstring(L"Offline"):Tr(L"Verificando...",L"Checking...",L"Verificando...",L"Sinusuri...")),
                  RectF(295,248,470,180),19,Color(255,240,230,208));
        g_btns.push_back({ID_CFG_FOLDER,{295,448,765,498},Tr(L"ABRIR PASTA DO JOGO",L"OPEN GAME FOLDER",L"ABRIR CARPETA DEL JUEGO",L"BUKSAN ANG FOLDER NG LARO"),true,false,false});
        g_btns.push_back({ID_WIKI,{295,514,520,564},Tr(L"WIKI OFICIAL",L"OFFICIAL WIKI",L"WIKI OFICIAL",L"OPISYAL NA WIKI"),true,false,false});
        g_btns.push_back({ID_CFG_CLOSE,{540,514,765,564},Tr(L"FECHAR",L"CLOSE",L"CERRAR",L"ISARA"),true,true,false});
        DrawTextW(g,Tr(L"Idioma:",L"Language:",L"Idioma:",L"Wika:"),RectF(295,578,200,26),17,Color(255,255,214,120),true);
        { const wchar_t* codes[4]={L"PT-BR",L"EN-US",L"ES-ES",L"FIL"};
          for(int i=0;i<4;i++)
            g_btns.push_back({ID_LANG0+i,{295+i*121,606,295+i*121+112,646},codes[i],true,g_lang==i,false}); }
        DrawTextW(g,Tr(L"Tamanho da janela (arraste as bordas ou escolha):",L"Window size (drag the edges or choose):",L"Tamaño de la ventana (arrastra los bordes o elige):",L"Laki ng window (i-drag ang gilid o pumili):"),
                  RectF(295,656,470,26),17,Color(255,255,214,120),true);
        g_btns.push_back({ID_SIZE_S,{295,686,445,726},Tr(L"PEQUENO",L"SMALL",L"PEQUEÑO",L"MALIIT"),true,false,false});
        g_btns.push_back({ID_SIZE_M,{455,686,605,726},Tr(L"MÉDIO",L"MEDIUM",L"MEDIANO",L"KATAMTAMAN"),true,false,false});
        g_btns.push_back({ID_SIZE_L,{615,686,765,726},Tr(L"GRANDE",L"LARGE",L"GRANDE",L"MALAKI"),true,false,false});
        g_btns.push_back({ID_UNINSTALL,{295,740,765,790},Tr(L"DESINSTALAR O JOGO (APAGA TUDO)",L"UNINSTALL THE GAME (DELETES EVERYTHING)",L"DESINSTALAR EL JUEGO (BORRA TODO)",L"I-UNINSTALL ANG LARO (BUBURAHIN LAHAT)"),!g_busy,false,false});
    }
#else
    RectF panel(90,156,W-180,356); DrawPanel(g,panel,228);
    if(g_step==-1){
        DrawTextW(g,L"Escolha o idioma  ·  Choose your language  ·  Elige el idioma  ·  Piliin ang wika",
                  RectF(110,172,W-220,34),20,Color(255,255,214,120),true,true);
        PushLangRows(300,222,500,58,12);
        g_btns.push_back({ID_LANG_OK,{W-340,H-92,W-90,H-34},
            Tr(L"CONTINUAR  ▶",L"CONTINUE  ▶",L"CONTINUAR  ▶",L"MAGPATULOY  ▶"),true,true});
    } else if(g_step==0){
        DrawTextW(g,Tr(L"Bem-vindo ao instalador do Adventure of Liberty!",L"Welcome to the Adventure of Liberty installer!",L"¡Bienvenido al instalador de Adventure of Liberty!",L"Maligayang pagdating sa installer ng Adventure of Liberty!"),RectF(130,176,W-260,40),23,Color(255,255,214,120),true,true);
        DrawTextW(g,Tr(
                    L"Este assistente vai baixar o jogo completo e o launcher oficial para o seu computador.\n\n"
                    L"• Download inteligente: baixa somente os arquivos necessários\n"
                    L"• Verificação automática de integridade ao final\n"
                    L"• Atualizações futuras pelo launcher, sem baixar tudo de novo\n\n"
                    L"Clique em AVANÇAR para escolher a pasta de instalação.",
                    L"This wizard will download the full game and the official launcher to your computer.\n\n"
                    L"• Smart download: only the files you need\n"
                    L"• Automatic integrity check at the end\n"
                    L"• Future updates through the launcher, without downloading everything again\n\n"
                    L"Click NEXT to choose the installation folder.",
                    L"Este asistente descargará el juego completo y el launcher oficial en tu computadora.\n\n"
                    L"• Descarga inteligente: solo los archivos necesarios\n"
                    L"• Verificación automática de integridad al final\n"
                    L"• Actualizaciones futuras desde el launcher, sin descargar todo de nuevo\n\n"
                    L"Haz clic en SIGUIENTE para elegir la carpeta de instalación.",
                    L"Ida-download ng wizard na ito ang buong laro at ang opisyal na launcher sa iyong computer.\n\n"
                    L"• Matalinong download: mga kailangang file lamang\n"
                    L"• Awtomatikong pagsusuri ng integridad sa dulo\n"
                    L"• Mga update sa hinaharap sa launcher, hindi na kailangang i-download lahat\n\n"
                    L"I-click ang SUSUNOD para piliin ang folder ng pag-install."),
                  RectF(150,232,W-300,220),16.5f,Color(255,240,230,208));
        g_btns.push_back({ID_NEXT,{W-300,H-92,W-90,H-34},Tr(L"AVANÇAR  ▶",L"NEXT  ▶",L"SIGUIENTE  ▶",L"SUSUNOD  ▶"),true,true});
    } else if(g_step==1){
        DrawTextW(g,Tr(L"Termos e privacidade",L"Terms and privacy",L"Términos y privacidad",L"Mga Tuntunin at privacy"),RectF(130,172,W-260,36),21,Color(255,255,214,120),true);
        DrawTextW(g,Tr(
                    L"Para instalar, é necessário aceitar os Termos de Uso e a Política de Privacidade do Adventure of Liberty (disponíveis no site oficial).\n\n"
                    L"Somente o item marcado como obrigatório é exigido para instalar. Os demais são opcionais e podem ficar desmarcados — o jogo funciona igual.",
                    L"To install, you must accept the Terms of Use and Privacy Policy of Adventure of Liberty (available on the official site).\n\n"
                    L"Only the item marked as required is needed to install. The others are optional and may stay unchecked — the game works the same.",
                    L"Para instalar, es necesario aceptar los Términos de Uso y la Política de Privacidad de Adventure of Liberty (disponibles en el sitio oficial).\n\n"
                    L"Solo el elemento marcado como obligatorio es necesario para instalar. Los demás son opcionales y pueden quedar sin marcar: el juego funciona igual.",
                    L"Para mag-install, kailangang tanggapin ang Mga Tuntunin ng Paggamit at Patakaran sa Privacy ng Adventure of Liberty (nasa opisyal na site).\n\n"
                    L"Ang minarkahang kinakailangan lamang ang kailangan para mag-install. Opsyonal ang iba at maaaring hindi i-check — pareho lang ang laro."),
                  RectF(130,222,W-260,120),15.5f,Color(255,240,230,208));
        {
            static const wchar_t* legal[][2]={
                {L"Termos de Uso",L"https://www.adventureofliberty.com/termos"},
                {L"Privacidade",L"https://www.adventureofliberty.com/privacidade"},
                {L"Código de Conduta",L"https://www.adventureofliberty.com/conduta"},
                {L"Banimentos",L"https://www.adventureofliberty.com/banimentos"},
                {L"Compras e Reembolsos",L"https://www.adventureofliberty.com/compras-e-reembolsos"},
                {L"Conteúdo dos Jogadores",L"https://www.adventureofliberty.com/conteudo-dos-jogadores"},
            };
            DrawTextW(g,Tr(L"Documentos oficiais (clique para abrir cada um):",L"Official documents (click to open each one):",L"Documentos oficiales (haz clic para abrir cada uno):",L"Mga opisyal na dokumento (i-click para buksan ang bawat isa):"),RectF(130,352,700,24),14,Color(255,255,226,160),true);
            for(int i=0;i<6;i++){
                int lx=130+(i%3)*300, ly=380+(i/3)*34;
                RECT lr={lx,ly,lx+290,ly+30}; g_newsRects.push_back(lr);
                g_legal.push_back({legal[i][0],legal[i][1]});
                DrawTextW(g,std::wstring(L"▸ ")+legal[i][0],RectF((REAL)lx,(REAL)ly,290,28),14.5f,Color(255,140,210,255));
            }
        }
        g_btns.push_back({ID_BACK,{90,H-92,270,H-34},Tr(L"◀  VOLTAR",L"◀  BACK",L"◀  ATRÁS",L"◀  BUMALIK"),!g_busy,false});
        g_btns.push_back({ID_NEXT,{W-340,H-92,W-90,H-34},Tr(L"AVANÇAR  ▶",L"NEXT  ▶",L"SIGUIENTE  ▶",L"SUSUNOD  ▶"),!g_busy,true});
    } else if(g_step==2){
        DrawTextW(g,Tr(L"O jogo será instalado no diretório C:",L"The game will be installed in the C: directory:",L"El juego se instalará en el directorio C:",L"Ii-install ang laro sa C: directory:"),RectF(130,172,W-260,36),21,Color(255,255,214,120),true);
        DrawTextW(g,Tr(L"Pasta fixa do jogo e do launcher (o atalho da Área de Trabalho aponta pra cá):",L"Fixed game and launcher folder (the Desktop shortcut points here):",L"Carpeta fija del juego y el launcher (el acceso directo apunta aquí):",L"Fixed folder ng laro at launcher (dito nakaturo ang Desktop shortcut):"),RectF(130,222,W-260,26),15,Color(255,240,230,208));
        // campo de texto e checks sao controles reais, posicionados em LayoutControls()
        DrawTextW(g,g_status,RectF(130,392,W-260,28),14.5f,Color(255,255,226,160),true);
        DrawTextW(g,g_detail,RectF(130,420,W-260,44),13.5f,Color(255,226,214,190));
        g_btns.push_back({ID_BACK,{90,H-92,270,H-34},Tr(L"◀  VOLTAR",L"◀  BACK",L"◀  ATRÁS",L"◀  BUMALIK"),!g_busy,false});
        g_btns.push_back({ID_NEXT,{W-340,H-92,W-90,H-34},Tr(L"INSTALAR  ▶",L"INSTALL  ▶",L"INSTALAR  ▶",L"I-INSTALL  ▶"),!g_busy,true});
    } else if(g_step==3){
        DrawTextW(g,Tr(L"Instalando o Adventure of Liberty...",L"Installing Adventure of Liberty...",L"Instalando Adventure of Liberty...",L"Ini-install ang Adventure of Liberty..."),RectF(130,190,W-260,40),22,Color(255,255,214,120),true,true);
        DrawTextW(g,g_status,RectF(130,260,W-260,30),17,Color(255,255,240,214),true,true);
        DrawTextW(g,g_detail,RectF(130,296,W-260,60),14,Color(255,226,214,190),false,true);
        if(g_progress>=0){
            RectF bar(150,372,W-300,26);
            SolidBrush bgc(Color(220,20,14,8)); g.FillRectangle(&bgc,bar);
            RectF fill=bar; fill.Width=bar.Width*(REAL)std::min(1.0,std::max(0.0,g_progress));
            LinearGradientBrush fb(fill,Color(255,255,205,90),Color(255,220,130,16),LinearGradientModeHorizontal);
            g.FillRectangle(&fb,fill);
            Pen pen(Color(255,201,162,75),1.2f); g.DrawRectangle(&pen,bar.X,bar.Y,bar.Width,bar.Height);
            wchar_t pct[32]; swprintf(pct,32,L"%d%%",(int)(g_progress*100));
            DrawTextW(g,pct,RectF(bar.X,bar.Y+2,bar.Width,24),15,Color(255,255,246,224),true,true);
        }
        g_btns.push_back({ID_CANCEL,{W/2-110,H-92,W/2+110,H-34},Tr(L"CANCELAR",L"CANCEL",L"CANCELAR",L"KANSELAHIN"),true,false});
    } else {
        DrawTextW(g,Tr(L"⚔  Obrigado por baixar o Adventure of Liberty!  ⚔",L"⚔  Thank you for downloading Adventure of Liberty!  ⚔",L"⚔  ¡Gracias por descargar Adventure of Liberty!  ⚔",L"⚔  Salamat sa pag-download ng Adventure of Liberty!  ⚔"),RectF(110,186,W-220,42),23,Color(255,255,214,120),true,true);
        DrawTextW(g,Tr(
                    L"A instalação foi concluída e verificada com sucesso.\n"
                    L"O launcher mantém seu jogo sempre atualizado, baixando só o que mudar.\n\n"
                    L"Nos vemos em Liberty, aventureiro!",
                    L"Installation completed and verified successfully.\n"
                    L"The launcher keeps your game always up to date, downloading only what changes.\n\n"
                    L"See you in Liberty, adventurer!",
                    L"La instalación se completó y verificó correctamente.\n"
                    L"El launcher mantiene tu juego siempre actualizado, descargando solo lo que cambie.\n\n"
                    L"¡Nos vemos en Liberty, aventurero!",
                    L"Matagumpay na natapos at nasuri ang pag-install.\n"
                    L"Pinapanatili ng launcher na laging updated ang laro, dina-download lang ang nagbago.\n\n"
                    L"Kita-kits sa Liberty, adventurer!"),
                  RectF(150,248,W-300,120),16.5f,Color(255,240,230,208),false,true);
        g_btns.push_back({ID_NEXT,{W-320,H-92,W-90,H-34},Tr(L"CONCLUIR",L"FINISH",L"FINALIZAR",L"TAPUSIN"),true,true});
    }
#endif
#ifndef AOL_SETUP
    if(g_showLang){
        DrawArtDim(g,0.68f);
        RectF lp(418,190,700,620);
        SolidBrush lb(Color(255,14,26,54)); g.FillRectangle(&lb,lp);
        Pen lpen(Color(255,201,162,75),2.0f); g.DrawRectangle(&lpen,lp.X,lp.Y,lp.Width,lp.Height);
        DrawTextW(g,L"Escolha o idioma  ·  Choose your language",RectF(438,216,660,34),22,Color(255,255,214,120),true,true);
        DrawTextW(g,L"Elige el idioma  ·  Piliin ang wika",RectF(438,252,660,30),19,Color(255,240,230,208),false,true);
        PushLangRows(518,306,500,64,14);
        g_btns.push_back({ID_LANG_OK,{618,640,918,700},
            Tr(L"CONTINUAR  ▶",L"CONTINUE  ▶",L"CONTINUAR  ▶",L"MAGPATULOY  ▶"),true,true,false});
    }
#endif
    for(auto& b:g_btns) DrawBtn(g,b);
#ifdef AOL_SETUP
    BitBlt(hdc,0,0,W,H,mem,0,0,SRCCOPY);
    SelectObject(mem,old); DeleteObject(bmp); DeleteDC(mem);
#else
    g.Flush(FlushIntentionSync);
    Bitmap finalBmp(W,H,PixelFormat32bppPARGB);
    { Graphics gf(&finalBmp);
      gf.SetInterpolationMode(InterpolationModeHighQualityBicubic);
      gf.SetPixelOffsetMode(PixelOffsetModeHighQuality);
      gf.SetCompositingMode(CompositingModeSourceCopy);
      gf.DrawImage(&canvas,Rect(0,0,W,H),0,0,W*SS,H*SS,UnitPixel);
      gf.Flush(FlushIntentionSync); }
    BITMAPINFO bi{}; bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=W; bi.bmiHeader.biHeight=-H; bi.bmiHeader.biPlanes=1;
    bi.bmiHeader.biBitCount=32; bi.bmiHeader.biCompression=BI_RGB;
    void* bits=nullptr; HDC screen=GetDC(nullptr);
    HBITMAP dib=CreateDIBSection(screen,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
    HDC mem=CreateCompatibleDC(screen); HGDIOBJ old=SelectObject(mem,dib);
    BitmapData bd; Rect all(0,0,W,H);
    if(bits&&finalBmp.LockBits(&all,ImageLockModeRead,PixelFormat32bppPARGB,&bd)==Ok){
        for(int y=0;y<H;y++)
            memcpy((uint8_t*)bits+(size_t)y*W*4,(uint8_t*)bd.Scan0+(size_t)y*bd.Stride,(size_t)W*4);
        finalBmp.UnlockBits(&bd);
    }
    RECT wr; GetWindowRect(hwnd,&wr);
    // Se a janela mudou de tamanho durante o render (arrasto de borda),
    // nao aplicar bitmap de tamanho velho: isso lutaria com o resize.
    // Repinta no tamanho novo.
    if(wr.right-wr.left!=W||wr.bottom-wr.top!=H){
        SelectObject(mem,old); DeleteObject(dib); DeleteDC(mem); ReleaseDC(nullptr,screen);
        InvalidateRect(hwnd,nullptr,FALSE);
        EndPaint(hwnd,&ps);
        return;
    }
    POINT dst={wr.left,wr.top}; SIZE sz={W,H}; POINT src={0,0};
    BLENDFUNCTION bf={AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd,screen,&dst,&sz,mem,&src,0,&bf,ULW_ALPHA);
    SelectObject(mem,old); DeleteObject(dib); DeleteDC(mem); ReleaseDC(nullptr,screen);
    (void)hdc;
#endif
    EndPaint(hwnd,&ps);
}

#ifdef AOL_SETUP
static HWND g_chkShortcut=nullptr,g_chkOpen=nullptr,g_btnBrowse=nullptr;
static HWND g_chkTerms=nullptr,g_chkNews=nullptr,g_chkData=nullptr;
static void ApplyLangTexts(){
    if(g_chkShortcut) SetWindowTextW(g_chkShortcut,Tr(L"Criar atalho na Área de Trabalho",L"Create a Desktop shortcut",L"Crear acceso directo en el Escritorio",L"Gumawa ng shortcut sa Desktop").c_str());
    if(g_chkOpen) SetWindowTextW(g_chkOpen,Tr(L"Abrir o launcher ao fechar o instalador",L"Open the launcher when the installer closes",L"Abrir el launcher al cerrar el instalador",L"Buksan ang launcher pagkasara ng installer").c_str());
    if(g_chkTerms) SetWindowTextW(g_chkTerms,Tr(L"Li e aceito os Termos de Uso e a Política de Privacidade (obrigatório para instalar)",L"I have read and accept the Terms of Use and Privacy Policy (required to install)",L"He leído y acepto los Términos de Uso y la Política de Privacidad (obligatorio para instalar)",L"Nabasa ko at tinatanggap ko ang Mga Tuntunin at Patakaran sa Privacy (kinakailangan)").c_str());
    if(g_chkNews) SetWindowTextW(g_chkNews,Tr(L"Quero receber novidades e eventos do AOL (opcional)",L"I want to receive AOL news and events (optional)",L"Quiero recibir novedades y eventos de AOL (opcional)",L"Gusto kong makatanggap ng balita at event ng AOL (opsyonal)").c_str());
    if(g_chkData) SetWindowTextW(g_chkData,Tr(L"Permitir dados de uso para melhorar o jogo (opcional)",L"Allow usage data to improve the game (optional)",L"Permitir datos de uso para mejorar el juego (opcional)",L"Payagan ang usage data para mapabuti ang laro (opsyonal)").c_str());
}
static void LayoutControls(HWND hwnd){
    ApplyLangTexts();
    bool show=(g_step==2);
    int cmd=show?SW_SHOW:SW_HIDE;
    int lcmd=(g_step==1)?SW_SHOW:SW_HIDE;
    if(g_chkTerms){ ShowWindow(g_chkTerms,lcmd); MoveWindow(g_chkTerms,130,316,760,28,TRUE); }
    if(g_chkNews){ ShowWindow(g_chkNews,lcmd); MoveWindow(g_chkNews,130,452,760,28,TRUE); }
    if(g_chkData){ ShowWindow(g_chkData,lcmd); MoveWindow(g_chkData,130,480,760,28,TRUE); }
    if(g_editPath){ ShowWindow(g_editPath,cmd); MoveWindow(g_editPath,130,254,790,34,TRUE); }
    if(g_btnBrowse){ ShowWindow(g_btnBrowse,SW_HIDE); MoveWindow(g_btnBrowse,786,254,150,34,TRUE); }
    if(g_chkShortcut){ ShowWindow(g_chkShortcut,cmd); MoveWindow(g_chkShortcut,130,308,520,28,TRUE); }
    if(g_chkOpen){ ShowWindow(g_chkOpen,cmd); MoveWindow(g_chkOpen,130,342,520,28,TRUE); }
    (void)hwnd;
}
#endif


static LRESULT CALLBACK WndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:{
#ifdef AOL_SETUP
        g_editPath=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",g_dir.c_str(),
            WS_CHILD|ES_AUTOHSCROLL|ES_READONLY,130,254,790,34,hwnd,nullptr,nullptr,nullptr);
        g_btnBrowse=CreateWindowW(L"BUTTON",L"Procurar...",WS_CHILD|BS_PUSHBUTTON,786,254,150,34,hwnd,(HMENU)ID_BROWSE,nullptr,nullptr);
        g_chkShortcut=CreateWindowW(L"BUTTON",L"Criar atalho na Área de Trabalho",
            WS_CHILD|BS_AUTOCHECKBOX,130,308,520,28,hwnd,nullptr,nullptr,nullptr);
        g_chkOpen=CreateWindowW(L"BUTTON",L"Abrir o launcher ao fechar o instalador",
            WS_CHILD|BS_AUTOCHECKBOX,130,342,520,28,hwnd,nullptr,nullptr,nullptr);
        g_chkTerms=CreateWindowW(L"BUTTON",L"Li e aceito os Termos de Uso e a Política de Privacidade (obrigatório para instalar)",
            WS_CHILD|BS_AUTOCHECKBOX,130,316,760,28,hwnd,nullptr,nullptr,nullptr);
        g_chkNews=CreateWindowW(L"BUTTON",L"Quero receber novidades e eventos do AOL (opcional)",
            WS_CHILD|BS_AUTOCHECKBOX,130,452,760,28,hwnd,nullptr,nullptr,nullptr);
        g_chkData=CreateWindowW(L"BUTTON",L"Permitir dados de uso para melhorar o jogo (opcional)",
            WS_CHILD|BS_AUTOCHECKBOX,130,480,760,28,hwnd,nullptr,nullptr,nullptr);
        SendMessageW(g_chkShortcut,BM_SETCHECK,BST_CHECKED,0); EnableWindow(g_chkShortcut,FALSE);
        SendMessageW(g_chkOpen,BM_SETCHECK,BST_CHECKED,0);
        HFONT f=CreateFontW(19,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        SendMessageW(g_editPath,WM_SETFONT,(WPARAM)f,TRUE);
        SendMessageW(g_btnBrowse,WM_SETFONT,(WPARAM)f,TRUE);
        SendMessageW(g_chkShortcut,WM_SETFONT,(WPARAM)f,TRUE);
        SendMessageW(g_chkOpen,WM_SETFONT,(WPARAM)f,TRUE);
        SendMessageW(g_chkTerms,WM_SETFONT,(WPARAM)f,TRUE);
        SendMessageW(g_chkNews,WM_SETFONT,(WPARAM)f,TRUE);
        SendMessageW(g_chkData,WM_SETFONT,(WPARAM)f,TRUE);
        SetStatus(Tr(L"Pronto para instalar.",L"Ready to install.",L"Listo para instalar.",L"Handa nang mag-install."),Tr(L"Espaço necessário: cerca de 450 MB. O download baixa só o que faltar.",L"Space needed: about 450 MB. Only missing files are downloaded.",L"Espacio necesario: unos 450 MB. Solo se descarga lo que falta.",L"Kailangang espasyo: mga 450 MB. Ang kulang lang ang ida-download."),-1);
        LayoutControls(hwnd);
#else
        SetTimer(hwnd,1,30000,nullptr); // tempo real: confere servidor/status a cada 30s
        CloseHandle(CreateThread(nullptr,0,ThreadCheck,nullptr,0,nullptr));
#endif
        return 0; }
    case WM_TIMER:
#ifndef AOL_SETUP
        if(!g_busy) CloseHandle(CreateThread(nullptr,0,ThreadCheck,nullptr,0,nullptr));
#endif
        return 0;
#ifndef AOL_SETUP
    // Janela sem moldura: area cliente = janela inteira (sem inset da borda
    // WS_THICKFRAME). Resize continua pelas bordas via WM_NCHITTEST.
    case WM_NCCALCSIZE: if(wp&&!IsZoomed(hwnd)) return 0; break;
    case WM_NCPAINT: return 0;
    case WM_NCACTIVATE: return TRUE;
    case WM_SIZE: InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case WM_GETMINMAXINFO:{ MINMAXINFO* mm=(MINMAXINFO*)lp; mm->ptMinTrackSize={640,427}; return 0; }
    case WM_SIZING:{ RECT* r=(RECT*)lp;
        // proporcao travada 1536x1024 arrastando QUALQUER borda/canto (diminuir e aumentar)
        if(wp==WMSZ_TOP||wp==WMSZ_BOTTOM){
            int h=r->bottom-r->top; int w=(int)(h*1536.0/1024.0);
            int cx=(r->left+r->right)/2; r->left=cx-w/2; r->right=r->left+w;
        } else {
            int w=r->right-r->left; int h=(int)(w*1024.0/1536.0);
            if(wp==WMSZ_TOPLEFT||wp==WMSZ_TOPRIGHT) r->top=r->bottom-h; else r->bottom=r->top+h;
        }
        return TRUE; }
    case WM_NCHITTEST:{ POINT pt={(short)LOWORD(lp),(short)HIWORD(lp)}; RECT rc; GetWindowRect(hwnd,&rc);
        const int e=18; bool l=pt.x<rc.left+e,r=pt.x>=rc.right-e,t=pt.y<rc.top+e,b=pt.y>=rc.bottom-e;
        if(t&&l)return HTTOPLEFT; if(t&&r)return HTTOPRIGHT; if(b&&l)return HTBOTTOMLEFT; if(b&&r)return HTBOTTOMRIGHT;
        if(l)return HTLEFT; if(r)return HTRIGHT; if(t)return HTTOP; if(b)return HTBOTTOM;
        return HTCLIENT; }
#endif
    case WM_PAINT: Paint(hwnd); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE:{
        POINT pt={(short)LOWORD(lp),(short)HIWORD(lp)};
#ifndef AOL_SETUP
        pt={(LONG)((pt.x-g_ox)/g_scale),(LONG)((pt.y-g_oy)/g_scale)};
#endif
        int hov=0;
        for(auto& b:g_btns){
            if(g_showLang && !(b.id>=ID_LANG0&&b.id<=ID_LANG3) && b.id!=ID_LANG_OK) continue;
            if(g_showConfig && b.id!=ID_CFG_FOLDER && b.id!=ID_WIKI && b.id!=ID_CFG_CLOSE && b.id!=ID_UNINSTALL
               && !(b.id>=ID_LANG0&&b.id<=ID_LANG3)
               && b.id!=ID_SIZE_S && b.id!=ID_SIZE_M && b.id!=ID_SIZE_L) continue;
            if(PtInRect(&b.rc,pt)&&b.enabled) hov=b.id;
        }
        if(hov!=g_hoverBtn){ g_hoverBtn=hov; InvalidateRect(hwnd,nullptr,FALSE); }
        bool link=false; if(!g_showConfig&&!g_showLang) for(auto& r:g_newsRects) if(PtInRect(&r,pt)) link=true;
        bool dh=PtInRect(&g_dotRect,pt)!=0;
        if(dh!=g_dotHover){ g_dotHover=dh; InvalidateRect(hwnd,nullptr,FALSE); }
        SetCursor(LoadCursorW(nullptr,(hov||link)?IDC_HAND:IDC_ARROW));
        return 0; }
    case WM_LBUTTONDOWN:{
        POINT pt={(short)LOWORD(lp),(short)HIWORD(lp)};
#ifndef AOL_SETUP
        POINT raw=pt; pt={(LONG)((pt.x-g_ox)/g_scale),(LONG)((pt.y-g_oy)/g_scale)}; (void)raw;
#endif
        {
            bool langScreen=g_showLang;
#ifdef AOL_SETUP
            langScreen=(g_step==-1);
#endif
            if(langScreen){
                for(auto& b:g_btns){
                    if(!PtInRect(&b.rc,pt)||!b.enabled) continue;
                    if(b.id>=ID_LANG0&&b.id<=ID_LANG3){ g_lang=b.id-ID_LANG0; InvalidateRect(hwnd,nullptr,FALSE); return 0; }
                    if(b.id==ID_LANG_OK){
#ifdef AOL_SETUP
                        g_step=0; LayoutControls(hwnd);
                        SetStatus(Tr(L"Pronto para instalar.",L"Ready to install.",L"Listo para instalar.",L"Handa nang mag-install."),
                                  Tr(L"Espaço necessário: cerca de 450 MB. O download baixa só o que faltar.",L"Space needed: about 450 MB. Only missing files are downloaded.",L"Espacio necesario: unos 450 MB. Solo se descarga lo que falta.",L"Kailangang espasyo: mga 450 MB. Ang kulang lang ang ida-download."),-1);
#else
                        g_showLang=false; SaveLang(g_dir);
#endif
                        InvalidateRect(hwnd,nullptr,FALSE); return 0;
                    }
                }
                return 0; // nada vaza p/ tras do seletor
            }
        }
#ifndef AOL_SETUP
        if(g_showConfig){
            // MODAL por cima: so os botoes do painel respondem; clique fora
            // fecha, clique dentro e engolido. Nunca vaza p/ noticia/site/jogar.
            for(auto& b:g_btns){
                if(b.id>=ID_LANG0&&b.id<=ID_LANG3){ if(PtInRect(&b.rc,pt)){ g_lang=b.id-ID_LANG0; SaveLang(g_dir); InvalidateRect(hwnd,nullptr,FALSE); return 0; } continue; }
                if(b.id==ID_SIZE_S||b.id==ID_SIZE_M||b.id==ID_SIZE_L){
                    if(PtInRect(&b.rc,pt)){
                        int nw=b.id==ID_SIZE_S?768:b.id==ID_SIZE_M?1152:1400;
                        int nh=nw*1024/1536; RECT wr; GetWindowRect(hwnd,&wr);
                        int cx=(wr.left+wr.right)/2, cy=(wr.top+wr.bottom)/2;
                        SetWindowPos(hwnd,nullptr,cx-nw/2,cy-nh/2,nw,nh,SWP_NOZORDER);
                        InvalidateRect(hwnd,nullptr,FALSE); return 0;
                    } continue; }
                if(b.id!=ID_CFG_FOLDER&&b.id!=ID_WIKI&&b.id!=ID_CFG_CLOSE&&b.id!=ID_UNINSTALL) continue;
                if(!PtInRect(&b.rc,pt)||!b.enabled) continue;
                if(b.id==ID_WIKI) ShellExecuteW(hwnd,L"open",WIKI_URL,nullptr,nullptr,SW_SHOWNORMAL);
                else if(b.id==ID_CFG_CLOSE){ g_showConfig=false; InvalidateRect(hwnd,nullptr,FALSE); }
                else if(b.id==ID_CFG_FOLDER) ShellExecuteW(hwnd,L"open",g_dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
                else if(b.id==ID_UNINSTALL) StartUninstall(hwnd);
                return 0;
            }
            RECT cfgRc={250,160,810,820};
            if(!PtInRect(&cfgRc,pt)){ g_showConfig=false; InvalidateRect(hwnd,nullptr,FALSE); }
            return 0;
        }
#endif
        {
            const std::vector<NewsItem>& links=g_legal.empty()?g_news:g_legal;
            for(size_t i=0;i<g_newsRects.size()&&i<links.size();i++)
                if(PtInRect(&g_newsRects[i],pt)){ ShellExecuteW(hwnd,L"open",links[i].url.c_str(),nullptr,nullptr,SW_SHOWNORMAL); return 0; }
        }
        for(auto& b:g_btns){
            if(!PtInRect(&b.rc,pt)||!b.enabled) continue;
            switch(b.id){
            case ID_SITE: ShellExecuteW(hwnd,L"open",SITE_URL,nullptr,nullptr,SW_SHOWNORMAL); break;
            case ID_WIKI: ShellExecuteW(hwnd,L"open",WIKI_URL,nullptr,nullptr,SW_SHOWNORMAL); break;
            case ID_SHOP: ShellExecuteW(hwnd,L"open",SHOP_URL,nullptr,nullptr,SW_SHOWNORMAL); break;
            case ID_SUPPORT: ShellExecuteW(hwnd,L"open",SUPPORT_URL,nullptr,nullptr,SW_SHOWNORMAL); break;
            case ID_CONFIG: g_showConfig=!g_showConfig; InvalidateRect(hwnd,nullptr,FALSE); break;
            case ID_CFG_CLOSE: g_showConfig=false; InvalidateRect(hwnd,nullptr,FALSE); break;
            case ID_CFG_FOLDER: ShellExecuteW(hwnd,L"open",g_dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL); break;
            case ID_MIN: ShowWindow(hwnd,SW_MINIMIZE); break;
            case ID_CLOSE: DestroyWindow(hwnd); break;
            case ID_CANCEL: g_cancel=true; SetStatus(Tr(L"Cancelando...",L"Canceling...",L"Cancelando...",L"Kinakansela..."),L"",-1); break;
            case ID_VERIFY: if(!g_busy) CloseHandle(CreateThread(nullptr,0,ThreadVerify,nullptr,0,nullptr)); break;
            case ID_UPDATE: if(!g_busy) CloseHandle(CreateThread(nullptr,0,ThreadUpdate,nullptr,0,nullptr)); break;
            case ID_PLAY:{
                std::wstring exe=g_dir+L"\\"+(g_man.exe.empty()?std::wstring(L"Adventure Of Liberty.exe"):g_man.exe);
                if(FileExists(exe)) ShellExecuteW(hwnd,L"open",exe.c_str(),nullptr,g_dir.c_str(),SW_SHOWNORMAL);
                else MessageBoxW(hwnd,Tr(L"Executável do jogo não encontrado. Clique em VERIFICAR.",L"Game executable not found. Click VERIFY.",L"No se encontró el ejecutable del juego. Haz clic en VERIFICAR.",L"Hindi makita ang executable ng laro. I-click ang I-VERIFY.").c_str(),L"Adventure of Liberty",MB_OK|MB_ICONWARNING);
                break; }
#ifdef AOL_SETUP
            case ID_BROWSE:{
                BROWSEINFOW bi{}; bi.hwndOwner=hwnd; static std::wstring browseTitle; browseTitle=Tr(L"Escolha a pasta de instalação do Adventure of Liberty",L"Choose the Adventure of Liberty installation folder",L"Elige la carpeta de instalación de Adventure of Liberty",L"Piliin ang folder ng pag-install ng Adventure of Liberty"); bi.lpszTitle=browseTitle.c_str();
                bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
                LPITEMIDLIST pidl=SHBrowseForFolderW(&bi);
                if(pidl){ wchar_t path[MAX_PATH]; if(SHGetPathFromIDListW(pidl,path)){
                    std::wstring pp=path;
                    (void)pp; g_dir=INSTALL_DIR; SetWindowTextW(g_editPath,g_dir.c_str());
                } CoTaskMemFree(pidl); }
                break; }
            case ID_BACK: if(g_step>0) g_step--; LayoutControls(hwnd); InvalidateRect(hwnd,nullptr,FALSE); break;
            case ID_NEXT:
                if(g_step==0){ g_step=1; LayoutControls(hwnd); }
                else if(g_step==1){
                    if(SendMessageW(g_chkTerms,BM_GETCHECK,0,0)!=BST_CHECKED){
                        MessageBoxW(hwnd,Tr(L"Para instalar, aceite os Termos de Uso e a Política de Privacidade. Os itens opcionais podem ficar desmarcados.",L"To install, accept the Terms of Use and Privacy Policy. Optional items may stay unchecked.",L"Para instalar, acepta los Términos de Uso y la Política de Privacidad. Los elementos opcionales pueden quedar sin marcar.",L"Para mag-install, tanggapin ang Mga Tuntunin at Patakaran sa Privacy. Maaaring hindi i-check ang opsyonal.").c_str(),L"AOL Setup",MB_OK|MB_ICONINFORMATION);
                        break;
                    }
                    g_optNews=SendMessageW(g_chkNews,BM_GETCHECK,0,0)==BST_CHECKED;
                    g_optData=SendMessageW(g_chkData,BM_GETCHECK,0,0)==BST_CHECKED;
                    g_step=2; LayoutControls(hwnd);
                }
                else if(g_step==2){
                    g_dir=INSTALL_DIR; SetWindowTextW(g_editPath,g_dir.c_str());
                    g_optShortcut=true;
                    g_optOpen=SendMessageW(g_chkOpen,BM_GETCHECK,0,0)==BST_CHECKED;
                    g_step=3; LayoutControls(hwnd);
                    CloseHandle(CreateThread(nullptr,0,ThreadInstall,nullptr,0,nullptr));
                } else if(g_step==4){
                    if(g_optOpen){
                        std::wstring launcher=g_dir+L"\\AOL-Launcher.exe";
                        if(FileExists(launcher)) ShellExecuteW(hwnd,L"open",launcher.c_str(),nullptr,g_dir.c_str(),SW_SHOWNORMAL);
                    }
                    DestroyWindow(hwnd);
                }
                InvalidateRect(hwnd,nullptr,FALSE);
                break;
#endif
            }
            return 0;
        }
#ifndef AOL_SETUP
        if(pt.y<292){ ReleaseCapture(); SendMessageW(hwnd,WM_NCLBUTTONDOWN,HTCAPTION,0); }
#endif
        return 0; }
#ifdef AOL_SETUP
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:{
        HDC dc=(HDC)wp; SetBkMode(dc,TRANSPARENT); SetTextColor(dc,RGB(255,240,214));
        static HBRUSH panelBrush=CreateSolidBrush(RGB(35,26,17)); return (LRESULT)panelBrush; }
    case WM_CTLCOLOREDIT:{
        HDC dc=(HDC)wp; SetBkColor(dc,RGB(255,248,232)); SetTextColor(dc,RGB(43,32,18));
        static HBRUSH editBrush=CreateSolidBrush(RGB(255,248,232)); return (LRESULT)editBrush; }
#endif
    case WM_COMMAND:
#ifdef AOL_SETUP
        if(LOWORD(wp)==ID_BROWSE){
            BROWSEINFOW bi{}; bi.hwndOwner=hwnd; static std::wstring browseTitle; browseTitle=Tr(L"Escolha a pasta de instalação do Adventure of Liberty",L"Choose the Adventure of Liberty installation folder",L"Elige la carpeta de instalación de Adventure of Liberty",L"Piliin ang folder ng pag-install ng Adventure of Liberty"); bi.lpszTitle=browseTitle.c_str();
            bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
            LPITEMIDLIST pidl=SHBrowseForFolderW(&bi);
            if(pidl){ wchar_t path[MAX_PATH]; if(SHGetPathFromIDListW(pidl,path)){
                std::wstring p=path;
                (void)p; g_dir=INSTALL_DIR; SetWindowTextW(g_editPath,g_dir.c_str());
            } CoTaskMemFree(pidl); }
        }
#endif
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

int WINAPI WinMain(HINSTANCE hi,HINSTANCE,LPSTR,int show){
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    {   // AOL-Uninstall.exe --uninstall "<pasta>" (copia em %TEMP%)
        int argc=0; LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
        if(argv&&argc>=3&&std::wstring(argv[1])==L"--uninstall"){
            std::wstring dir=argv[2]; LocalFree(argv);
            return RunUninstall(dir);
        }
        if(argv) LocalFree(argv);
    }
    ULONG_PTR gdip; GdiplusStartupInput gsi; GdiplusStartup(&gdip,&gsi,nullptr);
    #ifdef AOL_SETUP
    g_bg=LoadResBitmap(201); g_logo=LoadResBitmap(202);
#else
    g_bg=LoadResBitmap(204); g_logo=nullptr; // arte oficial do launcher (com logo)
#endif
#ifdef AOL_SETUP
    g_dir=INSTALL_DIR;
    const wchar_t* title=L"AOL Setup — Adventure of Liberty";
    int W=1100,H=680;
#else
    g_dir=INSTALL_DIR; // sempre a pasta canonica, mesmo aberto de outro lugar
    if(!LoadLang(g_dir)) g_showLang=true; // 1a abertura: escolher idioma
    const wchar_t* title=L"Adventure of Liberty — Launcher";
    int W=1152,H=768;
#endif
    WNDCLASSW wc{}; wc.lpfnWndProc=WndProc; wc.hInstance=hi;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(hi,MAKEINTRESOURCEW(101));
    wc.lpszClassName=L"AOLWindow";
    RegisterClassW(&wc);
#ifdef AOL_SETUP
    DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
#else
    DWORD style=WS_POPUP|WS_SYSMENU|WS_MINIMIZEBOX|WS_THICKFRAME; // bordas redimensionam, sem moldura visivel
#endif
    RECT r={0,0,W,H}; AdjustWindowRect(&r,style,FALSE);
    int sw=GetSystemMetrics(SM_CXSCREEN),sh=GetSystemMetrics(SM_CYSCREEN);
#ifdef AOL_SETUP
    g_hwnd=CreateWindowW(L"AOLWindow",title,style,(sw-(r.right-r.left))/2,(sh-(r.bottom-r.top))/2,
                         r.right-r.left,r.bottom-r.top,nullptr,nullptr,hi,nullptr);
#else
    g_hwnd=CreateWindowExW(WS_EX_LAYERED,L"AOLWindow",title,style,(sw-W)/2,(sh-H)/2,W,H,nullptr,nullptr,hi,nullptr);
#endif
    ShowWindow(g_hwnd,show); UpdateWindow(g_hwnd);
    MSG msg; while(GetMessageW(&msg,nullptr,0,0)>0){ TranslateMessage(&msg); DispatchMessageW(&msg); }
    GdiplusShutdown(gdip); CoUninitialize();
    return 0;
}

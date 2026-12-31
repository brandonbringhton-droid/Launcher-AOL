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

// ---------- HTTP (WinHTTP) ----------
struct HttpResult{ bool ok=false; std::string body; };
static bool HttpGet(const std::wstring& url, std::string* outBody,
                    HANDLE outFile=nullptr, int64_t* downloaded=nullptr,
                    volatile bool* cancel=nullptr){
    URL_COMPONENTS uc{}; uc.dwStructSize=sizeof uc;
    wchar_t host[512],path[4096];
    uc.lpszHostName=host; uc.dwHostNameLength=512;
    uc.lpszUrlPath=path; uc.dwUrlPathLength=4096;
    if(!WinHttpCrackUrl(url.c_str(),0,0,&uc)) return false;
    HINTERNET ses=WinHttpOpen(L"AOL-Launcher/1.0",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0);
    if(!ses) return false;
    WinHttpSetTimeouts(ses,15000,15000,30000,60000);
    HINTERNET con=WinHttpConnect(ses,host,uc.nPort,0);
    bool ok=false;
    if(con){
        DWORD flags=(uc.nScheme==INTERNET_SCHEME_HTTPS)?WINHTTP_FLAG_SECURE:0;
        HINTERNET req=WinHttpOpenRequest(con,L"GET",path,nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,flags);
        if(req){
            if(WinHttpSendRequest(req,WINHTTP_NO_ADDITIONAL_HEADERS,0,nullptr,0,0,0)&&WinHttpReceiveResponse(req,nullptr)){
                DWORD status=0,sz=sizeof status;
                WinHttpQueryHeaders(req,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&sz,nullptr);
                if(status>=200&&status<300){
                    ok=true; std::vector<char> buf(1<<18); DWORD avail=0;
                    while(WinHttpQueryDataAvailable(req,&avail)&&avail){
                        if(cancel&&*cancel){ ok=false; break; }
                        DWORD want=std::min<DWORD>(avail,(DWORD)buf.size()), got=0;
                        if(!WinHttpReadData(req,buf.data(),want,&got)||!got) break;
                        if(outBody) outBody->append(buf.data(),got);
                        if(outFile){ DWORD w; if(!WriteFile(outFile,buf.data(),got,&w,nullptr)){ ok=false; break; } }
                        if(downloaded) *downloaded+=got;
                    }
                }
            }
            WinHttpCloseHandle(req);
        }
        WinHttpCloseHandle(con);
    }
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
       ID_SHOP, ID_SUPPORT, ID_CONFIG, ID_MIN, ID_CLOSE, ID_CFG_FOLDER, ID_CFG_CLOSE };
static HWND g_hwnd=nullptr;
static Manifest g_man;
static std::vector<NewsItem> g_news;
static std::wstring g_dir;              // pasta do jogo (launcher) / destino (setup)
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
static int g_step=0; // 0 boas-vindas 1 termos 2 pasta/opcoes 3 instalando 4 concluir
static bool g_optNews=false, g_optData=false;
static bool g_optShortcut=true, g_optOpen=true;
static HWND g_editPath=nullptr;
#endif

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
    HANDLE fh=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr);
    if(fh==INVALID_HANDLE_VALUE) return false;
    int64_t got=0; bool ok=true;
    for(auto& part:f.parts){
        int64_t before=got;
        // progresso via thread de desenho: atualiza em blocos usando callback simples
        ok=HttpGet(part.url,nullptr,fh,&got,&g_cancel);
        (void)before;
        if(!ok) break;
        if(totalWork>0) SetStatus(g_status,f.path,(double)(doneBefore+got)/(double)totalWork);
    }
    CloseHandle(fh);
    if(!ok||FileSizeOf(tmp)!=f.size){ DeleteFileW(tmp.c_str()); return false; }
    if(!f.sha.empty()&&Sha256File(tmp)!=f.sha){ DeleteFileW(tmp.c_str()); return false; }
    DeleteFileW(dest.c_str());
    return MoveFileW(tmp.c_str(),dest.c_str())!=0;
}

// nucleo: verificar (hash) e/ou atualizar somente o que mudou
struct WorkResult{ bool ok=false; int changed=0; int64_t bytes=0; std::wstring error; };
static WorkResult SyncGame(bool forceHash,bool download,bool askBeforeDownload,HWND hwnd){
    WorkResult r;
    std::string body;
    if(!HttpGet(MANIFEST_URL,&body)){ r.error=L"Sem conexão com o servidor do launcher."; return r; }
    Manifest man=ParseManifest(body);
    if(!man.ok){ r.error=L"Manifesto inválido recebido do servidor."; return r; }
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
        if((i&15)==0) SetStatus(forceHash?L"Verificando arquivos...":L"Lendo arquivos...",
            f.path+L"  ("+std::to_wstring(i+1)+L"/"+std::to_wstring(man.files.size())+L")",
            man.files.empty()?0:(double)i/man.files.size());
        if(g_cancel){ r.error=L"Cancelado."; return r; }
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
        SetStatus(L"Baixando atualização...",f.path+L"  ("+std::to_wstring(i+1)+L"/"+std::to_wstring(todo.size())+L")",
                  bytes?(double)done/bytes:0);
        bool ok=false;
        for(int attempt=0;attempt<3&&!ok&&!g_cancel;attempt++)
            ok=DownloadFile(f,g_dir+L"\\"+f.path,done,bytes);
        if(!ok){ r.error=L"Falha ao baixar: "+f.path; return r; }
        done+=f.size;
    }
    // verificacao obrigatoria 1x apos atualizar
    SetStatus(L"Verificando a atualização...",L"",0);
    for(size_t i=0;i<man.files.size();i++){
        auto& f=man.files[i];
        std::wstring full=g_dir+L"\\"+f.path;
        if(FileSizeOf(full)!=f.size||(!f.sha.empty()&&Sha256File(full)!=f.sha)){
            r.error=L"Verificação falhou em: "+f.path; return r;
        }
        if((i&15)==0) SetStatus(L"Verificando a atualização...",f.path,(double)i/man.files.size());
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
            if(g_hasUpdate) SetStatus(L"Atualização disponível: versão "+man.version,
                man.notes.empty()?L"Clique em ATUALIZAR — baixa só o que mudou.":man.notes,-1);
            else if(!g_verified) SetStatus(L"Versão "+man.version+L" instalada.",
                L"Clique em VERIFICAR uma vez para liberar o botão JOGAR.",-1);
            else SetStatus(L"Tudo atualizado. Pronto para jogar!",L"Versão "+man.version+L" verificada.",-1);
        } else SetStatus(L"Servidor respondeu algo inesperado.",L"",-1);
    } else { g_online=false; SetStatus(L"Sem conexão com o servidor.",L"Verifique sua internet. Tentando de novo em instantes...",-1); }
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
    SetStatus(L"Verificando arquivos...",L"",0);
    WorkResult r=SyncGame(true,false,false,g_hwnd);
    if(r.ok){ g_verified=true; g_hasUpdate=false;
        SetStatus(L"Verificação concluída: tudo certo!",L"Versão "+g_man.version+L" íntegra. Bom jogo!",-1);
    } else if(r.changed>0){
        g_hasUpdate=true;
        SetStatus(L"Divergência encontrada em "+std::to_wstring(r.changed)+L" arquivo(s).",
                  L"Atualizando somente o que mudou ("+FmtBytes(r.bytes)+L")...",-1);
        WorkResult u=SyncGame(true,true,true,g_hwnd);
        if(u.ok){ g_verified=true; g_hasUpdate=false;
            SetStatus(L"Atualizado e verificado!",L"Versão "+g_man.version+L". Bom jogo!",-1);
        } else SetStatus(L"Atualização não concluída.",u.error,-1);
    } else SetStatus(L"Não foi possível verificar.",r.error,-1);
    g_busy=false; InvalidateRect(g_hwnd,nullptr,FALSE);
    return 0;
}
static DWORD WINAPI ThreadUpdate(LPVOID){
    g_busy=true; g_cancel=false;
    SetStatus(L"Preparando atualização...",L"",0);
    WorkResult r=SyncGame(false,true,false,g_hwnd);
    if(r.ok){ g_verified=true; g_hasUpdate=false;
        SetStatus(r.changed?L"Atualizado e verificado!":L"Você já está na versão mais recente.",
                  L"Versão "+g_man.version+L". Bom jogo!",-1);
    } else SetStatus(L"Atualização não concluída.",r.error,-1);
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
    IPersistFile* pf=nullptr; bool ok=false;
    if(SUCCEEDED(sl->QueryInterface(IID_IPersistFile,(void**)&pf))){ ok=SUCCEEDED(pf->Save(linkPath.c_str(),TRUE)); pf->Release(); }
    sl->Release(); return ok;
}
static DWORD WINAPI ThreadInstall(LPVOID){
    g_busy=true; g_cancel=false;
    SetStatus(L"Preparando instalação...",L"",0);
    CreateDirectoryW(g_dir.c_str(),nullptr);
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
            MessageBoxW(g_hwnd,L"Não foi possível extrair o launcher.",L"AOL Setup",MB_OK|MB_ICONERROR);
            InvalidateRect(g_hwnd,nullptr,FALSE); return 0; }
        if(g_optShortcut){
            wchar_t desk[MAX_PATH];
            if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_DESKTOPDIRECTORY,nullptr,0,desk)))
                CreateShortcut(launcher,std::wstring(desk)+L"\\Adventure of Liberty.lnk");
        }
        g_step=4;
        SetStatus(L"Instalação concluída!",L"",-1);
    } else {
        g_step=2;
        SetStatus(L"Instalação não concluída.",r.error,-1);
        MessageBoxW(g_hwnd,r.error.c_str(),L"AOL Setup",MB_OK|MB_ICONWARNING);
    }
    g_busy=false; InvalidateRect(g_hwnd,nullptr,FALSE);
    return 0;
}
#endif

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
static void DrawBtn(Graphics& g,const Btn& b){
    RectF r((REAL)b.rc.left,(REAL)b.rc.top,(REAL)(b.rc.right-b.rc.left),(REAL)(b.rc.bottom-b.rc.top));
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
static void Paint(HWND hwnd){
    PAINTSTRUCT ps; HDC hdc=BeginPaint(hwnd,&ps);
    RECT rc; GetClientRect(hwnd,&rc);
    int W=rc.right,H=rc.bottom;
    HDC mem=CreateCompatibleDC(hdc); HBITMAP bmp=CreateCompatibleBitmap(hdc,W,H);
    HGDIOBJ old=SelectObject(mem,bmp);
    Graphics g(mem); g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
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
    { SolidBrush key(Color(255,255,0,255)); g.FillRectangle(&key,0,0,W,H); }
    g.TranslateTransform((REAL)g_ox,(REAL)g_oy); g.ScaleTransform((REAL)g_scale,(REAL)g_scale);
    if(g_bg) g.DrawImage(g_bg,Rect(0,0,1536,1024),0,0,g_bg->GetWidth(),g_bg->GetHeight(),UnitPixel);
    g_btns.push_back({ID_MIN,{1368,122,1438,188},L"",true,false,true});
    g_btns.push_back({ID_CLOSE,{1438,122,1512,188},L"",true,false,true});
    g_btns.push_back({ID_SITE,{92,300,356,376},L"",true,false,true});
    g_btns.push_back({ID_SHOP,{356,300,576,376},L"",true,false,true});
    g_btns.push_back({ID_SUPPORT,{576,300,792,376},L"",true,false,true});
    // Novidades: somente titulos clicaveis, abaixo da frase pintada.
    {
        int y=532;
        if(g_news.empty())
            DrawTextW(g,L"Carregando novidades do site oficial...",RectF(122,(REAL)y,620,28),20,Color(255,28,52,96));
        for(auto& n:g_news){
            if(y>586) break;
            RECT nr={122,y,748,y+27}; g_newsRects.push_back(nr);
            DrawTextW(g,L"▸ "+n.title,RectF(122,(REAL)y,626,27),19.5f,Color(255,18,42,92),true);
            y+=28;
        }
    }
    // Versao ao lado do texto VERSAO pintado; barra exatamente a vazia da imagem.
    {
        std::wstring inst=InstalledVersion();
        std::wstring ver=inst.empty()?(g_man.version.empty()?std::wstring(L"..."):g_man.version):inst;
        DrawTextW(g,ver,RectF(258,632,300,34),23,Color(255,24,48,92),true);
        if(g_hasUpdate&&!g_man.version.empty())
            DrawTextW(g,L"→ "+g_man.version+L" disponível",RectF(430,636,320,30),19,Color(255,150,92,8),true);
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
    if(g_busy) g_btns.push_back({ID_CANCEL,{596,624,756,666},L"CANCELAR",true,false,false});
    else if(g_hasUpdate) g_btns.push_back({ID_UPDATE,{596,624,756,666},L"ATUALIZAR",true,true,false});
    // Bolinha de status; hover revela o nome.
    {
        std::wstring label; Color dot;
        if(!g_online||g_server==L"offline"){ label=L"Offline"; dot=Color(255,231,76,60); }
        else if(g_server==L"maintenance"){ label=L"Manutenção"; dot=Color(255,241,196,15); }
        else if(g_server==L"online"){ label=L"Online"; dot=Color(255,46,204,113); }
        else { label=L"Verificando..."; dot=Color(255,170,170,170); }
        int cx=724, cy=646; if(g_hasUpdate||g_busy) cx=574;
        g_dotRect={cx-16,cy-16,cx+16,cy+16};
        SolidBrush glow(Color(90,dot.GetR(),dot.GetG(),dot.GetB())); g.FillEllipse(&glow,cx-16,cy-16,32,32);
        SolidBrush db(dot); g.FillEllipse(&db,cx-11,cy-11,22,22);
        Pen dp(Color(220,255,240,200),1.6f); g.DrawEllipse(&dp,cx-11,cy-11,22,22);
        if(g_dotHover){
            RectF tip((REAL)cx-260,(REAL)cy-58,250,36);
            SolidBrush tb(Color(242,16,28,58)); g.FillRectangle(&tb,tip);
            Pen tp(Color(255,201,162,75),1.2f); g.DrawRectangle(&tp,tip.X,tip.Y,tip.Width,tip.Height);
            DrawTextW(g,L"Servidor: "+label,RectF(tip.X,tip.Y+6,tip.Width,26),18,Color(255,255,240,214),true,true);
        }
    }
    g_btns.push_back({ID_VERIFY,{108,714,432,782},L"",!g_busy,false,true});
    g_btns.push_back({ID_CONFIG,{448,714,792,782},L"",true,false,true});
    g_btns.push_back({ID_PLAY,{88,794,794,918},L"",
        !g_busy&&g_verified&&!g_hasUpdate&&g_online&&g_server==L"online",true,true});
    {
        RectF strip(150,928,580,40);
        SolidBrush sb(Color(205,12,22,48)); g.FillRectangle(&sb,strip);
        Pen sp(Color(180,201,162,75),1.2f); g.DrawRectangle(&sp,strip.X,strip.Y,strip.Width,strip.Height);
        std::wstring line=g_status; if(!g_detail.empty()) line+=L" — "+g_detail;
        DrawTextW(g,line,RectF(166,937,548,26),17,Color(255,255,236,200),true);
    }
    if(g_showConfig){
        RectF cfg(250,190,560,470);
        SolidBrush cb(Color(246,14,26,54)); g.FillRectangle(&cb,cfg);
        Pen cp(Color(255,201,162,75),2.0f); g.DrawRectangle(&cp,cfg.X,cfg.Y,cfg.Width,cfg.Height);
        DrawTextW(g,L"CONFIGURAÇÕES",RectF(280,216,500,38),25,Color(255,255,214,120),true,true);
        std::wstring inst=InstalledVersion();
        DrawTextW(g,L"Pasta do jogo:\n"+g_dir+L"\n\nVersão instalada: "+(inst.empty()?std::wstring(L"—"):inst)+
                    L"\nVersão do servidor: "+(g_man.version.empty()?std::wstring(L"..."):g_man.version)+
                    L"\nStatus do servidor: "+(g_server==L"online"?std::wstring(L"Online"):
                        g_server==L"maintenance"?std::wstring(L"Manutenção"):
                        g_server==L"offline"?std::wstring(L"Offline"):std::wstring(L"Verificando...")),
                  RectF(295,278,470,180),19,Color(255,240,230,208));
        g_btns.push_back({ID_CFG_FOLDER,{295,478,765,528},L"ABRIR PASTA DO JOGO",true,false,false});
        g_btns.push_back({ID_WIKI,{295,544,520,594},L"WIKI OFICIAL",true,false,false});
        g_btns.push_back({ID_CFG_CLOSE,{540,544,765,594},L"FECHAR",true,true,false});
    }
#else
    RectF panel(90,156,W-180,356); DrawPanel(g,panel,228);
    if(g_step==0){
        DrawTextW(g,L"Bem-vindo ao instalador do Adventure of Liberty!",RectF(130,176,W-260,40),23,Color(255,255,214,120),true,true);
        DrawTextW(g,L"Este assistente vai baixar o jogo completo e o launcher oficial para o seu computador.\n\n"
                    L"• Download inteligente: baixa somente os arquivos necessários\n"
                    L"• Verificação automática de integridade ao final\n"
                    L"• Atualizações futuras pelo launcher, sem baixar tudo de novo\n\n"
                    L"Clique em AVANÇAR para escolher a pasta de instalação.",
                  RectF(150,232,W-300,220),16.5f,Color(255,240,230,208));
        g_btns.push_back({ID_NEXT,{W-300,H-92,W-90,H-34},L"AVANÇAR  ▶",true,true});
    } else if(g_step==1){
        DrawTextW(g,L"Termos e privacidade",RectF(130,172,W-260,36),21,Color(255,255,214,120),true);
        DrawTextW(g,L"Para instalar, é necessário aceitar os Termos de Uso e a Política de Privacidade do Adventure of Liberty (disponíveis no site oficial).\n\n"
                    L"Somente o item marcado como obrigatório é exigido para instalar. Os demais são opcionais e podem ficar desmarcados — o jogo funciona igual.",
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
            DrawTextW(g,L"Documentos oficiais (clique para abrir cada um):",RectF(130,352,700,24),14,Color(255,255,226,160),true);
            for(int i=0;i<6;i++){
                int lx=130+(i%3)*300, ly=380+(i/3)*34;
                RECT lr={lx,ly,lx+290,ly+30}; g_newsRects.push_back(lr);
                g_legal.push_back({legal[i][0],legal[i][1]});
                DrawTextW(g,std::wstring(L"▸ ")+legal[i][0],RectF((REAL)lx,(REAL)ly,290,28),14.5f,Color(255,140,210,255));
            }
        }
        g_btns.push_back({ID_BACK,{90,H-92,270,H-34},L"◀  VOLTAR",!g_busy,false});
        g_btns.push_back({ID_NEXT,{W-340,H-92,W-90,H-34},L"AVANÇAR  ▶",!g_busy,true});
    } else if(g_step==2){
        DrawTextW(g,L"Onde você quer instalar o jogo?",RectF(130,172,W-260,36),21,Color(255,255,214,120),true);
        DrawTextW(g,L"Pasta de instalação (o jogo e o launcher ficarão aqui):",RectF(130,222,W-260,26),15,Color(255,240,230,208));
        // campo de texto e checks sao controles reais, posicionados em LayoutControls()
        g_btns.push_back({ID_BROWSE,{786,254,936,292},L"PROCURAR...",!g_busy,false,false});
        DrawTextW(g,g_status,RectF(130,392,W-260,28),14.5f,Color(255,255,226,160),true);
        DrawTextW(g,g_detail,RectF(130,420,W-260,44),13.5f,Color(255,226,214,190));
        g_btns.push_back({ID_BACK,{90,H-92,270,H-34},L"◀  VOLTAR",!g_busy,false});
        g_btns.push_back({ID_NEXT,{W-340,H-92,W-90,H-34},L"INSTALAR  ▶",!g_busy,true});
    } else if(g_step==3){
        DrawTextW(g,L"Instalando o Adventure of Liberty...",RectF(130,190,W-260,40),22,Color(255,255,214,120),true,true);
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
        g_btns.push_back({ID_CANCEL,{W/2-110,H-92,W/2+110,H-34},L"CANCELAR",true,false});
    } else {
        DrawTextW(g,L"⚔  Obrigado por baixar o Adventure of Liberty!  ⚔",RectF(110,186,W-220,42),23,Color(255,255,214,120),true,true);
        DrawTextW(g,L"A instalação foi concluída e verificada com sucesso.\n"
                    L"O launcher mantém seu jogo sempre atualizado, baixando só o que mudar.\n\n"
                    L"Nos vemos em Liberty, aventureiro!",
                  RectF(150,248,W-300,120),16.5f,Color(255,240,230,208),false,true);
        g_btns.push_back({ID_NEXT,{W-320,H-92,W-90,H-34},L"CONCLUIR",true,true});
    }
#endif
    for(auto& b:g_btns) DrawBtn(g,b);
    BitBlt(hdc,0,0,W,H,mem,0,0,SRCCOPY);
    SelectObject(mem,old); DeleteObject(bmp); DeleteDC(mem);
    EndPaint(hwnd,&ps);
}

#ifdef AOL_SETUP
static HWND g_chkShortcut=nullptr,g_chkOpen=nullptr,g_btnBrowse=nullptr;
static HWND g_chkTerms=nullptr,g_chkNews=nullptr,g_chkData=nullptr;
static void LayoutControls(HWND hwnd){
    bool show=(g_step==2);
    int cmd=show?SW_SHOW:SW_HIDE;
    int lcmd=(g_step==1)?SW_SHOW:SW_HIDE;
    if(g_chkTerms){ ShowWindow(g_chkTerms,lcmd); MoveWindow(g_chkTerms,130,316,760,28,TRUE); }
    if(g_chkNews){ ShowWindow(g_chkNews,lcmd); MoveWindow(g_chkNews,130,452,760,28,TRUE); }
    if(g_chkData){ ShowWindow(g_chkData,lcmd); MoveWindow(g_chkData,130,480,760,28,TRUE); }
    if(g_editPath){ ShowWindow(g_editPath,cmd); MoveWindow(g_editPath,130,254,640,34,TRUE); }
    if(g_btnBrowse){ ShowWindow(g_btnBrowse,SW_HIDE); MoveWindow(g_btnBrowse,786,254,150,34,TRUE); }
    if(g_chkShortcut){ ShowWindow(g_chkShortcut,cmd); MoveWindow(g_chkShortcut,130,308,520,28,TRUE); }
    if(g_chkOpen){ ShowWindow(g_chkOpen,cmd); MoveWindow(g_chkOpen,130,342,520,28,TRUE); }
    (void)hwnd;
}
#endif


#ifndef AOL_SETUP
static void ApplyArtRegion(HWND hwnd){
    if(!g_bg) return; RECT rc; GetClientRect(hwnd,&rc);
    double sc=std::min(rc.right/1536.0,rc.bottom/1024.0);
    double ox=(rc.right-1536*sc)/2, oy=(rc.bottom-1024*sc)/2;
    BitmapData bd; Rect all(0,0,(INT)g_bg->GetWidth(),(INT)g_bg->GetHeight());
    if(g_bg->LockBits(&all,ImageLockModeRead,PixelFormat32bppARGB,&bd)!=Ok) return;
    HRGN rgn=CreateRectRgn(0,0,0,0);
    for(int y=0;y<1024;y+=3){
        const uint32_t* row=(const uint32_t*)((const uint8_t*)bd.Scan0+(size_t)y*bd.Stride);
        int x=0;
        while(x<1536){
            while(x<1536&&((row[x]>>24)&0xff)<110) x++;
            int x0=x;
            while(x<1536&&((row[x]>>24)&0xff)>=110) x++;
            if(x>x0){
                HRGN part=CreateRectRgn((int)(ox+x0*sc),(int)(oy+y*sc),(int)(ox+x*sc)+1,(int)(oy+(y+3)*sc)+1);
                CombineRgn(rgn,rgn,part,RGN_OR); DeleteObject(part);
            }
        }
    }
    g_bg->UnlockBits(&bd);
    SetWindowRgn(hwnd,rgn,TRUE);
}
#endif
static LRESULT CALLBACK WndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:{
#ifdef AOL_SETUP
        g_editPath=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",g_dir.c_str(),
            WS_CHILD|ES_AUTOHSCROLL,130,254,640,34,hwnd,nullptr,nullptr,nullptr);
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
        SendMessageW(g_chkShortcut,BM_SETCHECK,BST_CHECKED,0);
        SendMessageW(g_chkOpen,BM_SETCHECK,BST_CHECKED,0);
        HFONT f=CreateFontW(19,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        SendMessageW(g_editPath,WM_SETFONT,(WPARAM)f,TRUE);
        SendMessageW(g_btnBrowse,WM_SETFONT,(WPARAM)f,TRUE);
        SendMessageW(g_chkShortcut,WM_SETFONT,(WPARAM)f,TRUE);
        SendMessageW(g_chkOpen,WM_SETFONT,(WPARAM)f,TRUE);
        SendMessageW(g_chkTerms,WM_SETFONT,(WPARAM)f,TRUE);
        SendMessageW(g_chkNews,WM_SETFONT,(WPARAM)f,TRUE);
        SendMessageW(g_chkData,WM_SETFONT,(WPARAM)f,TRUE);
        SetStatus(L"Pronto para instalar.",L"Espaço necessário: cerca de 450 MB. O download baixa só o que faltar.",-1);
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
    case WM_SIZE: ApplyArtRegion(hwnd); InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case WM_GETMINMAXINFO:{ MINMAXINFO* mm=(MINMAXINFO*)lp; mm->ptMinTrackSize={900,600}; return 0; }
    case WM_SIZING:{ RECT* r=(RECT*)lp; int w=r->right-r->left; int h=(int)(w*1024.0/1536.0);
        if(wp==WMSZ_TOP||wp==WMSZ_TOPLEFT||wp==WMSZ_TOPRIGHT) r->top=r->bottom-h; else r->bottom=r->top+h;
        return TRUE; }
    case WM_NCHITTEST:{ POINT pt={LOWORD(lp),HIWORD(lp)}; RECT rc; GetWindowRect(hwnd,&rc);
        const int e=12; bool l=pt.x<rc.left+e,r=pt.x>=rc.right-e,t=pt.y<rc.top+e,b=pt.y>=rc.bottom-e;
        if(t&&l)return HTTOPLEFT; if(t&&r)return HTTOPRIGHT; if(b&&l)return HTBOTTOMLEFT; if(b&&r)return HTBOTTOMRIGHT;
        if(l)return HTLEFT; if(r)return HTRIGHT; if(t)return HTTOP; if(b)return HTBOTTOM;
        return HTCLIENT; }
#endif
    case WM_PAINT: Paint(hwnd); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE:{
        POINT pt={LOWORD(lp),HIWORD(lp)};
#ifndef AOL_SETUP
        pt={(LONG)((pt.x-g_ox)/g_scale),(LONG)((pt.y-g_oy)/g_scale)};
#endif
        int hov=0;
        for(auto& b:g_btns) if(PtInRect(&b.rc,pt)&&b.enabled) hov=b.id;
        if(hov!=g_hoverBtn){ g_hoverBtn=hov; InvalidateRect(hwnd,nullptr,FALSE); }
        bool link=false; for(auto& r:g_newsRects) if(PtInRect(&r,pt)) link=true;
        bool dh=PtInRect(&g_dotRect,pt)!=0;
        if(dh!=g_dotHover){ g_dotHover=dh; InvalidateRect(hwnd,nullptr,FALSE); }
        SetCursor(LoadCursorW(nullptr,(hov||link)?IDC_HAND:IDC_ARROW));
        return 0; }
    case WM_LBUTTONDOWN:{
        POINT pt={LOWORD(lp),HIWORD(lp)};
#ifndef AOL_SETUP
        POINT raw=pt; pt={(LONG)((pt.x-g_ox)/g_scale),(LONG)((pt.y-g_oy)/g_scale)}; (void)raw;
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
            case ID_CANCEL: g_cancel=true; SetStatus(L"Cancelando...",L"",-1); break;
            case ID_VERIFY: if(!g_busy) CloseHandle(CreateThread(nullptr,0,ThreadVerify,nullptr,0,nullptr)); break;
            case ID_UPDATE: if(!g_busy) CloseHandle(CreateThread(nullptr,0,ThreadUpdate,nullptr,0,nullptr)); break;
            case ID_PLAY:{
                std::wstring exe=g_dir+L"\\"+(g_man.exe.empty()?std::wstring(L"Adventure Of Liberty.exe"):g_man.exe);
                if(FileExists(exe)) ShellExecuteW(hwnd,L"open",exe.c_str(),nullptr,g_dir.c_str(),SW_SHOWNORMAL);
                else MessageBoxW(hwnd,L"Executável do jogo não encontrado. Clique em VERIFICAR.",L"Adventure of Liberty",MB_OK|MB_ICONWARNING);
                break; }
#ifdef AOL_SETUP
            case ID_BROWSE:{
                BROWSEINFOW bi{}; bi.hwndOwner=hwnd; bi.lpszTitle=L"Escolha a pasta de instalação do Adventure of Liberty";
                bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
                LPITEMIDLIST pidl=SHBrowseForFolderW(&bi);
                if(pidl){ wchar_t path[MAX_PATH]; if(SHGetPathFromIDListW(pidl,path)){
                    std::wstring pp=path;
                    if(pp.find(L"Adventure of Liberty")==std::wstring::npos) pp+=L"\\Adventure of Liberty";
                    SetWindowTextW(g_editPath,pp.c_str()); g_dir=pp;
                } CoTaskMemFree(pidl); }
                break; }
            case ID_BACK: if(g_step>0) g_step--; LayoutControls(hwnd); InvalidateRect(hwnd,nullptr,FALSE); break;
            case ID_NEXT:
                if(g_step==0){ g_step=1; LayoutControls(hwnd); }
                else if(g_step==1){
                    if(SendMessageW(g_chkTerms,BM_GETCHECK,0,0)!=BST_CHECKED){
                        MessageBoxW(hwnd,L"Para instalar, aceite os Termos de Uso e a Política de Privacidade. Os itens opcionais podem ficar desmarcados.",L"AOL Setup",MB_OK|MB_ICONINFORMATION);
                        break;
                    }
                    g_optNews=SendMessageW(g_chkNews,BM_GETCHECK,0,0)==BST_CHECKED;
                    g_optData=SendMessageW(g_chkData,BM_GETCHECK,0,0)==BST_CHECKED;
                    g_step=2; LayoutControls(hwnd);
                }
                else if(g_step==2){
                    wchar_t buf[MAX_PATH]; GetWindowTextW(g_editPath,buf,MAX_PATH);
                    g_dir=Trim(buf);
                    if(g_dir.empty()){ MessageBoxW(hwnd,L"Escolha uma pasta de instalação.",L"AOL Setup",MB_OK|MB_ICONWARNING); break; }
                    g_optShortcut=SendMessageW(g_chkShortcut,BM_GETCHECK,0,0)==BST_CHECKED;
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
            BROWSEINFOW bi{}; bi.hwndOwner=hwnd; bi.lpszTitle=L"Escolha a pasta de instalação do Adventure of Liberty";
            bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
            LPITEMIDLIST pidl=SHBrowseForFolderW(&bi);
            if(pidl){ wchar_t path[MAX_PATH]; if(SHGetPathFromIDListW(pidl,path)){
                std::wstring p=path;
                if(p.find(L"Adventure of Liberty")==std::wstring::npos) p+=L"\\Adventure of Liberty";
                SetWindowTextW(g_editPath,p.c_str()); g_dir=p;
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
    ULONG_PTR gdip; GdiplusStartupInput gsi; GdiplusStartup(&gdip,&gsi,nullptr);
    #ifdef AOL_SETUP
    g_bg=LoadResBitmap(201); g_logo=LoadResBitmap(202);
#else
    g_bg=LoadResBitmap(204); g_logo=nullptr; // arte oficial do launcher (com logo)
#endif
#ifdef AOL_SETUP
    wchar_t pf[MAX_PATH];
    if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_PROGRAM_FILES,nullptr,0,pf)))
        g_dir=std::wstring(pf)+L"\\Adventure of Liberty";
    else g_dir=L"C:\\Adventure of Liberty";
    const wchar_t* title=L"AOL Setup — Adventure of Liberty";
    int W=1100,H=680;
#else
    g_dir=ExeDir();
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
    SetLayeredWindowAttributes(g_hwnd,RGB(255,0,255),0,LWA_COLORKEY);
    ApplyArtRegion(g_hwnd);
#endif
    ShowWindow(g_hwnd,show); UpdateWindow(g_hwnd);
    MSG msg; while(GetMessageW(&msg,nullptr,0,0)>0){ TranslateMessage(&msg); DispatchMessageW(&msg); }
    GdiplusShutdown(gdip); CoUninitialize();
    return 0;
}

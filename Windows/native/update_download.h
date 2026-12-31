#pragma once
#include "update_version.h"
#include "third_party/picojson.h"
#include "third_party/miniz_tinfl.h"
#include <winhttp.h>
#include <bcrypt.h>
#include <array>
#include <atomic>
#include <algorithm>
#include <stdexcept>

namespace update {
constexpr wchar_t github[]=L"github.com";
constexpr wchar_t api[]=L"api.github.com";
constexpr char githubUrl[]="https://github.com";
#if defined(CATCURSOR_FULL) && !defined(CATCURSOR_UNIFIED_PACKAGE)
constexpr Edition installedEdition=Edition::Full;
#else
constexpr Edition installedEdition=Edition::Base;
#endif
struct ReleaseSource {
    const wchar_t* projectUrl;
    const wchar_t* apiPath;
    const char* releaseRoot;
    std::string_view executable;
    std::array<const char*,2> packages;

    const char* package(Edition edition) const {return packages[static_cast<unsigned>(edition)];}
};
inline constexpr ReleaseSource legacySource{
    L"https://github.com/ICLiuLi/CatCursor4Win",
    L"/repos/ICLiuLi/CatCursor4Win/releases?per_page=30&page=",
    "/ICLiuLi/CatCursor4Win/releases","CatCursor.exe",
    {"CatCursor-Windows-x64.zip","CatCursor-Windows-x64-Full.zip"}
};
inline constexpr ReleaseSource meowseSource{
    L"https://github.com/ICLiuLi/Meowse",
    L"/repos/ICLiuLi/Meowse/releases?per_page=30&page=",
    "/ICLiuLi/Meowse/releases","Meowse.exe",
    {"Meowse-Windows-x64.zip","Meowse-Windows-x64-Full.zip"}
};
#ifdef CATCURSOR_BRAND_MEOWSE
inline constexpr const ReleaseSource& currentSource=meowseSource;
#else
inline constexpr const ReleaseSource& currentSource=legacySource;
#endif
constexpr uint64_t maxPackageBytes=512ull*1024*1024;

class Internet {
    HINTERNET handle;
public:
    explicit Internet(HINTERNET value):handle(value){require(value!=nullptr);}
    ~Internet(){WinHttpCloseHandle(handle);}
    Internet(const Internet&)=delete;
    Internet& operator=(const Internet&)=delete;
    HINTERNET get() const {return handle;}
};

class Download {
    Internet session{WinHttpOpen(L"CatCursor-Updater",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0)};
    Internet connection;
    Internet request;
    bool notFound=false;
public:
    Download(const wchar_t* host,const std::wstring& path,bool json,bool allowNotFound=false):
        connection(WinHttpConnect(session.get(),host,INTERNET_DEFAULT_HTTPS_PORT,0)),
        request(WinHttpOpenRequest(connection.get(),L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE|WINHTTP_FLAG_REFRESH)){
        require(WinHttpSetTimeouts(request.get(),7000,7000,10000,10000)!=FALSE);
        DWORD redirects=WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
        require(WinHttpSetOption(request.get(),WINHTTP_OPTION_REDIRECT_POLICY,&redirects,sizeof(redirects))!=FALSE);
        const wchar_t* headers=json?L"Accept: application/vnd.github+json\r\n":WINHTTP_NO_ADDITIONAL_HEADERS;
        require(WinHttpSendRequest(request.get(),headers,json?DWORD(-1):0,
            WINHTTP_NO_REQUEST_DATA,0,0,0) && WinHttpReceiveResponse(request.get(),nullptr));
        DWORD status=0,size=sizeof(status);
        require(WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX));
        notFound=allowNotFound && status==404;
        require(status==200 || notFound);
    }
    bool missing() const {return notFound;}
    DWORD read(void* data,DWORD size){
        DWORD received=0;
        require(WinHttpReadData(request.get(),data,size,&received)!=FALSE);
        return received;
    }
    uint64_t packageLength() const {
        DWORD length=0,size=sizeof(length);
        require(WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_CONTENT_LENGTH|WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,&length,&size,WINHTTP_NO_HEADER_INDEX));
        require(length>=30 && length<=maxPackageBytes);
        return length;
    }
};

inline std::string readText(Download& request){
    std::array<char,32768> buffer{};
    std::string data;
    for(DWORD count;(count=request.read(buffer.data(),DWORD(buffer.size())))!=0;){
        data.append(buffer.data(),count);
        require(data.size()<=4*1024*1024);
    }
    return data;
}

inline std::wstring wide(const std::string& input){
    if(input.empty())return {};
    int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,input.data(),int(input.size()),nullptr,0);
    require(count>0);
    std::wstring result(count,L'\0');
    require(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,input.data(),int(input.size()),result.data(),count)==count);
    return result;
}

inline bool parseVersion(const std::string& tag,Version& version){
    size_t at=tag.empty() || tag[0]!='v'?0:1;
    for(size_t part=0;part<version.size();++part){
        const size_t first=at;
        unsigned n=0;
        while(at<tag.size() && tag[at]>='0' && tag[at]<='9'){
            n=n*10+unsigned(tag[at++]-'0');
            if(n>65535)return false;
        }
        if(at==first)return false;
        version[part]=n;
        if(part+1<version.size() && (at==tag.size() || tag[at++]!='.'))return false;
    }
    return at==tag.size();
}

inline std::wstring versionText(const Version& v){
    return L"v"+std::to_wstring(v[0])+L"."+std::to_wstring(v[1])+L"."+std::to_wstring(v[2]);
}

struct Release {
    Version version{};
    std::string tag,notes,path,digest;
    uint64_t bytes=0;
    const ReleaseSource* source=&currentSource;
};

inline std::string packagePath(const ReleaseSource& source,const std::string& tag,Edition edition){
    return std::string(source.releaseRoot)+"/download/"+tag+"/"+source.package(edition);
}

inline bool validDigest(std::string_view digest){
    return digest.size()==71 && digest.substr(0,7)=="sha256:" &&
        digest.find_first_not_of("0123456789abcdef",7)==std::string_view::npos;
}

inline void sortReleases(std::vector<Release>& releases){
    std::sort(releases.begin(),releases.end(),[](const auto& a,const auto& b){return a.version>b.version;});
}

inline std::string field(const picojson::value& object,const char* key){
    if(!object.is<picojson::object>())return {};
    const auto& item=object.get(key);
    return item.is<std::string>()?item.get<std::string>():std::string{};
}

inline void appendApiReleases(const picojson::array& entries,const ReleaseSource& source,
                              const Version& current,Edition edition,std::vector<Release>& result){
    for(const auto& entry:entries){
        if(!entry.is<picojson::object>())continue;
        if(entry.get("draft").evaluate_as_boolean() || entry.get("prerelease").evaluate_as_boolean())continue;
        Release release;
        release.source=&source;
        release.tag=field(entry,"tag_name");
        if(!parseVersion(release.tag,release.version) || release.version<current)continue;
        release.notes=field(entry,"body");
        const auto& assets=entry.get("assets");
        if(!assets.is<picojson::array>())continue;
        const auto path=packagePath(source,release.tag,edition);
        for(const auto& asset:assets.get<picojson::array>()){
            if(field(asset,"name")!=source.package(edition) || field(asset,"state")!="uploaded")continue;
            if(field(asset,"browser_download_url")!=githubUrl+path)continue;
            const auto& size=asset.get("size");
            if(!size.is<double>() || size.get<double>()<30 || size.get<double>()>double(maxPackageBytes))continue;
            release.path=path;
            release.bytes=uint64_t(size.get<double>());
            release.digest=field(asset,"digest");
            result.push_back(std::move(release));
            break;
        }
    }
}

inline std::vector<Release> apiReleases(const ReleaseSource& source,const Version& current,
                                       const std::atomic<bool>& cancelled,Edition edition,bool optional=false){
    std::vector<Release> result;
    for(unsigned page=1;page<=20;++page){
        require(!cancelled);
        Download request(api,source.apiPath+std::to_wstring(page),true,optional && page==1);
        if(request.missing())return {};
        const auto data=readText(request);
        picojson::value json;
        require(picojson::parse(json,data).empty() && json.is<picojson::array>());
        const auto& entries=json.get<picojson::array>();
        appendApiReleases(entries,source,current,edition,result);
        if(entries.size()<30){
            sortReleases(result);
            return result;
        }
    }
    throw std::runtime_error("Too many release pages");
}

class Sha256 {
    BCRYPT_ALG_HANDLE algorithm=nullptr;
    BCRYPT_HASH_HANDLE hash=nullptr;
public:
    Sha256(){
        require(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0);
        if(BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0)<0){
            BCryptCloseAlgorithmProvider(algorithm,0);
            require(false);
        }
    }
    ~Sha256(){BCryptDestroyHash(hash);BCryptCloseAlgorithmProvider(algorithm,0);}
    void add(unsigned char* bytes,DWORD size){require(BCryptHashData(hash,bytes,size,0)>=0);}
    std::string finish(){
        unsigned char digest[32]{};
        require(BCryptFinishHash(hash,digest,sizeof(digest),0)>=0);
        std::string result="sha256:";
        const char hex[]="0123456789abcdef";
        for(auto byte:digest){result+=hex[byte>>4];result+=hex[byte&15];}
        return result;
    }
};

inline unsigned little16(const unsigned char* b){return unsigned(b[0])|(unsigned(b[1])<<8);}
inline uint32_t little32(const unsigned char* b){return little16(b)|(uint32_t(little16(b+2))<<16);}

inline void writeAll(HANDLE file,const unsigned char* data,DWORD size){
    DWORD written=0;
    require(WriteFile(file,data,size,&written,nullptr) && written==size);
}

inline bool launchInstaller(const std::wstring& target,const std::wstring& stage,HANDLE guard,
                            const InstallOptions& options){
    std::wstring installer;
    try{
        const HRSRC resource=FindResourceW(nullptr,MAKEINTRESOURCEW(105),RT_RCDATA);
        require(resource!=nullptr);
        const DWORD bytes=SizeofResource(nullptr,resource);
        const void* data=LockResource(LoadResource(nullptr,resource));
        require(data && bytes);
        wchar_t temp[MAX_PATH]{};
        const DWORD size=GetTempPathW(MAX_PATH,temp);
        require(size && size<MAX_PATH);
        const auto path=std::wstring(temp)+L"CatCursor-update-"+std::to_wstring(GetCurrentProcessId())+
            L"-"+std::to_wstring(GetTickCount64())+L".exe";
        {
            Handle file(CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
            require(bool(file));
            installer=path;
            writeAll(file.get(),static_cast<const unsigned char*>(data),bytes);
        }
        auto duplicate=[](HANDLE handle,DWORD access){
            HANDLE inherited=nullptr;
            require(DuplicateHandle(GetCurrentProcess(),handle,GetCurrentProcess(),&inherited,access,TRUE,0)!=FALSE);
            return inherited;
        };
        SECURITY_ATTRIBUTES inheritance{sizeof(inheritance),nullptr,TRUE};
        Handle mainProcess(duplicate(GetCurrentProcess(),SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION)),
               guardProcess(guard?duplicate(guard,SYNCHRONIZE):CreateEventW(&inheritance,TRUE,TRUE,nullptr));
        require(bool(guardProcess));
        HANDLE handles[]={mainProcess.get(),guardProcess.get()};
        PROCESS_INFORMATION child{};
        auto args=L" "+quote(target)+L" "+quote(stage)+L" "+handleText(handles[0])+L" "+handleText(handles[1]);
        auto add=[&](const wchar_t* option){args+=L" ";args+=option;};
        if(options.local)add(localFlag);
        if(options.create)add(createFlag);
        if(options.rename)add(renameFlag);
        if(options.enableStartup)add(startupFlag);
        if(options.remember)add(rememberFlag);
        if(options.lowFps)add(options.lowFps==30?lowPower30Flag:lowPowerFlag);
        require(launchWithHandles(installer,args,handles,2,child));
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        return true;
    }catch(...){
        if(!installer.empty())DeleteFileW(installer.c_str());
        return false;
    }
}

// The official ZIP puts the executable for its release source first. The ZIP is never written to disk.
template<class Reader>
inline void unpack(Reader& request,const Release& release,const std::wstring& destination,std::wstring& stage,
                   const std::atomic<bool>& cancelled,std::atomic<unsigned>& percent){
    require(validDigest(release.digest) && release.bytes>=30 && release.bytes<=maxPackageBytes);
    Sha256 hash;
    uint64_t received=0;
    auto read=[&](unsigned char* data,DWORD count){
        require(!cancelled);
        DWORD actual=request.read(data,count);
        hash.add(data,actual);
        received+=actual;
        require(received<=release.bytes);
        percent.store(unsigned(received*100/release.bytes));
        return actual;
    };
    auto exact=[&](unsigned char* data,DWORD count){
        while(count){
            DWORD got=read(data,count);
            require(got>0);
            data+=got;count-=got;
        }
    };

    std::array<unsigned char,32768> input{};
    exact(input.data(),30);
    require(little32(input.data())==0x04034b50);
    const unsigned flags=little16(input.data()+6),method=little16(input.data()+8);
    uint32_t remaining=little32(input.data()+18),expected=little32(input.data()+22);
    const unsigned name=little16(input.data()+26),extra=little16(input.data()+28);
    require(!(flags&9) && (method==0 || method==8) && remaining && expected &&
            expected<=maxPackageBytes && uint64_t(remaining)+30+name+extra<=release.bytes);
    const auto executable=release.source->executable;
    require(name==executable.size() && extra<=input.size());
    exact(input.data(),name);
    require(std::string_view(reinterpret_cast<char*>(input.data()),name)==executable);
    exact(input.data(),extra);

    Handle output(CreateFileW(destination.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
    require(bool(output));
    stage=destination;
    uint64_t total=0;
    if(method==0){
        require(remaining==expected);
        while(remaining){
            DWORD count=std::min(remaining,uint32_t(input.size()));
            exact(input.data(),count);
            writeAll(output.get(),input.data(),count);
            remaining-=count;total+=count;
        }
    }else{
        tinfl_decompressor inflater{};
        tinfl_init(&inflater);
        std::array<unsigned char,TINFL_LZ_DICT_SIZE> dictionary{};
        size_t position=0,available=0,out=0;
        for(;;){
            require(!cancelled);
            if(position==available && remaining){
                available=std::min(remaining,uint32_t(input.size()));
                exact(input.data(),DWORD(available));
                remaining-=DWORD(available);position=0;
            }
            size_t consumed=available-position,produced=dictionary.size()-out;
            const auto status=tinfl_decompress(&inflater,input.data()+position,&consumed,dictionary.data(),
                dictionary.data()+out,&produced,remaining?TINFL_FLAG_HAS_MORE_INPUT:0);
            position+=consumed;total+=produced;
            require(status>=0 && total<=expected);
            if(produced)writeAll(output.get(),dictionary.data()+out,DWORD(produced));
            out=(out+produced)%dictionary.size();
            if(status==TINFL_STATUS_DONE){require(!remaining && position==available);break;}
            require(consumed || produced);
        }
    }
    require(total==expected);
    while(read(input.data(),DWORD(input.size()))){}
    require(!cancelled && received==release.bytes && hash.finish()==release.digest && FlushFileBuffers(output.get()));
}
}

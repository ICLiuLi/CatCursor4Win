#define NOMINMAX
#include "update_release_pages.h"
#include <fstream>
#include <iostream>

using namespace update;

void expect(bool yes,const char* message){
    if(!yes)throw std::runtime_error(message);
}

std::wstring readArgumentDirectory(const wchar_t* root,const wchar_t* path){
    return std::wstring(root)+L"\\"+path;
}

void checkFeedSelection(){
    const Version installed{1,5,0};
    const Version latest{1,5,1};
    const std::atomic<bool> cancelled{false};
    int legacyCalls=0;
    auto select=[&](const ReleaseSource& active,Version successor,bool missing,bool broken){
        return selectReleases(active,installed,cancelled,[&](const ReleaseSource& source,bool optional){
            if(&source==&meowseSource){
                if(broken)throw std::runtime_error("Temporary error");
                if(missing)return std::vector<Release>{};
                Release release;
                release.version=successor;release.source=&meowseSource;
                return std::vector<Release>{release};
            }
            ++legacyCalls;
            expect(!optional,"legacy is the required fallback");
            Release release;
            release.version=installed;release.source=&legacySource;
            return std::vector<Release>{release};
        });
    };
    auto result=select(legacySource,latest,false,false);
    expect(result.size()==1 && result.front().source==&meowseSource &&
        result.front().version==latest && legacyCalls==0,"jump directly to newest Meowse release");
    for(auto variant:{0,1,2}){
        result=select(legacySource,installed,variant==1,variant==2);
        expect(result.size()==1 && result.front().source==&legacySource,"legacy fallback");
    }
    result=select(meowseSource,latest,true,false);
    expect(result.empty() && legacyCalls==3,"Meowse exclusively checks the successor");
}

void checkMetadata(){
    const std::string metadata=R"([{"tag_name":"v2.4.1","body":"Meowse","assets":[
       {"name":"Meowse-Windows-x64.zip","state":"uploaded","size":100,
        "browser_download_url":"https://github.com/ICLiuLi/Meowse/releases/download/v2.4.1/Meowse-Windows-x64.zip"},
       {"name":"Meowse-Windows-x64-Full.zip","state":"uploaded","size":200,
        "browser_download_url":"https://github.com/ICLiuLi/Meowse/releases/download/v2.4.1/Meowse-Windows-x64-Full.zip"}]},
       {"tag_name":"v2.5.0","prerelease":true,"assets":[
       {"name":"Meowse-Windows-x64.zip","state":"uploaded","size":100,
        "browser_download_url":"https://github.com/ICLiuLi/Meowse/releases/download/v2.5.0/Meowse-Windows-x64.zip"}]}])";
    picojson::value json;
    expect(picojson::parse(json,metadata).empty(),"parse release metadata");
    for(auto edition:{Edition::Base,Edition::Full}){
        std::vector<Release> found;
        const Version installed{1,5,0};
        appendApiReleases(json.get<picojson::array>(),legacySource,installed,edition,found);
        expect(found.empty(),"legacy cannot consume new source URLs");
        appendApiReleases(json.get<picojson::array>(),meowseSource,installed,edition,found);
        expect(found.size()==1 && found.front().source==&meowseSource &&
            found.front().version==Version{2,4,1} && found.front().path==packagePath(meowseSource,"v2.4.1",edition),
            "matching released edition");
        found.clear();
        appendReleasePage("<section id=\"release-v2.4.1\"><div data-test-selector=\"body-content\">New</div>"
            "</section><div class=\"paginate-container\"></div></rails-partial>",meowseSource,installed,found,edition);
        expect(found.size()==1 && found.front().path==packagePath(meowseSource,"v2.4.1",edition) &&
            found.front().source==&meowseSource,"HTML fallback retains the successor source");
        const std::string digest="sha256:"+std::string(64,'a');
        expect(releasePageDigest("<li class=\"asset\"><a href=\""+found.front().path+
            "\"></a><clipboard-copy value=\""+digest+"\"></clipboard-copy></li>",found.front().path)==digest,
            "read digest from successor asset row");
    }
}

struct ZipReader {
    std::ifstream input;
    explicit ZipReader(const std::wstring& path):input(path.c_str(),std::ios::binary){}
    DWORD read(void* buffer,DWORD bytes){
        input.read(static_cast<char*>(buffer),bytes);
        return DWORD(input.gcount());
    }
};

void checkArchive(const wchar_t* root,const wchar_t* name,const wchar_t* digestFile,const ReleaseSource& source){
    const auto path=readArgumentDirectory(root,name);
    ZipReader reader(path);
    Release release;
    release.source=&source;
    reader.input.seekg(0,std::ios::end);
    release.bytes=uint64_t(reader.input.tellg());
    reader.input.seekg(0);
    const auto digestPath=readArgumentDirectory(root,digestFile);
    std::ifstream hash(digestPath.c_str());
    hash>>release.digest;
    const auto destination=readArgumentDirectory(root,L"verified-stage.exe");
    DeleteFileW(destination.c_str());
    std::atomic<bool> cancelled{false};
    std::atomic<unsigned> percent{0};
    std::wstring stage;
    unpack(reader,release,destination,stage,cancelled,percent);
    expect(stage==destination && percent==100,"checked package fully");
    {
        std::ifstream executable(destination.c_str(),std::ios::binary);
        std::string bytes;
        executable>>bytes;
        expect(bytes=="packaging-fixture","correct executable extracted");
    }
    DeleteFileW(destination.c_str());

    for(int check=0;check<3;++check){
        ZipReader invalid(path);
        auto candidate=release;
        if(check==0)candidate.source=&source==&legacySource?&meowseSource:&legacySource;
        if(check==1)candidate.digest="sha256:"+std::string(64,'0');
        cancelled=check==2;
        stage.clear();
        bool rejected=false;
        try{unpack(invalid,candidate,destination,stage,cancelled,percent);}
        catch(const std::runtime_error&){rejected=true;}
        expect(rejected,"reject wrong entry name, failed digest, or cancelled extraction");
        if(!stage.empty())expect(DeleteFileW(stage.c_str())!=FALSE,"remove rejected staging file");
        expect(GetFileAttributesW(destination.c_str())==INVALID_FILE_ATTRIBUTES,"no rejected executable remains");
    }
}

int wmain(int argc,wchar_t** argv){
    try{
        const std::wstring_view command=argc>=2?argv[1]:L"";
        if(argc==4 && (command==L"--full-package"||command==L"--unified-package")){
            const bool full=command==L"--full-package";
            checkFeedSelection();
            checkMetadata();
            const auto edition=full?Edition::Full:Edition::Base;
            const auto name=wide(meowseSource.package(edition));
            const auto path=readArgumentDirectory(argv[2],name.c_str());
            ZipReader reader(path);
            reader.input.seekg(0,std::ios::end);
            Release release;
            release.source=&meowseSource;
            release.bytes=uint64_t(reader.input.tellg());
            reader.input.seekg(0);
            release.digest="sha256:"+std::string(argv[3],argv[3]+wcslen(argv[3]));
            const auto output=readArgumentDirectory(argv[2],L"full-package-stage.exe");
            std::atomic<bool> cancelled{false};
            std::atomic<unsigned> percent{0};
            std::wstring stage;
            unpack(reader,release,output,stage,cancelled,percent);
            auto product=readProduct(stage);
            expect(product.recognized && product.meowse && product.edition==edition && percent==100,"Meowse package product");
            expect(DeleteFileW(stage.c_str()),"clean verified output");
            std::cout<<"PASS release metadata, repository selection and Windows package verification\n";
            return 0;
        }
        expect(argc==2,"pass the fixture directory");
        checkFeedSelection();
        checkMetadata();
        checkArchive(argv[1],L"legacy.zip",L"legacy.sha256",legacySource);
        checkArchive(argv[1],L"meowse.zip",L"meowse.sha256",meowseSource);
        expect(meowseInstallPath(L"C:\\Cats At Home\\catcursor.exe")==L"C:\\Cats At Home\\Meowse.exe" &&
            meowseInstallPath(L"C:\\Cats At Home\\MyCat.exe").empty(),"rename only the stock filename");
        std::cout<<"Repository selection, package names, release metadata and ZIP extraction passed.\n";
        return 0;
    }catch(const std::exception& error){
        std::cerr<<error.what()<<"\n";
        return 1;
    }
}

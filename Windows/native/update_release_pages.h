#pragma once
#include "update_download.h"
#include <charconv>

namespace update {
inline std::string htmlEntity(std::string_view entity){
    if(entity=="amp")return "&";
    if(entity=="lt")return "<";
    if(entity=="gt")return ">";
    if(entity=="quot")return "\"";
    if(entity=="apos")return "'";
    if(entity=="nbsp")return " ";
    if(entity=="hellip")return "\xe2\x80\xa6";
    if(entity=="ndash")return "\xe2\x80\x93";
    if(entity=="mdash")return "\xe2\x80\x94";
    if(entity.empty() || entity.front()!='#')return {};

    entity.remove_prefix(1);
    const bool hex=!entity.empty() && (entity.front()=='x' || entity.front()=='X');
    if(hex)entity.remove_prefix(1);
    unsigned codepoint=0;
    const auto parsed=std::from_chars(entity.data(),entity.data()+entity.size(),codepoint,hex?16:10);
    if(parsed.ec!=std::errc{} || parsed.ptr!=entity.data()+entity.size() || !codepoint ||
       codepoint>0x10ffff || (codepoint>=0xd800 && codepoint<=0xdfff))return {};
    wchar_t chars[2]={wchar_t(codepoint),0};
    int count=1;
    if(codepoint>=0x10000){
        codepoint-=0x10000;
        chars[0]=wchar_t(0xd800+(codepoint>>10));
        chars[1]=wchar_t(0xdc00+(codepoint&0x3ff));
        count=2;
    }
    char utf8[4];
    const int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,chars,count,utf8,sizeof(utf8),nullptr,nullptr);
    return std::string(utf8,size);
}

// The release page serves sanitized Markdown as HTML. Render it as plain text for the dialog.
inline std::string releasePageNotes(std::string_view body){
    std::string notes;
    int divs=1;
    bool space=false,preformatted=false;
    auto newline=[&]{
        if(!notes.empty() && notes.back()!='\n')notes+='\n';
        space=false;
    };
    while(!body.empty()){
        if(body.front()=='<'){
            const auto end=body.find('>');
            require(end!=std::string_view::npos);
            const auto tag=body.substr(1,end-1);
            const auto name=tag.substr(0,tag.find_first_of(" \t\r\n"));
            if(name=="div")++divs;
            if(name=="/div" && --divs==0){
                if(!notes.empty() && notes.back()=='\n')notes.pop_back();
                return notes;
            }
            if(name=="pre"){
                newline();
                preformatted=true;
            }else if(name=="/pre"){
                preformatted=false;
                newline();
            }else if(name=="li"){
                newline();
                notes+="- ";
            }else if(name=="br" || name=="br/" || name=="/li" || name=="/p" || name=="/div" ||
                     name=="/tr" || (name.size()==3 && name.substr(0,2)=="/h")){
                newline();
            }
            body.remove_prefix(end+1);
            continue;
        }
        if(!preformatted && (body.front()==' ' || body.front()=='\t' || body.front()=='\r' || body.front()=='\n')){
            space=true;
            body.remove_prefix(1);
            continue;
        }
        if(space && !notes.empty() && notes.back()!='\n' && notes.back()!=' ')notes+=' ';
        space=false;
        if(body.front()=='&'){
            const auto end=body.substr(0,16).find(';');
            if(end!=std::string_view::npos){
                const auto entity=htmlEntity(body.substr(1,end-1));
                if(!entity.empty()){
                    notes+=entity;
                    body.remove_prefix(end+1);
                    continue;
                }
            }
        }
        notes+=body.front();
        body.remove_prefix(1);
    }
    throw std::runtime_error("Incomplete release notes");
}

inline bool appendReleasePage(std::string_view html,const ReleaseSource& source,const Version& current,
                              std::vector<Release>& result,Edition edition){
    constexpr std::string_view marker="<section id=\"release-";
    constexpr std::string_view notesMarker="data-test-selector=\"body-content\"";
    const auto pagination=html.find("<div class=\"paginate-container");
    if(pagination==std::string_view::npos){
        require(html.find(">There aren’t any releases here</h2>")!=std::string_view::npos);
        return false;
    }
    auto list=html.substr(0,pagination);
    size_t start=list.find(marker);
    require(start!=std::string_view::npos);
    while(start!=std::string_view::npos){
        list.remove_prefix(start+marker.size());
        const auto tagEnd=list.find('"');
        const auto sectionEnd=list.find("</section>");
        require(tagEnd<sectionEnd && sectionEnd!=std::string_view::npos);
        const auto section=list.substr(tagEnd,sectionEnd-tagEnd);
        const auto notes=section.find(notesMarker);
        // GitHub labels prereleases even when their tag is numeric.
        Release release;
        release.source=&source;
        release.tag=list.substr(0,tagEnd);
        if(parseVersion(release.tag,release.version) && release.version>=current &&
           section.substr(0,notes).find(">Pre-release</span>")==std::string_view::npos){
            if(notes!=std::string_view::npos){
                const auto body=section.find('>',notes+notesMarker.size());
                require(body!=std::string_view::npos);
                release.notes=releasePageNotes(section.substr(body+1));
            }
            release.path=packagePath(source,release.tag,edition);
            result.push_back(std::move(release));
        }
        list.remove_prefix(sectionEnd+sizeof("</section>")-1);
        start=list.find(marker);
    }
    const auto end=html.find("</rails-partial>",pagination);
    require(end!=std::string_view::npos);
    return html.substr(pagination,end-pagination).find("rel=\"next\"")!=std::string_view::npos;
}

inline std::string webPackageDigest(const Release& release,bool allowMissing=false);

inline std::vector<Release> webReleases(const ReleaseSource& source,const Version& current,
                                       const std::atomic<bool>& cancelled,Edition edition,bool optional){
    std::vector<Release> result;
    for(unsigned page=1;page<=60;++page){
        require(!cancelled);
        Download request(github,wide(source.releaseRoot)+L"?page="+std::to_wstring(page),false,optional && page==1);
        if(request.missing())return {};
        if(!appendReleasePage(readText(request),source,current,result,edition)){
            sortReleases(result);
            for(auto& release:result){
                require(!cancelled);
                release.digest=webPackageDigest(release,true);
            }
            result.erase(std::remove_if(result.begin(),result.end(),
                [](const Release& release){return release.digest.empty();}),result.end());
            return result;
        }
    }
    throw std::runtime_error("Too many release pages");
}

inline std::vector<Release> sourceReleases(const ReleaseSource& source,const Version& current,
                                          const std::atomic<bool>& cancelled,Edition edition,bool optional=false){
    try{
        return apiReleases(source,current,cancelled,edition,optional);
    }catch(const std::runtime_error&){
        return webReleases(source,current,cancelled,edition,optional);
    }
}

// The last CatCursor builds can jump to any newer Windows release from Meowse.
template<class ReadSource>
inline std::vector<Release> selectReleases(const ReleaseSource& installed,const Version& current,
                                           const std::atomic<bool>& cancelled,ReadSource read){
    if(&installed==&legacySource){
        try{
            auto next=read(meowseSource,true);
            if(!next.empty() && next.front().version>current)return next;
        }catch(const std::runtime_error&){
            require(!cancelled);
        }
    }
    return read(installed,false);
}

inline std::vector<Release> releases(const Version& current,const std::atomic<bool>& cancelled,Edition edition){
    return selectReleases(currentSource,current,cancelled,[&](const ReleaseSource& source,bool optional){
        return sourceReleases(source,current,cancelled,edition,optional);
    });
}
inline std::string releasePageDigest(std::string_view html,const std::string& path,bool allowMissing=false){
    const auto link=html.find("<a href=\""+path+"\"");
    if(link==std::string_view::npos && allowMissing)return {};
    require(link!=std::string_view::npos);
    const auto item=html.rfind("<li ",link);
    const auto end=html.find("</li>",link);
    require(item!=std::string_view::npos && end!=std::string_view::npos &&
            html.find("</li>",item)==end);
    const auto row=html.substr(item,end-item);
    const auto copy=row.find("<clipboard-copy ");
    require(copy!=std::string_view::npos);
    const auto button=row.substr(copy,row.find('>',copy)-copy);
    constexpr std::string_view valueKey=" value=\"";
    const auto value=button.find(valueKey);
    require(value!=std::string_view::npos);
    const auto start=value+valueKey.size();
    const auto finish=button.find('"',start);
    require(finish!=std::string_view::npos);
    const auto digest=button.substr(start,finish-start);
    require(validDigest(digest));
    return std::string(digest);
}

inline std::string webPackageDigest(const Release& release,bool allowMissing){
    Download request(github,wide(std::string(release.source->releaseRoot)+"/expanded_assets/"+release.tag),false);
    return releasePageDigest(readText(request),release.path,allowMissing);
}
}

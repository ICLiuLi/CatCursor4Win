#pragma once
#include <string>
#include <vector>
#include <string_view>

namespace update {
// Release text can come from the API (Markdown) or the HTML fallback.
// Keep formatting local. No release content is passed as RTF or a clickable URL.
struct Notes {
    enum class Kind { body, version, heading, item };
    struct Span {long from,to;Kind kind;};
    std::wstring text;
    std::vector<Span> spans;
    void line(const std::wstring& value,Kind kind=Kind::body){
        if(value.empty())return;
        if(!text.empty())text+=L'\r';
        auto start=static_cast<long>(text.size());
        text+=value;
        spans.push_back({start,static_cast<long>(text.size()),kind});
    }
    static std::wstring clean(std::wstring s){
        auto first=s.find_first_not_of(L" \t\r");
        if(first==s.npos)return {};
        s=s.substr(first,s.find_last_not_of(L" \t\r")-first+1);
        for(const std::wstring marker:{L"**",L"__",L"`"}){
            for(size_t i=0;(i=s.find(marker,i))!=s.npos;){
                auto j=s.find(marker,i+marker.size());
                if(j==s.npos)break;
                s.erase(j,marker.size());s.erase(i,marker.size());i=j-marker.size();
            }
        }
        for(size_t i=0;(i=s.find(L"](",i))!=s.npos;){
            auto from=s.rfind(L'[',i),end=s.find(L')',i+2);
            if(from==s.npos||end==s.npos){i+=2;continue;}
            bool image=from&&s[from-1]==L'!';
            if(image)s.erase(from-1,end-from+2);
            else {s.erase(i,end-i+1);s.erase(from,1);}
            i=from;
        }
        return s;
    }
    void append(const std::wstring& version,const std::wstring& source){
        line(version,Kind::version);
        auto before=spans.size();
        size_t begin=0;
        while(begin<source.size()){
            auto end=source.find(L'\n',begin);
            auto s=clean(source.substr(begin,end-begin));
            begin=end==source.npos?source.size():end+1;
            if(s.empty()||s==L"---"||s==L"***")continue;
            if(s==L"### 这次更新"||s==L"更新内容"||s==L"### 更新内容")continue;
            if(s.front()==L'#'){
                auto p=s.find_first_not_of(L"# \t");
                if(p!=s.npos&&s.substr(p)!=version)line(s.substr(p),Kind::heading);
            }else if(s.size()>2&&s[1]==L' '&&std::wstring_view(L"-*+•").find(s[0])!=s.npos){
                line(L"•  "+s.substr(2),Kind::item);
            }else line(s);
        }
        if(spans.size()==before)line(L"这个版本没有附带更新说明。");
    }
};
}

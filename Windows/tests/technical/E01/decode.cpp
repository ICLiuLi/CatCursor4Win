#include <windows.h>
#include <psapi.h>
#include "model.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>

namespace fs=std::filesystem;
using Bytes=std::vector<unsigned char>;
using Key=tabby::Key;
using Breed=tabby::Breed;
using Source=std::span<const unsigned char>;
using Clock=std::chrono::steady_clock;
constexpr const char* names[]{"black","orange","silver","devon","longhair"};

static void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
static Bytes read(const fs::path& file){
    std::ifstream f(file,std::ios::binary);
    require(bool(f),"cannot open pose table");
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
static unsigned word(Source src,size_t at){
    require(at+4<=src.size(),"short header");
    uint32_t value;std::memcpy(&value,src.data()+at,4);return value;
}
static bool magic(Source src,const char* tag){return src.size()>=4&&!std::memcmp(src.data(),tag,4);}
static size_t privateBytes(){
    PROCESS_MEMORY_COUNTERS_EX memory{};
    require(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof memory),
            "cannot sample private bytes");
    return memory.PrivateUsage;
}
static void inflate(Source src,unsigned char* dst,size_t size){
    require(tinfl_decompress_mem_to_mem(dst,size,src.data(),src.size(),TINFL_FLAG_PARSE_ZLIB_HEADER)==size,
            "invalid complete inflate");
}

template<class Output>
static void stream(Source input,size_t expected,Output output){
    std::array<unsigned char,TINFL_LZ_DICT_SIZE> ring;
    tinfl_decompressor state;
    tinfl_init(&state);
    size_t total=0;
    for(;;){
        const auto at=total&(ring.size()-1);
        size_t inputBytes=input.size(),count=ring.size()-at;
        const auto status=tinfl_decompress(&state,input.data(),&inputBytes,ring.data(),ring.data()+at,&count,
                                           TINFL_FLAG_PARSE_ZLIB_HEADER);
        require(count<=expected-total,"oversized streamed decode");
        output(std::span(ring).subspan(at,count),total);
        total+=count;
        input=input.subspan(inputBytes);
        if(status==TINFL_STATUS_DONE)break;
        require(status==TINFL_STATUS_HAS_MORE_OUTPUT&&count!=0,"invalid streamed inflate");
    }
    require(total==expected&&input.empty(),"uncompressed length or stream trailer");
}

struct Benchmark {
    std::vector<Key> frames;
    size_t peak=0,scratch=0;
    void measure(size_t payload){
        peak=std::max(peak,privateBytes());
        scratch=std::max(scratch,payload);
    }
    void decode(Source src,const std::array<Bytes,5>& all,bool small){
        const size_t count=word(src,4),stride=sizeof(Key);
        frames.resize(count);
        auto* target=reinterpret_cast<unsigned char*>(frames.data());
        if(magic(src,"DV01")){
            inflate(src.subspan(8),target,count*stride);measure(0);return;
        }
        if(magic(src,"DV02")){
            if(small){
                size_t row=0,col=0;
                unsigned char value=0;
                stream(src.subspan(8),count*stride,[&](auto chunk,size_t offset){
                    for(auto delta:chunk){
                        value+=delta;target[row*stride+col]=value;
                        if(++row==count){row=0;++col;value=0;}
                    }
                    if(!offset)measure(TINFL_LZ_DICT_SIZE);
                });
            }else{
                std::vector<unsigned char> columns(count*stride);
                inflate(src.subspan(8),columns.data(),columns.size());measure(columns.size());
                for(size_t start=0;start<count;start+=64){
                    const auto end=std::min(start+64,count);
                    for(size_t col=0;col<stride;++col){
                        const auto* column=columns.data()+count*col;
                        unsigned char value=start?target[(start-1)*stride+col]:0;
                        for(size_t i=start;i<end;++i){value+=column[i];target[i*stride+col]=value;}
                    }
                }
            }
            return;
        }
        require(magic(src,"DP02"),"unknown pack signature");
        const size_t base=word(src,8),changes=word(src,12),record=stride+4;
        const Source parent=all.at(base);
        require(magic(parent,"DV02")&&word(parent,4)==count&&changes<=count&&src.size()>20&&
                !std::memcmp(parent.data()+parent.size()-4,src.data()+16,4),"wrong DP02 base");
        decode(parent,all,small);
        const auto apply=[&](Source bytes){
            auto row=word(bytes,0);
            require(row<count,"DP02 row");
            std::memcpy(&frames[row],bytes.data()+4,stride);
        };
        if(changes&&small){
            std::array<unsigned char,sizeof(Key)+4> partial;
            size_t used=0;
            stream(src.subspan(20),changes*record,[&](auto chunk,size_t offset){
                while(!chunk.empty()){
                    const size_t take=std::min(record-used,chunk.size());
                    std::memcpy(partial.data()+used,chunk.data(),take);
                    chunk=chunk.subspan(take);
                    used+=take;
                    if(used==record){apply(partial);used=0;}
                }
                if(!offset)measure(TINFL_LZ_DICT_SIZE+record);
            });
        }else if(changes){
            Bytes rows(changes*record);
            inflate(src.subspan(20),rows.data(),rows.size());measure(rows.size());
            for(size_t at=0;at<rows.size();at+=record)apply(Source(rows).subspan(at,record));
        }
    }
};

int wmain(int argc,wchar_t** argv){
    try{
        require(argc==3||argc==5,"provide source and packed directories, optionally method and phase");
        int selected=-1;
        bool wantFresh=true,wantSwitch=true;
        if(argc==5){
            selected=std::stoi(argv[3]);
            const std::wstring_view phase=argv[4];
            require(selected>=0&&selected<=2&&(phase==L"fresh"||phase==L"switch"),"invalid method or phase");
            wantFresh=phase==L"fresh";
            wantSwitch=!wantFresh;
        }
        std::array<Bytes,5> original,packed;
        std::array<std::vector<Key>,5> expected;
        auto benchmark=Benchmark{};
        for(int i=0;i<5;++i){
            const auto name=std::string(names[i])+".motion";
            original[i]=read(fs::path(argv[1])/name);packed[i]=read(fs::path(argv[2])/name);
            benchmark.decode(original[i],packed,false);expected[i]=benchmark.frames;
        }
        std::cout<<"condition,method,format,breed,round,loadUs,privateBefore,privatePeak,privateAfter,scratchBytes\n";
        const auto run=[&](Benchmark& b,int i,int round,int method,bool cold){
            const Source input=method?Source(packed[i]):Source(original[i]);
            b.peak=0;b.scratch=0;
            const auto before=privateBytes();
            const auto start=Clock::now();
            b.decode(input,packed,method==2);
            const auto duration=std::chrono::duration<double,std::micro>(Clock::now()-start).count();
            const auto after=privateBytes();
            require(b.frames.size()==expected[i].size()&&
                    !std::memcmp(b.frames.data(),expected[i].data(),expected[i].size()*sizeof(Key)),"pose bytes differ");
            std::cout<<(cold?"fresh_rig":"switch")<<','<<(method==2?"stream":method?"bulk":"direct")<<','
                     <<std::string_view(reinterpret_cast<const char*>(input.data()),4)<<','<<names[i]<<','<<round<<','
                     <<duration<<','<<before<<','<<b.peak<<','<<after<<','<<b.scratch<<'\n';
        };
        if(wantFresh)for(int n=0;n<21;++n){
            for(int j=0;j<3;++j){
                const int method=(n+j)%3;
                if(selected!=-1&&method!=selected)continue;
                for(int i=0;i<5;++i){
                    Benchmark fresh;run(fresh,i,n,method,true);
                }
            }
        }
        std::array<Benchmark,3> running;
        if(wantSwitch)for(int n=0;n<21;++n)for(int j=0;j<3;++j){
            const int method=(n+j)%3;
            if(selected!=-1&&method!=selected)continue;
            for(int i=0;i<5;++i)run(running[method],i,n,method,false);
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

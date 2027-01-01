#pragma once
#include <compressapi.h>
#include <atomic>
#include <deque>
#include <map>
#include <bit>
#include "render_cache_files.h"
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
#include <chrono>
#endif

// Bake only frames that were actually requested. The foreground never waits
// for compression, indexing, or writing. Existing bitmaps take priority.
namespace localbake {
using namespace live2d;

#ifdef CATCURSOR_CACHE_DIAGNOSTICS
struct Timings {
    using Clock=std::chrono::steady_clock;
    static void record(std::vector<double>& samples,Clock::time_point start){
        samples.push_back(std::chrono::duration<double,std::micro>(Clock::now()-start).count());
    }
    std::vector<double> read,checksum,decode,compress,write;
    size_t indexMisses=0,busy=0,failedReads=0,enqueued=0,queuePeak=0,queueBytesPeak=0;
    size_t queuedDuplicates=0,indexedDuplicates=0;
};
#endif
inline bool resolve(Request& r){
    if(r.yaw==authoredYaw)return true;
    constexpr float step=6.28318530718f/32;
    const float bearing=std::round(r.yaw/step);
    const float snapped=bearing*step;
    // Preserve exact headings between the common bearings.
    if(std::abs(r.yaw-snapped)>step*.375f)return false;
    r.yaw=snapped==0?0.f:snapped;
    // Frame IDs include the old direction bucket. Recompute it from the
    // resolved yaw, preserving the animation phase and existing cache format.
    for(const auto& m:tabby::motions){
        if(m.first!=r.clip)continue;
        if(m.dirs>1&&r.frame>=m.first&&r.frame<m.first+m.dirs*m.count){
            const int d=int(std::round(bearing*m.dirs/32.f));
            const int phase=(r.frame-m.first)%m.count;
            r.frame=m.first+((d%m.dirs+m.dirs)%m.dirs)*m.count+phase;
        }
        break;
    }
    return true;
}
class Store{
    static constexpr uint32_t magic=0x3143424d, revision=14401;
    static constexpr size_t MiB=1024*1024,segmentSize=64*MiB;
    struct Segment{uint32_t signature,version;uint64_t serial;};
    using Key=std::array<int,3>;
    static Key key(const Request& r){return {r.frame,r.scale,std::bit_cast<int>(r.yaw)};}
    struct Record{Key id;int x,y,w,h;uint32_t bytes,checksum;};
    struct Entry{Record record;uint32_t offset;int slot;};
    std::map<Key,Entry> index;
    std::filesystem::path path[2];
    std::ifstream input[2];
    std::ofstream output;
    uint64_t generation=0;
    int active=0;
    std::mutex files,jobs;
    std::condition_variable wake;
    std::deque<Image> queue;
    size_t queued=0;
    bool stopping=false;
    std::atomic<bool> failed=false;
    std::atomic<uint64_t> saved=0;
    COMPRESSOR_HANDLE encoder{};
    DECOMPRESSOR_HANDLE decoder{};
    std::thread writer;
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
    Timings* timings;
#endif
    static uint32_t digest(const std::vector<unsigned char>& data){
        uint32_t v=2166136261u;
        for(auto x:data)v=(v^x)*16777619u;
        return v;
    }
    static bool sane(const Record& r){
        return r.w>0&&r.h>0&&r.w<=2048&&r.h<=2048&&r.w*r.h<=MiB&&
            r.x>=-4096&&r.x<=4096&&r.y>=-4096&&r.y<=4096&&r.bytes>0&&r.bytes<=5*MiB;
    }
    void reset(int slot){
        output.close();output.clear();input[slot].close();input[slot].clear();
        std::erase_if(index,[=](const auto& item){return item.second.slot==slot;});
        active=slot;
        output.open(path[slot],std::ios::binary|std::ios::trunc);
        Segment s{magic,revision,++generation};
        output.write(reinterpret_cast<const char*>(&s),sizeof s).flush();
        input[slot].open(path[slot],std::ios::binary);
        check(output&&input[slot]);
    }
    void scan(){
        std::lock_guard lock(files);
        Segment headers[2]{};
        for(int i=0;i<2;i++){
            input[i].open(path[i],std::ios::binary);
            auto& s=headers[i];
            if(!input[i].read(reinterpret_cast<char*>(&s),sizeof s)||s.signature!=magic||
               s.version!=revision||std::filesystem::file_size(path[i])>segmentSize)s={};
        }
        int older=headers[0].serial<=headers[1].serial?0:1;
        for(int i:{older,1-older}){
            if(!headers[i].serial)continue;
            auto& stream=input[i];auto size=std::filesystem::file_size(path[i]);
            uint32_t offset=sizeof(Segment);Record r{};
            while(offset<size&&stream.read(reinterpret_cast<char*>(&r),sizeof r)){
                if(!sane(r)||offset+sizeof r+r.bytes>size)break;
                offset+=sizeof r;index[r.id]={r,offset,i};offset+=r.bytes;
                stream.seekg(offset);
            }
            stream.clear();
            if(offset!=size)std::filesystem::resize_file(path[i],offset);
            generation=headers[i].serial;active=i;
        }
        if(!generation)reset(0);
        else{
            output.open(path[active],std::ios::binary|std::ios::app);
            output.seekp(0,std::ios::end);
            check(bool(output));
        }
    }
    void run(){
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        try{
            scan();
            std::vector<unsigned char> bytes;
            for(;;){
                Image image;
                {
                    std::unique_lock lock(jobs);
                    wake.wait(lock,[&]{return stopping||!queue.empty();});
                    if(queue.empty())return;
                    image=std::move(queue.front());queue.pop_front();queued-=image.pixels.size();
                }
                const auto id=key(image.request);
                {
                    std::lock_guard lock(files);
                    if(index.contains(id)){
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
                        if(timings)++timings->indexedDuplicates;
#endif
                        continue;
                    }
                }
                auto& src=image.pixels;auto& a=image.rect;
                bytes.resize(2*src.size()+4096);
                SIZE_T n=0;
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
                const auto compressStart=Timings::Clock::now();
#endif
                const bool compressed=Compress(encoder,src.data(),src.size(),bytes.data(),bytes.size(),&n);
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
                if(timings)Timings::record(timings->compress,compressStart);
#endif
                if(!compressed)continue;
                bytes.resize(n);
                Record record{id,a.x,a.y,a.width,a.height,uint32_t(n),digest(bytes)};
                if(!sane(record))continue;
                std::lock_guard lock(files);
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
                const auto writeStart=Timings::Clock::now();
#endif
                if(uint64_t(output.tellp())+n+sizeof record>segmentSize)reset(1-active);
                output.write(reinterpret_cast<const char*>(&record),sizeof record);
                uint32_t offset=uint32_t(output.tellp());
                output.write(reinterpret_cast<const char*>(bytes.data()),n).flush();
                check(bool(output));
                index[record.id]={record,offset,active};++saved;
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
                if(timings)Timings::record(timings->write,writeStart);
#endif
            }
        }catch(...){failed=true;}
    }
public:
    uint64_t hits=0;
    explicit Store(const std::filesystem::path& folder
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
                   ,Timings* diagnostics=nullptr
#endif
    )
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
        :timings(diagnostics)
#endif
    {
        std::filesystem::create_directories(folder);
        for(int i=0;i<2;++i)path[i]=folder/rendercache::segmentNames[i];
        // Check for a writable cache before enabling the option.
        std::ofstream test(path[0],std::ios::binary|std::ios::app);check(bool(test));test.close();
        check(CreateCompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&encoder));
        try{
            check(CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&decoder));
            writer=std::thread([this]{run();});
        }catch(...){
            CloseCompressor(encoder);if(decoder)CloseDecompressor(decoder);throw;
        }
    }
    ~Store(){
        {std::lock_guard lock(jobs);stopping=true;}
        wake.notify_one();writer.join();
        CloseCompressor(encoder);CloseDecompressor(decoder);
    }
    bool healthy()const{return !failed;}
    uint64_t writes()const{return saved;}
    void enqueue(const Image& image){
        if(failed||image.pixels.size()>4*MiB)return;
        std::lock_guard lock(jobs);
        const auto id=key(image.request);
        if(std::any_of(queue.begin(),queue.end(),[&](const Image& pending){return key(pending.request)==id;})){
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
            if(timings)++timings->queuedDuplicates;
#endif
            return;
        }
        if(queued+image.pixels.size()>8*MiB||queue.size()>=32)return;
        queue.push_back(image);queued+=image.pixels.size();wake.notify_one();
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
        if(timings){
            ++timings->enqueued;
            timings->queuePeak=std::max(timings->queuePeak,queue.size());
            timings->queueBytesPeak=std::max(timings->queueBytesPeak,queued);
        }
#endif
    }
    bool load(const Request& request,Image& image){
        if(failed)return false;
        std::unique_lock lock(files,std::try_to_lock);
        if(!lock){
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
            if(timings)++timings->busy;
#endif
            return false;
        }
        auto it=index.find(key(request));
        if(it==index.end()){
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
            if(timings)++timings->indexMisses;
#endif
            return false;
        }
        auto [r,offset,slot]=it->second;
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
        const auto readStart=Timings::Clock::now();
#endif
        auto& file=input[slot];file.clear();file.seekg(offset);
        std::vector<unsigned char> data(r.bytes);
        if(!file.read(reinterpret_cast<char*>(data.data()),data.size())){
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
            if(timings)++timings->failedReads;
#endif
            index.erase(it);return false;
        }
        lock.unlock();
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
        if(timings)Timings::record(timings->read,readStart);
        const auto checksumStart=Timings::Clock::now();
#endif
        const bool valid=digest(data)==r.checksum;
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
        if(timings)Timings::record(timings->checksum,checksumStart);
        const auto decodeStart=Timings::Clock::now();
#endif
        SIZE_T n=0;
        image.pixels.resize(r.w*r.h*4);
        const bool decoded=valid&&Decompress(decoder,data.data(),data.size(),image.pixels.data(),image.pixels.size(),&n)&&
            n==image.pixels.size();
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
        if(timings&&valid)Timings::record(timings->decode,decodeStart);
#endif
        if(!decoded){
#ifdef CATCURSOR_CACHE_DIAGNOSTICS
            if(timings)++timings->failedReads;
#endif
            std::lock_guard again(files);index.erase(r.id);return false;
        }
        image.request=request;
        image.rect={int(n),r.x,r.y,r.w,r.h,0,2};++hits;return true;
    }
};
}

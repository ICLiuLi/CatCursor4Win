#include <windows.h>
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>
#include "live_frames.h"
#include "model.h"

inline void check(bool ok){if(!ok)throw std::runtime_error("Windows cache operation failed");}
#include "full/local-cache.h"

namespace fs=std::filesystem;
using localbake::Store;
using live2d::Image;
using live2d::Request;
using Clock=std::chrono::steady_clock;
static constexpr size_t segmentLimit=64*1024*1024;
static constexpr Request testKey{0,3900,live2d::authoredYaw,0};
static constexpr Request readyKey{1,3900,live2d::authoredYaw,0};
static std::string_view currentCase;

static void expect(bool condition,const char* diagnosis){
    if(!condition)throw std::runtime_error(diagnosis);
}
static Image makeImage(Request key,unsigned char value){
    return {key,{16,-2,-3,2,2,0,2},std::vector<unsigned char>(16,value)};
}
static uint32_t digest(const std::vector<unsigned char>& pixels){
    uint32_t value=2166136261u;
    for(auto c:pixels)value=(value^c)*16777619u;
    return value;
}
static uintmax_t disk(const fs::path& root){
    uintmax_t bytes=0;
    for(const auto& file:fs::directory_iterator(root)){
        if(!file.is_regular_file())continue;
        std::ifstream stream(file.path(),std::ios::binary|std::ios::ate);
        expect(bool(stream),"cannot measure fixture size");
        bytes+=uintmax_t(stream.tellg());
    }
    return bytes;
}
static void seed(const fs::path& folder,std::initializer_list<Image> images){
    Store store(folder);
    for(const auto& image:images)store.enqueue(image);
}
// A successful write proves the async index has finished. A known entry can
// then establish readiness without sleeping through a cache miss.
static void waitFor(Store& store,uint64_t count){
    const auto until=Clock::now()+std::chrono::seconds(5);
    while(store.writes()<count&&Clock::now()<until){
        expect(store.healthy(),"index or writer failed");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    expect(store.writes()>=count,"index or writer readiness timeout");
}
static void log(const fs::path& folder,const char* step,const Image* image){
    std::cout<<currentCase<<','<<step<<','<<bool(image)<<',';
    if(image){
        const auto& r=image->rect;
        std::cout<<r.x<<','<<r.y<<','<<r.width<<','<<r.height<<','<<digest(image->pixels);
    }else std::cout<<",,,,";
    std::cout<<','<<disk(folder)<<'\n';
}
static void assertImage(const Image& got,const Image& expected){
    const auto& r=got.rect;
    const auto& e=expected.rect;
    expect(got.request==expected.request&&r.x==e.x&&r.y==e.y&&r.width==e.width&&r.height==e.height&&
        r.bytes==e.bytes&&got.pixels==expected.pixels,"cache returned a different frame");
}
static void verify(Store& store,const fs::path& folder,const char* step,Request key,const Image* expected){
    Image got;
    bool hit=store.load(key,got);
    const auto until=Clock::now()+std::chrono::seconds(2);
    while(expected&&!hit&&store.healthy()&&Clock::now()<until){
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        hit=store.load(key,got);
    }
    log(folder,step,hit?&got:nullptr);
    expect(hit==bool(expected),"unexpected cache hit or miss");
    if(expected)assertImage(got,*expected);
}

static std::vector<unsigned char> read(const fs::path& file){
    std::ifstream f(file,std::ios::binary);
    expect(bool(f),"cannot read cache fixture");
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
static void put(const fs::path& file,const std::vector<unsigned char>& data){
    std::ofstream f(file,std::ios::binary|std::ios::trunc);
    f.write(reinterpret_cast<const char*>(data.data()),data.size());
    expect(bool(f),"cannot write cache fixture");
}
static void damaged(const fs::path& folder,std::string_view kind){
    currentCase=kind;
    const auto old=makeImage(testKey,0x20), repaired=makeImage(testKey,0x60);
    auto ready=makeImage(readyKey,0x10);
    seed(folder,{old});
    auto file=folder/L"frames-a.bin";
    auto data=read(file);
    expect(data.size()>52,"unexpected fixture format");
    if(kind=="half_header")data.resize(8);
    if(kind=="half_record")data.resize(16+18);
    if(kind=="truncated_payload")data.pop_back();
    if(kind=="wrong_version")data[4]^=1;
    if(kind=="checksum")data.back()^=1;
    put(file,data);
    {
        Store store(folder);
        store.enqueue(ready);
        waitFor(store,1);
        verify(store,folder,"index_ready",readyKey,&ready);
        verify(store,folder,"after_damage",testKey,nullptr);
        store.enqueue(repaired);
        waitFor(store,2);
        verify(store,folder,"after_repair",testKey,&repaired);
    }
    {
        Store store(folder);
        auto next=readyKey;next.frame=2;
        store.enqueue(makeImage(next,0x18));
        waitFor(store,1);
        verify(store,folder,"reopen",testKey,&repaired);
    }
}
static void generations(const fs::path& folder){
    currentCase="generation";
    const auto older=makeImage(testKey,0x20), newer=makeImage(testKey,0x60);
    auto atLarge=testKey;atLarge.scale=7800;
    auto large=makeImage(atLarge,0x7a);
    fs::create_directories(folder/L"newer");
    seed(folder,{older,large});
    seed(folder/L"newer",{newer});
    auto data=read(folder/L"newer"/L"frames-a.bin");
    data[8]=2; // Serial is a little-endian uint64_t at offset 8.
    put(folder/L"frames-b.bin",data);
    Store store(folder);
    store.enqueue(makeImage(readyKey,0x10));
    waitFor(store,1);
    verify(store,folder,"newer_wins",testKey,&newer);
    verify(store,folder,"same_frame_other_scale",atLarge,&large);
}

static Image noisy(int frame,std::vector<unsigned char> pixels){
    return {{frame,3900,live2d::authoredYaw,0},{int(pixels.size()),-4,-7,1024,1024,0,2},std::move(pixels)};
}
static void rotate(const fs::path& folder){
    currentCase="rotation";
    std::vector<unsigned char> pixels(4*1024*1024);
    uint32_t rng=17;
    for(auto& byte:pixels){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;byte=static_cast<unsigned char>(rng);}
    const auto first=noisy(100,pixels);
    auto next=noisy(101,pixels);
    auto last=noisy(132,std::move(pixels));
    {
        Store store(folder);
        store.enqueue(first);
        waitFor(store,1);
        for(int i=101;i<=132;++i){
            next.request.frame=i;
            store.enqueue(next);
            waitFor(store,i-99);
            if(i==116){
                verify(store,folder,"after_first_rotation",first.request,&first);
                expect(fs::exists(folder/L"frames-b.bin"),"did not rotate to segment B");
            }
        }
        verify(store,folder,"old_slot_evicted",first.request,nullptr);
        verify(store,folder,"newest",last.request,&last);
        for(const auto* name:{L"frames-a.bin",L"frames-b.bin"})
            expect(fs::file_size(folder/name)<=segmentLimit,"segment exceeds 64 MiB");
    }
    Store store(folder);
    store.enqueue(makeImage(readyKey,0x10));
    waitFor(store,1);
    verify(store,folder,"reopen_newest",last.request,&last);
}
static void stale(const fs::path& folder){
    currentCase="same_format_stale_pixels";
    const auto old=makeImage(testKey,0x20);
    const auto replacement=makeImage(testKey,0x60);
    seed(folder,{old});
    Store store(folder);
    store.enqueue(makeImage(readyKey,0x10));
    waitFor(store,1);
    verify(store,folder,"old_pixels_reproduced",testKey,&old);
    expect(old.pixels!=replacement.pixels,"fixture did not change");
}

int main(){
    try{
        std::cout<<"case,step,hit,x,y,width,height,pixelDigest,diskBytes\n";
        for(const auto kind:{"half_header","half_record","truncated_payload","wrong_version","checksum"})
            damaged(fs::path(kind),kind);
        generations("generation");
        rotate("rotation");
        stale("stale");
    }catch(const std::exception& e){std::cerr<<currentCase<<": "<<e.what()<<'\n';return 1;}
}

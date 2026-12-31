// Offline feasibility test. Never writes into the application cache.
#include "main.cpp"
#include <compressapi.h>
#include <chrono>
#include <iostream>

using BenchClock=std::chrono::steady_clock;
struct CacheSample {
    size_t frames=0, raw=0, packed=0;
    double drawMs=0,packMs=0,unpackMs=0;
    void print(int scale,const char* breed,const char* group) const {
        if(!frames)return;
        std::cout<<scale<<','<<breed<<','<<group<<','<<frames<<','<<raw<<','<<packed<<','
                 <<drawMs<<','<<packMs<<','<<unpackMs<<std::endl;
    }
};
int main(){
    try{
        live2d::Worker worker;
        worker.init();
        COMPRESSOR_HANDLE encoder{};
        DECOMPRESSOR_HANDLE decoder{};
        check(CreateCompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&encoder));
        check(CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&decoder));
        std::vector<unsigned char> packed,decoded;
        std::cout<<"scale,breed,group,frames,rawBytes,compressedBytes,drawMs,compressMs,decompressMs"<<std::endl;
        for(int scale:{3900,7800}){
            for(auto& breed:coatOptions){
                CacheSample fixed,run,other;
                for(auto& m:tabby::motions){
                    auto cat=tabby::breedFor(m.first);
                    if(int(cat)!=int(breed.coat))continue;
                    if(cat!=tabby::Breed::devon && (scale!=3900 || m.dirs>1))continue;
                    if(scale!=3900 && m.dirs>1)continue;
                    auto& result=m.dirs==1?fixed:m.first==devon_run.first?run:other;
                    for(int i=0;i<m.dirs*m.count;i++){
                        auto start=BenchClock::now();
                        auto image=worker.draw({m.first+i,scale,live2d::authoredYaw,m.first});
                        auto drawn=BenchClock::now();
                        auto& src=image.pixels;
                        packed.resize(src.size()*2+4096);
                        decoded.resize(src.size());
                        SIZE_T bytes=0,restored=0;
                        auto ready=BenchClock::now();
                        check(Compress(encoder,src.data(),src.size(),packed.data(),packed.size(),&bytes));
                        auto encoded=BenchClock::now();
                        check(Decompress(decoder,packed.data(),bytes,decoded.data(),decoded.size(),&restored));
                        auto end=BenchClock::now();
                        check(restored==src.size()&&src==decoded);
                        result.frames++;result.raw+=src.size();result.packed+=bytes;
                        result.drawMs+=std::chrono::duration<double,std::milli>(drawn-start).count();
                        result.packMs+=std::chrono::duration<double,std::milli>(encoded-ready).count();
                        result.unpackMs+=std::chrono::duration<double,std::milli>(end-encoded).count();
                    }
                }
                fixed.print(scale,breed.key,"fixed");
                run.print(scale,breed.key,"run");
                other.print(scale,breed.key,"other_directional");
            }
        }
        CloseCompressor(encoder);
        CloseDecompressor(decoder);
    }catch(const std::exception& e){std::cerr<<e.what()<<" error "<<GetLastError()<<std::endl;return 1;}
}

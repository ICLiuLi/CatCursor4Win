// Same loader and linked resources as the corresponding executable. No drawing.
#include "main.cpp"
#include <iostream>

int main(int argc,char** argv){
    try{
        check(argc==2);
        const bool original=std::string_view(argv[1])=="DV01";
        check(original||std::string_view(argv[1])=="DV02");
        tabby::Rig rig;
        std::vector<std::vector<unsigned char>> inputs;
        for(const auto& entry:coatOptions){
            auto src=std::filesystem::path(__FILE__).parent_path()/"../../prototypes/native-devon/full"/
                (std::string(entry.key)+".motion");
            std::ifstream file(src,std::ios::binary);check(bool(file));
            inputs.emplace_back(std::istreambuf_iterator<char>{file},std::istreambuf_iterator<char>{});
        }
        std::cout<<"round,breed,loadUs\n";
        for(int n=0;n<=20;n++){
            for(const auto& entry:coatOptions){
                auto breed=static_cast<tabby::Breed>(entry.coat);
                const auto& input=inputs.at(int(breed));
                const auto start=std::chrono::steady_clock::now();
                if(original)rig.load(input.data(),input.size(),breed);
                else rig.loadResource(breed,live2d::motionSource);
                const auto end=std::chrono::steady_clock::now();
                if(n)std::cout<<n<<','<<entry.key<<','<<std::chrono::duration<double,std::micro>(end-start).count()<<'\n';
            }
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

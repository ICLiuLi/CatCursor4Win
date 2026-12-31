#include <windows.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstdio>
#include <fstream>

int wmain(int argc,wchar_t** argv){
    if(argc!=3&&argc!=4)return 1;
    const bool screen=argc==4&&std::wcscmp(argv[3],L"--screen")==0;
    const bool layers=argc==4&&std::wcscmp(argv[3],L"--layers")==0;
    const bool native=argc==4&&std::wcscmp(argv[3],L"--native")==0;
    D3D_SHADER_MACRO macros[]={{"PET_NATIVE","1"},{nullptr,nullptr}};
    std::ofstream output(argv[2],std::ios::binary);
    for(int index=0;index<(layers?4:2);index++){
        const auto entry=index==3?"groundPass":index==2?"fillPass":(screen||layers)?(index?"composite":"screen"):(index?"coatPass":"depthPass");
        const auto target=index>=2?"cs_5_0":(screen||layers)?(index?"ps_5_0":"vs_5_0"):"cs_5_0";
        Microsoft::WRL::ComPtr<ID3DBlob> code,errors;
        HRESULT hr=D3DCompileFromFile(argv[1],(native||index>=2)?macros:nullptr,nullptr,entry,target,
            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
        if(errors)std::fwrite(errors->GetBufferPointer(),1,errors->GetBufferSize(),stderr);
        if(FAILED(hr))return 1;
        const DWORD bytes=DWORD(code->GetBufferSize());
        output.write(reinterpret_cast<const char*>(&bytes),sizeof(bytes));
        output.write(static_cast<const char*>(code->GetBufferPointer()),bytes);
    }
    output.close();
    return output?0:1;
}

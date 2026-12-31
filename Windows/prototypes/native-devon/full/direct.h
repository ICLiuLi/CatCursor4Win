#pragma once
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>

// A single hardware device, separate surfaces for the pet and the yarn.
// Intermediate textures are grow-only within a mode and never read back.
namespace direct2dpet {
struct Texture {
    ComPtr<ID3D11Texture2D> data;
    ComPtr<ID3D11ShaderResourceView> read;
    ComPtr<ID3D11UnorderedAccessView> write;
    UINT w=0,h=0;
    void ensure(ID3D11Device* d,UINT width,UINT height,bool output=false,bool depth=false,bool vectors=false,bool integer=false){
        if(width<=w&&height<=h)return;
        w=std::max(w,(width+31)&~31u);h=std::max(h,(height+31)&~31u);
        D3D11_TEXTURE2D_DESC t{};
        t.Width=w;t.Height=h;t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;
        t.Format=integer?DXGI_FORMAT_R32_UINT:vectors?DXGI_FORMAT_R32G32B32A32_FLOAT:depth?DXGI_FORMAT_R32_FLOAT:DXGI_FORMAT_R8G8B8A8_UNORM;
        t.BindFlags=D3D11_BIND_SHADER_RESOURCE|(output?D3D11_BIND_UNORDERED_ACCESS:0);
        hr(d->CreateTexture2D(&t,nullptr,data.ReleaseAndGetAddressOf()));
        hr(d->CreateShaderResourceView(data.Get(),nullptr,read.ReleaseAndGetAddressOf()));
        if(output)hr(d->CreateUnorderedAccessView(data.Get(),nullptr,write.ReleaseAndGetAddressOf()));
    }
};
struct View {
    HWND hwnd=nullptr;
    ComPtr<IDCompositionTarget> target;
    ComPtr<IDCompositionVisual> visual;
    ComPtr<IDCompositionSurface> surface;
    ComPtr<ID3D11RenderTargetView> rtv;
    UINT w=0,h=0;
    int x=0,y=0;
    int left=0,top=0,windowWidth=0,windowHeight=0;
    ~View(){if(hwnd)DestroyWindow(hwnd);}
};
struct Shaders {
    const unsigned char *p;
    size_t remaining;
    explicit Shaders(int id){
        auto r=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
        check(r!=nullptr);
        remaining=SizeofResource(nullptr,r);
        p=static_cast<const unsigned char*>(LockResource(LoadResource(nullptr,r)));check(p);
    }
    template<class F>void next(F create){
        check(remaining>=4);
        DWORD n;memcpy(&n,p,4);p+=4;remaining-=4;
        check(n>0&&n<=remaining);hr(create(p,n));p+=n;remaining-=n;
    }
};
struct Device {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDCompositionDevice> compositor;

    ComPtr<ID3D11ComputeShader> depth,shade,fill,ground;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11Buffer> params,scene,projected;
    Texture background,mask,patch,shadow,fur,detail,face,edges,floors;
    View views[2];
#ifdef PET_VERIFY_PIXELS
    std::vector<unsigned char> verified;
#endif
    Device(){
        constexpr D3D_FEATURE_LEVEL minimum=D3D_FEATURE_LEVEL_11_0;
        hr(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            &minimum,1,D3D11_SDK_VERSION,&device,nullptr,&ctx));
        ComPtr<IDXGIDevice> dx;
        hr(device.As(&dx));
        hr(DCompositionCreateDevice(dx.Get(),IID_PPV_ARGS(&compositor)));
        Shaders compute(161),draw(162);
        compute.next([&](auto p,auto n){return device->CreateComputeShader(p,n,nullptr,&depth);});
        compute.next([&](auto p,auto n){return device->CreateComputeShader(p,n,nullptr,&shade);});
        draw.next([&](auto p,auto n){return device->CreateVertexShader(p,n,nullptr,&vs);});
        draw.next([&](auto p,auto n){return device->CreatePixelShader(p,n,nullptr,&ps);});
        draw.next([&](auto p,auto n){return device->CreateComputeShader(p,n,nullptr,&fill);});
        draw.next([&](auto p,auto n){return device->CreateComputeShader(p,n,nullptr,&ground);});
        D3D11_BUFFER_DESC b{};b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;b.ByteWidth=64;
        hr(device->CreateBuffer(&b,nullptr,&params));
        b.ByteWidth=(devon::sceneFloats+8)*4;
        hr(device->CreateBuffer(&b,nullptr,&scene));
        b.ByteWidth=sizeof(tabby::Ground::Data);
        static_assert(sizeof(tabby::Ground::Data)==7216);
        hr(device->CreateBuffer(&b,nullptr,&projected));
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
        ctx->PSSetConstantBuffers(0,1,params.GetAddressOf());
        ctx->CSSetConstantBuffers(0,1,scene.GetAddressOf());
    }
    ~Device(){ctx->ClearState();ctx->Flush();}
    void resize(View& v,UINT width,UINT height){
        if(v.w>=width&&v.h>=height)return;
        if(!v.hwnd){
            v.hwnd=CreateWindowExW(WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST|
                WS_EX_NOREDIRECTIONBITMAP|WS_EX_LAYERED,L"STATIC",L"CatCursor.Direct",WS_POPUP,
                0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            check(v.hwnd!=nullptr);
            check(SetLayeredWindowAttributes(v.hwnd,0,255,LWA_ALPHA));
            hr(compositor->CreateTargetForHwnd(v.hwnd,TRUE,&v.target));
            hr(compositor->CreateVisual(&v.visual));
            hr(v.target->SetRoot(v.visual.Get()));
        }
        v.w=std::max(v.w,(width+63)&~63u);v.h=std::max(v.h,(height+63)&~63u);
        hr(compositor->CreateSurface(v.w,v.h,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_ALPHA_MODE_PREMULTIPLIED,
                                     v.surface.ReleaseAndGetAddressOf()));
        hr(v.visual->SetContent(v.surface.Get()));
    }
    // Keep a transparent margin around the visual. Within this margin
    // only the compositor moves the visual, without a Win32 move on each tick.
    bool batching=false,pending=false;
    void commit(){
        if(pending){hr(compositor->Commit());pending=false;}
    }
    void place(View& v,POINT p,bool show){
        bool shift=show||p.x<v.left||p.y<v.top||p.x+int(v.w)>v.left+v.windowWidth||
            p.y+int(v.h)>v.top+v.windowHeight;
        if(shift){
            v.left=p.x-352;v.top=p.y-256;
            v.windowWidth=int(v.w)+704;v.windowHeight=int(v.h)+512;
        }
        hr(v.visual->SetOffsetX(float(p.x-v.left)));
        hr(v.visual->SetOffsetY(float(p.y-v.top)));
        pending=true;
        if(!batching)commit();
        if(shift){
            UINT flags=SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOSENDCHANGING|(show?SWP_SHOWWINDOW:SWP_NOZORDER);
            check(SetWindowPos(v.hwnd,HWND_TOPMOST,v.left,v.top,v.windowWidth,v.windowHeight,flags));
        }
    }
    void upload(Texture& t,const std::vector<tabby::Pixel>& pixels,UINT w,UINT h){
#ifdef PET_STAGE_PROFILE
        petprofile::stats.uploaded+=w*h*4;
#endif
        check(pixels.size()==size_t(w)*h);
        t.ensure(device.Get(),w,h);
        D3D11_BOX box{0,0,0,w,h,1};
        ctx->UpdateSubresource(t.data.Get(),0,&box,pixels.data(),w*4,0);
    }
    void render(unsigned channel,tabby::Renderer& r,int alpha,float yaw){
        PET_MARK(End);
        auto& v=views[channel];auto& g=r.g;
        resize(v,g.w,g.h);
        v.x=int(g.l);v.y=int(g.t);
#ifdef CATCURSOR_DESKTOP_PROBE
        markProbeFrame(g.data.data(),g.w,yaw);
#endif
        upload(face,g.data,g.w,g.h);
        struct Params{int w,h,x,y,cw,ch;float opacity;int prop;UINT first,count;POINT origin;UINT slices;float shadowAlpha;UINT hasBackdrop,unused;} settings{g.w,g.h,0,0,1,1,alpha/255.f,int(channel)};
        ID3D11ShaderResourceView* layers[6]={nullptr,nullptr,nullptr,nullptr,face.read.Get()};
        if(!channel){
            auto& coat=r.coat.g;
            settings.x=r.coatX;settings.y=r.coatY;settings.cw=coat.w;settings.ch=coat.h;
            settings.hasBackdrop=r.hasBackdrop;
            if(r.hasBackdrop)upload(background,r.background,g.w,g.h);
            settings.slices=r.ground.rows;
            settings.shadowAlpha=r.ground.alpha;
            mask.ensure(device.Get(),g.w,g.h,true);
            if(r.edges.empty())upload(mask,r.coverage,g.w,g.h);
            else{
                settings.first=r.outlineEnd;settings.count=UINT(r.edges.size());
                edges.ensure(device.Get(),2048,1,false,false,true);
                D3D11_BOX box{0,0,0,settings.count,1,1};
                ctx->UpdateSubresource(edges.data.Get(),0,&box,r.edges.data(),settings.count*16,0);
#ifdef PET_STAGE_PROFILE
                petprofile::stats.uploaded+=settings.count*16;
#endif
            }
            upload(detail,coat.data,coat.w,coat.h);
            layers[0]=background.read.Get();layers[1]=mask.read.Get();
            if(tabby::classic(r.body.breed)){
                layers[2]=detail.read.Get();
            }else{
                auto s=r.coat.scene;
                if(r.body.breed==tabby::Breed::devon)upload(patch,r.coat.markings,coat.w,coat.h);
                shadow.ensure(device.Get(),UINT(s[10]),UINT(s[11]),true,true);
                fur.ensure(device.Get(),coat.w,coat.h,true);
                PET_MARK(Upload);
                ctx->UpdateSubresource(scene.Get(),0,nullptr,s,0,0);
                ID3D11UnorderedAccessView* uav[]={shadow.write.Get(),fur.write.Get()};
                ctx->CSSetUnorderedAccessViews(0,2,uav,nullptr);
                ctx->CSSetConstantBuffers(0,1,scene.GetAddressOf());
                ctx->CSSetShaderResources(0,1,patch.read.GetAddressOf());
                ctx->CSSetShader(depth.Get(),nullptr,0);
                ctx->Dispatch((UINT(s[10])+7)/8,(UINT(s[11])+7)/8,1);
                ctx->CSSetShader(shade.Get(),nullptr,0);
                ctx->Dispatch((coat.w+7)/8,(coat.h+7)/8,1);
                ID3D11UnorderedAccessView* empty[2]={};ctx->CSSetUnorderedAccessViews(0,2,empty,nullptr);
                layers[2]=fur.read.Get();layers[3]=detail.read.Get();
            }
        }
        if(channel||tabby::classic(r.body.breed)){PET_MARK(Upload);}else{PET_MARK(Dispatch);}
        ComPtr<IDXGISurface> target;
        hr(v.surface->BeginDraw(nullptr,IID_PPV_ARGS(&target),&settings.origin));
        ComPtr<ID3D11Texture2D> back;hr(target.As(&back));
        hr(device->CreateRenderTargetView(back.Get(),nullptr,v.rtv.ReleaseAndGetAddressOf()));
        ctx->UpdateSubresource(params.Get(),0,nullptr,&settings,0,0);
        ctx->CSSetConstantBuffers(0,1,params.GetAddressOf());
        if(settings.slices){
            floors.ensure(device.Get(),g.w,g.h*settings.slices,true,false,false,true);
            UINT zero[4]{};
            ctx->ClearUnorderedAccessViewUint(floors.write.Get(),zero);
            ctx->UpdateSubresource(projected.Get(),0,nullptr,&r.ground.data,0,0);
            ctx->CSSetConstantBuffers(1,1,projected.GetAddressOf());
            ctx->CSSetShader(ground.Get(),nullptr,0);
            ctx->CSSetUnorderedAccessViews(1,1,floors.write.GetAddressOf(),nullptr);
            ctx->Dispatch(r.ground.count,settings.slices,1);
            ID3D11UnorderedAccessView* none=nullptr;ctx->CSSetUnorderedAccessViews(1,1,&none,nullptr);
            layers[5]=floors.read.Get();
        }
        if(settings.count){
            ctx->CSSetShader(fill.Get(),nullptr,0);
            ctx->CSSetShaderResources(6,1,edges.read.GetAddressOf());
            ctx->CSSetUnorderedAccessViews(0,1,mask.write.GetAddressOf(),nullptr);
            ctx->Dispatch((g.w+127)/128,g.h,1);
            ID3D11UnorderedAccessView* none=nullptr;ctx->CSSetUnorderedAccessViews(0,1,&none,nullptr);
        }
        D3D11_VIEWPORT vp{float(settings.origin.x),float(settings.origin.y),float(v.w),float(v.h),0,1};
        ctx->RSSetViewports(1,&vp);
        ctx->OMSetRenderTargets(1,v.rtv.GetAddressOf(),nullptr);
        ctx->PSSetShaderResources(0,6,layers);ctx->Draw(3,0);
        ID3D11ShaderResourceView* empty[6]={};ctx->PSSetShaderResources(0,6,empty);
#ifdef PET_VERIFY_PIXELS
        // Only the verification binary reads back the composition surface.
        ComPtr<ID3D11Texture2D> copy;
        D3D11_TEXTURE2D_DESC d{};back->GetDesc(&d);
        d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.BindFlags=0;d.MiscFlags=0;
        d.Width=g.w;d.Height=g.h;
        hr(device->CreateTexture2D(&d,nullptr,&copy));
        UINT ox=settings.origin.x,oy=settings.origin.y;
        D3D11_BOX crop{ox,oy,0,ox+UINT(g.w),oy+UINT(g.h),1};
        ctx->CopySubresourceRegion(copy.Get(),0,0,0,0,back.Get(),0,&crop);
        D3D11_MAPPED_SUBRESOURCE mapped{};hr(ctx->Map(copy.Get(),0,D3D11_MAP_READ,0,&mapped));
        verified.resize(g.w*g.h*4);
        for(int i=0;i<g.h;i++)memcpy(verified.data()+i*g.w*4,static_cast<char*>(mapped.pData)+mapped.RowPitch*i,g.w*4);
        ctx->Unmap(copy.Get(),0);
#endif
        PET_MARK(Draw);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        v.rtv.Reset();back.Reset();target.Reset();
        hr(v.surface->EndDraw());
#ifdef PET_VERIFY_PIXELS
        hr(compositor->Commit());
#endif
        PET_MARK(Present);
    }
};
}

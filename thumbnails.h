#pragma once
#include <wincodec.h>
#include <wrl/client.h>
#include <condition_variable>
#include <deque>
#include <map>
#pragma comment(lib,"windowscodecs.lib")

// A single on-demand decoder; never create a Windows shell thumbnail cache.
namespace thumbs {
using Microsoft::WRL::ComPtr;
struct Image { UINT width=0,height=0;std::vector<BYTE> pixels;uint64_t used=0; };
uint64_t clockTick=0;
constexpr UINT ready=WM_APP+3;
std::map<S,std::shared_ptr<Image>> cache;
std::deque<S> queue;
std::mutex lock;
std::condition_variable wake;
std::thread decoder;
bool stopping=false;

void decode(IWICImagingFactory* factory,const S& file,Image& decoded){
 ComPtr<IWICBitmapDecoder> reader;
 if(!factory||FAILED(factory->CreateDecoderFromFilename(file.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&reader)))return;
 ComPtr<IWICBitmapFrameDecode> frame;
 UINT w=0,h=0;
 if(FAILED(reader->GetFrame(0,&frame))||FAILED(frame->GetSize(&w,&h))||!w||!h||uint64_t(w)*h>50000000)return;
 double factor=std::min(1.,224./std::max(w,h));
 w=std::max(1u,UINT(w*factor));h=std::max(1u,UINT(h*factor));
 ComPtr<IWICBitmapScaler> scale;
 ComPtr<IWICFormatConverter> convert;
 if(FAILED(factory->CreateBitmapScaler(&scale))||FAILED(scale->Initialize(frame.Get(),w,h,WICBitmapInterpolationModeFant))
  ||FAILED(factory->CreateFormatConverter(&convert))||FAILED(convert->Initialize(scale.Get(),GUID_WICPixelFormat32bppBGR,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return;
 decoded.pixels.resize(w*h*4);
 if(SUCCEEDED(convert->CopyPixels(nullptr,w*4,w*h*4,decoded.pixels.data()))){decoded.width=w;decoded.height=h;}
}
void run(){
 HRESULT init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 ComPtr<IWICImagingFactory> factory;
 CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory));
 for(;;){
  S file;unsigned ticket;
  {
   std::unique_lock<std::mutex> guard(lock);
   wake.wait(guard,[]{return stopping||!queue.empty();});
   if(stopping)break;
   file=queue.front();queue.pop_front();ticket=generation;
  }
  auto img=std::make_shared<Image>();
  if(usbPath(file))decode(factory.Get(),file,*img);
  std::lock_guard<std::mutex> guard(lock);
  if(ticket!=generation||!cache.count(file))continue;
  img->used=++clockTick;cache[file]=img;PostMessageW(win,ready,0,0);
 }
 factory.Reset();if(SUCCEEDED(init))CoUninitialize();
}
void clear(){
 std::lock_guard<std::mutex> guard(lock);
 cache.clear();queue.clear();
}
void stop(){
 {std::lock_guard<std::mutex> guard(lock);stopping=true;}
 wake.notify_one();if(decoder.joinable())decoder.join();
}
bool drawFile(HDC ctx,const S& file,ULONGLONG size,int x,int y,int width,int height){
 if(size>64ULL*1024*1024||!PathMatchSpecW(file.c_str(),L"*.jpg;*.jpeg;*.png;*.bmp;*.gif"))return false;
 std::shared_ptr<Image> img;
 {
  std::lock_guard<std::mutex> guard(lock);
  if(!cache.count(file)){
   if(!decoder.joinable())decoder=std::thread(run);
   if(cache.size()>=std::max<size_t>(64,size_t(H/32+4))){
    auto first=cache.end();
    for(auto it=cache.begin();it!=cache.end();++it)
     if(it->second&&(first==cache.end()||it->second->used<first->second->used))first=it;
    if(first==cache.end())return false;
    cache.erase(first);
   }
   cache[file]=nullptr;queue.push_back(file);wake.notify_one();
  }
  img=cache[file];
  if(img)img->used=++clockTick;
 }
 if(!img||!img->width)return false;
 double k=std::min(double(width)/img->width,double(height)/img->height);
 int w=std::max(1,int(img->width*k)),h=std::max(1,int(img->height*k));
 BITMAPINFO b{};b.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);b.bmiHeader.biWidth=LONG(img->width);b.bmiHeader.biHeight=-LONG(img->height);
 b.bmiHeader.biPlanes=1;b.bmiHeader.biBitCount=32;
 int mode=SetStretchBltMode(ctx,HALFTONE);
 StretchDIBits(ctx,x+(width-w)/2,y+(height-h)/2,w,h,0,0,img->width,img->height,img->pixels.data(),&b,DIB_RGB_COLORS,SRCCOPY);
 SetStretchBltMode(ctx,mode);return true;
}
bool draw(HDC ctx,const Item& f,int x,int y,int width,int height){
 return drawFile(ctx,join(path,f.name),f.size,x,y,width,height);
}
}

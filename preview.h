#pragma once
#include <fstream>
// Developer preview: paint only synthetic entries, without reading user folders.
int preview(){
 path=L"G:\\";volumeName=L"External HDD (G:)";fsName=L"NTFS";drives={L"C:\\",L"G:\\"};
 tabs={path,L"C:\\Projects"};capacity=930ULL<<30;freeSpace=618ULL<<30;
 for(auto name:{L"Games",L"Documents",L"Downloads",L"Images",L"Music",L"Projects",L"Videos"})
  files.push_back({name,FILE_ATTRIBUTE_DIRECTORY,0,134100000000000000ULL});
 volumes={{L"Windows (C:)",312ULL<<30,118ULL<<30},{L"Data (D:)",163ULL<<30,91ULL<<30},{volumeName,capacity,freeSpace}};
 arrange();selectRow(2);W=1220;H=740;
 auto ctx=CreateCompatibleDC(nullptr);
 BITMAPINFO info{};auto& b=info.bmiHeader;b.biSize=sizeof b;b.biWidth=W;b.biHeight=-H;b.biPlanes=1;b.biBitCount=32;
 void* pixels=nullptr;auto bitmap=CreateDIBSection(ctx,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
 if(!bitmap)return 31;
 auto old=SelectObject(ctx,bitmap);
 for(int i=0;i<=9;i++){
  if(i==8)continue;page=i;full=i==7;draw(ctx);GdiFlush();
  BITMAPFILEHEADER head{};head.bfType=0x4d42;head.bfOffBits=sizeof head+sizeof b;head.bfSize=head.bfOffBits+W*H*4;
  std::ofstream out("out/view"+std::to_string(i)+".bmp",std::ios::binary);
  out.write((char*)&head,sizeof head);out.write((char*)&b,sizeof b);out.write((char*)pixels,W*H*4);
  if(!out)return 32;
 }
 SelectObject(ctx,old);DeleteObject(bitmap);DeleteDC(ctx);return 0;
}






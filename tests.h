#pragma once
int tests(){
 try{
  if(folderType(L"Projects")||!folderType(L"gAmEs"))return 19;
  for(const auto& s:shortcuts)if(folderType(s.name)!=&s)return 21;
  files={{L"b10",0,12,1},{L"b2",0,11,2},{L"z",FILE_ATTRIBUTE_DIRECTORY,0,0},{L"a",FILE_ATTRIBUTE_HIDDEN,0,1}};
  arrange();if(view!=std::vector<int>{2,1,0})return 11;
  path=L"G:\\";
  selectRow(0);selectRow(2,true);if(marked!=2||selected(1))return 22;
  selectGroup(true);if(marked!=1||!selected(1))return 23;
  selectRow(0);selectRow(2,false,true);if(marked!=3)return 24;
  selectRow(1,true);if(marked!=2||sel<0||!selected(sel))return 25;
  auto paths=selection();auto data=shellList(paths);
  if(paths.size()!=2||data.back()!=0||data.size()!=paths[0].size()+paths[1].size()+2)return 26;
  clearSelection();if(marked||sel!=-1)return 27;
  filter=L"B2";arrange();if(view!=std::vector<int>{1})return 12;
  selectGroup(false);if(marked!=1||selection().front()!=L"G:\\b2")return 28;
  if(simpleName(L"CON.txt")||simpleName(L"bad.")||simpleName(L"..")||simpleName(L"a/b")||!simpleName(L"image 1.png"))return 29;
  vault::Header h;vault::Bytes b{12,0,225,14,88};auto plain=b;
  vault::transform(h,b,L"sample passphrase",true);if(b==plain)return 13;
  auto encoded=b;
  vault::transform(h,b,L"sample passphrase",false);if(b!=plain)return 14;
  bool failed=false;b=encoded;
  try{vault::transform(h,b,L"wrong password",false);}catch(...){failed=true;}
  if(!failed)return 15;
  b=encoded;b[0]^=1;failed=false;
  try{vault::transform(h,b,L"sample passphrase",false);}catch(...){failed=true;}
  if(!failed)return 16;
  wchar_t temp[MAX_PATH]{},name[MAX_PATH]{};
  if(!GetTempPathW(MAX_PATH,temp)||!GetTempFileNameW(temp,L"dxt",0,name))return 17;
  S sealed=S(name)+L".dxv",restored=S(name)+L".out";
  {
   BITMAPFILEHEADER bh{0x4d42,62,0,0,54};
   BITMAPINFOHEADER bi{};bi.biSize=40;bi.biWidth=2;bi.biHeight=1;bi.biPlanes=1;bi.biBitCount=24;
   BYTE pixels[8]={0,0,255,255,0,0,0,0};
   HANDLE file=CreateFileW(name,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,0,nullptr);
   DWORD written=0;
   WriteFile(file,&bh,sizeof bh,&written,nullptr);WriteFile(file,&bi,sizeof bi,&written,nullptr);
   WriteFile(file,pixels,sizeof pixels,&written,nullptr);CloseHandle(file);
   thumbs::ComPtr<IWICImagingFactory> factory;
   CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory));
   thumbs::Image image;thumbs::decode(factory.Get(),name,image);
   if(image.width!=2||image.height!=1||image.pixels[2]!=255||image.pixels[4]!=255){DeleteFileW(name);return 38;}
  }
  {HANDLE file=CreateFileW(name,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,0,nullptr);
   DWORD count=0;WriteFile(file,plain.data(),DWORD(plain.size()),&count,nullptr);CloseHandle(file);}
  if(createItem(name,false))return 30;
  S temporaryFolder=S(name)+L".folder";
  if(!createItem(temporaryFolder,true))return 31;
  S temporaryFile=join(temporaryFolder,L"sample.txt");
  if(!createItem(temporaryFile,false)||createItem(temporaryFile,false))return 32;
  if(!DeleteFileW(temporaryFile.c_str())||!RemoveDirectoryW(temporaryFolder.c_str()))return 33;
  vault::Secret enc,dec;wcscpy_s(enc.pass,L"synthetic test data");wcscpy_s(dec.pass,enc.pass);
  vault::process(name,sealed.c_str(),enc,true);
  vault::process(sealed.c_str(),restored.c_str(),dec,false);
  bool same=dec.data==plain;
  DeleteFileW(name);DeleteFileW(sealed.c_str());DeleteFileW(restored.c_str());
  if(!same)return 18;
  return 0;
 }catch(...){return 20;}
}

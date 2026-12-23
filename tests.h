#pragma once
int tests(){
 try{
  if(folderType(L"Projects")||!folderType(L"gAmEs"))return 19;
  for(const auto& s:shortcuts)if(folderType(s.name)!=&s)return 21;
  files={{L"b10",0,12,1},{L"b2",0,11,2},{L"z",FILE_ATTRIBUTE_DIRECTORY,0,0},{L"a",FILE_ATTRIBUTE_HIDDEN,0,1}};
  arrange();if(view!=std::vector<int>{2,1,0})return 11;
  filter=L"B2";arrange();if(view!=std::vector<int>{1})return 12;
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
  {HANDLE file=CreateFileW(name,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,0,nullptr);
   DWORD count=0;WriteFile(file,plain.data(),DWORD(plain.size()),&count,nullptr);CloseHandle(file);}
  vault::Secret enc,dec;wcscpy_s(enc.pass,L"synthetic test data");wcscpy_s(dec.pass,enc.pass);
  vault::process(name,sealed.c_str(),enc,true);
  vault::process(sealed.c_str(),restored.c_str(),dec,false);
  bool same=dec.data==plain;
  DeleteFileW(name);DeleteFileW(sealed.c_str());DeleteFileW(restored.c_str());
  if(!same)return 18;
  return 0;
 }catch(...){return 20;}
}



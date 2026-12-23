#pragma once
S resolveLocation(S input);
struct Picker {
 S title,dir,name;
 int mode; // 0 folder, 1 open, 2 save, 3 rename
 std::vector<S> entries;
};
S field(HWND h,int id){
 wchar_t buf[MAX_PATH+1]{};GetDlgItemTextW(h,id,buf,MAX_PATH+1);return buf;
}
bool simpleName(const S& s){
 return !s.empty()&&s.size()<MAX_PATH&&s.back()!=L'.'&&s.back()!=L' '&&s.find_first_of(L"\\/:*?\"<>|")==S::npos;
}
void fillPicker(HWND h,Picker& p){
 SetDlgItemTextW(h,111,p.dir.c_str());SendDlgItemMessageW(h,114,LB_RESETCONTENT,0,0);p.entries.clear();
 auto add=[&](const S& title,S value){
  SendDlgItemMessageW(h,114,LB_ADDSTRING,0,(LPARAM)title.c_str());p.entries.push_back(value);
 };
 for(auto& drive:drives)add(L"[Drive]   "+drive,drive);
 WIN32_FIND_DATAW f{};HANDLE handle=FindFirstFileW(join(p.dir,L"*").c_str(),&f);
 if(handle!=INVALID_HANDLE_VALUE){
  do{
   if(f.dwFileAttributes&(FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_SYSTEM))continue;
   S s=f.cFileName;if(s==L"."||s==L"..")continue;
   if(f.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)add(L"[Folder]   "+s,join(p.dir,s));
   else if(p.mode)add(s,join(p.dir,s));
  }while(FindNextFileW(handle,&f));
  FindClose(handle);
 }
}
INT_PTR CALLBACK pickerProc(HWND h,UINT m,WPARAM w,LPARAM lp){
 auto p=(Picker*)GetWindowLongPtrW(h,DWLP_USER);
 if(m==WM_INITDIALOG){
  p=(Picker*)lp;SetWindowLongPtrW(h,DWLP_USER,lp);SetWindowTextW(h,p->title.c_str());
  SetDlgItemTextW(h,115,p->name.c_str());SendDlgItemMessageW(h,115,EM_SETLIMITTEXT,MAX_PATH-1,0);
  if(!p->mode)ShowWindow(GetDlgItem(h,115),SW_HIDE);
  if(p->mode!=3)fillPicker(h,*p);
  return TRUE;
 }
 if(!p||m!=WM_COMMAND)return FALSE;
 int id=LOWORD(w);
 if(id==IDCANCEL){EndDialog(h,0);return TRUE;}
 if(id==112||id==113||(id==IDOK&&GetFocus()==GetDlgItem(h,111))){
  auto dir=resolveLocation(id==113?join(p->dir,L".."):field(h,111));
  if(dir.empty())MessageBoxW(h,L"Choose a valid local folder.",L"DriveX",0);
  else{p->dir=dir;fillPicker(h,*p);SetFocus(GetDlgItem(h,114));}return TRUE;
 }
 if(id==114&&(HIWORD(w)==LBN_DBLCLK||HIWORD(w)==LBN_SELCHANGE)){
  int i=int(SendDlgItemMessageW(h,114,LB_GETCURSEL,0,0));if(i<0||i>=int(p->entries.size()))return TRUE;
  S value=p->entries[i];
  if(PathIsDirectoryW(value.c_str())){
   if(HIWORD(w)==LBN_DBLCLK){p->dir=value;fillPicker(h,*p);}
   return TRUE;
  }
  SetDlgItemTextW(h,115,PathFindFileNameW(value.c_str()));
  if(HIWORD(w)!=LBN_DBLCLK||p->mode!=1)return TRUE;
  id=IDOK;
 }
 if(id==IDOK){
  if(!p->mode){
   int i=int(SendDlgItemMessageW(h,114,LB_GETCURSEL,0,0));
   if(i>=0&&i<int(p->entries.size()))p->dir=p->entries[i];
  }else{
   p->name=field(h,115);
   if(!simpleName(p->name)){MessageBoxW(h,L"Enter a valid file or folder name.",L"DriveX",0);return TRUE;}
   if(p->mode==2&&p->title==L"Encrypted copy"&&_wcsicmp(PathFindExtensionW(p->name.c_str()),L".dxv"))p->name+=L".dxv";
  }
  EndDialog(h,IDOK);return TRUE;
 }
 return FALSE;
}
S pickFolder(S title=L"Destination folder",int mode=0,S name=L""){
 Picker p{title,path,name,mode,{}};
 if(DialogBoxParamW(instance,MAKEINTRESOURCEW(mode==3?120:110),win,pickerProc,(LPARAM)&p)!=IDOK)return L"";
 return mode?join(p.dir,p.name):p.dir;
}

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <shlwapi.h>
#include <string>
#include <vector>
#include <algorithm>
#include <atomic>
#include <thread>
#include <memory>
#include <mutex>
#include "vault.h"
using S=std::wstring;
using std::to_wstring;
constexpr UINT scanned=WM_APP+1;
HWND win,search,address;
HINSTANCE instance;
int W,H,sel=-1,scroll=0,hover=-1,page=0,sortCol=0,game=0;
bool desc=false,loading=false,full=false,hidden=false;
std::vector<S> tabs;
int activeTab=0;
S path,filter,notice;
bool cutting=false;
std::vector<S> past,future;
struct Item {S name; DWORD attr; ULONGLONG size,stamp; bool dir()const{return attr&FILE_ATTRIBUTE_DIRECTORY;}};
std::vector<Item> files;
std::vector<int> view;
S root(){return path.substr(0,3);}
S join(S a,const S& b){return a+(a.back()==L'\\'?L"":L"\\")+b;}
S chosen(){return sel<0?L"":join(path,files[view[sel]].name);}
S formatSize(ULONGLONG n){
 wchar_t buf[64]; StrFormatByteSizeW(n,buf,64);return buf;
}
S dateStr(ULONGLONG value){
 FILETIME t{DWORD(value),DWORD(value>>32)},local{};SYSTEMTIME st{};
 FileTimeToLocalFileTime(&t,&local);FileTimeToSystemTime(&local,&st);
 wchar_t b[56]{};GetDateFormatW(LOCALE_USER_DEFAULT,DATE_SHORTDATE,&st,nullptr,b,56);return b;
}
S label(S r){
 wchar_t name[256]{};
 GetVolumeInformationW(r.c_str(),name,256,nullptr,nullptr,nullptr,nullptr,0);
 return S(name[0]?name:L"Drive")+L" ("+r.substr(0,2)+L")";
}
void repaint(){InvalidateRect(win,nullptr,FALSE);}
#include "selection.h"
void arrange(){
 view.clear();scroll=0;clearSelection();
 for(int i=0;i<int(files.size());++i){
  auto& f=files[i];
  if((hidden || !(f.attr&(FILE_ATTRIBUTE_SYSTEM|FILE_ATTRIBUTE_HIDDEN))) &&
    (filter.empty()||StrStrIW(f.name.c_str(),filter.c_str())))view.push_back(i);
 }
 std::sort(view.begin(),view.end(),[](int x,int y){
  auto& a=files[x];auto& b=files[y];
  if(a.dir()!=b.dir())return a.dir();
  int c=0;
  if(sortCol==1)c=(a.stamp>b.stamp)-(a.stamp<b.stamp);
  if(sortCol==2)c=(a.size>b.size)-(a.size<b.size);
  if(!c)c=StrCmpLogicalW(a.name.c_str(),b.name.c_str());
  return desc?c>0:c<0;
 });
 if(win)repaint();
}
struct Result {std::vector<Item> items; S error;};
std::atomic<unsigned> generation{};
std::thread worker;
std::mutex resultLock;
std::unique_ptr<Result> result;
S volumeName,fsName;
ULONGLONG capacity=0,freeSpace=0;
std::vector<S> drives;
void loadVolumes();
void scan(){
 const auto ticket=++generation;
 if(worker.joinable())worker.join();
 loading=true;files.clear();view.clear();clearSelection();scroll=0;notice.clear();
 S p=path;
 worker=std::thread([p,ticket]{
  auto out=std::make_unique<Result>();
  WIN32_FIND_DATAW d{};
  HANDLE h=FindFirstFileExW(join(p,L"*").c_str(),FindExInfoBasic,&d,FindExSearchNameMatch,nullptr,0);
  if(h==INVALID_HANDLE_VALUE){
   if(GetLastError()!=ERROR_FILE_NOT_FOUND)out->error=L"Cannot read this folder. Check permissions or reconnect the drive.";
  }else{
   do{
    if(ticket!=generation)break;
    if(wcscmp(d.cFileName,L".") && wcscmp(d.cFileName,L".."))
     out->items.push_back({d.cFileName,d.dwFileAttributes,(ULONGLONG(d.nFileSizeHigh)<<32)|d.nFileSizeLow,
      (ULONGLONG(d.ftLastWriteTime.dwHighDateTime)<<32)|d.ftLastWriteTime.dwLowDateTime});
   }while(FindNextFileW(h,&d));
   if(GetLastError()!=ERROR_NO_MORE_FILES)out->error=L"Folder read interrupted.";
   FindClose(h);
  }
  if(ticket==generation){
   std::lock_guard<std::mutex> guard(resultLock);result=std::move(out);PostMessageW(win,scanned,ticket,0);
  }
 });
 drives.clear(); DWORD mask=GetLogicalDrives();
 for(int i=0;i<26;i++)if(mask&(1UL<<i)){
  S r=L"A:\\";r[0]=wchar_t('A'+i);UINT t=GetDriveTypeW(r.c_str());
  if(t==DRIVE_FIXED||t==DRIVE_REMOVABLE)drives.push_back(r);
 }
 auto current=std::find(drives.begin(),drives.end(),root());
 if(current!=drives.end() && current-drives.begin()>=3)std::rotate(drives.begin(),current,current+1);
 wchar_t fs[64]{};
 volumeName=label(root());GetVolumeInformationW(root().c_str(),nullptr,0,nullptr,nullptr,nullptr,fs,64);fsName=fs;
 ULARGE_INTEGER total{},avail{};GetDiskFreeSpaceExW(root().c_str(),&avail,&total,nullptr);
 capacity=total.QuadPart;freeSpace=avail.QuadPart;if(page==9)loadVolumes();repaint();
}
void navigate(S p,bool record=true){
 if(p.empty())return;
 if(record && p!=path){past.push_back(path);future.clear();}
 path=p;
 if(tabs.empty())tabs.push_back(path);else tabs[activeTab]=path;
 filter.clear();SetWindowTextW(search,L"");scan();
}
void message(S msg){MessageBoxW(win,msg.c_str(),L"DriveX",MB_OK|MB_ICONINFORMATION);}
bool confirm(S msg){return MessageBoxW(win,msg.c_str(),L"DriveX",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES;}
#include "dialogs.h"
#include "sharing.h"
#include "operations.h"
static vault::Secret* secret;
static bool sealing;
INT_PTR CALLBACK password(HWND h,UINT m,WPARAM w,LPARAM){
 if(m==WM_INITDIALOG){
  for(int id:{102,104})SendDlgItemMessageW(h,id,EM_SETLIMITTEXT,256,0);
  if(!sealing){ShowWindow(GetDlgItem(h,103),SW_HIDE);ShowWindow(GetDlgItem(h,104),SW_HIDE);}
  return TRUE;
 }
 if(m==WM_COMMAND && LOWORD(w)==IDOK){
  GetDlgItemTextW(h,102,secret->pass,257);
  wchar_t other[257]{};GetDlgItemTextW(h,104,other,257);
  bool ok=wcslen(secret->pass)>=12 && (!sealing||wcscmp(other,secret->pass)==0);
  SecureZeroMemory(other,sizeof other);
  if(!ok){MessageBoxW(h,L"Use 12 or more characters. Both entries must match.",L"Check passphrase",0);return TRUE;}
  EndDialog(h,IDOK);return TRUE;
 }
 if(m==WM_COMMAND && LOWORD(w)==IDCANCEL){EndDialog(h,IDCANCEL);return TRUE;}return FALSE;
}
void protect(bool seal){
 S in=pickFolder(seal?L"Select a file to encrypt":L"Select an encrypted copy",1);if(in.empty())return;
 S out=pickFolder(seal?L"Encrypted copy":L"Restore to a new file — include extension",2);if(out.empty())return;
 vault::Secret s;secret=&s;sealing=seal;
 int answer=int(DialogBoxW(instance,MAKEINTRESOURCEW(100),win,password));secret=nullptr;
 if(answer!=IDOK)return;
 try{vault::process(in.c_str(),out.c_str(),s,seal);message(seal?L"Encrypted copy saved. Original is unchanged. Test restore before relying on this copy.":L"Verified and restored. This new file is unencrypted.");}
 catch(...){message(L"Could not finish. Check password, file integrity, permissions, size (1 byte–64 MiB) and choose a new output name.");}
 scan();
}

constexpr COLORREF bg=RGB(24,24,24),panel=RGB(31,31,31),line=RGB(54,54,54),fg=RGB(244,244,244),muted=RGB(185,187,191),blue=RGB(119,204,249),gold=RGB(255,206,74);
HDC dc;
struct Hit{RECT r;int id;};std::vector<Hit> hits;
void rect(int x,int y,int w,int h,COLORREF c,int radius=0){
 if(w<=0||h<=0)return;
 auto b=CreateSolidBrush(c);auto prev=SelectObject(dc,b);
 if(radius)RoundRect(dc,x,y,x+w,y+h,radius,radius);else Rectangle(dc,x,y,x+w,y+h);
 SelectObject(dc,prev);DeleteObject(b);
}
void text(int x,int y,int width,int height,const S& s,int size=15,COLORREF color=fg,bool bold=false,bool center=false,bool icon=false){
 HFONT f=CreateFontW(-size,0,0,0,bold?600:400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,icon?L"Segoe Fluent Icons":L"Segoe UI");
 auto prev=SelectObject(dc,f);SetTextColor(dc,color);
 RECT r{x,y,x+width,y+height};DrawTextW(dc,s.c_str(),int(s.size()),&r,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX|(center?DT_CENTER:0));
 SelectObject(dc,prev);DeleteObject(f);
}
void glyph(int x,int y,wchar_t ch,COLORREF c=fg,int size=17){text(x,y,32,32,S(1,ch),size,c,false,true,true);}
void hit(int x,int y,int w,int h,int id){hits.push_back({{x,y,x+w,y+h},id});}
int at(int x,int y){for(auto it=hits.rbegin();it!=hits.rend();++it)if(PtInRect(&it->r,{x,y}))return it->id;return -1;}
void button(int x,int y,int w,S title,int id,bool primary=false){
 rect(x,y,w,36,primary?(hover==id?RGB(164,221,255):blue):(hover==id?RGB(68,68,68):RGB(47,47,47)),9);
 text(x+5,y,w-10,36,title,14,primary?bg:fg,true,true);hit(x,y,w,36,id);
}
void nav(int y,int id,wchar_t ch,S name,bool active=false,COLORREF tint=fg){
 if(active||hover==id)rect(7,y,195,36,active?RGB(51,57,62):line,8);
 if(active)rect(7,y+8,3,20,blue,3);
 glyph(15,y+2,ch,tint);text(54,y,144,36,name,15);hit(7,y,195,36,id);
}
void folderIcon(int x,int y,int n){
 rect(x,y,n/2,n/3,RGB(226,162,45),n/8);
 rect(x,y+n/8,n,n*2/3,RGB(237,175,53),n/8);
 rect(x,y+n/4,n,n*3/5,gold,n/9);
}
int rows(){return std::max(1,(H-173)/38);}
void gameStation(){
 rect(0,0,W,H,RGB(13,16,22));
 text(40,22,300,44,L"DriveX    /    Game Station",22,fg,true);
 text(W-270,22,220,44,L"OFFLINE DEMO     •     ESC to exit",13,blue);
 const wchar_t* games[]={L"APEX 86",L"LUNAR",L"ROAR",L"GROVE",L"BLOCK 9"};
 COLORREF colors[]={RGB(255,175,96),RGB(126,179,237),RGB(251,91,70),RGB(110,207,168),RGB(223,217,184)};
 int w=(W-126)/5,h=std::min(w*3/2,H-265),y=(H-h)/2-22;
 for(int i=0;i<5;i++){
  int x=39+i*(w+12);COLORREF c=colors[i];
  if(i==game){rect(x-5,y-5,w+10,h+10,fg,12);rect(x-2,y-2,w+4,h+4,bg,10);}
  rect(x,y,w,h,c,8);
  text(x+12,y+10,w-24,24,L"DX   /   00"+to_wstring(i+1),12,bg,true);
  text(x+10,y+36,w-20,52,games[i],w/6,bg,true);
  int a=std::min(w-12,h-100);
  for(int j=0;j<9;j++){
   int z=a-j*a/10;int left=x+(w-z)/2+(i==1?j*2:0);
   int top=y+h-a+(a-z)/2-6;
   COLORREF ink=RGB(25,29,39);
   if(i==0){
    if(!j)rect(left+a/4,top,a/2,a/2,RGB(235,61,32),a/2);
    POINT mountain[]={{left,top+z},{left+z/2,top+z/4},{left+z,top+z}};
    auto brush=CreateSolidBrush(j%2?c:ink);auto prev=SelectObject(dc,brush);
    Polygon(dc,mountain,3);SelectObject(dc,prev);DeleteObject(brush);
   }else if(i==2){
    POINT slash[]={{x+4+j*w/11,y+h-6},{x+4+j*w/11+w/7,top},{x+4+j*w/11+w/5,top}};
    auto brush=CreateSolidBrush(ink);auto prev=SelectObject(dc,brush);Polygon(dc,slash,3);SelectObject(dc,prev);DeleteObject(brush);
   }else if(i==3){
    int d=a/3-4;rect(x+(w-a)/2+j%3*(d+4),y+h-a+j/3*(d+4),d,d,ink,d);
   }else if(i==4){
    int d=w/10;int height=a*(1+(j*5)%9)/10;rect(x+5+j*d,y+h-height-5,d-2,height,ink);
   }else rect(left,top,z,z,j%2?c:ink,a);
  }
  hit(x,y,w,h,200+i);
 }
 text(40,y+h+14,W-370,46,games[game],27,fg,true);
 text(40,y+h+60,W-100,28,L"Sample library only. No game files are scanned or launched.",16,muted);
 button(W-220,y+h+22,174,L"Exit full screen",10,true);
 text(40,H-50,W-80,32,L"←   →    Browse       •       Enter   Preview       •       Esc   Return to files",15,muted);
}
void content(){
 int x=244,y=156,w=W-x-35;
 const wchar_t* headers[]={L"",L"Private Vault",L"Backups",L"Drive health",L"Settings",L"Safe eject",L"Transfers"};
 text(x,y,w,52,headers[page],29,fg,true);y+=72;
 auto row=[&](S s){text(x,y,w,32,s,16,muted);y+=34;};
 if(page==1 || page==5){
  int cx=x+w/2;
  if(page==1){
   rect(cx-75,y,150,114,RGB(28,79,161),24);rect(cx-66,y+9,132,96,RGB(20,49,104),16);
   rect(cx-29,y+28,58,58,RGB(192,207,222),58);glyph(cx-16,y+41,0xe72e,bg,21);
  }else{
   rect(cx-86,y+12,172,91,RGB(65,68,77),18);rect(cx-86,y+7,172,87,line,16);
   rect(cx+45,y+79,20,3,blue);
  }
  y+=126;
  text(x,y,w,38,page==1?L"Encrypted file copies":volumeName,22,fg,true,true);y+=46;
  if(page==1){
   text(x,y,w,30,L"One file at a time, up to 64 MiB. Original and restored files stay unencrypted.",15,muted,false,true);
   text(x,y+28,w,30,L"Use a unique passphrase. No password recovery. Keep a separate backup.",15,muted,false,true);
   button(cx-180,y+75,174,L"Encrypt a copy",31,true);button(cx+6,y+75,174,L"Restore a file",32);
  }else{
   text(x,y,w,30,L"Close open files. Select the correct USB device in Windows and wait for confirmation.",15,muted,false,true);
   button(cx-120,y+50,240,L"Open Windows Safe Removal",33,true);
  }
 }else if(page==2){
  row(L"Copy a folder to a separate destination using Windows.");
  row(L"Each backup is a full copy. Existing names are kept separate.");
  row(L"Choose a different physical drive for protection from disk failure.");
  button(x,y+20,200,L"Choose source folder",34,true);
 }else if(page==3){
  row(volumeName);row(L"File system     "+(fsName.empty()?L"Unavailable":fsName));
  row(L"Capacity         "+formatSize(capacity));row(L"Available        "+formatSize(freeSpace));
  row(L"SMART and temperature are not monitored.");
  button(x,y+18,215,L"Refresh drive details",35,true);
 }else if(page==4){
  row(L"DriveX     /     Desktop preview 0.4");
  row(L"Wi-Fi sharing is opt-in. No telemetry or cloud sync.");
  row(L"Vault protection applies only to encrypted copies.");
  button(x,y+18,252,hidden?L"Hide hidden and system files":L"Show hidden and system files",36);
 }else{
  row(clip.empty()?L"No pending transfer.":(cutting?L"Ready to move: ":L"Ready to copy: ")+to_wstring(clip.size())+L" items");
  row(L"Select files or folders, copy or cut, then paste in the destination.");
  row(L"Windows displays progress while copying.");
  if(!clip.empty())button(x,y+22,180,L"Clear selection",37);
 }
}
#include "navigation.h"
const Shortcut* folderType(const S& name){
 for(const auto& s:shortcuts)if(!_wcsicmp(s.name,name.c_str()))return &s;
 return nullptr;
}
void list(){
 int end=W-255,mid=end-210,x=215;
 rect(end,95,1,H-125,line);
 text(x+22,99,mid-x-22,35,L"Name"+S(sortCol==0?(desc?L"  ↓":L"  ↑"):L""),14,muted);
 text(mid,99,119,35,L"Date modified",14,muted);text(end-86,99,80,35,L"Size",14,muted);
 hit(x,99,mid-x,36,40);hit(mid,99,120,36,41);hit(end-90,99,90,36,42);
 rect(x,135,end-x,1,line);
 if(view.empty())text(x+20,168,end-x-40,40,loading?L"Reading folder…":!notice.empty()?notice:filter.empty()?L"This folder is empty":L"No matches",15,muted);
 for(int j=0;j<rows() && scroll+j<int(view.size());j++){
  int n=scroll+j,y=140+j*38;auto& f=files[view[n]];
  if(selected(n)||hover==1000+n)rect(x+4,y,end-x-12,36,selected(n)?RGB(53,70,84):line,7);
  if(f.dir()){
   auto type=folderType(f.name);
   if(type)glyph(x+10,y+2,type->icon,type->color,20);
   else folderIcon(x+15,y+9,22);
  }else glyph(x+10,y+2,0xe8a5,muted);
  text(x+48,y,mid-x-56,36,f.name);text(mid,y,115,36,dateStr(f.stamp),14,muted);
  if(!f.dir())text(end-86,y,79,36,formatSize(f.size),14,muted);
  hit(x,y,end-x,36,1000+n);
 }
 if(int(view.size())>rows()){
  int track=H-180,thumb=std::max(18,track*rows()/int(view.size()));
  rect(end-5,140+(track-thumb)*scroll/(int(view.size())-rows()),3,thumb,muted,3);
 }
 int a=end+19;
 text(a,113,210,30,L"Details",16,fg,true);
 if(marked>1){
  text(a,175,215,42,to_wstring(marked)+L" selected",22,fg,true);
  button(a,242,215,L"Copy to…",51,true);
  button(a,288,215,L"Move to…",52);
  button(a,334,215,L"Clear selection",63);
 }else if(sel>=0){
  auto& f=files[view[sel]];
  bool games=f.dir()&&!_wcsicmp(f.name.c_str(),L"Games");
  if(f.dir()){
   auto type=folderType(f.name);
   if(type)text(a,167,214,100,S(1,type->icon),74,type->color,false,true,true);
   else folderIcon(a+60,171,94);
  }else glyph(a+91,195,0xe8a5,blue,30);
  text(a,282,215,38,f.name,20,fg,true);
  text(a,324,215,28,f.dir()?L"File folder":formatSize(f.size),15,muted);
  text(a,360,215,28,L"Modified    "+dateStr(f.stamp),14,muted);
  button(a,416,215,games?L"Game Station demo":L"Open",games?10:50,true);
  if(games)button(a,508,215,L"Open folder",50);button(a,462,215,L"Copy to…",51);
 }else{
  text(a,167,214,100,S(1,0xeda2),76,blue,false,true,true);text(a,288,213,32,volumeName,18,fg,true);
  text(a,330,215,26,fsName+L"    •    "+formatSize(capacity),15,muted);
  text(a,366,215,26,formatSize(freeSpace)+L" free",15,muted);
  button(a,416,215,L"Open Game Station",10,true);
 }
}



void draw(HDC target){
 dc=target;SetBkMode(dc,TRANSPARENT);SelectObject(dc,GetStockObject(NULL_PEN));hits.clear();
 rect(0,0,W,H,bg);if(full){gameStation();return;}
 rect(0,0,W,94,panel);rect(0,94,W,1,line);
 glyph(9,8,0xe72b,past.empty()?muted:fg);hit(9,8,32,32,1);
 glyph(52,8,0xe72a,future.empty()?muted:fg);hit(52,8,32,32,2);
 glyph(95,8,0xe74a);hit(95,8,32,32,3);glyph(138,8,0xe72c);hit(138,8,32,32,4);
 rect(181,7,W-445,34,line,9);glyph(186,8,0xeda2,blue);
 text(225,7,W-495,34,page==pcPage?L"This PC":L"This PC   ›   "+volumeName+(path.size()>3?L"   ›   "+path.substr(3):L""));
 hit(181,7,W-445,34,69);rect(W-254,7,244,34,line,8);glyph(W-251,8,0xe721,muted);
 int x=12;
 auto tool=[&](int id,S name,wchar_t icon,int w){
  if(hover==id)rect(x,51,w,36,line,7);
  glyph(x,53,icon);text(x+34,51,w-34,36,name,14);hit(x,51,w,36,id);x+=w+5;
 };
 tool(28,L"New  ▾",0xe710,91);tool(21,L"Cut",0xe8c6,65);tool(22,L"Copy",0xe8c8,79);tool(23,L"Paste",0xe77f,80);
 tool(24,L"Rename",0xe8ac,91);tool(25,L"Delete",0xe74d,84);tool(26,L"Transfers",0xe8ab,98);
 tool(27,shareOpen()?L"Stop share":L"Wi-Fi share",0xe701,115);
 if(!page)tool(65,L"Select ▾",0xe762,98);
 int pos=W-42;
 glyph(pos,53,0xe710);hit(pos,52,32,32,70);
 for(int i=int(tabs.size())-1;i>=0;i--){
  int width=std::min(158,(W-918)/int(tabs.size()));
  pos-=width+2;
  rect(pos,53,width,35,i==activeTab&&!page?RGB(62,64,68):line,7);
  text(pos+9,53,width-32,35,tabs[i].size()==3?tabs[i]:PathFindFileNameW(tabs[i].c_str()),13);
  hit(pos,53,width,35,71+i);
  if(tabs.size()>1){text(pos+width-23,53,22,35,L"×",15,muted,false,true);hit(pos+width-23,53,22,35,81+i);}
 }
 rect(0,95,210,H-127,RGB(27,27,27));rect(210,95,1,H-127,line);
 sidePanel(); if(page==pcPage)landing();else if(page)content();else list();
 rect(0,H-32,W,32,panel);rect(0,H-32,W,1,line);
 text(20,H-32,W-360,32,page==pcPage?to_wstring(volumes.size())+L" drives":to_wstring(view.size())+L" items"+(marked?L"    |    "+to_wstring(marked)+L" selected":L"")+(!clip.empty()?L"     •     Ready to paste":L""),13,muted);
 text(W-250,H-32,240,32,shareOpen()?L"Wi-Fi window open    |    F11 Games":L"Local only     |     F11   Game Station",13,muted);
}
WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
void toggle(){
 full=!full;ShowWindow(search,full?SW_HIDE:SW_SHOW);SetFocus(win);
 if(full){
  GetWindowPlacement(win,&placement);MONITORINFO info{};info.cbSize=sizeof(info);
  GetMonitorInfoW(MonitorFromWindow(win,MONITOR_DEFAULTTONEAREST),&info);
  auto r=info.rcMonitor;SetWindowLongPtrW(win,GWL_STYLE,WS_POPUP|WS_VISIBLE|WS_CLIPCHILDREN);
  SetWindowPos(win,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);
 }else{
  SetWindowLongPtrW(win,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE|WS_CLIPCHILDREN);
  SetWindowPlacement(win,&placement);SetWindowPos(win,nullptr,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE|SWP_FRAMECHANGED|SWP_NOZORDER);
 }repaint();
}
void shell(S p){
 if(PathIsDirectoryW(p.c_str())||PathMatchSpecW(p.c_str(),L"*.lnk;*.url;*.zip;*.cab;*.7z;*.rar;*.library-ms;*.search-ms;*.explorercommand;*.scf")){
  message(L"Opening shortcuts or shell folders is disabled in DriveX.");return;
 }
 SHELLEXECUTEINFOW info{};info.cbSize=sizeof info;info.hwnd=win;info.fMask=SEE_MASK_INVOKEIDLIST|SEE_MASK_NOASYNC;
 info.lpFile=p.c_str();info.lpVerb=L"open";info.nShow=SW_SHOWNORMAL;
 if(!ShellExecuteExW(&info))message(L"Windows could not open this item.");
}
void editLocation(){
 SetWindowTextW(address,path.c_str());
 ShowWindow(address,SW_SHOW);
 SetFocus(address);
 SendMessageW(address,EM_SETSEL,0,-1);
}
S resolveLocation(S input){
 auto first=input.find_first_not_of(L" \t\"");
 if(first==S::npos)return {};
 input=input.substr(first,input.find_last_not_of(L" \t\"")-first+1);
 std::replace(input.begin(),input.end(),L'/',L'\\');
 if(input.rfind(L"\\\\",0)==0)return {};
 if(input.size()==2 && input[1]==L':')input+=L"\\";
 if(input.front()==L'\\')input=root().substr(0,2)+input;
 else if(input.find(L':')==S::npos)input=join(path,input);
 if(input.size()<3||input[1]!=L':'||input[2]!=L'\\'||input.find(L':',2)!=S::npos)return {};
 wchar_t buf[MAX_PATH]{};
 DWORD n=GetFullPathNameW(input.c_str(),MAX_PATH,buf,nullptr);
 if(!n||n>=MAX_PATH)return {};
 S resolved=buf;
 while(resolved.size()>3&&resolved.back()==L'\\')resolved.pop_back();
 UINT type=GetDriveTypeW(resolved.substr(0,3).c_str());
 if(type!=DRIVE_FIXED&&type!=DRIVE_REMOVABLE)return {};
 return PathIsDirectoryW(resolved.c_str())?resolved:S{};
}
void finishLocation(bool submit){
 wchar_t buf[MAX_PATH+2]{};
 GetWindowTextW(address,buf,MAX_PATH+2);
 S p=submit?resolveLocation(buf):S{};
 SetFocus(win);
 if(!submit)return;
 if(p.empty()){
  message(L"Enter an existing local folder path, such as G:\\ or C:\\Windows.");
  editLocation();SetWindowTextW(address,buf);SendMessageW(address,EM_SETSEL,0,-1);
  return;
 }
 page=0;navigate(p);
}
void action(int id){
 if(id<0)return;
 if(id==10){toggle();return;}
 if(full){
  if(id>=200 && id<205)game=id-200;
  if(id==50)message(L"Demo only. No game will launch.");
  repaint();return;
 }

 if(id==6){
  SetWindowTextW(search,L"");clearSelection();page=pcPage;
  if(page==pcPage)loadVolumes();repaint();return;
 }
 if(id==7){page=0;navigate(root());return;}
 if(id>=55&&id<=60){shortcut(id-55);return;}
 if(id==66||id==67){driveOffset=std::clamp(driveOffset+(id==66?-1:1),0,maxOffset());repaint();return;}
 if(page && (id==1||id==3)){page=0;repaint();return;}
 if(page && id==4){scan();return;}
 if(id==69){editLocation();return;}
 if(id>=70&&id<90){
  if(id==70){
   if(tabs.size()>=4 || W-918<85*int(tabs.size()+1)){message(L"Expand the window or close a tab. Up to four folders can be open.");return;}
   tabs.push_back(path);activeTab=int(tabs.size())-1;
  }else if(id>=81){
   int n=id-81;if(n>=int(tabs.size())||tabs.size()==1)return;
   tabs.erase(tabs.begin()+n);if(activeTab>=n && activeTab>0)--activeTab;
  }else if(id-71<int(tabs.size()))activeTab=id-71;
  past.clear();future.clear();page=0;navigate(tabs[activeTab],false);return;
 }
 if(id>=1000){selectRow(id-1000,GetKeyState(VK_CONTROL)<0,GetKeyState(VK_SHIFT)<0);repaint();return;}
 if(id>=11&&id<=15){page=id-10;clearSelection();repaint();return;}
 if(id>=100&&id<100+int(drives.size())){page=0;navigate(drives[id-100]);return;}
 if(id==26){page=6;clearSelection();repaint();return;}
 if(id==31||id==32){protect(id==31);return;}
 if(id==33){
  if(shareOpen()){message(L"Stop Wi-Fi sharing before ejecting.");return;}
  wchar_t dir[MAX_PATH]{};GetSystemDirectoryW(dir,MAX_PATH);
  S exe=join(dir,L"rundll32.exe");
  if((INT_PTR)ShellExecuteW(win,L"open",exe.c_str(),L"shell32.dll,Control_RunDLL hotplug.dll",dir,SW_SHOW)<=32)
   message(L"Use Safely Remove Hardware in the Windows system tray.");
  return;
 }
 if(id==34){S src=pickFolder(L"Source folder");if(!src.empty())batchTransfer({src},pickFolder(),false);return;}
 if(id==35){scan();return;}
 if(id==36){hidden=!hidden;arrange();return;}
 if(id==37){clip.clear();cutting=false;repaint();return;}
 if(id==27){
  if(page&&!shareOpen()){message(L"Open the folder containing the files you want to share first.");return;}
  if(shareOpen()){if(confirm(L"Stop sharing and disconnect all phones?"))stopSharing();}
  else if(!launchSharing()){stopSharing();message(L"Cannot open Wi-Fi sharing.");}
  repaint();return;
 }
 if(page && id>=20){message(L"Open a folder or drive first.");return;}
 page=0;repaint();
 if(id==1&&!past.empty()){future.push_back(path);S p=past.back();past.pop_back();navigate(p,false);}
 if(id==2&&!future.empty()){past.push_back(path);S p=future.back();future.pop_back();navigate(p,false);}
 if(id==3 && path.size()>3){S p=path.substr(0,path.find_last_of(L'\\'));if(p.size()==2)p+=L"\\";navigate(p);}
 if(id==4)scan();


 if(id>=40&&id<=42){desc=sortCol==id-40?!desc:false;sortCol=id-40;arrange();}
 if(id==28||id==65){
  HMENU menu=CreatePopupMenu();
  if(id==28){
   AppendMenuW(menu,MF_STRING,29,L"New file…\tCtrl+N");
   AppendMenuW(menu,MF_STRING,20,L"New folder…\tCtrl+Shift+N");
  }else{
   AppendMenuW(menu,MF_STRING,62,L"Select all\tCtrl+A");
   AppendMenuW(menu,MF_STRING,63,L"Select none\tCtrl+Shift+A");
   AppendMenuW(menu,MF_STRING,64,L"Invert selection\tCtrl+I");
  }
  POINT pt{id==28?12:670,89};ClientToScreen(win,&pt);
  int choice=TrackPopupMenu(menu,TPM_RETURNCMD,pt.x,pt.y,0,win,nullptr);
  DestroyMenu(menu);if(choice)action(choice);return;
 }
 if(id==62||id==64){selectGroup(id==64);return;}
 if(id==63){clearSelection();return;}
 if(id==20||id==29){newItem(id==20);return;}
 if(id==23){
  if(clip.empty())message(L"Use Copy or Cut in DriveX first.");else batchTransfer(clip,path,cutting,true);
  return;
 }
 if(sel<0)return;
 if(id==51||id==52){auto items=selection();batchTransfer(items,pickFolder(),id==52);return;}
 if(id==21||id==22){clip=selection();cutting=id==21;return;}
 if(id==25){deleteItems(selection());return;}
 if(id==53){copyPaths(selection());return;}
 if(marked>1){if(id==50||id==24)message(L"Select one item to open or rename.");return;}
 auto src=chosen();
 if(id==50){
  if(files[view[sel]].dir())navigate(src);
  else if(confirm(L"Open with Windows? Only open files you trust.\n\n"+src))shell(src);
 }
 if(id==24){
  S dst=pickFolder(L"Rename",3,PathFindFileNameW(src.c_str()));
  if(!dst.empty()&&!MoveFileW(src.c_str(),dst.c_str()))message(L"Rename failed. Choose a new name.");
  scan();
 }
}
void keys(int k){
 bool ctrl=GetKeyState(VK_CONTROL)<0;
 if(k==VK_F11){toggle();return;}
 if(full){
  if(k==VK_ESCAPE)toggle();
  if(k==VK_LEFT||k==VK_RIGHT)game=(game+(k==VK_LEFT?4:1))%5;
  if(k==VK_RETURN)action(50);repaint();return;
 }
 bool shift=GetKeyState(VK_SHIFT)<0;
 if(k==VK_ESCAPE){
  if(!page&&marked)clearSelection();else{page=0;SetWindowTextW(search,L"");}
  repaint();return;
 }
 if(k==VK_F5){action(4);return;}
 if(k==VK_BACK){action(1);return;}
 if(ctrl&&k==VK_TAB){action(71+(activeTab+(shift?int(tabs.size())-1:1))%int(tabs.size()));return;}
 if(ctrl&&k=='T'){action(70);return;}
 if(ctrl&&k=='W'){if(tabs.size()>1)action(81+activeTab);return;}
 if(page)return;
 if(ctrl){
  if(k=='N')action(shift?20:29);
  if(k=='A')action(shift?63:62);
  if(k=='I')action(64);
  if(k=='F')SetFocus(search);
  if(k=='C')action(shift?53:22);
  if(k=='X')action(21);
  if(k=='V')action(23);
  return;
 }
 if(k==VK_DELETE)action(25);if(k==VK_F2)action(24);if(k==VK_RETURN)action(50);
 if(!view.empty()&&(k==VK_UP||k==VK_DOWN||k==VK_HOME||k==VK_END||k==VK_PRIOR||k==VK_NEXT)){
  int offset=k==VK_PRIOR?-rows():k==VK_NEXT?rows():k==VK_UP?-1:1;
  int n=k==VK_HOME?0:k==VK_END?int(view.size())-1:std::clamp(sel+offset,0,int(view.size())-1);
  selectRow(n,false,shift);
  scroll=std::clamp(scroll,std::max(0,sel-rows()+1),sel);repaint();
 }
}
LRESULT CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
 int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp);
 switch(m){
 case WM_GETMINMAXINFO:reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize={960,752};return 0;
 case WM_SIZE:
  if(wp!=SIZE_MINIMIZED){W=LOWORD(lp);H=HIWORD(lp);if(address)MoveWindow(address,223,14,W-500,22,TRUE);if(search)MoveWindow(search,W-212,14,192,22,TRUE);InvalidateRect(h,nullptr,FALSE);}return 0;
 case WM_CTLCOLOREDIT:SetBkColor((HDC)wp,line);SetTextColor((HDC)wp,fg);{static auto b=CreateSolidBrush(line);return (LRESULT)b;}
 case WM_COMMAND:
  if((HWND)lp==address&&HIWORD(wp)==EN_KILLFOCUS){ShowWindow(address,SW_HIDE);repaint();return 0;}
  if((HWND)lp==search&&HIWORD(wp)==EN_CHANGE){
   wchar_t buf[512]{};GetWindowTextW(search,buf,512);filter=buf;page=0;arrange();
  }return 0;
 case scanned:{
  if(wp==generation){
   std::lock_guard<std::mutex> guard(resultLock);
   if(result){files=std::move(result->items);notice=result->error;result.reset();loading=false;arrange();}
  }return 0;
 }
 case WM_ERASEBKGND:return 1;
 case WM_PAINT:{
  PAINTSTRUCT ps{};auto ctx=BeginPaint(h,&ps);
  auto mem=CreateCompatibleDC(ctx);auto bmp=CreateCompatibleBitmap(ctx,W,H);auto old=SelectObject(mem,bmp);
  draw(mem);BitBlt(ctx,0,0,W,H,mem,0,0,SRCCOPY);SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);EndPaint(h,&ps);return 0;
 }
 case WM_MOUSEMOVE:{int id=at(x,y);if(id!=hover){hover=id;repaint();}return 0;}
 case WM_LBUTTONDOWN:SetFocus(h);if(!full&&!page&&at(x,y)<0&&x>210&&y>95){clearSelection();repaint();}action(at(x,y));return 0;
 case WM_LBUTTONDBLCLK:if(at(x,y)>=1000)action(50);return 0;
 case WM_RBUTTONUP:
  if(!full&&at(x,y)<0&&x>210&&y>95&&y<H-32&&(!page||page==pcPage)){
   SetFocus(h);repaint();HMENU menu=CreatePopupMenu();
   if(!page){
    AppendMenuW(menu,MF_STRING,29,L"New file…\tCtrl+N");
    AppendMenuW(menu,MF_STRING,20,L"New folder…\tCtrl+Shift+N");
    AppendMenuW(menu,MF_STRING,62,L"Select all\tCtrl+A");
    AppendMenuW(menu,MF_STRING,63,L"Select none");
    AppendMenuW(menu,MF_STRING,64,L"Invert selection");
    AppendMenuW(menu,clip.empty()?MF_GRAYED:MF_STRING,23,L"Paste\tCtrl+V");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,40,L"Sort by name");
    AppendMenuW(menu,MF_STRING,41,L"Sort by date");
    AppendMenuW(menu,MF_STRING,42,L"Sort by size");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
   }
   AppendMenuW(menu,MF_STRING,4,L"Refresh\tF5");
   AppendMenuW(menu,MF_STRING,70,L"New tab\tCtrl+T");
   AppendMenuW(menu,MF_STRING,69,L"Go to folder\tCtrl+L");
   if(!page||shareOpen())AppendMenuW(menu,MF_STRING,27,shareOpen()?L"Stop sharing":L"Wi-Fi share");
   POINT pt{x,y};ClientToScreen(h,&pt);
   int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,h,nullptr);
   DestroyMenu(menu);if(choice)action(choice);return 0;
  }
  if(!full&&!page && at(x,y)>=1000){
   SetFocus(h);if(!selected(at(x,y)-1000))selectRow(at(x,y)-1000);repaint();HMENU menu=CreatePopupMenu();
   for(auto pair:std::vector<std::pair<int,S>>{{50,L"Open"},{51,L"Copy to…"},{52,L"Move to…"},{53,L"Copy path"},{62,L"Select all"},{22,L"Copy"},{21,L"Cut"},{24,L"Rename"},{25,L"Delete"}})AppendMenuW(menu,marked>1&&(pair.first==50||pair.first==24)?MF_GRAYED:MF_STRING,pair.first,pair.second.c_str());
   POINT p{x,y};ClientToScreen(h,&p);int id=TrackPopupMenu(menu,TPM_RETURNCMD,p.x,p.y,0,h,nullptr);DestroyMenu(menu);if(id)action(id);
  }return 0;
 case WM_DROPFILES:{
  HDROP drop=(HDROP)wp;Paths items;
  UINT count=DragQueryFileW(drop,0xffffffff,nullptr,0);
  for(UINT i=0;i<count;i++){
   wchar_t src[MAX_PATH]{};
   if(DragQueryFileW(drop,i,nullptr,0)>=MAX_PATH||!DragQueryFileW(drop,i,src,MAX_PATH)){items.clear();break;}
   items.emplace_back(src);
  }
  DragFinish(drop);
  if(page||full||items.empty())message(L"Drop files or folders with supported paths into the Files view.");
  else batchTransfer(items,path,false);return 0;
 }
 case WM_MOUSEWHEEL:if(page==pcPage){action(GET_WHEEL_DELTA_WPARAM(wp)>0?66:67);return 0;}scroll=std::clamp(scroll-GET_WHEEL_DELTA_WPARAM(wp)/40,0,std::max(0,int(view.size())-rows()));repaint();return 0;
 case WM_SYSKEYDOWN:
  if(!full && (wp==VK_LEFT||wp==VK_RIGHT||wp==VK_UP)){action(wp==VK_LEFT?1:wp==VK_RIGHT?2:3);return 0;}
  break;
 case WM_KEYDOWN:keys(int(wp));return 0;
 case WM_DEVICECHANGE:if(wp==0x8004||wp==0x8000){clip.clear();scan();}return 0;
 case WM_TIMER:if(wp==42&&!shareOpen()){stopSharing();repaint();}return 0;
 case WM_DESTROY:stopSharing();++generation;if(worker.joinable())worker.join();PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(h,m,wp,lp);
}
#include "tests.h"
#include "preview.h"
int WINAPI wWinMain(HINSTANCE app,HINSTANCE,PWSTR args,int){
 instance=app;SetErrorMode(SEM_FAILCRITICALERRORS);SetProcessDPIAware();OleInitialize(nullptr);
 if(!wcscmp(args,L"--preview"))return preview(); if(!wcscmp(args,L"--test"))return tests();
 WNDCLASSW c{};c.hInstance=app;c.style=CS_DBLCLKS;c.lpszClassName=L"DriveXLocal";c.lpfnWndProc=proc;
 c.hCursor=LoadCursorW(nullptr,IDC_ARROW);c.hIcon=LoadIconW(nullptr,IDI_APPLICATION);RegisterClassW(&c);
 win=CreateWindowW(c.lpszClassName,L"DriveX    •    Files",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,1240,780,nullptr,nullptr,app,nullptr);
 if(!win)return 1;
 BOOL dark=TRUE;DwmSetWindowAttribute(win,20,&dark,sizeof dark);
 RECT r{};GetClientRect(win,&r);W=r.right;H=r.bottom;
 address=CreateWindowW(L"EDIT",L"",WS_CHILD|ES_AUTOHSCROLL,223,14,W-500,22,win,nullptr,app,nullptr);
 SendMessageW(address,EM_SETLIMITTEXT,MAX_PATH+1,0);
 search=CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,W-212,14,192,22,win,nullptr,app,nullptr);
 HFONT font=CreateFontW(-15,0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
 SendMessageW(address,WM_SETFONT,(WPARAM)font,TRUE);SendMessageW(search,WM_SETFONT,(WPARAM)font,TRUE);SendMessageW(search,0x1501,TRUE,(LPARAM)L"Search this folder");
 path=L"G:\\";
 DWORD mask=GetLogicalDrives();
 for(int i=0;i<26;i++)if(mask&(1UL<<i)){
  S drive=L"A:\\";drive[0]=wchar_t(L'A'+i);
  UINT type=GetDriveTypeW(drive.c_str());
  if((type==DRIVE_FIXED||type==DRIVE_REMOVABLE)&&!_wcsnicmp(label(drive).c_str(),L"External HDD (",14)){path=drive;break;}
 }
 if(GetDriveTypeW(path.c_str())!=DRIVE_FIXED&&GetDriveTypeW(path.c_str())!=DRIVE_REMOVABLE)path=L"C:\\";
 DragAcceptFiles(win,TRUE);navigate(path,false);page=pcPage;loadVolumes();ShowWindow(win,SW_SHOWMAXIMIZED);UpdateWindow(win);
 if(!wcscmp(args,L"--smoke")){
  if(!IsZoomed(win)||page!=pcPage){DestroyWindow(win);return 53;}
  if(!launchSharing()){DestroyWindow(win);return 54;}
  if(WaitForSingleObject(shareProcess,1500)!=WAIT_TIMEOUT){DestroyWindow(win);return 55;}
  stopSharing();
  action(6);UpdateWindow(win);if(page!=pcPage||volumes.empty()){DestroyWindow(win);return 46;}

  action(7);UpdateWindow(win);if(page||path!=root()){DestroyWindow(win);return 48;}
  S before=path; action(at(260,20));
  if(!IsWindowVisible(address)){DestroyWindow(win);return 49;}
  SetWindowTextW(address,L"C:\\Windows");finishLocation(false);
  if(path!=before||IsWindowVisible(address)){DestroyWindow(win);return 50;}
  wchar_t system[MAX_PATH]{};GetSystemDirectoryW(system,MAX_PATH);
  action(69);SetWindowTextW(address,system);finishLocation(true);
  if(path!=system||page!=0||IsWindowVisible(address)||!resolveLocation(L"\\\\server\\share").empty()){DestroyWindow(win);return 51;}
  action(1);if(path!=before){DestroyWindow(win);return 52;}
  action(70);if(tabs.size()!=2){DestroyWindow(win);return 41;}
  action(82);if(tabs.size()!=1){DestroyWindow(win);return 42;}
  toggle();UpdateWindow(win);if(!full||IsWindowVisible(search)){DestroyWindow(win);return 43;}
  keys(VK_RIGHT);if(game!=1){DestroyWindow(win);return 44;}
  keys(VK_ESCAPE);UpdateWindow(win);if(full||!IsWindowVisible(search)){DestroyWindow(win);return 45;}
  DestroyWindow(win);
 }
 MSG msg{};
 while(GetMessageW(&msg,nullptr,0,0)>0){
  if(msg.message==WM_KEYDOWN && !full && (msg.wParam==VK_F4 || (msg.wParam=='L' && GetKeyState(VK_CONTROL)<0))){editLocation();continue;}
  if(msg.hwnd==address&&msg.message==WM_KEYDOWN){
   if(msg.wParam==VK_RETURN||msg.wParam==VK_ESCAPE){finishLocation(msg.wParam==VK_RETURN);continue;}
   if(msg.wParam=='A'&&GetKeyState(VK_CONTROL)<0){SendMessageW(address,EM_SETSEL,0,-1);continue;}
   if(msg.wParam==VK_TAB){SetFocus(search);continue;}
   if(msg.wParam==VK_F11){finishLocation(false);toggle();continue;}
  }
  if(msg.hwnd==search&&msg.message==WM_KEYDOWN&&msg.wParam=='A'&&GetKeyState(VK_CONTROL)<0){SendMessageW(search,EM_SETSEL,0,-1);continue;}
  if(msg.hwnd==search&&msg.message==WM_KEYDOWN&&(msg.wParam==VK_ESCAPE||msg.wParam==VK_RETURN||msg.wParam==VK_F11)){
   SetFocus(win);if(msg.wParam!=VK_RETURN)keys(int(msg.wParam));continue;
  }
  TranslateMessage(&msg);DispatchMessageW(&msg);
 }
 DeleteObject(font);OleUninitialize();return 0;
}










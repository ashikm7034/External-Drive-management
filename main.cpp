#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <mmsystem.h>
#include <dwmapi.h>
#include <shlwapi.h>
#include <cmath>
#include <fstream>
#include <sstream>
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
int W,H,sel=-1,scroll=0,hover=-1,page=0,sortCol=0,game=0,zoomLevel=0,rxSel=-1,rxScroll=0;
bool desc=false,loading=false,full=false,hidden=false,gridView=true;
double ringAnim=1.0;
std::vector<S> tabs;
int activeTab=0;
S path,filter,notice;
bool cutting=false;
std::vector<S> past,future,crumbPaths;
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
#include "games.h"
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
#include "external.h"
#include "thumbnails.h"
void loadVolumes();
void scan(){
 const auto ticket=++generation;thumbs::clear();
 if(worker.joinable())worker.join();
 loading=true;files.clear();view.clear();clearSelection();scroll=0;notice.clear();
 discoverUSB();
 if(!usbPath(root())){
  past.clear();future.clear();clip.clear();tabs.clear();activeTab=0;page=9;
  path=drives.empty()?L"":drives.front();
  if(path.empty()){
   volumeName=L"No USB drive";capacity=freeSpace=0;loading=false;loadVolumes();repaint();return;
  }
  tabs.push_back(path);
 }
 if(!usbPath(path)){path=root();tabs[activeTab]=path;}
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
    if(!(d.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&wcscmp(d.cFileName,L".") && wcscmp(d.cFileName,L".."))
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

 wchar_t fs[64]{};
 volumeName=label(root());GetVolumeInformationW(root().c_str(),nullptr,0,nullptr,nullptr,nullptr,fs,64);fsName=fs;
 ULARGE_INTEGER total{},avail{};GetDiskFreeSpaceExW(root().c_str(),&avail,&total,nullptr);
 capacity=total.QuadPart;freeSpace=avail.QuadPart;if(page==9)loadVolumes();repaint();
}
void navigate(S p,bool record=true){
 if(p.empty()||!usbPath(p)){scan();return;}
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

#include "glass.h"
constexpr COLORREF bg=RGB(25,25,25),panel=RGB(32,32,32),card=RGB(44,44,44),line=RGB(56,56,56),fg=RGB(240,240,240),muted=RGB(160,160,160),blue=RGB(117,187,255),gold=RGB(251,201,69),mint=RGB(106,219,187),coral=RGB(251,146,108),violet=RGB(198,154,252),rose=RGB(255,138,159);
HDC dc;
struct Hit{RECT r;int id;};std::vector<Hit> hits;
void rect(int x,int y,int w,int h,COLORREF c,int radius=0){
 if(w<=0||h<=0)return;
 auto b=CreateSolidBrush(c);auto prev=SelectObject(dc,b);
 if(radius)RoundRect(dc,x,y,x+w,y+h,radius,radius);else Rectangle(dc,x,y,x+w,y+h);
 SelectObject(dc,prev);DeleteObject(b);
}
void box(int x,int y,int w,int h,COLORREF fill,COLORREF border=line,int radius=12,bool=false){
 rect(x,y,w,h,border,radius);rect(x+1,y+1,w-2,h-2,fill,std::max(0,radius-1));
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
 rect(x,y,w,36,primary?(hover==id?RGB(164,221,255):blue):(hover==id?RGB(68,68,68):card),8);
 text(x+5,y,w-10,36,title,14,primary?RGB(20,20,20):fg,true,true);hit(x,y,w,36,id);
}
void nav(int y,int id,wchar_t ch,S name,bool active=false,COLORREF tint=fg){
 if(active||hover==id)rect(7,y,195,34,active?RGB(51,57,62):line,8);
 if(active)rect(7,y+7,3,20,blue,3);
 glyph(15,y+1,ch,tint);text(54,y,144,34,name,14,fg,active);hit(7,y,195,34,id);
}
void folderIcon(int x,int y,int n,COLORREF=gold,COLORREF=gold){
 rect(x,y,n/2,n/3,RGB(226,162,45),n/8);
 rect(x,y+n/8,n,n*2/3,RGB(237,175,53),n/8);
 rect(x,y+n/4,n,n*3/5,gold,n/9);
}
int rowH(){return std::max(26,38+zoomLevel*6);}
int rows(){return std::max(1,(H-173)/rowH());}
void gameStation(){
 if(gameList.empty())scanGames(drives,drives.empty()?L"":root());
 if(game>=int(gameList.size()))game=0;
 auto& cur=gameList[game];
 rect(0,0,W,H,RGB(10,13,20));
 if(cur.art){
  Gdiplus::Graphics gr(dc);
  gr.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
  UINT iw=cur.art->GetWidth(),ih=cur.art->GetHeight();
  if(iw>0&&ih>0){
   double sc=std::max(double(W)/iw,double(H)/ih);
   int dw=int(iw*sc),dh=int(ih*sc),dx=(W-dw)/2,dy=(H-dh)/2;
   gr.DrawImage(cur.art,dx,dy,dw,dh);
  }else gr.DrawImage(cur.art,0,0,W,H);
  Gdiplus::LinearGradientBrush topGrad(Gdiplus::Point(0,0),Gdiplus::Point(0,220),Gdiplus::Color(210,10,13,20),Gdiplus::Color(0,10,13,20));
  gr.FillRectangle(&topGrad,0,0,W,220);
  Gdiplus::LinearGradientBrush botGrad(Gdiplus::Point(0,H-280),Gdiplus::Point(0,H),Gdiplus::Color(0,10,13,20),Gdiplus::Color(235,10,13,20));
  gr.FillRectangle(&botGrad,0,H-280,W,280);
 }
 text(44,22,360,40,L"DriveX    /    Game Station",20,fg,true);
 S ramInfo=freeRamText();
 text(W-560,22,250,40,ramInfo,13,blue,true);
 button(W-300,24,136,gameBoost?L"RAM Boost: ON":L"RAM Boost: OFF",210,gameBoost);
 button(W-154,24,110,L"+ Add game",211);

 // PS5-style top horizontal game switcher row (renders game's separate logo/icon)
 int total=int(gameList.size());
 int start=(game/7)*7,count=std::min(7,total-start);
 int sz=128,gap=16,rowY=76;
 for(int i=0;i<count;i++){
  int idx=start+i;auto& g=gameList[idx];
  int x=44+i*(sz+gap);
  if(idx==game){rect(x-4,rowY-4,sz+8,sz+8,fg,18);rect(x-1,rowY-1,sz+2,sz+2,RGB(10,13,20),15);}
  rect(x,rowY,sz,sz,(g.logo||g.icon||g.art)?RGB(20,24,34):g.color,14);
  if(g.logo){
   Gdiplus::Graphics gr(dc);
   gr.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
   gr.DrawImage(g.logo,x+5,rowY+5,sz-10,sz-10);
  }else if(g.icon){
   DrawIconEx(dc,x+(sz-84)/2,rowY+(sz-84)/2,g.icon,84,84,0,nullptr,DI_NORMAL);
  }else if(g.art){
   Gdiplus::Graphics gr(dc);
   gr.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
   gr.DrawImage(g.art,x+2,rowY+2,sz-4,sz-4);
  }else if(g.addCard){
   text(x,rowY,sz,sz,L"+",48,fg,true,true);
  }else{
   text(x+8,rowY+8,sz-16,sz-16,g.name,15,bg,true,true);
  }
  hit(x,rowY,sz,sz,200+i);
 }
 if(!cur.art&&(cur.logo||cur.icon)){
  int bx=W/2-90,by=H/2-80;
  rect(bx-14,by-14,208,208,RGB(22,27,38),32);
  if(cur.logo){Gdiplus::Graphics gr(dc);gr.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);gr.DrawImage(cur.logo,bx+14,by+14,152,152);}
  else DrawIconEx(dc,bx+26,by+26,cur.icon,128,128,0,nullptr,DI_NORMAL);
 }

 // PS5-style bottom hero title & launch bar
 int barY=H-185;
 text(44,barY,W-88,52,cur.name,36,fg,true);
 S sub=gameNotice.empty()?(cur.addCard?L"Pick any .exe, .url, or .lnk to add to Game Station.":(cur.demo?L"Put games in <Drive>:\\Games or click + Add game.":L"Ready to play  •  Launch closes all open apps to free RAM")):gameNotice;
 text(44,barY+54,W-88,28,sub,15,RGB(205,212,224));
 button(44,barY+96,156,cur.addCard?L"Browse…":L"Play",50,true);
 button(212,barY+96,104,L"Set logo",213);
 button(328,barY+96,110,L"Set cover",214);
 button(450,barY+96,100,L"Rescan",212);
 button(562,barY+96,150,L"Exit full screen",10);
 text(44,H-36,W-88,26,L"←   →   Switch game     •     Enter   Play (closes open software & frees RAM)     •     Esc   Exit",13,muted);
}
struct TransferRow { bool ok=true; S name,info; ULONGLONG size=0; };
struct TransferInfo {
 S dlStatus=L"idle",dlFile,dlMode,dlSpeed=L"0.0",dlMsg;
 ULONGLONG dlDone=0,dlTotal=0;int dlSplits=0;std::vector<int> dlParts;
 int upActive=0,upOk=0,upFail=0;S upFile,upSpeed=L"0.0",upBatch;ULONGLONG upDone=0,upTotal=0;
 std::vector<TransferRow> logs;
};
std::vector<TransferRow> rxItems;
TransferInfo readTransfer(){
 TransferInfo t;
 wchar_t local[MAX_PATH]{};
 if(!SHGetSpecialFolderPathW(nullptr,local,CSIDL_LOCAL_APPDATA,TRUE))return t;
 S p=join(join(local,L"DriveX"),L"transfer.txt");
 std::ifstream in(p,std::ios::binary);if(!in)return t;
 std::string raw((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
 int wlen=MultiByteToWideChar(CP_UTF8,0,raw.data(),int(raw.size()),nullptr,0);
 S wraw(wlen,0);MultiByteToWideChar(CP_UTF8,0,raw.data(),int(raw.size()),&wraw[0],wlen);
 if(!wraw.empty()&&wraw[0]==0xFEFF)wraw.erase(0,1);
 std::wstringstream ss(wraw);S line;
 auto splitTab=[](const S& s){
  std::vector<S> out;size_t a=0;
  for(;;){size_t b=s.find(L'\t',a);if(b==S::npos){out.push_back(s.substr(a));break;}out.push_back(s.substr(a,b-a));a=b+1;}
  return out;
 };
 while(std::getline(ss,line)){
  if(!line.empty()&&line.back()==L'\r')line.pop_back();
  auto cols=splitTab(line);
  if(cols.size()>=10&&cols[0]==L"DL"){
   t.dlStatus=cols[1];t.dlFile=cols[2];
   t.dlDone=_wcstoui64(cols[3].c_str(),nullptr,10);
   long long tot=_wcstoi64(cols[4].c_str(),nullptr,10);t.dlTotal=tot>0?ULONGLONG(tot):0;
   t.dlMode=cols[5];t.dlSplits=_wtoi(cols[6].c_str());t.dlSpeed=cols[7];t.dlMsg=cols[9];
   std::wstringstream ps(cols[8]);S seg;
   while(std::getline(ps,seg,L','))if(!seg.empty())t.dlParts.push_back(_wtoi(seg.c_str()));
  }else if(cols.size()>=6&&cols[0]==L"UP"){
   t.upActive=_wtoi(cols[1].c_str());t.upFile=cols[2];
   t.upDone=_wcstoui64(cols[3].c_str(),nullptr,10);
   t.upTotal=_wcstoui64(cols[4].c_str(),nullptr,10);
   t.upSpeed=cols[5];t.upBatch=cols.size()>=7?cols[6]:L"";
   if(cols.size()>=9){t.upOk=_wtoi(cols[7].c_str());t.upFail=_wtoi(cols[8].c_str());}
  }else if(cols.size()>=5&&cols[0]==L"LOG"){
   t.logs.push_back({cols[1]==L"OK",cols[2],cols[4],_wcstoui64(cols[3].c_str(),nullptr,10)});
  }
 }
 return t;
}
void content(){
 int x=232,y=114,w=W-x-28;
 const wchar_t* headers[]={L"",L"Private Vault",L"Backups",L"Drive health",L"Settings",L"Safe eject",L"Transfers",L"Receiving & Download Manager"};
 if(page!=7){text(x+12,y+10,w,48,headers[page],28,fg,true);y+=72;}
 auto row=[&](S s){text(x+12,y,w,32,s,16,muted);y+=34;};
 if(page==7){
  auto tr=readTransfer();
  int end=W-255,lw=end-x-14;
  rect(end,95,1,H-125,line);
  text(x,y,lw-160,34,L"Receiving & Download Manager",22,fg,true);
  button(x+lw-148,y,148,L"Open Inbox",38,true);
  y+=44;
  // Section 1: Incoming Files (Android -> PC) with batch counts (Received / Failed / Remaining)
  rect(x,y,lw,132,panel,10);
  text(x+16,y+10,lw-340,24,L"Incoming Files (Android → PC)",15,fg,true);
  int rem=0,totBatch=0,curBatch=0;
  if(!tr.upBatch.empty()){
   size_t sl=tr.upBatch.find(L'/');
   if(sl!=S::npos){curBatch=_wtoi(tr.upBatch.substr(0,sl).c_str());totBatch=_wtoi(tr.upBatch.substr(sl+1).c_str());rem=std::max(0,totBatch-curBatch);}
  }
  auto pill=[&](int px,S txt,COLORREF c,COLORREF bgc){
   rect(px,y+10,92,22,bgc,11);text(px,y+10,92,22,txt,11,c,true,true);
  };
  pill(x+lw-304,L"✓ "+to_wstring(tr.upOk)+L" Recv",mint,RGB(20,56,42));
  pill(x+lw-204,L"✕ "+to_wstring(tr.upFail)+L" Fail",tr.upFail?coral:muted,tr.upFail?RGB(64,30,30):card);
  pill(x+lw-104,tr.upActive>0?(to_wstring(rem)+L" Left"):L"IDLE",tr.upActive>0?blue:muted,card);
  if(tr.upActive>0){
   int pct=tr.upTotal?int(std::min<ULONGLONG>(100,100ULL*tr.upDone/tr.upTotal)):0;
   S btxt=totBatch>0?(L"File "+to_wstring(curBatch)+L" of "+to_wstring(totBatch)+L"  •  "):L"";
   text(x+16,y+40,lw-32,22,tr.upFile,14,fg,true);
   text(x+16,y+64,lw-32,20,btxt+to_wstring(pct)+L"%   •   "+formatSize(tr.upDone)+L" / "+formatSize(tr.upTotal)+L"   •   "+tr.upSpeed+L" MiB/s",13,mint,true);
   rect(x+16,y+94,lw-32,10,card,5);
   rect(x+16,y+94,std::max(10,(lw-32)*pct/100),10,mint,5);
  }else{
   S summary=tr.upOk+tr.upFail>0?(to_wstring(tr.upOk)+L" received, "+to_wstring(tr.upFail)+L" failed in last batch."):L"Ready to receive files from Android.";
   text(x+16,y+48,lw-32,24,summary,14,muted);
   rect(x+16,y+92,lw-32,8,card,4);
   if(tr.upOk>0)rect(x+16,y+92,lw-32,8,RGB(32,78,60),4);
  }
  y+=142;
  // Section 2: Link Download & Split Manager
  int dh=tr.dlSplits>4?216:tr.dlSplits>1?186:124;
  rect(x,y,lw,dh,panel,10);
  text(x+16,y+10,lw-260,24,L"PC Link Download Manager",15,fg,true);
  if(tr.dlStatus==L"running"||tr.dlStatus==L"paused"||tr.dlStatus==L"done"||tr.dlStatus==L"error"){
   S badge=tr.dlSplits>1?(to_wstring(tr.dlSplits)+L" SPLITS"):L"1 STREAM";
   COLORREF stCol=tr.dlStatus==L"running"?blue:tr.dlStatus==L"paused"?gold:tr.dlStatus==L"done"?mint:coral;
   S stTxt=tr.dlStatus==L"running"?L"DOWNLOADING":tr.dlStatus==L"paused"?L"PAUSED":tr.dlStatus==L"done"?L"COMPLETE":L"ERROR";
   bool canCtrl=(tr.dlStatus==L"running"||tr.dlStatus==L"paused"||tr.dlStatus==L"error");
   rect(x+lw-(canCtrl?406:224),y+10,96,22,card,11);text(x+lw-(canCtrl?406:224),y+10,96,22,badge,11,blue,true,true);
   rect(x+lw-(canCtrl?302:120),y+10,104,22,card,11);text(x+lw-(canCtrl?302:120),y+10,104,22,stTxt,11,stCol,true,true);
   if(canCtrl){
    S btnTxt=tr.dlStatus==L"error"?L"Retry":(tr.dlStatus==L"paused"?L"Resume":L"Pause");
    rect(x+lw-190,y+8,84,26,blue,6);text(x+lw-190,y+8,84,26,btnTxt,12,RGB(20,20,20),true,true);hit(x+lw-190,y+8,84,26,45);
    rect(x+lw-98,y+8,82,26,RGB(64,30,30),6);text(x+lw-98,y+8,82,26,L"Cancel",12,coral,true,true);hit(x+lw-98,y+8,82,26,46);
   }
   int pct=tr.dlTotal?int(std::min<ULONGLONG>(100,100ULL*tr.dlDone/tr.dlTotal)):(tr.dlStatus==L"done"?100:0);
   text(x+16,y+38,lw-32,22,tr.dlFile,14,fg,true);
   text(x+16,y+62,lw-32,20,to_wstring(pct)+L"%   •   "+formatSize(tr.dlDone)+(tr.dlTotal?L" / "+formatSize(tr.dlTotal):L"")+L"   •   "+tr.dlSpeed+L" MiB/s",13,stCol,true);
   rect(x+16,y+88,lw-32,10,card,5);
   rect(x+16,y+88,std::max(10,(lw-32)*pct/100),10,stCol,5);
   if(tr.dlSplits>1&&!tr.dlParts.empty()){
    int nParts=int(tr.dlParts.size());
    int showCols=nParts>4?4:nParts;
    int sw=(lw-32-(showCols-1)*10)/showCols;
    for(int i=0;i<nParts;i++){
     int rowIdx=i/4,colIdx=i%4;
     int sx=x+16+colIdx*(sw+10),sy=y+112+rowIdx*32;
     text(sx,sy,sw,16,L"Split "+to_wstring(i+1)+L": "+to_wstring(tr.dlParts[i])+L"%",11,muted,true);
     rect(sx,sy+17,sw,6,card,3);
     rect(sx,sy+17,std::max(4,sw*std::clamp(tr.dlParts[i],0,100)/100),6,mint,3);
    }
    text(x+16,y+112+(nParts>4?68:36),lw-32,20,tr.dlMsg,12,muted);
   }else{
    text(x+16,y+100,lw-32,20,tr.dlMsg,12,muted);
   }
  }else{
   rect(x+lw-104,y+10,88,22,card,11);text(x+lw-104,y+10,88,22,L"IDLE",11,muted,true,true);
   text(x+16,y+46,lw-32,22,L"Send an HTTPS link from Android and choose PC (Fastest) to see split progress.",13,muted);
   rect(x+16,y+84,lw-32,8,card,4);
  }
  y+=dh+14;
  // Section 3: Transferred & Inbox files list (clickable with thumbnail preview!)
  rxItems=tr.logs;
  S inboxDir=join(root(),L"DriveX Inbox"),dlDir=join(inboxDir,L"Downloads");
  for(const S& dir:{dlDir,inboxDir}){
   WIN32_FIND_DATAW fd{};
   HANDLE fh=FindFirstFileW(join(dir,L"*").c_str(),&fd);
   if(fh!=INVALID_HANDLE_VALUE){
    do{
     if(!(fd.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_SYSTEM))&&rxItems.size()<50){
      S fp=join(dir,fd.cFileName);
      bool dup=false;for(const auto& r:rxItems)if(!_wcsicmp(r.info.c_str(),fp.c_str())){dup=true;break;}
      if(!dup){
       ULONGLONG fsz=(ULONGLONG(fd.nFileSizeHigh)<<32)|fd.nFileSizeLow;
       rxItems.push_back({true,fd.cFileName,fp,fsz});
      }
     }
    }while(FindNextFileW(fh,&fd)&&rxItems.size()<50);
    FindClose(fh);
   }
  }
  text(x,y,lw-90,24,L"Transferred & Inbox Files ("+to_wstring(rxItems.size())+L")  •  Click to preview",14,fg,true);
  rect(x+lw-74,y-2,74,24,card,6);
  text(x+lw-72,y-2,35,24,L"⊞",13,gridView?blue:muted,true,true);
  text(x+lw-37,y-2,35,24,L"☰",13,gridView?muted:blue,true,true);
  hit(x+lw-74,y-2,74,24,68);
  y+=28;
  if(rxItems.empty())text(x+8,y+12,lw-16,24,L"No files in DriveX Inbox yet.",14,muted);
  else if(gridView){
   int gw=134,gh=124,cols=std::max(2,(lw+10)/(gw+10)),gapX=std::max(8,(lw-cols*gw)/std::max(1,cols-1));
   if(gapX>18)gapX=18;
   int visRows=std::max(1,(H-y-38)/(gh+10)),totalRows=(int(rxItems.size())+cols-1)/cols;
   rxScroll=std::clamp(rxScroll,0,std::max(0,totalRows-visRows));
   int start=rxScroll*cols;
   for(int r=0;r<visRows;r++){
    for(int c=0;c<cols;c++){
     int idx=start+r*cols+c;if(idx>=int(rxItems.size()))break;
     int gx=x+c*(gw+gapX),gy=y+r*(gh+10);
     const auto& item=rxItems[idx];
     bool isSel=(rxSel==idx),isHov=(hover==2000+idx);
     rect(gx,gy,gw,gh,isSel?RGB(53,70,84):isHov?card:panel,8);
     if(!item.ok||!thumbs::drawFile(dc,item.info,item.size,gx+10,gy+8,gw-20,66))
      glyph(gx+gw/2-16,gy+24,item.ok?0xe8a5:0xe711,item.ok?blue:coral,28);
     rect(gx+gw-26,gy+6,20,18,item.ok?RGB(20,56,42):RGB(64,30,30),9);
     text(gx+gw-26,gy+6,20,18,item.ok?L"✓":L"✕",10,item.ok?mint:coral,true,true);
     text(gx+8,gy+78,gw-16,22,item.name,12,fg,isSel,true);
     text(gx+8,gy+99,gw-16,16,formatSize(item.size),10,muted,false,true);
     hit(gx,gy,gw,gh,2000+idx);
    }
   }
  }else{
   int visRows=std::max(1,(H-y-42)/40);
   rxScroll=std::clamp(rxScroll,0,std::max(0,int(rxItems.size())-visRows));
   for(int j=0;j<visRows&&rxScroll+j<int(rxItems.size());j++){
    int idx=rxScroll+j,ry=y+j*40;
    const auto& r=rxItems[idx];
    bool isSel=(rxSel==idx),isHov=(hover==2000+idx);
    rect(x,ry,lw,36,isSel?RGB(53,70,84):isHov?card:panel,7);
    if(!r.ok||!thumbs::drawFile(dc,r.info,r.size,x+8,ry+3,32,30))glyph(x+8,ry+2,r.ok?0xe8a5:0xe711,r.ok?blue:coral,17);
    text(x+48,ry,lw-240,36,r.name,14,fg,isSel);
    text(x+lw-186,ry,76,36,formatSize(r.size),12,muted);
    rect(x+lw-104,ry+7,92,22,r.ok?RGB(20,56,42):RGB(64,30,30),11);
    text(x+lw-104,ry+7,92,22,r.ok?L"✓ Received":L"✕ Failed",11,r.ok?mint:coral,true,true);
    hit(x,ry,lw,36,2000+idx);
   }
  }
  // Right Preview / Details Pane
  int a=end+19;
  text(a,113,210,30,L"Preview",16,fg,true);
  if(rxSel>=0&&rxSel<int(rxItems.size())){
   const auto& r=rxItems[rxSel];
   if(!r.ok||!thumbs::drawFile(dc,r.info,r.size,a,152,214,142))
    glyph(a+91,200,r.ok?0xe8a5:0xe711,r.ok?blue:coral,34);
   text(a,306,215,36,r.name,18,fg,true);
   text(a,344,215,24,r.ok?L"✓ Received  •  "+formatSize(r.size):L"✕ Transfer failed",13,r.ok?mint:coral,true);
   text(a,370,215,24,r.info,12,muted);
   if(r.ok)button(a,412,215,L"Open file",39,true);
   button(a,r.ok?458:412,215,L"Open Inbox",38);
  }else{
   glyph(a+91,200,0xe898,mint,34);
   text(a,280,215,28,L"Select a file",17,fg,true);
   text(a,312,215,44,L"Click any received file to preview its thumbnail and details.",13,muted);
  }
  return;
 }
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
  row(L"DriveX     /     Desktop preview 0.7");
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
void startRingAnim(){ringAnim=0.0;if(win)SetTimer(win,43,16,nullptr);}
#include "navigation.h"
const Shortcut* folderType(const S& name){
 for(const auto& s:shortcuts)if(!_wcsicmp(s.name,name.c_str()))return &s;
 return nullptr;
}
int gridW(){return 136+zoomLevel*18;}
int gridH(){return 130+zoomLevel*18;}
int gridCols(){return std::max(1,(W-258-222-24)/(gridW()+12));}
int gridRowsVis(){return std::max(1,(H-180)/(gridH()+12));}
void list(){
 int end=W-255,mid=end-210,x=215;
 rect(end,95,1,H-125,line);
 text(x+22,99,gridView?100:mid-x-22,35,L"Name"+S(sortCol==0?(desc?L"  ↓":L"  ↑"):L""),14,muted);
 text(gridView?x+120:mid,99,119,35,L"Date modified",14,muted);
 text(gridView?x+240:end-86,99,80,35,L"Size",14,muted);
 hit(x,99,gridView?110:mid-x,36,40);hit(gridView?x+120:mid,99,120,36,41);hit(gridView?x+240:end-90,99,90,36,42);
 rect(end-80,103,70,26,card,7);
 text(end-78,103,33,26,L"⊞",14,gridView?blue:muted,true,true);
 text(end-45,103,33,26,L"☰",14,gridView?muted:blue,true,true);
 hit(end-80,103,70,26,68);
 rect(x,135,end-x,1,line);
 if(view.empty())text(x+20,168,end-x-40,40,loading?L"Reading folder…":!notice.empty()?notice:filter.empty()?L"This folder is empty":L"No matches",15,muted);
 else if(gridView){
  int cols=gridCols(),visRows=gridRowsVis(),gw=gridW(),gh=gridH(),gapX=(end-x-24-cols*gw)/std::max(1,cols-1);
  if(gapX<10)gapX=10;if(gapX>22)gapX=22;
  int start=scroll*cols;
  for(int r=0;r<visRows;r++){
   for(int c=0;c<cols;c++){
    int n=start+r*cols+c;if(n>=int(view.size()))break;
    int gx=x+12+c*(gw+gapX),gy=148+r*(gh+12);
    auto& f=files[view[n]];
    bool isSel=selected(n),isHov=hover==1000+n;
    if(isSel||isHov)rect(gx,gy,gw,gh,isSel?RGB(53,70,84):line,8);
    int iconArea=gh-46;
    if(f.dir()){
     auto type=folderType(f.name);
     if(type)text(gx,gy+10,gw,iconArea,S(1,type->icon),std::max(28,48+zoomLevel*7),type->color,false,true,true);
     else folderIcon(gx+gw/2-(28+zoomLevel*4),gy+16,56+zoomLevel*8);
    }else if(!thumbs::draw(dc,f,gx+12,gy+10,gw-24,iconArea-4)){
     glyph(gx+gw/2-16,gy+iconArea/2-8,0xe8a5,blue,std::max(20,28+zoomLevel*4));
    }
    text(gx+8,gy+gh-44,gw-16,22,f.name,std::max(11,13+zoomLevel/2),fg,false,true);
    text(gx+8,gy+gh-22,gw-16,16,f.dir()?L"File folder":formatSize(f.size),std::max(10,11+zoomLevel/3),muted,false,true);
    hit(gx,gy,gw,gh,1000+n);
   }
  }
  int totalRows=(int(view.size())+cols-1)/cols;
  if(totalRows>visRows){
   int track=H-188,thumb=std::max(22,track*visRows/totalRows);
   rect(end-6,146+(track-thumb)*scroll/std::max(1,totalRows-visRows),3,thumb,muted,3);
  }
 }else{
  int rh=rowH(),tw=std::max(20,32+zoomLevel*6),th=std::max(18,rh-8),fsz=std::max(12,15+zoomLevel);
  int tx=x+16+tw;
  for(int j=0;j<rows() && scroll+j<int(view.size());j++){
   int n=scroll+j,y=140+j*rh;auto& f=files[view[n]];
   if(selected(n)||hover==1000+n)rect(x+4,y,end-x-12,rh-2,selected(n)?RGB(53,70,84):line,7);
   if(f.dir()){
    auto type=folderType(f.name);
    if(type)glyph(x+10,y+(rh-32)/2,type->icon,type->color,std::max(16,20+zoomLevel*3));
    else folderIcon(x+14,y+(rh-std::max(14,22+zoomLevel*3))/2,std::max(14,22+zoomLevel*3));
   }else if(!thumbs::draw(dc,f,x+10,y+3,tw,th))glyph(x+10,y+(rh-32)/2,0xe8a5,muted,std::max(15,17+zoomLevel*2));
   text(tx,y,mid-tx-8,rh-2,f.name,fsz);text(mid,y,115,rh-2,dateStr(f.stamp),std::max(12,14+zoomLevel/2),muted);
   if(!f.dir())text(end-86,y,79,rh-2,formatSize(f.size),std::max(12,14+zoomLevel/2),muted);
   hit(x,y,end-x,rh-2,1000+n);
  }
  if(int(view.size())>rows()){
   int track=H-180,thumb=std::max(18,track*rows()/int(view.size()));
   rect(end-5,140+(track-thumb)*scroll/(int(view.size())-rows()),3,thumb,muted,3);
  }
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
  }else if(!thumbs::draw(dc,f,a,149,214,127))glyph(a+91,195,0xe8a5,blue,30);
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
 hit(181,7,W-445,34,69);
 {
  std::vector<S> names{L"This PC"};crumbPaths={L""};
  if(page!=pcPage&&!path.empty()){
   names.push_back(volumeName);crumbPaths.push_back(root());
   S cur=root();
   if(path.size()>3){
    size_t pos=3;
    while(pos<path.size()){
     size_t next=path.find(L'\\',pos);
     S seg=next==S::npos?path.substr(pos):path.substr(pos,next-pos);
     if(!seg.empty()){cur=join(cur,seg);names.push_back(seg);crumbPaths.push_back(cur);}
     if(next==S::npos)break;
     pos=next+1;
    }
   }
  }
  HFONT f=CreateFontW(-15,0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
  auto prev=SelectObject(dc,f);
  int cx=222,maxX=181+W-445-10;
  for(int i=0;i<int(names.size())&&cx<maxX;i++){
   if(i>0){
    int sw=std::min(18,maxX-cx);
    if(sw>6)text(cx,7,sw,34,L"›",14,muted,false,true);
    cx+=18;
   }
   SIZE sz{};GetTextExtentPoint32W(dc,names[i].c_str(),int(names[i].size()),&sz);
   int bw=std::min(int(sz.cx)+14,maxX-cx);
   if(bw<=10)break;
   int cid=300+i;
   if(hover==cid)rect(cx,10,bw,28,card,6);
   text(cx+7,7,bw-14,34,names[i],15,i==int(names.size())-1?fg:RGB(210,210,210),i==int(names.size())-1);
   hit(cx,10,bw,28,cid);
   cx+=bw+2;
  }
  SelectObject(dc,prev);DeleteObject(f);
 }
 rect(W-254,7,244,34,line,8);glyph(W-251,8,0xe721,muted);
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
 S barMsg=page==pcPage?to_wstring(volumes.size())+L" drives":to_wstring(view.size())+L" items"+(marked?L"    |    "+to_wstring(marked)+L" selected":L"")+(!clip.empty()?L"     •     Ready to paste":L"");
 auto tr=readTransfer();
 if(tr.dlStatus==L"running")barMsg=L"⬇ "+tr.dlFile+L" ("+to_wstring(tr.dlTotal?int(std::min<ULONGLONG>(100,100ULL*tr.dlDone/tr.dlTotal)):0)+L"% • "+tr.dlSpeed+L" MiB/s) — Click for details";
 else if(tr.upActive>0)barMsg=L"⬆ Receiving "+tr.upFile+L" ("+tr.upSpeed+L" MiB/s) — Click for details";
 text(20,H-32,W-360,32,barMsg,13,tr.dlStatus==L"running"?blue:tr.upActive>0?mint:muted);
 if(tr.dlStatus==L"running"||tr.upActive>0)hit(20,H-32,W-360,32,16);
 text(W-250,H-32,240,32,shareOpen()?L"Wi-Fi window open    |    F11 Games":L"Local only     |     F11   Game Station",13,muted);
}
WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
void gameSound(int kind){
 static std::vector<BYTE> moveWav,enterWav;
 auto build=[](std::vector<BYTE>& buf,double f1,double f2,int ms){
  const int sr=22050,n=sr*ms/1000;buf.resize(44+n*2);
  auto w32=[&](int o,DWORD v){memcpy(&buf[o],&v,4);};
  auto w16=[&](int o,WORD v){memcpy(&buf[o],&v,2);};
  memcpy(&buf[0],"RIFF",4);w32(4,36+n*2);memcpy(&buf[8],"WAVEfmt ",8);
  w32(16,16);w16(20,1);w16(22,1);w32(24,sr);w32(28,sr*2);w16(32,2);w16(34,16);
  memcpy(&buf[36],"data",4);w32(40,n*2);
  for(int i=0;i<n;i++){
   double t=double(i)/sr,env=std::exp(-t*18.0)*std::min(1.0,t*140.0);
   double freq=(f2>0&&i>n/2)?f2:f1;
   double v=std::sin(6.2831853*freq*t)*0.22*env;
   short s=short(std::clamp(v,-1.0,1.0)*32767.0);
   w16(44+i*2,WORD(s));
  }
 };
 if(moveWav.empty()){build(moveWav,523.25,0.0,95);build(enterWav,523.25,659.25,180);}
 auto& wav=kind?enterWav:moveWav;
 PlaySoundW(reinterpret_cast<LPCWSTR>(wav.data()),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT);
}
void toggle(){
 full=!full;ShowWindow(search,full?SW_HIDE:SW_SHOW);SetFocus(win);
 if(full){scanGames(drives,drives.empty()?L"":root());game=0;gameNotice.clear();gameSound(1);}
 else{clearGameList();}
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
 if(!usbPath(p)||PathIsDirectoryW(p.c_str())||PathMatchSpecW(p.c_str(),L"*.lnk;*.url;*.zip;*.cab;*.7z;*.rar;*.library-ms;*.search-ms;*.explorercommand;*.scf")){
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
 if(path.empty())return {};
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
 if(!usbPath(resolved))return {};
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
  message(L"Only folders on external USB storage are allowed.");
  editLocation();SetWindowTextW(address,buf);SendMessageW(address,EM_SETSEL,0,-1);
  return;
 }
 page=0;navigate(p);
}
void action(int id){
 if(id<0)return;
 if(id==10){toggle();return;}
 if(full){
  if(id>=200&&id<207){int idx=(game/7)*7+(id-200);if(idx<int(gameList.size())){game=idx;gameSound(0);if(gameList[game].addCard)action(211);}}
  else if(id==210){gameBoost=!gameBoost;gameSound(0);}
  else if(id==211){
   S p=pickAnyGameFile(win);
   if(!p.empty()){saveCustomGame(p);scanGames(drives,drives.empty()?L"":root());game=0;gameNotice=L"Added "+gameDisplayName(p);}
  }else if(id==212){
   scanGames(drives,drives.empty()?L"":root());game=0;gameNotice=L"Scanned Games folders.";
  }else if(id==213||id==214){
   if(game>=0&&game<int(gameList.size())&&!gameList[game].addCard){
    bool isCover=(id==214);
    S img=pickImageFile(win,isCover?L"Choose full-screen cover image":L"Choose game tile logo / icon");
    if(!img.empty()){
     S key=gameList[game].exe.empty()?gameList[game].name:gameList[game].exe;
     int keep=game;
     saveMappedImage(isCover?gameCoversConfigPath():gameLogosConfigPath(),key,img);
     scanGames(drives,drives.empty()?L"":root());
     game=std::min(keep,std::max(0,int(gameList.size())-1));
     gameNotice=(isCover?S(L"Updated cover for "):S(L"Updated logo for "))+gameList[game].name;
    }
   }
  }else if(id==50){
   if(game>=0&&game<int(gameList.size())){
    if(gameList[game].addCard){action(211);return;}
    if(gameList[game].demo){gameSound(1);message(L"Demo card. Put games in <Drive>:\\Games or click + Add game.");}
    else{
     bool isLauncher=gameList[game].exe.find(L"://")!=S::npos||StrStrIW(gameList[game].exe.c_str(),L".url")!=nullptr;
     if(gameBoost){int n=boostRamForGame(win,isLauncher);gameNotice=L"RAM Boost: closed "+to_wstring(n)+L" app(s) • "+freeRamText();}
     gameSound(1);
     const wchar_t* wd=gameList[game].dir.empty()?nullptr:gameList[game].dir.c_str();
     S target=gameList[game].exe;
     ShowWindow(win,SW_MINIMIZE);
     if((INT_PTR)ShellExecuteW(win,L"open",target.c_str(),nullptr,wd,SW_SHOWNORMAL)<=32)
      message(L"Windows could not launch this game.");
    }
   }
  }
  repaint();return;
 }

 if(drives.empty()){scan();return;}
 if(id==6){
  SetWindowTextW(search,L"");clearSelection();page=pcPage;
  if(page==pcPage)loadVolumes();startRingAnim();repaint();return;
 }
 if(id==7){page=0;navigate(root());return;}
 if(id>=55&&id<=60){shortcut(id-55);return;}
 if(id==68){gridView=!gridView;scroll=0;repaint();return;}
 if(id==66||id==67){driveOffset=std::clamp(driveOffset+(id==66?-1:1),0,maxOffset());repaint();return;}
 if(page && (id==1||id==3)){page=0;repaint();return;}
 if(page && id==4){scan();return;}
 if(id==69){editLocation();return;}
 if(id>=300&&id<300+int(crumbPaths.size())){if(id==300)action(6);else{page=0;navigate(crumbPaths[id-300]);}return;}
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
 if(id>=11&&id<=16){
  page=id==16?7:id-10;clearSelection();
  if(page==7)SetTimer(win,44,350,nullptr);else SetTimer(win,44,1000,nullptr);
  repaint();return;
 }
 if(id>=100&&id<100+int(drives.size())){page=0;navigate(drives[id-100]);return;}
 if(id>=2000&&id<2100){rxSel=id-2000;repaint();return;}
 if(id==39){if(rxSel>=0&&rxSel<int(rxItems.size())&&rxItems[rxSel].ok)shell(rxItems[rxSel].info);return;}
 if(id==45||id==46){
  wchar_t local[MAX_PATH]{};
  if(SHGetSpecialFolderPathW(nullptr,local,CSIDL_LOCAL_APPDATA,TRUE)){
   S cp=join(join(local,L"DriveX"),L"dl_cmd.txt");
   auto tr=readTransfer();
   std::ofstream out(cp,std::ios::binary);
   if(out)out<<(id==46?"cancel":((tr.dlStatus==L"paused"||tr.dlStatus==L"error")?"resume":"pause"));
  }
  repaint();return;
 }
 if(id==38){
  S inbox=join(root(),L"DriveX Inbox");CreateDirectoryW(inbox.c_str(),nullptr);
  page=0;KillTimer(win,44);navigate(inbox);return;
 }
 if(id==26){page=6;KillTimer(win,44);clearSelection();repaint();return;}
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
  if(page&&page!=pcPage&&!shareOpen()){message(L"Open This PC or an external folder first.");return;}
  if(shareOpen()){if(confirm(L"Stop sharing and disconnect all phones?"))stopSharing();}
  else if(!usbPath(path)||!launchSharing()){stopSharing();message(L"Cannot open Wi-Fi sharing.");}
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
  else shell(src);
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
  if(k==VK_LEFT||k==VK_RIGHT){int n=std::max(1,int(gameList.size()));game=(game+(k==VK_LEFT?n-1:1))%n;gameSound(0);}
  if(k==VK_RETURN)action(50);repaint();return;
 }
 bool shift=GetKeyState(VK_SHIFT)<0;
 if(k==VK_ESCAPE){
  if(!page&&marked)clearSelection();else{page=drives.empty()?pcPage:0;SetWindowTextW(search,L"");}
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
  if(k==VK_OEM_PLUS||k==VK_ADD){zoomLevel=std::min(6,zoomLevel+1);scroll=0;repaint();}
  if(k==VK_OEM_MINUS||k==VK_SUBTRACT){zoomLevel=std::max(-2,zoomLevel-1);scroll=0;repaint();}
  if(k=='0'||k==VK_NUMPAD0){zoomLevel=0;scroll=0;repaint();}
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
   wchar_t buf[512]{};GetWindowTextW(search,buf,512);filter=buf;page=drives.empty()?pcPage:0;arrange();
  }return 0;
 case thumbs::ready:repaint();return 0;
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
 case WM_LBUTTONDBLCLK:if(at(x,y)>=2000&&at(x,y)<2100){rxSel=at(x,y)-2000;action(39);return 0;}if(at(x,y)>=1000)action(50);return 0;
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
   AppendMenuW(menu,MF_STRING,27,shareOpen()?L"Stop sharing":L"Wi-Fi share");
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
 case WM_MOUSEWHEEL:if(page==pcPage){action(GET_WHEEL_DELTA_WPARAM(wp)>0?66:67);return 0;}
  if(page==7){rxScroll=std::max(0,rxScroll-(GET_WHEEL_DELTA_WPARAM(wp)>0?1:-1));repaint();return 0;}
  if(!page&&!full&&GetKeyState(VK_CONTROL)<0){zoomLevel=std::clamp(zoomLevel+(GET_WHEEL_DELTA_WPARAM(wp)>0?1:-1),-2,6);scroll=0;repaint();return 0;}
  {int cols=gridView?gridCols():1;int vis=gridView?gridRowsVis():rows();int totalRows=(int(view.size())+cols-1)/cols;scroll=std::clamp(scroll-(GET_WHEEL_DELTA_WPARAM(wp)>0?1:-1),0,std::max(0,totalRows-vis));repaint();}return 0;
 case WM_SYSKEYDOWN:
  if(!full && (wp==VK_LEFT||wp==VK_RIGHT||wp==VK_UP)){action(wp==VK_LEFT?1:wp==VK_RIGHT?2:3);return 0;}
  break;
 case WM_KEYDOWN:keys(int(wp));return 0;
 case WM_DEVICECHANGE:if(wp==0x8004||wp==0x8000){clip.clear();stopSharing();past.clear();future.clear();tabs.clear();activeTab=0;path.clear();scan();}return 0;
 case WM_TIMER:
  if(wp==42&&!shareOpen()){stopSharing();repaint();}
  if(wp==43){ringAnim+=0.028;if(ringAnim>=1.0){ringAnim=1.0;KillTimer(win,43);}repaint();}
  if(wp==44&&(shareOpen()||page==7)){repaint();}
  return 0;
 case WM_DESTROY:thumbs::stop();stopSharing();++generation;if(worker.joinable())worker.join();PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(h,m,wp,lp);
}
#include "tests.h"
#include "preview.h"
int WINAPI wWinMain(HINSTANCE app,HINSTANCE,PWSTR args,int){
 instance=app;SetErrorMode(SEM_FAILCRITICALERRORS);SetProcessDPIAware();OleInitialize(nullptr);glass::init();
 if(!wcscmp(args,L"--preview")){int r=preview();glass::shutdown();return r;} if(!wcscmp(args,L"--test")){int r=tests();glass::shutdown();return r;}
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
 DragAcceptFiles(win,TRUE);page=pcPage;scan();startRingAnim();SetTimer(win,44,1000,nullptr);ShowWindow(win,SW_SHOWMAXIMIZED);UpdateWindow(win);
 if(!wcscmp(args,L"--wifi")&&!drives.empty())action(27);
 if(!wcscmp(args,L"--smoke")){
  if(!IsZoomed(win)||page!=pcPage){DestroyWindow(win);return 53;}
  if(drives.empty()){DestroyWindow(win);return 0;}
  if(!launchSharing()){DestroyWindow(win);return 54;}
  if(WaitForSingleObject(shareProcess,1500)!=WAIT_TIMEOUT){DestroyWindow(win);return 55;}
  stopSharing();
  action(6);UpdateWindow(win);if(page!=pcPage||volumes.empty()){DestroyWindow(win);return 46;}

  action(7);UpdateWindow(win);if(page||path!=root()){DestroyWindow(win);return 48;}
  S before=path; action(at(W-300,20));
  if(!IsWindowVisible(address)){DestroyWindow(win);return 49;}
  SetWindowTextW(address,L"C:\\Windows");finishLocation(false);
  if(path!=before||IsWindowVisible(address)){DestroyWindow(win);return 50;}
  if(!resolveLocation(L"C:\\Windows").empty()||!resolveLocation(L"D:\\").empty()||!resolveLocation(L"\\\\server\\share").empty()){DestroyWindow(win);return 51;}
  action(69);SetWindowTextW(address,before.c_str());finishLocation(true);
  if(path!=before||page!=0||IsWindowVisible(address)){DestroyWindow(win);return 52;}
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
 DeleteObject(font);glass::shutdown();OleUninitialize();return 0;
}

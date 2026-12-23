#pragma once

constexpr int pcPage=9;
struct Shortcut { const wchar_t* name; wchar_t icon; COLORREF color; };
constexpr Shortcut shortcuts[]={
 {L"Images",0xeb9f,RGB(117,187,255)}, {L"Videos",0xe714,RGB(198,154,252)},
 {L"Music",0xe8d6,RGB(255,138,159)}, {L"Documents",0xe8a5,blue},
 {L"Downloads",0xe896,RGB(106,219,187)}, {L"Games",0xe7fc,gold}
};
struct VolumeInfo { S name; ULONGLONG total,available; };
std::vector<VolumeInfo> volumes;
int driveOffset=0;

void loadVolumes(){
 volumes.clear();
 for(const auto& drive:drives){
  ULARGE_INTEGER total{},available{};
  GetDiskFreeSpaceExW(drive.c_str(),&available,&total,nullptr);
  volumes.push_back({label(drive),total.QuadPart,available.QuadPart});
 }
 driveOffset=0;
}
void shortcut(int i){
 S p=join(root(),shortcuts[i].name);
 if(!PathIsDirectoryW(p.c_str())){
  if(!confirm(L"Create this folder?\n\n"+p+L"\n\nThis is an ordinary folder, outside Private Vault."))return;
  if(!CreateDirectoryW(p.c_str(),nullptr)){message(L"Could not create "+p);return;}
 }
 page=0;navigate(p);
}
void sidePanel(){
 nav(106,6,0xe7f8,L"This PC",page==pcPage);
 if(drives.empty())return;
 nav(150,7,0xeda2,volumeName,!page&&path==root(),blue);
 rect(17,215,176,2,RGB(75,75,75));
 text(21,219,175,26,L"Folders   "+root(),13,muted,true);
 for(int i=0;i<6;i++){
  auto& s=shortcuts[i];
  nav(247+i*36,55+i,s.icon,s.name,!page&&!_wcsicmp(path.c_str(),join(root(),s.name).c_str()),s.color);
 }
 rect(17,469,176,2,RGB(75,75,75));
 nav(476,10,0xe7fc,L"Game Station");nav(512,11,0xe72e,L"Private Vault",page==1);
 nav(548,12,0xe896,L"Backups",page==2);nav(584,13,0xe9d9,L"Drive health",page==3);
 int y=std::max(621,H-111);
 rect(17,y,176,2,RGB(75,75,75));
 nav(y+3,14,0xe713,L"Settings",page==4);nav(y+39,15,0xf847,L"Safe eject",page==5);
}
void driveTile(int x,int y,int width,int id,const VolumeInfo& info){
 bool external=_wcsnicmp(info.name.c_str(),L"External HDD (",14)==0;
 if(external){
  rect(x,y,width,98,blue,12);
  rect(x+2,y+2,width-4,94,hover==id?RGB(40,75,98):RGB(27,52,71),10);
 }else rect(x,y,width,98,hover==id?RGB(48,53,56):panel,12);
 glyph(x+22,y+32,0xeda2,blue,30);
 int n=width-96;
 text(x+74,y+10,n,26,info.name,16,fg,true);
 rect(x+74,y+44,n,6,RGB(65,65,65),6);
 S summary=L"Space unavailable";
 if(info.total){
  int used=int(n*(1.0-double(info.available)/double(info.total)));
  rect(x+74,y+44,used,6,used>n*0.9?RGB(251,123,113):blue,6);
  summary=formatSize(info.available)+L" free of "+formatSize(info.total);
 }
 text(x+74,y+56,n,30,summary,14,muted);
 hit(x,y,width,98,id);
}
int driveRows(){return std::max(1,(H-258)/110);}
int maxOffset(){return std::max(0,(int(volumes.size())+1)/2-driveRows());}
void landing(){
 int x=244,w=W-x-32;
 text(x,116,w,44,L"This PC",26,fg,true);
 {
  text(x,172,w,36,L"External USB drives ("+to_wstring(volumes.size())+L")",16,fg,true);
  if(volumes.empty()){text(x,235,w,36,L"Connect an external USB drive to get started.",18,muted);button(x,295,130,L"Refresh",4);return;}
  if(maxOffset()>0){
   driveOffset=std::min(driveOffset,maxOffset());
   button(x+w-144,170,66,L"Up",66);button(x+w-72,170,72,L"Down",67);
  }else driveOffset=0;
  int cell=(w-14)/2;
  for(int j=0;j<driveRows()*2;j++){
   int i=driveOffset*2+j;if(i>=int(volumes.size()))break;
   driveTile(x+j%2*(cell+14),222+j/2*110,cell,100+i,volumes[i]);
  }
 }
}




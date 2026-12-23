#pragma once

constexpr int homePage=8, pcPage=9;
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
 nav(100,5,0xe80f,L"Home",page==homePage);
 nav(136,6,0xe7f8,L"This PC",page==pcPage);
 nav(172,7,0xeda2,volumeName,!page&&path==root());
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
 rect(x,y,width,98,hover==id?RGB(48,53,56):panel,12);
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
 bool home=page==homePage;
 text(x,116,w,44,home?L"Home":L"This PC",26,fg,true);
 if(home){
  text(x,174,w,32,L"Quick access    /    "+volumeName,16,fg,true);
  int cell=(w-24)/3;
  for(int i=0;i<6;i++){
   auto& s=shortcuts[i];
   int left=x+(i%3)*(cell+12),top=220+(i/3)*96;
   rect(left,top,cell,84,hover==55+i?line:panel,11);
   folderIcon(left+17,top+21,46);
   glyph(left+24,top+29,s.icon,RGB(73,55,24),19);
   text(left+80,top+15,cell-88,28,s.name,16,fg,true);
   text(left+80,top+42,cell-88,22,root()+s.name,13,muted);
   hit(left,top,cell,84,55+i);
  }
  rect(x,430,w,1,line);
  text(x,448,w-150,36,L"Current drive",16,fg,true);
  button(x+w-120,448,120,L"This PC   →",6);
  driveTile(x,500,w,7,{volumeName,capacity,freeSpace});
 }else{
  text(x,172,w,36,L"Devices and drives ("+to_wstring(volumes.size())+L")",16,fg,true);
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


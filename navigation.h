#pragma once

constexpr int pcPage=9;
struct Shortcut { const wchar_t* name; wchar_t icon; COLORREF color; COLORREF fade; };
constexpr Shortcut shortcuts[]={
 {L"Images",0xeb9f,RGB(59,130,246),RGB(147,197,253)}, {L"Videos",0xe714,RGB(139,92,246),RGB(196,181,253)},
 {L"Music",0xe8d6,RGB(244,63,94),RGB(253,164,175)}, {L"Documents",0xe8a5,RGB(37,99,235),RGB(96,165,250)},
 {L"Downloads",0xe896,RGB(34,197,94),RGB(134,239,172)}, {L"Games",0xe7fc,RGB(249,115,92),RGB(253,186,116)}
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
 nav(102,6,0xe7f8,L"This PC",page==pcPage);
 if(drives.empty())return;
 nav(138,7,0xeda2,volumeName,!page&&path==root(),blue);
 rect(17,178,176,1,line);
 text(21,182,175,22,L"FOLDERS   "+root(),11,muted,true);
 for(int i=0;i<6;i++){
  auto& s=shortcuts[i];
  nav(206+i*30,55+i,s.icon,s.name,!page&&!_wcsicmp(path.c_str(),join(root(),s.name).c_str()),s.color);
 }
 rect(17,390,176,1,line);
 nav(396,10,0xe7fc,L"Game Station",false,coral);nav(428,11,0xe72e,L"Private Vault",page==1,violet);
 nav(460,12,0xe896,L"Backups",page==2,mint);nav(492,13,0xe9d9,L"Drive health",page==3,blue);
 nav(524,27,0xe701,shareOpen()?L"Stop sharing":L"Wi-Fi sharing",shareOpen(),shareOpen()?mint:blue);
 nav(556,16,0xe898,L"Receiving",page==7,mint);
 int y=std::max(596,H-106);
 rect(17,y,176,1,line);
 nav(y+4,14,0xe713,L"Settings",page==4,muted);nav(y+38,15,0xf847,L"Safe eject",page==5,muted);
}
void startRingAnim();
void driveTile(int x,int y,int width,int height,int id,const VolumeInfo& info){
 bool external=_wcsnicmp(info.name.c_str(),L"External HDD (",14)==0;
 double usedFrac=info.total?std::clamp(1.0-double(info.available)/double(info.total),0.0,1.0):0.0;
 bool warn=usedFrac>0.9;
 double eased=1.0-std::pow(1.0-std::clamp(ringAnim,0.0,1.0),3.0);
 ULONGLONG usedBytes=info.total>info.available?info.total-info.available:0;
 rect(x,y,width,height,hover==id?RGB(45,48,54):panel,10);
 if(external){
  rect(x,y,width,2,blue,2);
 }
 glass::hddIsometric(dc,x+58,y+height/2+10,96,external);
 int tx=x+118,tw=width-132;
 text(tx,y+14,tw,24,info.name,15,fg,true);
 glass::glowBar(dc,tx,y+46,tw,8,usedFrac*eased,warn);
 text(tx,y+62,tw,20,formatSize(usedBytes)+L" / "+formatSize(info.total)+L" Used",12,muted);
 text(tx,y+80,tw,18,formatSize(info.available)+L" free",11,external?mint:muted);
 hit(x,y,width,height,id);
}
int driveRows(){return std::max(1,(H-210)/122);}
int maxOffset(){return std::max(0,(int(volumes.size())+1)/2-driveRows());}
void landing(){
 int x=240,w=W-x-28,y=114;
 text(x,y,w-140,30,L"External USB drives ("+to_wstring(volumes.size())+L")",16,fg,true);
 if(maxOffset()>0){
  driveOffset=std::min(driveOffset,maxOffset());
  button(x+w-110,y-2,48,L"‹",66);
  button(x+w-54,y-2,48,L"›",67);
 }else driveOffset=0;
 if(volumes.empty()){
  text(x,y+56,w,30,L"Connect an external USB drive to get started.",16,muted);
  button(x,y+98,130,L"Refresh",4,true);return;
 }
 int cw=std::min(380,(w-16)/2),ch=108;
 for(int j=0;j<driveRows()*2;j++){
  int i=driveOffset*2+j;if(i>=int(volumes.size()))break;
  driveTile(x+(j%2)*(cw+16),y+44+(j/2)*(ch+14),cw,ch,100+i,volumes[i]);
 }
}




#pragma once
#include <winioctl.h>
// USB HDDs often report DRIVE_FIXED. Check the actual storage bus instead.
bool usbRoot(const S& r){
 if(r.size()!=3||r[1]!=L':'||r[2]!=L'\\'||!iswalpha(r[0]))return false;
 wchar_t sys[MAX_PATH]{};
 if(!GetWindowsDirectoryW(sys,MAX_PATH)||towupper(r[0])==towupper(sys[0]))return false;
 auto type=GetDriveTypeW(r.c_str());
 if(type!=DRIVE_FIXED&&type!=DRIVE_REMOVABLE)return false;
 S device=L"\\\\.\\"+r.substr(0,2);
 HANDLE f=CreateFileW(device.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
 if(f==INVALID_HANDLE_VALUE)return false;
 STORAGE_PROPERTY_QUERY q{};q.PropertyId=StorageDeviceProperty;q.QueryType=PropertyStandardQuery;
 alignas(STORAGE_DEVICE_DESCRIPTOR) BYTE buffer[4096]{};DWORD n=0;
 BOOL ok=DeviceIoControl(f,IOCTL_STORAGE_QUERY_PROPERTY,&q,sizeof q,buffer,sizeof buffer,&n,nullptr);
 CloseHandle(f);
 return ok&&n>=sizeof(STORAGE_DEVICE_DESCRIPTOR)&&reinterpret_cast<STORAGE_DEVICE_DESCRIPTOR*>(buffer)->BusType==BusTypeUsb;
}
bool usbPath(const S& value,bool newLeaf=false){
 if(!usbRoot(value.substr(0,3))||value.find_first_of(L":/*?",2)!=S::npos)return false;
 size_t i=3;
 while(i<value.size()){
  auto end=value.find(L'\\',i);
  auto part=value.substr(i,end-i);
  if(part.empty()||part.back()==L'.'||part.back()==L' ')return false;
  DWORD attr=GetFileAttributesW(value.substr(0,end).c_str());
  if(attr==INVALID_FILE_ATTRIBUTES)return newLeaf&&end==S::npos&&GetLastError()==ERROR_FILE_NOT_FOUND;
  if(attr&FILE_ATTRIBUTE_REPARSE_POINT)return false;
  if(end==S::npos)break;
  i=end+1;
 }
 return true;
}
void discoverUSB(){
 drives.clear();
 DWORD mask=GetLogicalDrives();
 for(int i=0;i<26;i++)if(mask&(1UL<<i)){
  S r=L"A:\\";r[0]=wchar_t('A'+i);
  if(usbRoot(r)){
   if(!_wcsnicmp(label(r).c_str(),L"External HDD (",14))drives.insert(drives.begin(),r);
   else drives.push_back(r);
  }
 }
}

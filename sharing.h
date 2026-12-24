#pragma once
HANDLE shareJob=nullptr,shareProcess=nullptr;
S helperFile;
bool shareOpen(){return shareProcess&&WaitForSingleObject(shareProcess,0)==WAIT_TIMEOUT;}
void stopSharing(){
 if(shareJob){CloseHandle(shareJob);shareJob=nullptr;}
 if(shareProcess){WaitForSingleObject(shareProcess,1500);CloseHandle(shareProcess);shareProcess=nullptr;}
 if(win)KillTimer(win,42);
}
bool launchSharing(){
 stopSharing();
 auto res=FindResourceW(instance,MAKEINTRESOURCEW(200),RT_RCDATA);
 if(!res)return false;
 auto bytes=LockResource(LoadResource(instance,res));DWORD size=SizeofResource(instance,res);
 wchar_t local[MAX_PATH]{};
 if(!bytes||!SHGetSpecialFolderPathW(nullptr,local,CSIDL_LOCAL_APPDATA,TRUE))return false;
 S dir=join(local,L"DriveX");CreateDirectoryW(dir.c_str(),nullptr);
 S file=join(dir,L"DriveXShare.exe");
 bool write=true;
 HANDLE check=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(check!=INVALID_HANDLE_VALUE){
  LARGE_INTEGER sz{};
  if(GetFileSizeEx(check,&sz)&&ULONGLONG(sz.QuadPart)==size){
   std::vector<BYTE> existing(size);DWORD got=0;
   if(ReadFile(check,existing.data(),size,&got,nullptr)&&got==size&&!memcmp(existing.data(),bytes,size))write=false;
  }
  CloseHandle(check);
 }
 if(write){
  HANDLE f=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(f==INVALID_HANDLE_VALUE)return false;
  DWORD n=0;BOOL ok=WriteFile(f,bytes,size,&n,nullptr);CloseHandle(f);
  if(!ok||n!=size)return false;
 }
 helperFile=file;
 shareJob=CreateJobObjectW(nullptr,nullptr);
 JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
 limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
 if(!shareJob||!SetInformationJobObject(shareJob,JobObjectExtendedLimitInformation,&limits,sizeof limits))return false;
 S args=L"\""+file+L"\" \""+join(path,L".")+L"\"";
 STARTUPINFOW si{};si.cb=sizeof si;PROCESS_INFORMATION pi{};
 if(!CreateProcessW(file.c_str(),args.data(),nullptr,nullptr,FALSE,CREATE_SUSPENDED,nullptr,dir.c_str(),&si,&pi))return false;
 shareProcess=pi.hProcess;
 bool launched=AssignProcessToJobObject(shareJob,pi.hProcess)&&ResumeThread(pi.hThread)!=DWORD(-1);
 if(!launched)TerminateProcess(pi.hProcess,1);
 CloseHandle(pi.hThread);SetTimer(win,42,1000,nullptr);return launched;
}

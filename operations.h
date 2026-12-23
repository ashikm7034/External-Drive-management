#pragma once
bool createItem(const S& name,bool directory){
 if(directory)return CreateDirectoryW(name.c_str(),nullptr)!=FALSE;
 HANDLE f=CreateFileW(name.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f==INVALID_HANDLE_VALUE)return false;
 CloseHandle(f);return true;
}
void newItem(bool folder){
 S initial=folder?L"New folder":L"New file.txt";
 for(;;){
  auto name=pickFolder(folder?L"New folder — enter a name":L"New file — include an extension",3,initial);
  if(name.empty())return;
  if(createItem(name,folder)){scan();return;}
  DWORD error=GetLastError();
  message(error==ERROR_ALREADY_EXISTS||error==ERROR_FILE_EXISTS?L"Name already in use. Choose another name.":L"Could not create this item. Check permissions and name length.");
  initial=PathFindFileNameW(name.c_str());
 }
}
void batchTransfer(Paths sources,S dst,bool move,bool fromClip=false){
 if(sources.empty()||dst.empty())return;
 if(!usbPath(dst)||!PathIsDirectoryW(dst.c_str())){message(L"Choose an existing destination folder.");return;}
 for(auto& src:sources){
  if(!usbPath(src)||src.empty()||!PathFileExistsW(src.c_str())||PathIsPrefixW(src.c_str(),dst.c_str())||
     (move&&!_wcsicmp(join(dst,PathFindFileNameW(src.c_str())).c_str(),src.c_str()))){
   message(L"Check the source and choose a different destination.\n"+src);return;
  }
 }
 if(!confirm(S(move?L"Move ":L"Copy ")+describe(sources)+L"\n\nTo "+dst))return;
 S names=shellList(sources);dst.push_back(0);
 SHFILEOPSTRUCTW op{};op.hwnd=win;op.wFunc=move?FO_MOVE:FO_COPY;
 op.pFrom=names.c_str();op.pTo=dst.c_str();op.fFlags=FOF_RENAMEONCOLLISION|FOF_NOCONFIRMMKDIR;
 int status=SHFileOperationW(&op);
 if(status||op.fAnyOperationsAborted)message(L"Transfer incomplete. Check the destination.");
 else if(move&&fromClip){clip.clear();cutting=false;}
 scan();
}
void deleteItems(Paths items){
 for(auto& item:items)if(!usbPath(item))return;
 if(items.empty()||!confirm(L"Delete these items and their contents? This may be permanent on external drives.\n\n"+describe(items)))return;
 auto names=shellList(items);
 SHFILEOPSTRUCTW op{};op.hwnd=win;op.wFunc=FO_DELETE;op.pFrom=names.c_str();op.fFlags=FOF_ALLOWUNDO;
 if(SHFileOperationW(&op)||op.fAnyOperationsAborted)message(L"Deletion did not finish.");
 scan();
}
void copyPaths(const Paths& paths){
 S data;
 for(auto& p:paths){if(!data.empty())data+=L"\r\n";data+=p;}
 if(data.empty()||!confirm(L"Copy paths to the Windows clipboard? Clipboard history or sync may retain them."))return;
 SIZE_T n=(data.size()+1)*sizeof(wchar_t);
 auto block=GlobalAlloc(GMEM_MOVEABLE,n);if(!block)return;
 void* dest=GlobalLock(block);
 if(!dest){GlobalFree(block);return;}
 memcpy(dest,data.c_str(),n);GlobalUnlock(block);
 if(OpenClipboard(win)){
  if(EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,block))block=nullptr;
  CloseClipboard();
 }
 if(block){GlobalFree(block);message(L"Could not access the clipboard.");}
}



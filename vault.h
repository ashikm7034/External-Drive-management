#pragma once
#include <bcrypt.h>
#include <stdexcept>
#include <array>
#include <cstring>

// Single-file envelope: authenticated fixed header, random salt, nonce, tag, ciphertext.
namespace vault {
using Bytes=std::vector<unsigned char>;
constexpr DWORD limit=64*1024*1024;
struct Header {
 unsigned char magic[4]={'D','X','V','1'};
 unsigned char salt[16]{}, nonce[12]{}, tag[16]{};
};
static_assert(sizeof(Header)==48);
inline void check(NTSTATUS status){if(status<0) throw std::runtime_error("CNG");}
struct Keys {
 BCRYPT_ALG_HANDLE sha{},aes{};
 BCRYPT_KEY_HANDLE key{};
 unsigned char raw[32]{};
 ~Keys(){
  if(key) BCryptDestroyKey(key);
  SecureZeroMemory(raw,sizeof raw);
  if(aes) BCryptCloseAlgorithmProvider(aes,0);
  if(sha) BCryptCloseAlgorithmProvider(sha,0);
 }
};
inline void transform(Header& h,Bytes& data,const wchar_t* pass,bool seal){
 if(data.empty() || data.size()>limit || memcmp(h.magic,"DXV1",4)) throw std::runtime_error("format");
 if(seal){
  check(BCryptGenRandom(nullptr,h.salt,sizeof h.salt,BCRYPT_USE_SYSTEM_PREFERRED_RNG));
  check(BCryptGenRandom(nullptr,h.nonce,sizeof h.nonce,BCRYPT_USE_SYSTEM_PREFERRED_RNG));
 }
 Keys k;
 check(BCryptOpenAlgorithmProvider(&k.sha,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG));
 check(BCryptDeriveKeyPBKDF2(k.sha,(PUCHAR)pass,ULONG(wcslen(pass)*2),h.salt,sizeof h.salt,600000,k.raw,32,0));
 check(BCryptOpenAlgorithmProvider(&k.aes,BCRYPT_AES_ALGORITHM,nullptr,0));
 check(BCryptSetProperty(k.aes,BCRYPT_CHAINING_MODE,(PUCHAR)BCRYPT_CHAIN_MODE_GCM,sizeof BCRYPT_CHAIN_MODE_GCM,0));
 check(BCryptGenerateSymmetricKey(k.aes,&k.key,nullptr,0,k.raw,32,0));
 BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
 BCRYPT_INIT_AUTH_MODE_INFO(info);
 info.pbNonce=h.nonce; info.cbNonce=12;
 info.pbTag=h.tag; info.cbTag=16;
 info.pbAuthData=h.magic; info.cbAuthData=4;
 ULONG count=0, n=ULONG(data.size());
 auto fn=seal?BCryptEncrypt:BCryptDecrypt;
 check(fn(k.key,data.data(),n,&info,nullptr,0,data.data(),n,&count,0));
 if(count!=n) throw std::runtime_error("length");
}
struct Secret {
 wchar_t pass[257]{};
 Bytes data;
 ~Secret(){SecureZeroMemory(pass,sizeof pass);if(!data.empty()) SecureZeroMemory(data.data(),data.size());}
};
struct File {
 HANDLE f;
 File(const wchar_t* path,bool output):f(CreateFileW(path,output?GENERIC_WRITE:GENERIC_READ,
  output?0:FILE_SHARE_READ,nullptr,output?CREATE_NEW:OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)){
  if(f==INVALID_HANDLE_VALUE) throw std::runtime_error("file");
 }
 ~File(){CloseHandle(f);}
 void transfer(void* buf,DWORD n,bool write){
  DWORD done=0;
  BOOL ok=write?WriteFile(f,buf,n,&done,nullptr):ReadFile(f,buf,n,&done,nullptr);
  if(!ok || done!=n) throw std::runtime_error("io");
 }
};
inline void process(const wchar_t* from,const wchar_t* to,Secret& s,bool seal){
 Header h;
 File input(from,false);
 LARGE_INTEGER size{};
 if(!GetFileSizeEx(input.f,&size)) throw std::runtime_error("size");
 if(!seal){input.transfer(&h,sizeof h,false);size.QuadPart-=sizeof h;}
 if(size.QuadPart<1 || size.QuadPart>limit) throw std::runtime_error("size");
 s.data.resize(size_t(size.QuadPart));
 input.transfer(s.data.data(),DWORD(s.data.size()),false);
 transform(h,s.data,s.pass,seal);
 File output(to,true);
 try{
  if(seal) output.transfer(&h,sizeof h,true);
  output.transfer(s.data.data(),DWORD(s.data.size()),true);
  if(!FlushFileBuffers(output.f)) throw std::runtime_error("flush");
 }catch(...){
  CloseHandle(output.f);output.f=INVALID_HANDLE_VALUE;DeleteFileW(to);throw;
 }
}
}

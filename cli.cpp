#include "engine.h"
#include <windows.h>
#include <iostream>
using namespace std;
fc::Control control;
BOOL WINAPI stop(DWORD e){
 if(e!=CTRL_C_EVENT && e!=CTRL_BREAK_EVENT)return FALSE;
 control.cancel=true;return TRUE;
}
int wmain(int n,wchar_t** a){
 if(n<4){
  cerr<<"flashcopy-cli copy SOURCE DEST_FOLDER [--source PATH] [--to FOLDER] [--workers 1..16] [--rename | --if-different | --incremental] [--profile 0..7] [--buffer-kib 64..8192] [--limit-mib N] [--resume] [--extensions jpg,png] [--min-bytes N] [--max-bytes N] [--size-only | --sha256]\nMove and update require --confirm. Replace requires --replace --confirm.\n";return 2;
 }
 fc::Job job;
 wstring op=a[1];
 if(op==L"move")job.mode=fc::Mode::Move;
 else if(op==L"update")job.mode=fc::Mode::Update;
 else if(op!=L"copy")return 2;
 job.sources={a[2]};job.destinations={a[3]};
 bool confirmed=false;
 for(int i=4;i<n;i++){
  wstring v=a[i];
  if(v==L"--confirm")confirmed=true;
  else if(v==L"--source"&&i+1<n)job.sources.push_back(a[++i]);
  else if(v==L"--to"&&i+1<n)job.destinations.push_back(a[++i]);
  else if(v==L"--rename")job.conflict=fc::Conflict::Rename;
  else if(v==L"--replace")job.conflict=fc::Conflict::Replace;
  else if(v==L"--incremental"&&op==L"copy")job.conflict=fc::Conflict::Incremental;
  else if(v==L"--if-different"&&op==L"copy")job.conflict=fc::Conflict::Different;
  else if(v==L"--resume"&&op==L"copy")job.resume=true;
  else if(v==L"--extensions"&&i+1<n)job.extensions=a[++i];
  else if((v==L"--profile"||v==L"--buffer-kib"||v==L"--limit-mib"||v==L"--min-bytes"||v==L"--max-bytes")&&i+1<n){
   wstring arg=a[++i];if(arg.empty()||arg.find_first_not_of(L"0123456789")!=wstring::npos)return 2;
   uint64_t value;try{value=stoull(arg);}catch(...){return 2;}
   if(v==L"--profile"&&value<=7)job.profile=unsigned(value);
   else if(v==L"--buffer-kib"&&value>=64&&value<=8192)job.bufferKiB=unsigned(value);
   else if(v==L"--limit-mib"&&value<=65535)job.limitMiB=unsigned(value);
   else if(v==L"--min-bytes")job.minBytes=value;
   else if(v==L"--max-bytes")job.maxBytes=value;
   else return 2;
  }
  else if(v==L"--sha256")job.sha256=true;
  else if(v==L"--size-only"&&op==L"copy")job.verify=false;
  else if(v==L"--workers"&&i+1<n){
   wchar_t* end;auto k=wcstol(a[++i],&end,10);
   if(*end||k<1||k>16)return 2;
   job.workers=k;
  }else return 2;
 }
 if(job.resume||job.sha256||job.profile==6)job.verify=true;
 if(!confirmed&&(op!=L"copy"||job.conflict==fc::Conflict::Replace||job.conflict==fc::Conflict::Different)){
  cerr<<"Review paths. Move deletes originals, update can replace older targets. Use --confirm to authorize.\n";return 2;
 }
 SetConsoleCtrlHandler(stop,TRUE);
 try{
 auto started=GetTickCount64();
 auto s=fc::run(job,control,{},[](auto& line){wcerr<<line<<endl;});
 cout<<"copied="<<s.copied<<" skipped="<<s.skipped<<" errors="<<s.errors<<" verified="<<s.verified<<" filtered="<<s.filtered<<" written="<<s.written<<" resumed="<<s.resumed<<" finalized="<<s.finalBytes<<" verification_ms="<<s.verifyNs/1000000<<" elapsed_ms="<<(GetTickCount64()-started)<<" workers="<<s.workers<<"\n";
 return control.cancel?130:s.errors?1:0;
 }catch(const exception& e){cerr<<e.what();return 1;}
}

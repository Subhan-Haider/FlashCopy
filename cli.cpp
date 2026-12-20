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
  cerr<<"flashcopy-cli copy SOURCE DEST_FOLDER [--source PATH] [--to FOLDER] [--workers 1..16] [--rename] [--size-only | --sha256]\nMove and update require --confirm. Replace requires --replace --confirm.\n";return 2;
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
  else if(v==L"--sha256")job.sha256=true;
  else if(v==L"--size-only"&&op==L"copy")job.verify=false;
  else if(v==L"--workers"&&i+1<n){
   wchar_t* end;auto k=wcstol(a[++i],&end,10);
   if(*end||k<1||k>16)return 2;
   job.workers=k;
  }else return 2;
 }
 if(!confirmed&&(op!=L"copy"||job.conflict==fc::Conflict::Replace)){
  cerr<<"Review paths. Move deletes originals, update can replace older targets. Use --confirm to authorize.\n";return 2;
 }
 SetConsoleCtrlHandler(stop,TRUE);
 try{
 auto s=fc::run(job,control,{},[](auto& line){wcerr<<line<<endl;});
 cout<<"copied="<<s.copied<<" skipped="<<s.skipped<<" errors="<<s.errors<<"\n";
 return control.cancel?130:s.errors?1:0;
 }catch(const exception& e){cerr<<e.what();return 1;}
}

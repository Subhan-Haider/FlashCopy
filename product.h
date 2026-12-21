#pragma once
#include "installer/version.h"
#include "edition.h"
#include <winhttp.h>
#include <array>
#include <optional>
#include <string_view>

namespace product {
using namespace std;
#ifdef FLASHCOPY_PORTABLE
inline constexpr bool portable=true;
#else
inline constexpr bool portable=false;
#endif
constexpr auto releases=L"https://github.com/Subhan-Haider/FlashCopy/releases";
constexpr UINT checked=WM_APP+72;
constexpr auto pref=L"Software\\S. Tech Studio\\FlashCopy";
inline bool automatic(){
 DWORD value=0,size=sizeof value;
 return !portable&&RegGetValueW(HKEY_CURRENT_USER,pref,L"CheckStable",RRF_RT_REG_DWORD,nullptr,&value,&size)==ERROR_SUCCESS&&value==1;
}
using Version=array<unsigned,3>;
inline optional<Version> parse(wstring_view text){
 Version result{};
 for(int i=0;i<3;++i){
  if(text.empty()||text[0]<L'0'||text[0]>L'9')return {};
  while(!text.empty()&&text[0]>=L'0'&&text[0]<=L'9'){
   result[i]=result[i]*10+(text[0]-L'0');
   if(result[i]>65535)return {};
   text.remove_prefix(1);
  }
  if(i<2){
   if(text.empty()||text.front()!=L'.')return {};
   text.remove_prefix(1);
  }
 }
 if(!text.empty())return {};
 return result;
}
struct Http {
 HINTERNET h;
 ~Http(){if(h)WinHttpCloseHandle(h);}
};
inline wstring latest(){
 Http session{WinHttpOpen(L"FlashCopy/" FC_VERSION_W,WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0)};
 if(!session.h||!WinHttpSetTimeouts(session.h,4000,4000,4000,5000))return {};
 Http host{WinHttpConnect(session.h,L"github.com",INTERNET_DEFAULT_HTTPS_PORT,0)};
 if(!host.h)return {};
 Http request{WinHttpOpenRequest(host.h,L"HEAD",L"/Subhan-Haider/FlashCopy/releases/latest",nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE)};
 DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
 if(!request.h||!WinHttpSetOption(request.h,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof policy)||
    !WinHttpSendRequest(request.h,nullptr,0,nullptr,0,0,0)||!WinHttpReceiveResponse(request.h,nullptr))return {};
 wchar_t url[512]{};
 DWORD len=sizeof url;
 if(!WinHttpQueryHeaders(request.h,WINHTTP_QUERY_LOCATION,nullptr,url,&len,nullptr))return {};
 wstring prefix=wstring(releases)+L"/tag/v",location=url;
 if(!location.starts_with(prefix))return {};
 auto version=location.substr(prefix.size());
 return parse(version)?version:L"";
}
inline thread worker;
inline wstring latestVersion,notice=L"Stable releases only. Downloads and installation are manual.";
inline HWND about=nullptr;
inline bool background=false;
inline void check(HWND owner,bool startup){
 if(worker.joinable())return;
 background=startup;
 notice=L"Checking GitHub for a stable release...";
 if(about)SetDlgItemText(about,307,notice.c_str());
 worker=thread([owner]{
  try{latestVersion=latest();}catch(...){latestVersion.clear();}
  PostMessage(owner,checked,0,0);
 });
}
inline void finish(HWND owner){
 if(!worker.joinable())return;
 worker.join();
 auto v=parse(latestVersion);
 bool newer=v&&*v>*parse(FC_VERSION_W);
 if(!v)notice=L"No stable version could be verified. Check the connection or view prereleases on GitHub.";
 else if(newer)notice=L"Version "+latestVersion+L" is available. Review the release notes on GitHub before updating.";
 else notice=L"No newer stable release found. Latest stable version: "+latestVersion;
 if(about)SetDlgItemText(about,307,notice.c_str());
 else if(newer&&background)MessageBox(owner,notice.c_str(),L"FlashCopy update",MB_ICONINFORMATION);
}
inline void brand(HWND dialog){
 static HFONT heading=CreateFontW(-MulDiv(18,GetDpiForWindow(dialog),96),0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
 SendDlgItemMessage(dialog,300,WM_SETFONT,(WPARAM)heading,TRUE);
}
inline wstring document(int id){
 auto mod=GetModuleHandle(nullptr);
 auto res=FindResource(mod,MAKEINTRESOURCE(id),RT_RCDATA);
 if(!res)return L"Document missing.";
 auto data=(const char*)LockResource(LoadResource(mod,res));
 int size=SizeofResource(mod,res);
 wstring text(size,0);
 text.resize(MultiByteToWideChar(CP_UTF8,0,data,size,text.data(),size));
 wstring lines;
 for(auto c:text){
  if(c==L'\n'&&(lines.empty()||lines.back()!=L'\r'))lines+=L'\r';
  lines+=c;
 }
 return lines;
}
inline INT_PTR CALLBACK reader(HWND h,UINT m,WPARAM w,LPARAM l){
 if(m==WM_INITDIALOG){
  SetWindowText(h,l==302?L"License and terms - draft for legal review":l==303?L"Third-party notices":L"Release notes");
  auto content=document(l-201);
  if(l==302)content+=L"\r\n\r\n"+document(102);
  SetDlgItemText(h,310,content.c_str());
  SendDlgItemMessage(h,310,EM_SETSEL,0,0);return TRUE;
 }
 if(m==WM_COMMAND&&(LOWORD(w)==IDOK||LOWORD(w)==IDCANCEL)){EndDialog(h,0);return TRUE;}
 return FALSE;
}
inline INT_PTR CALLBACK dialog(HWND h,UINT m,WPARAM w,LPARAM){
 if(m==WM_INITDIALOG){
  about=h;brand(h);
  wstring title=wstring(L"FlashCopy ")+edition::current.label+(portable?L"  /  Portable":L"");
  SetDlgItemText(h,300,title.c_str());
  auto info=L"Version " FC_VERSION_W L"   |   Build "+to_wstring(FC_BUILD)+L"   |   Windows x64   |   S. Tech Studio";
  SetDlgItemText(h,301,info.c_str());
  SetDlgItemText(h,307,notice.c_str());
  CheckDlgButton(h,306,automatic()?BST_CHECKED:BST_UNCHECKED);
  EnableWindow(GetDlgItem(h,306),!portable);
  return TRUE;
 }
 if(m==WM_DESTROY)about=nullptr;
 if(m!=WM_COMMAND)return FALSE;
 switch(LOWORD(w)){
 case IDOK:case IDCANCEL:EndDialog(h,0);break;
 case 302:case 303:case 304:DialogBoxParam(GetModuleHandle(nullptr),MAKEINTRESOURCE(202),h,reader,LOWORD(w));break;
 case 305:ShellExecute(h,L"open",releases,nullptr,nullptr,SW_SHOWNORMAL);break;
 case 306:{
  DWORD value=IsDlgButtonChecked(h,306)==BST_CHECKED;
  if(!portable&&RegSetKeyValueW(HKEY_CURRENT_USER,pref,L"CheckStable",REG_DWORD,&value,sizeof value)!=ERROR_SUCCESS){
   CheckDlgButton(h,306,automatic());SetDlgItemText(h,307,L"Could not save your preference.");
  }
  break;
 }
 case 308:check(GetWindow(h,GW_OWNER),false);break;
 default:return FALSE;
 }
 return TRUE;
}
inline INT_PTR CALLBACK splash(HWND h,UINT m,WPARAM,LPARAM){
 if(m==WM_INITDIALOG){brand(h);SetTimer(h,1,650,nullptr);return TRUE;}
 if(m==WM_TIMER){DestroyWindow(h);return TRUE;}
 return FALSE;
}
}

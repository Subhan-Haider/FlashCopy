#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <dwmapi.h>
#include <commdlg.h>
#include <shellapi.h>
#include <filesystem>
#include <fstream>
#include <thread>
#include <mutex>
#include <deque>
#include <sstream>
#include <algorithm>
#include "engine.h"
#include "storage.h"
#include "profiles.h"
#include "mobile.h"
#include "thumbs.h"
#include <commctrl.h>
#include <memory>
#include <map>
#include <psapi.h>
#include <powrprof.h>
#include <iomanip>
#include <optional>
using namespace std;
using S=wstring;
namespace fs=filesystem;
S benchmark(S,int,atomic_bool&);
S preview(const fc::Job&,atomic_bool&);
namespace {
HWND window,fields[140]{};
HFONT normal,bold,title,icon;
int dpi=96,page=6,width,height;
enum {Transfer=1,Queue,Drives,Bench,History,Home,Phone,Gallery,Cleanup,Tuning,Jobs,Source=12,Dest,Files,Folder,Browse,Mode,Conflict,Workers,Verify,Start,Preview,Pause,Cancel,Refresh,TestDir,Choose,Size,Test,Report,Details,Records,Clear,Find,Search,Theme,SaveForm,LoadForm,DevicePick,Discover,Mount,Scan,PhoneInfo,Group,Organize,Policy,OutPath,OutPick,Go,ViewItems,MediaList,Query,Large,SelectAll,ImportSelected,QuickCopy,QuickPhone,QuickBench,VolumeList,StopScan,BackPhone,SaveMobile,OpenMobile,Thumbnails,CheckDuplicates,UseSource,UseTarget,Speed,Buffer,Cap,Ext,Minimum,Maximum,ResumeFiles,Delay,OpenSource,OpenTarget,BeepDone,ReportDone,EndAction,GoBack,Manage,WaitList,Up,Down,Hold,RemoveJob,HoldAll,Export,SaveJobs,ReadJobs,ResetOptions,RunNow,More,ControlCount};
static_assert(ControlCount<140);
int navigation[]={Home,Transfer,Tuning,Drives,Phone,Gallery,Cleanup,Queue,Jobs,Bench,History};
const wchar_t* names[]={L"",L"File transfer",L"Activity",L"Drives",L"Benchmark",L"History",L"Home",L"Phone backup",L"Media gallery",L"Storage review",L"Performance",L"Transfer queue"};
const wchar_t* glyph[]={L"",L"\uE8AB",L"\uE9D9",L"\uEDA2",L"\uE945",L"\uE81C",L"\uE80F",L"\uE8EA",L"\uEB9F",L"\uE9D5",L"\uE713",L"\uE8FD"};
COLORREF bg,side,ink,dim,line,accent,selected;
HBRUSH brush;
bool dark=false;
int px(int v){return MulDiv(v,dpi,96);}
S get(int id){
 S t(GetWindowTextLength(fields[id])+1,0);
 t.resize(GetWindowText(fields[id],t.data(),int(t.size())));return t;
}
void set(int id,S t){SetWindowText(fields[id],t.c_str());}
int indexOf(int id){return SendMessage(fields[id],CB_GETCURSEL,0,0);}
void repaint(){InvalidateRect(window,nullptr,FALSE);}
void palette(){
 bg=dark?0x231e1b:0xffffff;side=dark?0x191512:0xfaf7f5;
 ink=dark?0xfffaf5:0x39251b;dim=dark?0xc7bab0:0x776253;
 line=dark?0x463933:0xeee6df;selected=dark?0x603928:0xffefe4;
 accent=dark?0xffbd78:0xc05213;
 if(brush)DeleteObject(brush);
 brush=CreateSolidBrush(bg);
 BOOL on=dark;DwmSetWindowAttribute(window,20,&on,sizeof on);
 RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
void fonts(){
 for(auto h:{normal,bold,title,icon})if(h)DeleteObject(h);
 auto font=[](int size,int weight,LPCWSTR face=L"Segoe UI"){
  return CreateFont(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,face);
 };
 normal=font(15,400);bold=font(15,600);title=font(28,600);icon=font(17,400,L"Segoe MDL2 Assets");
 for(auto h:fields)if(h)SendMessage(h,WM_SETFONT,(WPARAM)normal,TRUE);
}
void button(int id,LPCWSTR label){
 fields[id]=CreateWindow(L"BUTTON",label,WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,window,(HMENU)(INT_PTR)id,nullptr,nullptr);
}
void edit(int id,bool multi=false,bool ro=false){
 fields[id]=CreateWindowEx(0,L"EDIT",L"",WS_CHILD|WS_TABSTOP|(multi?ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL|ES_WANTRETURN:ES_AUTOHSCROLL)|(ro?ES_READONLY:0),0,0,0,0,window,(HMENU)(INT_PTR)id,nullptr,nullptr);
 SendMessage(fields[id],EM_SETLIMITTEXT,8000000,0);
}
void combo(int id,initializer_list<LPCWSTR> items){
 fields[id]=CreateWindow(L"COMBOBOX",L"",WS_TABSTOP|WS_CHILD|CBS_DROPDOWNLIST|WS_VSCROLL,0,0,0,0,window,(HMENU)(INT_PTR)id,nullptr,nullptr);
 for(auto t:items)SendMessage(fields[id],CB_ADDSTRING,0,(LPARAM)t);
 SendMessage(fields[id],CB_SETCURSEL,0,0);
}
void layout(){
 RECT r;GetClientRect(window,&r);width=MulDiv(r.right,96,dpi);height=MulDiv(r.bottom,96,dpi);
 int x=232,w=width-x-36,h=height;
 bool shown[140]{};
 auto pos=[&](int i,int a,int b,int c,int d){
  shown[i]=true;MoveWindow(fields[i],px(a),px(b),px(c),px(d),TRUE);
 };
 int n=0;for(int i:navigation)pos(i,12,94+47*n++,172,41);
 pos(Theme,12,h-62,172,40);
 if(page==Transfer){
  pos(Source,x+10,161,w-20,64);pos(Files,x+w-202,107,92,34);pos(Folder,x+w-102,107,102,34);
  pos(Dest,x+10,301,w-20,51);pos(Browse,x+w-102,247,102,34);
  for(int i=0;i<2;i++){
   pos(Mode+i,x+i*(w+16)/2,411,(w-16)/2,180);
   pos(Workers+i,x+i*(w+16)/2,488,(w-16)/2,180);
  }
  pos(LoadForm,x+w-252,30,118,36);pos(SaveForm,x+w-126,30,126,36);
  pos(More,x,h-82,165,46);
  pos(Start,x+w-165,h-82,165,46);pos(Preview,x+w-295,h-82,116,46);
 }else if(page==Queue){
  pos(Details,x,431,w,h-539);pos(Pause,x+w-244,h-80,112,42);pos(Cancel,x+w-120,h-80,120,42);
  pos(Manage,x,h-80,139,42);pos(Export,x+150,h-80,135,42);
 }else if(page==Tuning){
  int col=(w+16)/2;
  for(int i=0;i<8;i++){
   bool input=i>=2&&i<=5;
   pos(Speed+i,x+(i%2)*col+(input?10:0),136+(i/2)*71+(input?5:0),col-(input?36:16),input?26:260);
  }
  for(int i=0;i<4;i++)pos(OpenSource+i,x+(i%2)*col,438+(i/2)*36,col-16,32);
  pos(EndAction,x,550,w,230);pos(GoBack,x+w-178,h-78,178,43);pos(ResetOptions,x,h-78,132,43);
 }else if(page==Jobs){
  pos(WaitList,x,119,w,h-385);
  pos(Up,x,h-249,85,40);pos(Down,x+95,h-249,85,40);pos(Hold,x+190,h-249,126,40);
  pos(RemoveJob,x+326,h-249,109,40);pos(RunNow,x+w-150,h-249,150,40);
  pos(HoldAll,x,h-181,154,40);pos(Clear,x+166,h-181,146,40);
  pos(SaveJobs,x,h-78,145,42);pos(ReadJobs,x+155,h-78,152,42);
 }else if(page==Drives){
  pos(Refresh,x+w-114,32,114,40);pos(Report,x,124,w,h-158);
 }else if(page==Bench){
  pos(TestDir,x+10,166,w-165,26);pos(Choose,x+w-134,153,134,44);
  pos(Size,x,250,160,180);pos(Test,x+w-160,241,160,44);
  pos(Report,x,347,w,h-380);
 }else if(page==Home){
  for(int i=0;i<3;i++)pos(QuickCopy+i,x+i*(w+12)/3,112,(w-24)/3,50);
  pos(VolumeList,x,229,w,h-387);pos(UseSource,x+w-297,178,130,38);pos(UseTarget,x+w-155,178,155,38);pos(Discover,x+w-112,26,112,38);
 }else if(page==Phone){
  pos(DevicePick,x,136,w-250,270);pos(Mount,x+w-240,130,128,39);pos(Scan,x+w-102,130,102,39);
  pos(Discover,x+w-109,31,109,36);
  pos(PhoneInfo,x,188,w,h-610);pos(ViewItems,x,h-415,155,36);pos(StopScan,x+w-130,h-415,130,36);
  pos(Group,x,h-321,(w-20)/3,210);pos(Organize,x+(w+10)/3,h-321,(w-20)/3,210);
  pos(Policy,x+2*(w+10)/3,h-321,(w-20)/3,210);
  pos(OutPath,x+9,h-234,w-158,25);pos(OutPick,x+w-134,h-244,134,43);
  pos(Go,x+w-181,h-80,181,46);pos(OpenMobile,x,h-80,119,44);pos(SaveMobile,x+129,h-80,119,44);
 }else if(page==Gallery||page==Cleanup){
  if(page==Cleanup)pos(CheckDuplicates,x+w-310,30,154,37);
  pos(Thumbnails,x+w-144,30,144,37);
  pos(Query,x+8,119,w-344,26);pos(Group,x+w-319,118,151,205);pos(Large,x+w-159,118,159,200);
  pos(MediaList,x,198,w,h-307);
  ListView_SetColumnWidth(fields[MediaList],0,px(w-277));
  pos(SelectAll,x,h-80,120,42);pos(BackPhone,x+130,h-80,145,42);pos(ImportSelected,x+w-190,h-80,190,42);
 }else{
  pos(Find,x+10,118,w-145,26);pos(Search,x+w-118,107,118,42);
  pos(Records,x,174,w,h-208);
 }
 for(int i=1;i<140;i++)if(fields[i])ShowWindow(fields[i],shown[i]?SW_SHOWNA:SW_HIDE);
 repaint();
}
void box(HDC dc,int x,int y,int w,int h,COLORREF color,int radius=0){
 auto b=CreateSolidBrush(color);auto old=SelectObject(dc,b);auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
 RoundRect(dc,px(x),px(y),px(x+w)+1,px(y+h)+1,px(radius),px(radius));
 SelectObject(dc,old);SelectObject(dc,pen);DeleteObject(b);
}
void label(HDC dc,int x,int y,int w,int h,S s,HFONT f,COLORREF c,bool center=false){
 RECT r{px(x),px(y),px(x+w),px(y+h)};
 auto old=SelectObject(dc,f);SetTextColor(dc,c);SetBkMode(dc,TRANSPARENT);
 DrawText(dc,s.c_str(),-1,&r,DT_NOPREFIX|DT_SINGLELINE|DT_END_ELLIPSIS|DT_VCENTER|(center?DT_CENTER:0));
 SelectObject(dc,old);
}
void drawButton(DRAWITEMSTRUCT& d){
 int i=d.CtlID,w=MulDiv(d.rcItem.right,96,dpi),h=MulDiv(d.rcItem.bottom,96,dpi);
 bool nav=i<=Jobs||i==Theme,primary=i==Start||i==Test||i==Go||i==QuickPhone||i==ImportSelected||i==Scan;
 auto dc=d.hDC;
 auto fill=primary?accent:i==page?selected:nav?side:line;
 box(dc,0,0,w,h,nav?side:bg);
 box(dc,0,0,w,h,(d.itemState&ODS_SELECTED)?dim:fill,12);
 auto color=(d.itemState&ODS_DISABLED)?dim:primary?(dark?bg:0xffffff):i==page?accent:ink;
 if(nav)label(dc,15,0,25,h,i==Theme?L"\uE706":glyph[i],icon,color);
 label(dc,nav?46:0,0,nav?w-48:w,h,get(i),bold,color,!nav);
 if(d.itemState&ODS_FOCUS){RECT r=d.rcItem;InflateRect(&r,-3,-3);DrawFocusRect(dc,&r);}
}

fc::Control control;
fc::Stats sample,live;
mutex guard;
thread task;

int running=0;
S operation; S status=L"No transfers yet",notes,driveInfo,testResult,output,issues;
fs::path history;
double rate,peak,avg,elapsed;
uint64_t started,lastTick,lastBytes;
deque<double> graph;
ITaskbarList3* bar=nullptr;
S fmt(double n){
 wchar_t b[64];swprintf(b,64,L"%.1f",n);return b;
}
#include "mobile_ui.inc"
#include "options.inc"
void paint(HDC dc){
 int x=232,w=width-x-36,h=height;
 box(dc,0,0,width+2,h+2,bg);box(dc,0,0,196,h,side);
 DrawIconEx(dc,px(22),px(30),LoadIcon(GetModuleHandle(nullptr),MAKEINTRESOURCE(1)),px(29),px(29),0,nullptr,DI_NORMAL);
 label(dc,60,25,130,38,L"FlashCopy",bold,ink);
 label(dc,x,26,w,44,names[page],title,ink);
 auto text=[&](int y,S s){label(dc,x,y,w,24,s,normal,dim);};
 auto frame=[&](int y,int a,int b){
  box(dc,x,y,a,b,line,12);box(dc,x+1,y+1,a-2,b-2,bg,11);
 };
 if(page==Transfer){
  text(71,L"Drop files or folders here, or enter one full path per line.");
  label(dc,x,110,225,30,L"Source",bold,ink);frame(150,w,86);
  label(dc,x,250,225,30,L"Destination folders",bold,ink);frame(290,w,73);
  for(int i=0;i<4;i++)label(dc,x+(i%2)*(w+16)/2,378+(i/2)*77,w/2,26,
   i==0?L"Operation":i==1?L"Existing files":i==2?L"Parallel files":L"Verification",bold,ink);
  text(537,L"Copies content and timestamps. Skips permissions and refuses extra streams.");
  text(564,indexOf(Mode)==2?L"Update skips equal or newer targets. Older targets are replaced.":L"Each source keeps its name inside the destination folder.");
  box(dc,x,h-108,w,1,line);
  label(dc,x+178,h-82,w-478,46,running?L"Busy":get(Speed),normal,dim);
 }else if(page==Queue){
  text(76,status+L"    •    "+to_wstring(pending.size())+L" waiting");
  auto pct=live.total?min(100.,live.done*100./live.total):0.;
  label(dc,x,113,w,32,fmt(rate)+L" MiB/s     Average "+fmt(avg)+L"     Peak "+fmt(peak)+L"     "+fmt(elapsed)+L" s",bold,ink);
  box(dc,x,156,w,90,side,10);
  auto pen=CreatePen(PS_SOLID,px(2),accent);auto old=SelectObject(dc,pen);
  int n=0;
  for(double v:graph){
   int a=px(x+w*n/119),b=px(240-int(78*v/max(peak,0.01)));
   if(n++)LineTo(dc,a,b);else MoveToEx(dc,a,b,nullptr);
  }
  SelectObject(dc,old);DeleteObject(pen);
  box(dc,x,259,w,6,line,6);if(pct>0)box(dc,x,259,int(w*pct/100),6,accent,6);
  text(275,fmt(pct)+L"% processed   •   "+to_wstring(live.copied)+L" copied   •   "+to_wstring(live.skipped)+L" skipped   •   "+to_wstring(live.errors)+L" errors   •   "+to_wstring(live.files)+L" planned");
  text(307,live.current); text(339,fmt(live.written/1048576.)+L" MiB written    •    "+fmt((live.total-live.done)/1048576.)+L" MiB remaining"+(rate>0&&(running==1||running==6)?L"    •    Est. "+fmt((live.total-live.done)/1048576./rate)+L" s":L""));
  text(374,L"Worker time (s)    Read "+fmt(live.readNs/1e9)+L"     Write "+fmt(live.writeNs/1e9)+L"     Flush + verify "+fmt(live.verifyNs/1e9));
  if(live.verifyNs>live.readNs+live.writeNs&&live.verifyNs>100000000)text(400,L"Verification took longer than data I/O. Keep it enabled for important files.");
  else if(live.files>500&&live.total/live.files<131072)text(400,L"Small files dominate. Directory operations may limit speed.");
 }else if(page==Tuning||page==Jobs)paintOptions(dc,x,w,h);
 else if(page>=Home)paintMobile(dc,x,w,h);
 else if(page==Drives)text(74,L"Read-only inventory. Disk cloning and partition changes are unavailable.");
 else if(page==Bench){
  text(75,L"Uses a new temporary file. Repeated writes contribute to SSD wear.");
  label(dc,x,119,w,25,L"Test folder",bold,ink);frame(153,w-150,45);
  label(dc,x,213,w,26,L"Test size",bold,ink);
  text(305,L"Results include Windows caching and device cache effects.");
 }else{
  text(72,L"Local transfer summaries. Search by date, operation or result.");frame(107,w-132,42);
 }
}
void records(){
 ifstream f(history,ios::binary);
 S filter=get(Find),all;
 if(f){
  f.seekg(0,ios::end);auto len=streamoff(f.tellg());
  f.seekg(max<streamoff>(0,len-200000));
  string row;vector<S> rows;
  while(getline(f,row)){
   S t(row.begin(),row.end());
   if(t.find(filter)!=S::npos)rows.push_back(t);
  }
  for(auto i=rows.rbegin();i!=rows.rend();++i)all+=*i+L"\r\n";
 }
 set(Records,all.empty()?L"No matching transfers.":all);
}
void navigate(int p){
 page=p;
 if(page==Jobs)queueList();
 if(page==Gallery||page==Cleanup)filterItems();
 if(p==History)records();
 if(p==Drives||p==Bench)set(Report,p==Drives?driveInfo:testResult);
 layout();
 for(int i:navigation)InvalidateRect(fields[i],nullptr,TRUE);
}
void controls(){
 EnableWindow(fields[Pause],running==1||running==6||running==7);EnableWindow(fields[Cancel],running&&running!=2);
 EnableWindow(fields[Clear],!pending.empty());
 for(int i:{DevicePick,Mount,OpenMobile})EnableWindow(fields[i],running!=5&&running!=7);
 volumeSelection();EnableWindow(fields[CheckDuplicates],!running);
 EnableWindow(fields[Scan],!running);EnableWindow(fields[StopScan],running==5);
 set(Go,(running||queueHeld||!pending.empty())?L"Queue backup":L"Start backup");
 for(int i:{Refresh,Test,Preview})EnableWindow(fields[i],!running);
 set(Start,(running||queueHeld||!pending.empty()||indexOf(Delay)>0)?L"Add to queue":L"Start transfer");
 set(Pause,control.pause?L"Resume":L"Pause");
}
void tick(){
 if(running!=1&&running!=6&&running!=7)return;
 {lock_guard lock(guard);live=sample;}
 auto now=GetTickCount64();
 if(now-lastTick>=450 || (!task.joinable() && now>lastTick)){
  elapsed=(now-started)/1000.;
  rate=(live.written-lastBytes)/1048576.*1000/(now-lastTick);
  lastBytes=live.written;lastTick=now;
  avg=live.written/1048576./elapsed;peak=max(rate,peak);
  graph.push_back(rate);if(graph.size()>120)graph.pop_front();
 }
 status=control.cancel?L"Cancelling":control.pause?L"Pause requested":running==7?L"Comparing SHA-256":live.scanning?L"Scanning":L"Transferring and checking files";
 if(bar&&live.total)bar->SetProgressValue(window,live.done,live.total);
 if(page==Queue||page==Home)repaint();
}
void launch(int kind,fc::Job job,shared_ptr<Import> source){
 running=kind;control.pause=false;control.cancel=false;issues.clear();output.clear();
 auto path=get(TestDir);int count=64<<(2*indexOf(Size));
 if(kind==5){
  status=L"Scanning accessible files";set(PhoneInfo,L"Reading accessible files…");navigate(Phone);
 }else if(kind==1||kind==6||kind==7){
  operation=kind==7?L"Review":kind==6?L"Backup":job.mode==fc::Mode::Move?L"Move":job.mode==fc::Mode::Update?L"Update":L"Copy"; sample=live={};graph.clear();rate=peak=avg=elapsed=lastBytes=0;
  started=lastTick=GetTickCount64();status=L"Scanning";
  set(Details,kind==7?L"Reading nonempty files with matching sizes. Originals remain unchanged.":L"");navigate(Queue);
 }else if(kind==4){
  status=L"Preparing preview";set(Details,L"Comparing paths…");navigate(Queue);
 }else {status=kind==2?L"Reading drive information":L"Benchmark in progress";set(Report,kind==2?L"Reading drive information…":L"Running benchmark. Cancel from Activity.");}
 controls();
 task=thread([=]{
  SetThreadExecutionState(ES_CONTINUOUS|ES_SYSTEM_REQUIRED);
  try{
   if(kind>=5)runMobile(kind,source);
   else if(kind==1){
    auto result=fc::run(job,control,[](const auto& s){lock_guard lock(guard);sample=s;},
      [](const S& s){if(issues.size()<200000)issues+=s+L"\r\n";});
    lock_guard lock(guard);sample=result;
   }else if(kind==2)output=diskReport();
   else if(kind==3)output=benchmark(path,count,control.cancel);
   else output=preview(job,control.cancel);
  }catch(...){
   try{throw;}catch(const S& s){issues+=s;}catch(const exception& e){string t=e.what();issues+=S(t.begin(),t.end());}catch(...){issues+=L"Unexpected worker failure.";}
   output.clear();lock_guard lock(guard);sample.errors++;
  }
  SetThreadExecutionState(ES_CONTINUOUS);PostMessage(window,WM_APP,0,0);
 });
}
void finish(){
 task.join();tick();
 if(running==5){
  status=control.cancel?L"Scan cancelled":output.empty()?L"Scan failed":L"Scan complete";
  if(!control.cancel&&!output.empty())catalog=scanning;
  scanning.reset();set(PhoneInfo,catalog?output:status+L"\r\n"+issues);
  if(page==Gallery||page==Cleanup)filterItems();
 }else if(running==7){
  if(bar)bar->SetProgressState(window,TBPF_NOPROGRESS);
  status=control.cancel?L"Duplicate check cancelled":live.errors?L"Check incomplete":L"Duplicate check complete";
  if(!control.cancel&&stagedGroups.size()==catalog->items.size())groups=move(stagedGroups);
  set(Details,status+L"\r\n"+issues);
  if(!control.cancel&&!live.errors){
   SendMessage(fields[Large],CB_SETCURSEL,4,0);SendMessage(fields[Group],CB_SETCURSEL,0,0);
   set(Query,L"");navigate(Cleanup);
  }else navigate(Queue);
 }else if(running==1||running==6){
  if(bar)bar->SetProgressState(window,TBPF_NOPROGRESS);
  rate=0;status=control.cancel?L"Cancelled":live.errors?L"Finished with errors":L"Complete";
  SYSTEMTIME t;GetLocalTime(&t);wchar_t date[60];
  swprintf(date,60,L"%04d-%02d-%02d %02d:%02d   ",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute);
  S row=S(date)+operation+L"   "+status+L"   "+to_wstring(live.copied)+L" copied, "+to_wstring(live.skipped)+L" skipped, "+to_wstring(live.errors)+L" errors";
  if(!history.empty()){
   ofstream f(history,ios::app);f<<string(row.begin(),row.end())<<endl;
   if(!f)issues+=L"History could not be saved.";
  }
  notes=(row+L"\r\n"+issues+L"\r\n"+notes).substr(0,240000);
  set(Details,notes);if(page==History)records();
 }else if(running==4){
  status=L"Preview only";set(Details,output);
 }else{
  status=running==2?L"Drive report ready":L"See Benchmark for results";if(running==2)driveInfo=output;else testResult=output;
  if(page==Drives||page==Bench)set(Report,page==Drives?driveInfo:testResult);
 }
 running=0;control.pause=false;controls();repaint();
 if(currentWork){auto completed=move(*currentWork);currentWork.reset();if(!control.cancel&&!live.errors)completeWork(completed);}
 dispatchWaiting();if(page==Jobs)queueList();
}

void append(int id,S path){
 S old=get(id);set(id,old+(old.empty()?L"":L"\r\n")+path);
}
void choose(int target,bool files,S initial){
 IFileOpenDialog* dialog=nullptr;
 if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog))))return;
 if(!initial.empty()){
  IShellItem* place=nullptr;
  if(SUCCEEDED(SHCreateItemFromParsingName(initial.c_str(),nullptr,IID_PPV_ARGS(&place)))){
   dialog->SetFolder(place);place->Release();
  }
 }
 DWORD flags=0;dialog->GetOptions(&flags);
 dialog->SetOptions(flags|FOS_FORCEFILESYSTEM|(files?0:FOS_PICKFOLDERS)|(target>=TestDir?0:FOS_ALLOWMULTISELECT));
 IShellItemArray* items=nullptr;
 if(SUCCEEDED(dialog->Show(window))&&SUCCEEDED(dialog->GetResults(&items))){
  DWORD n=0;items->GetCount(&n);
  for(DWORD i=0;i<n;i++){
   IShellItem* item=nullptr;
   if(SUCCEEDED(items->GetItemAt(i,&item))){
    PWSTR path=nullptr;
    if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))){
     if(target==Mount)useFolder(path);else if(target>=TestDir)set(target,path);else append(target,path);
     CoTaskMemFree(path);
    }item->Release();
   }
  }items->Release();
 }dialog->Release();
}
bool yes(S msg){return MessageBox(window,msg.c_str(),L"FlashCopy",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES;}
void warn(S msg){MessageBox(window,msg.c_str(),L"FlashCopy",MB_OK|MB_ICONWARNING);}
void submit(bool dry){
 fc::Job j;
 for(int i:{Source,Dest}){
  wistringstream input(get(i));S path;
  while(getline(input,path)){
   if(!path.empty()&&path.back()==L'\r')path.pop_back();
   if(path.empty())continue;
   if(path.size()>1&&path.front()==L'"'&&path.back()==L'"')path=path.substr(1,path.size()-2);
   if(!fs::path(path).is_absolute()){warn(L"Enter absolute paths, one per line.");return;}
   (i==Source?j.sources:j.destinations).push_back(path);
  }
 }
 if(j.sources.empty()||j.destinations.empty()){warn(L"Choose at least one source and one existing destination folder.");return;}
 j.mode=fc::Mode(indexOf(Mode));j.conflict=fc::Conflict(indexOf(Conflict));
 j.sha256=indexOf(Verify)==2; j.verify=indexOf(Verify)!=1||j.mode!=fc::Mode::Copy;
 int workers[]={0,1,2,4,8,16};j.workers=workers[indexOf(Workers)];
 if(!configureJob(j))return;
 if(dry){launch(4,j);return;}
 if(j.mode!=fc::Mode::Copy||j.conflict==fc::Conflict::Replace){
  S m=j.mode==fc::Mode::Move?L"Delete each original file after successful verified transfer?\n":L"";
  if(j.mode==fc::Mode::Update)m+=L"Replace older destination files? Equal or newer files will be skipped.\n";
  else if(j.conflict==fc::Conflict::Replace)m+=L"Replace existing files at the destination?\n";
  m+=L"\nSource\n"+get(Source)+L"\n\nDestination\n"+get(Dest);
  if(!yes(m))return;
 }
 Work work(j);work.after=completion();work.due=scheduled();
 if(running||queueHeld||!pending.empty()||work.due){pending.push_back(move(work));controls();navigate(Jobs);dispatchWaiting();}
 else beginWork(move(work));
}
void action(int i){
 if(i>=Speed){optionCommand(i);return;}
 if(i>=DevicePick){mobileAction(i);return;}
 if(i<=Jobs){
  if(i==Cleanup){orderColumn=1;descending=true;}
  navigate(i);
  if(i==Drives&&driveInfo.empty()&&!running)launch(2);
  return;
 }
 switch(i){
 case Theme:dark=!dark;palette();set(Theme,dark?L"Light mode":L"Dark mode");break;
 case Files:case Folder:choose(Source,i==Files);break;
 case Browse:choose(Dest,false);break;
 case Choose:choose(TestDir,false);break;
 case Mode:{
  bool update=indexOf(Mode)==2;
  SendMessage(fields[Conflict],CB_SETCURSEL,update?2:0,0);
  EnableWindow(fields[Conflict],!update);
  if(indexOf(Mode)&&indexOf(Verify)==1)SendMessage(fields[Verify],CB_SETCURSEL,0,0);
  repaint();break;
 }
 case SaveForm:case LoadForm:{
  wchar_t path[32768]{};
  OPENFILENAME of{sizeof(of)};
  of.hwndOwner=window;of.lpstrFile=path;of.nMaxFile=32768;
  of.lpstrFilter=L"FlashCopy profiles\0*.fcp\0";of.lpstrDefExt=L"fcp";
  of.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT;
  profiles::Form form;
  if(i==SaveForm){
   if(!GetSaveFileName(&of))break;
   if(fs::path(path).extension()!=L".fcp"){warn(L"Save with a .fcp extension.");break;}
   for(int k=0;k<4;k++)form.options[k]=indexOf(Mode+k);
   form.source=get(Source);form.destination=get(Dest);
   if(!profiles::save(path,form))warn(L"Could not save profile.");
  }else{
   of.Flags|=OFN_FILEMUSTEXIST;
   if(!GetOpenFileName(&of))break;
   if(!profiles::load(path,form)){warn(L"Invalid or unreadable profile.");break;}
   for(int k=0;k<4;k++)SendMessage(fields[Mode+k],CB_SETCURSEL,form.options[k],0);
   EnableWindow(fields[Conflict],form.options[0]!=2);
   set(Source,form.source);set(Dest,form.destination);repaint();
  }
  break;
 }
 case Start:case Preview:submit(i==Preview);break;
 case Refresh:launch(2);break;
 case Test:
  if(!fs::path(get(TestDir)).is_absolute())warn(L"Select a test folder first.");
  else if(yes(L"Write and read a temporary test file here?\n"+get(TestDir)+L"\nThis contributes to drive wear."))launch(3);
  break;
 case Pause:control.pause=!control.pause;controls();break;
 case Cancel:control.cancel=true;control.pause=false;controls();break;
 case Clear:pending.clear();controls();queueList();repaint();break;
 case Search:records();break;
 }
}
void init(){
 INITCOMMONCONTROLSEX ic{sizeof(ic),ICC_LISTVIEW_CLASSES};InitCommonControlsEx(&ic);
 DWORD light=1,len=sizeof(light);
 RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&len);
 dark=!light;palette();
 wchar_t local[MAX_PATH];
 if(SUCCEEDED(SHGetFolderPath(window,CSIDL_LOCAL_APPDATA,nullptr,0,local))){
  auto folder=fs::path(local)/L"FlashCopy";
  error_code e;fs::create_directories(folder,e);
  if(!e)history=folder/L"history.txt";
 }
 for(int i:navigation)button(i,names[i]);
 edit(Source,true);edit(Dest,true);edit(TestDir);edit(Find);
 for(int i:{Report,Records,Details})edit(i,true,true);
 button(Theme,dark?L"Light mode":L"Dark mode");
 button(Files,L"+  Files");button(Folder,L"+  Folder");button(Browse,L"+  Folder");
 combo(Mode,{L"Copy",L"Move",L"Update older files"});
 combo(Conflict,{L"Skip",L"Keep both",L"Replace"});
 combo(Workers,{L"Automatic",L"1",L"2",L"4",L"8",L"16"});
 combo(Verify,{L"Compare every byte",L"Size only",L"Compare bytes + SHA-256"});
 button(LoadForm,L"Open profile");button(SaveForm,L"Save profile");
 button(Start,L"Start transfer");button(Preview,L"Preview");button(Pause,L"Pause");button(Cancel,L"Cancel active");
 button(Clear,L"Clear waiting");button(Refresh,L"Refresh");button(Choose,L"Choose folder");
 combo(Size,{L"64 MiB",L"256 MiB",L"1 GiB"});button(Test,L"Run benchmark");button(Search,L"Search");
 initMobile();initOptions();
 dpi=GetDpiForWindow(window);fonts();layout();controls();DragAcceptFiles(window,TRUE);
 int argc;auto argv=CommandLineToArgvW(GetCommandLine(),&argc);
 if(argv){if(argc>1)navigate(Transfer);for(int i=1;i<argc;i++)append(Source,argv[i]);LocalFree(argv);}
 SetTimer(window,1,250,nullptr);
}
LRESULT CALLBACK proc(HWND hwnd,UINT m,WPARAM w,LPARAM l){
 switch(m){
 case WM_CREATE:window=hwnd;init();return 0;
 case WM_GETMINMAXINFO:{
  auto p=(MINMAXINFO*)l;p->ptMinTrackSize={px(880),px(768)};return 0;}
 case WM_DPICHANGED:{
  dpi=HIWORD(w);fonts();SendMessage(fields[VolumeList],LB_SETITEMHEIGHT,0,px(51));auto r=(RECT*)l;SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER);layout();return 0;}
 case WM_SIZE:if(w!=SIZE_MINIMIZED&&fields[Theme])layout();return 0;
 case WM_ERASEBKGND:return 1;
 case WM_PRINTCLIENT:paint((HDC)w);return 0;
 case WM_PAINT:{
  PAINTSTRUCT ps;auto dc=BeginPaint(hwnd,&ps);
  RECT rect;GetClientRect(hwnd,&rect);
  auto mem=CreateCompatibleDC(dc);auto bmp=CreateCompatibleBitmap(dc,rect.right,rect.bottom);auto old=SelectObject(mem,bmp);
  paint(mem);BitBlt(dc,0,0,rect.right,rect.bottom,mem,0,0,SRCCOPY);
  SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);EndPaint(hwnd,&ps);return 0;
 }
 case WM_MEASUREITEM:if(w==VolumeList){((MEASUREITEMSTRUCT*)l)->itemHeight=px(51);return TRUE;}break;
 case WM_DRAWITEM:if(w==VolumeList){drawVolume(*(DRAWITEMSTRUCT*)l);return TRUE;}drawButton(*(DRAWITEMSTRUCT*)l);return TRUE;
 case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:case WM_CTLCOLORLISTBOX:
  SetBkColor((HDC)w,bg);SetTextColor((HDC)w,ink);return (LRESULT)brush;
 case thumbs::Ready:thumbs::refresh();return 0;
 case WM_NOTIFY:if(((NMHDR*)l)->idFrom==MediaList)return mediaNotify((NMHDR*)l);break;
 case WM_DEVICECHANGE:SetTimer(window,8,1100,nullptr);break;
 case WM_APP+1:if(detector.joinable())discovered();return 0;
 case WM_COMMAND:
  if(LOWORD(w)==VolumeList){
   if(HIWORD(w)==LBN_SELCHANGE)volumeSelection();
   if(HIWORD(w)==LBN_DBLCLK&&IsWindowEnabled(fields[UseSource]))mobileAction(UseSource);
   return 0;
  }
  if(LOWORD(w)==Query&&HIWORD(w)==EN_CHANGE){SetTimer(window,9,180,nullptr);return 0;}
  if(LOWORD(w)==WaitList)return 0;
  if(HIWORD(w)==CBN_SELCHANGE&&LOWORD(w)>=Speed){controls();repaint();return 0;}
  if(HIWORD(w)==CBN_SELCHANGE&&LOWORD(w)>=DevicePick){mobileAction(LOWORD(w));return 0;}
  if(LOWORD(w)==Verify&&HIWORD(w)==CBN_SELCHANGE&&indexOf(Mode)&&indexOf(Verify)==1){SendMessage(fields[Verify],CB_SETCURSEL,0,0);warn(L"Move and update require content verification.");return 0;}
  if((HIWORD(w)==BN_CLICKED&&l&&LOWORD(w)!=Mode)||(LOWORD(w)==Mode&&HIWORD(w)==CBN_SELCHANGE))action(LOWORD(w));
  return 0;
 case WM_DROPFILES:{
  HDROP drop=(HDROP)w;POINT p;DragQueryPoint(drop,&p);
  int target=page==Transfer&&p.y>=px(288)&&p.y<=px(364)?Dest:Source;
  for(UINT i=0;i<DragQueryFile(drop,~0u,nullptr,0);i++){
   wchar_t path[32768];DragQueryFile(drop,i,path,32768);append(target,path);
  }
  DragFinish(drop);navigate(Transfer);return 0;
 }
 case WM_TIMER:if(w==9){KillTimer(window,9);if(page==Gallery||page==Cleanup)filterItems();}else if(w==8){KillTimer(window,8);discover();}else {tick();dispatchWaiting();}return 0;
 case WM_APP:if(task.joinable())finish();return 0;
 case WM_CLOSE:if(!running&&!pending.empty()&&!yes(L"Close and discard the waiting queue?"))return 0;if(running){warn(L"Wait for work to finish or cancel it from Activity before closing.");return 0;}break;
 case WM_DESTROY:thumbs::stop();if(detector.joinable())detector.join();PostQuitMessage(0);return 0;
 }
 return DefWindowProc(hwnd,m,w,l);
}
}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,LPWSTR,int show){
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 dpi=GetDpiForSystem();
 WNDCLASS wc{};wc.hInstance=h;wc.lpszClassName=L"FlashCopyWindow";wc.lpfnWndProc=proc;
 wc.hIcon=LoadIcon(h,MAKEINTRESOURCE(1));wc.hCursor=LoadCursor(nullptr,IDC_ARROW);RegisterClass(&wc);
 if(!CreateWindow(wc.lpszClassName,L"FlashCopy 0.2.0",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,px(1010),px(812),nullptr,nullptr,h,nullptr))return 1;
 if(SUCCEEDED(CoCreateInstance(CLSID_TaskbarList,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&bar))))bar->HrInit();
 discover();ShowWindow(window,show);MSG msg;
 while(GetMessage(&msg,nullptr,0,0)>0){
  if(msg.message==WM_KEYDOWN&&msg.wParam==VK_RETURN&&GetDlgCtrlID(msg.hwnd)==Find){records();continue;}
  if(msg.message==WM_KEYDOWN&&msg.wParam==VK_RETURN&&GetDlgCtrlID(msg.hwnd)!=Source&&GetDlgCtrlID(msg.hwnd)!=Dest){
   SendMessage(msg.hwnd,BM_CLICK,0,0);continue;
  }
  if(!IsDialogMessage(window,&msg)){TranslateMessage(&msg);DispatchMessage(&msg);}
 }
 if(bar)bar->Release();
 CoUninitialize();return 0;
}

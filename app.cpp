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
#include <utility>
using namespace std;
using S=wstring;
namespace fs=filesystem;
#include "benchmark.h"
#include "product.h"
S preview(const fc::Job&,atomic_bool&);
namespace {
HWND window,fields[140]{};
HFONT normal,bold,title,icon;
int dpi=96,page=6,width,height;
enum {Transfer=1,Queue,Drives,Bench,History,Home,Phone,Gallery,Cleanup,Tuning,Jobs,Source=12,Dest,Files,Folder,Browse,Mode,Conflict,Workers,Verify,Start,Preview,Pause,Cancel,Refresh,TestDir,Choose,Size,Test,Report,Details,Records,Clear,Find,Search,Theme,SaveForm,LoadForm,DevicePick,Discover,Mount,Scan,PhoneInfo,Group,Organize,Policy,OutPath,OutPick,Go,ViewItems,MediaList,Query,Large,SelectAll,ImportSelected,VolumeList=SelectAll+4,StopScan,BackPhone,SaveMobile,OpenMobile,Thumbnails,CheckDuplicates,UseSource,UseTarget,Speed,Buffer,Cap,Ext,Minimum,Maximum,ResumeFiles,Delay,OpenSource,OpenTarget,BeepDone,ReportDone,EndAction,GoBack,Manage,WaitList,Up,Down,Hold,RemoveJob,HoldAll,Export,SaveJobs,ReadJobs,ResetOptions,RunNow,More,RetryMissing,PickMode,PickConflict,PickVerify,PickWorkers,Profiles,DriveList,HistoryList,About,ControlCount};
static_assert(ControlCount<140);
int navigation[]={Home,Transfer,Phone,Queue,Jobs,History,Drives,Gallery,Cleanup,Bench,Tuning};
const wchar_t* names[]={L"",L"File transfer",L"Activity",L"Drives",L"Benchmark",L"History",L"Overview",L"Phone backup",L"Media gallery",L"Storage review",L"Performance",L"Transfer queue"};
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
bool reviewNeedsScan();
#include "design.inc"
void palette(){
 bg=dark?RGB(23,33,50):RGB(255,255,255);
 side=dark?RGB(33,46,68):RGB(244,247,252);
 ink=dark?RGB(245,248,254):RGB(23,33,53);
 dim=dark?RGB(173,193,220):RGB(89,105,129);
 line=dark?RGB(55,72,99):RGB(220,227,237);
 selected=dark?RGB(36,63,111):RGB(229,242,238);
 accent=dark?RGB(130,176,255):RGB(0,113,83);
 if(brush)DeleteObject(brush);
 brush=CreateSolidBrush(bg);
 BOOL on=dark;DwmSetWindowAttribute(window,20,&on,sizeof on);
 RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
void fonts(){
 for(auto h:{normal,bold,title,icon,navFont,smallFont,caption,sectionFont,brandFont,bigGlyph})if(h)DeleteObject(h);
 auto font=[](int size,int weight,LPCWSTR face=L"Segoe UI"){
  return CreateFont(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,face);
 };
 normal=font(15,400);bold=font(14,600);title=font(29,600);icon=font(16,400,L"Segoe Fluent Icons");
 navFont=font(14,400);smallFont=font(13,400);caption=font(11,600);sectionFont=font(17,600);brandFont=font(20,600);bigGlyph=font(20,400,L"Segoe Fluent Icons");
 for(auto h:fields)if(h)SendMessage(h,WM_SETFONT,(WPARAM)normal,TRUE);
}
void button(int id,LPCWSTR label){
 fields[id]=CreateWindow(L"BUTTON",label,WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,window,(HMENU)(INT_PTR)id,nullptr,nullptr);
 SetWindowSubclass(fields[id],watchButton,id,0);
}
void edit(int id,bool multi=false,bool ro=false){
 fields[id]=CreateWindowEx(0,L"EDIT",L"",WS_CHILD|WS_TABSTOP|(multi?ES_MULTILINE|ES_AUTOVSCROLL|(id==Source||id==Dest?0:WS_VSCROLL)|ES_WANTRETURN:ES_AUTOHSCROLL)|(ro?ES_READONLY:0),0,0,0,0,window,(HMENU)(INT_PTR)id,nullptr,nullptr);
 SendMessage(fields[id],EM_SETLIMITTEXT,8000000,0);
}
void combo(int id,initializer_list<LPCWSTR> items){
 fields[id]=CreateWindow(L"COMBOBOX",L"",WS_TABSTOP|WS_CHILD|CBS_DROPDOWNLIST|WS_VSCROLL,0,0,0,0,window,(HMENU)(INT_PTR)id,nullptr,nullptr);
 for(auto t:items)SendMessage(fields[id],CB_ADDSTRING,0,(LPARAM)t);
 SendMessage(fields[id],CB_SETCURSEL,0,0);
}
vector<DriveRow> drives, scannedDrives;
constexpr int driveHeight=118;
int driveListHeight(){
 return min(max(1,int(drives.size())),max(1,(height-177)/driveHeight))*driveHeight;
}
bool hasMediaRows();
constexpr int historyHeight=76;
vector<S> historyRows;
int historyBody(){
 return min(max(1,int(historyRows.size())),max(1,(height-261)/historyHeight))*historyHeight;
}
void layout(){
 RECT r;GetClientRect(window,&r);width=MulDiv(r.right,96,dpi);height=MulDiv(r.bottom,96,dpi);
 int x=leftEdge(),w=contentWidth(),h=height;
 bool shown[140]{};
 auto pos=[&](int i,int a,int b,int c,int d){
  shown[i]=true;MoveWindow(fields[i],px(a),px(b),px(c),px(d),TRUE);
 };
 int n=0;for(int i:navigation){pos(i,4,n<4?90+35*n:n<6?273+35*(n-4):385+35*(n-6),184,33);n++;}
 pos(About,4,h-94,184,33);
 pos(Theme,4,h-47,184,36);
 if(page==Transfer){
  int y=targetTop(),top=rulesTop(),col=(w-24)/2;
  pos(Source,x+17,165,w-34,top-196);
  pos(Files,x+w-224,105,92,39);pos(Folder,x+w-122,105,105,39);
  pos(Dest,x+27,y+41,w-192,25);pos(Browse,x+w-151,y+31,134,43);
  for(int i=0;i<4;i++)pos(PickMode+i,x+17+i%2*col,top+33+i/2*62,col-10,28);
  pos(More,x+w-140,31,140,36);
  pos(LoadForm,x,h-80,119,44);pos(SaveForm,x+129,h-80,119,44);
  pos(Start,x+w-181,h-80,181,46);pos(Preview,x+w-315,h-80,124,44);
 }else if(page==Queue){
  pos(Details,x+17,535,w-34,h-650);pos(RetryMissing,x+w-146,29,146,40);pos(Pause,x+w-244,h-80,112,42);pos(Cancel,x+w-120,h-80,120,42);
  pos(Manage,x,h-80,139,42);pos(Export,x+150,h-80,135,42);
 }else if(page==Tuning){
  x+=17;w-=34;int col=(w+16)/2;
  for(int i=0;i<8;i++){
   bool input=i>=2&&i<=5;
   pos(Speed+i,x+(i%2)*col+(input?10:0),169+(i/2)*65+(input?3:0),col-(input?36:16),input?26:260);
  }
  for(int i=0;i<4;i++)pos(OpenSource+i,x+(i%2)*col,465+(i/2)*32,col-16,32);
  pos(EndAction,x,555,w,230);pos(GoBack,x+w-161,h-78,178,43);pos(ResetOptions,x-17,h-78,132,43);
 }else if(page==Jobs){
  pos(WaitList,x+17,150,w-34,h-430);
  pos(Up,x,h-249,85,40);pos(Down,x+95,h-249,85,40);pos(Hold,x+190,h-249,126,40);
  pos(RemoveJob,x+326,h-249,109,40);pos(RunNow,x+w-150,h-249,150,40);
  pos(HoldAll,x,h-181,154,40);pos(Clear,x+166,h-181,146,40);
  pos(SaveJobs,x,h-78,145,42);pos(ReadJobs,x+155,h-78,152,42);
 }else if(page==Drives){
  pos(Refresh,x+w-114,32,114,40);SendMessage(fields[DriveList],LB_SETITEMHEIGHT,0,px(driveHeight));
  if(!drives.empty())pos(DriveList,x+2,96,w-4,driveListHeight());
 }else if(page==Bench){
  pos(TestDir,x+55,158,w-237,26);pos(Choose,x+w-158,149,140,44);
  pos(Size,x+18,241,159,180);pos(Test,x+w-200,229,182,44);
 }else if(page==Home){
  SendMessage(fields[VolumeList],LB_SETITEMHEIGHT,0,px(rowHeight()));
  pos(VolumeList,x+1,178,w-2,tableHeight());
  InvalidateRect(fields[VolumeList],nullptr,TRUE);
  if(IsWindowEnabled(fields[UseSource]))pos(UseSource,x+w-297,101,127,36);
  if(IsWindowEnabled(fields[UseTarget]))pos(UseTarget,x+w-160,101,143,36);
  pos(Discover,x+w-115,30,115,38);
 }else if(page==Phone){
  pos(DevicePick,x+17,145,w-284,270);pos(Mount,x+w-257,139,128,39);pos(Scan,x+w-119,139,102,39);
  pos(Discover,x+w-109,31,109,36);
  pos(PhoneInfo,x+17,200,w-34,h-635);pos(ViewItems,x+17,h-424,155,36);pos(StopScan,x+w-147,h-424,130,36);
  for(int i=0;i<3;i++)pos(i==0?Group:i==1?Organize:Policy,x+17+i*(w-24)/3,h-321,(w-54)/3,210);
  pos(OutPath,x+27,h-234,w-192,25);pos(OutPick,x+w-151,h-244,134,43);
  pos(Go,x+w-181,h-80,181,46);pos(OpenMobile,x,h-80,119,44);pos(SaveMobile,x+129,h-80,119,44);
 }else if(page==Cleanup&&reviewNeedsScan()){
  pos(BackPhone,x+w/2-95,306,190,44);
 }else if(page==Gallery||page==Cleanup){
  if(page==Cleanup)pos(CheckDuplicates,x+w-310,14,154,37);
  pos(Thumbnails,x+w-144,14,144,37);
  pos(Query,x+54,118,w-408,26);pos(Group,x+w-336,118,151,205);pos(Large,x+w-176,118,159,200);
  if(hasMediaRows())pos(MediaList,x+17,202,w-34,h-321);
  ListView_SetColumnWidth(fields[MediaList],0,px(w-311));
  pos(SelectAll,x,h-80,120,42);pos(BackPhone,x+130,h-80,145,42);pos(ImportSelected,x+w-190,h-80,190,42);
 }else{
  pos(Find,x+40,115,w-182,26);pos(Search,x+w-118,107,118,42);
  SendMessage(fields[HistoryList],LB_SETITEMHEIGHT,0,px(historyHeight));
  if(!historyRows.empty())pos(HistoryList,x+10,216,w-20,historyBody());
 }
 for(int i=1;i<140;i++)if(fields[i])ShowWindow(fields[i],shown[i]?SW_SHOWNA:SW_HIDE);
 repaint();
}
void box(HDC dc,int x,int y,int w,int h,COLORREF color,int radius){
 auto b=CreateSolidBrush(color);auto old=SelectObject(dc,b);auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
 RoundRect(dc,px(x),px(y),px(x+w)+1,px(y+h)+1,px(radius),px(radius));
 SelectObject(dc,old);SelectObject(dc,pen);DeleteObject(b);
}
void label(HDC dc,int x,int y,int w,int h,S s,HFONT f,COLORREF c,bool center){
 RECT r{px(x),px(y),px(x+w),px(y+h)};
 auto old=SelectObject(dc,f);SetTextColor(dc,c);SetBkMode(dc,TRANSPARENT);
 DrawText(dc,s.c_str(),-1,&r,DT_NOPREFIX|DT_SINGLELINE|DT_END_ELLIPSIS|DT_VCENTER|(center?DT_CENTER:0));
 SelectObject(dc,old);
}
fc::Control control;
fc::Stats sample,live;
mutex guard;
thread task;

int running=0;
BenchmarkRates lastRates, workerRates;
S benchmarkFolder;
int benchmarkSize=0;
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
void drawDrive(const DRAWITEMSTRUCT& item){
 if(item.itemID>=drives.size())return;
 const auto& row=drives[item.itemID];
 auto dc=item.hDC;
 int saved=SaveDC(dc);
 SetViewportOrgEx(dc,item.rcItem.left,item.rcItem.top,nullptr);
 int w=MulDiv(item.rcItem.right-item.rcItem.left,96,dpi);
 box(dc,0,0,w,driveHeight,(item.itemState&ODS_SELECTED)?side:bg);
 if(item.itemID)box(dc,18,0,w-36,1,line);
 box(dc,18,17,44,44,selected,14);
 label(dc,18,17,44,44,glyph[Drives],bigGlyph,accent,true);
 label(dc,76,11,45,28,row.root,sectionFont,ink);
 label(dc,124,12,w-250,27,row.type,navFont,dim);
 label(dc,76,39,w-98,23,row.capacity,normal,ink);
 if(row.usedPercent>=0){
  int used=row.usedPercent;
  COLORREF color=used>=90?(dark?RGB(255,190,94):RGB(176,90,9)):accent;
  label(dc,w-117,12,104,27,to_wstring(used)+L"% used",bold,color,true);
  box(dc,76,70,w-98,7,line,7);
  if(used)box(dc,76,70,MulDiv(w-98,used,100),7,color,7);
 }
 label(dc,76,83,w-94,24,row.hardware,navFont,dim);
 RestoreDC(dc,saved);
 if(item.itemState&ODS_FOCUS)DrawFocusRect(dc,&item.rcItem);
}
void drawHistory(const DRAWITEMSTRUCT& item){
 if(item.itemID>=historyRows.size())return;
 auto dc=item.hDC;
 int saved=SaveDC(dc);
 SetViewportOrgEx(dc,item.rcItem.left,item.rcItem.top,nullptr);
 int w=MulDiv(item.rcItem.right-item.rcItem.left,96,dpi);
 box(dc,0,0,w,historyHeight,item.itemState&ODS_SELECTED?selected:bg);
 if(item.itemID)box(dc,7,0,w-14,1,line);
 const auto& row=historyRows[item.itemID];
 auto a=row.find(L"   ");
 auto b=a==S::npos?a:row.find(L"   ",a+3);
 auto c=b==S::npos?b:row.find(L"   ",b+3);
 if(c==S::npos)label(dc,12,0,w-24,historyHeight,row,normal,ink);
 else{
  auto result=row.substr(b+3,c-b-3);
  bool ok=result==L"Complete",cancelled=result==L"Cancelled";
  COLORREF tone=ok?accent:cancelled?dim:dark?RGB(255,185,155):RGB(178,58,25);
  label(dc,6,0,42,76,ok?L"\uE73E":cancelled?L"\uE711":L"\uE7BA",icon,tone,true);
  label(dc,55,10,w-250,27,row.substr(a+3,b-a-3),sectionFont,ink);
  label(dc,55,38,w-235,26,row.substr(c+3),navFont,dim);
  label(dc,w-180,10,174,27,result,bold,tone,true);
  label(dc,w-180,38,174,26,row.substr(0,a),navFont,dim,true);
 }
 RestoreDC(dc,saved);
 if(item.itemState&ODS_FOCUS)DrawFocusRect(dc,&item.rcItem);
}
void paint(HDC dc){
 int x=leftEdge(),w=contentWidth(),h=height;
 box(dc,0,0,width+2,h+2,workspaceColor());paintRail(dc,h);
 label(dc,x,13,w-(page==Cleanup?320:155),41,names[page],title,ink);
 auto subtitle=[&](S t){label(dc,x,55,w,23,t,navFont,dim);};
 if(page==Home)subtitle(L"View connected devices and available space.");
 if(page==Transfer)subtitle(L"Choose what to transfer and where to save it.");
 if(page==Phone)subtitle(L"Unlock your phone and allow USB access or tap Trust on your iPhone.");
 if(page==Transfer){
  drawTransfer(dc,x,w);
 }else if(page==Queue){
  paintActivity(dc,x,w);
 }else if(page==Tuning||page==Jobs)paintOptions(dc,x,w,h);
 else if(page>=Home)paintMobile(dc,x,w,h);
 else if(page==Drives){
  subtitle(running==2?L"Refreshing drives…":L"Available space on local drives and partitions");
  int bottom=96+driveListHeight();
  outline(dc,x,94,w,driveListHeight()+4,bg,line,16);
  if(drives.empty()){
   S message=running==2?L"Reading drive information…":driveInfo.empty()?L"Use Refresh to check for drives.":
    driveInfo.starts_with(L"Cannot")?driveInfo:L"No local drives found.";
   label(dc,x+12,96,w-24,driveHeight,message,normal,dim,true);
  }
  label(dc,x+2,bottom+11,w-4,24,L"Temperature is a sensor reading, not a drive health test.",navFont,dim);
 }else if(page==Bench){
  subtitle(L"Measure sequential write and read speeds with a temporary file.");
  panel(dc,x,94,w,200,L"Test folder",L"\uE8B7");
  outline(dc,x+18,149,w-188,44,bg,line,14);
  label(dc,x+23,149,30,44,glyph[Drives],icon,dim,true);
  label(dc,x+18,206,160,25,L"Test size",bold,ink);
  label(dc,x+193,242,w-404,25,L"Repeated tests add SSD wear.",smallFont,dim);
  bool busy=running==3;
  bool ready=!busy&&lastRates.read>=0;
  label(dc,x,316,w,32,L"Results",sectionFont,ink);
  int col=(w-16)/2;
  for(int i=0;i<2;i++){
   int left=x+i*(col+16);
   int speed=i?lastRates.read:lastRates.write;
   outline(dc,left,358,col,150,bg,line,22);
   box(dc,left+18,375,34,34,selected,12);
   label(dc,left+18,375,34,34,i?L"\uE74C":L"\uE74A",icon,accent,true);
   label(dc,left+63,375,col-76,34,i?L"Sequential read":L"Sequential write",bold,ink);
   label(dc,left+18,414,col-36,44,ready?to_wstring(speed)+L" MiB/s":L"—",title,ready?ink:dim);
   label(dc,left+18,465,col-36,24,i?L"Reads may be cached":L"Write-through enabled",navFont,dim);
  }
  S message=busy?L"Testing… Cancel from Activity.":ready?L"Completed":testResult.empty()?L"Choose a folder and run the benchmark to see speeds.":testResult;
  if(busy||ready)message+=L"   ·   "+to_wstring(benchmarkSize)+L" MiB   ·   "+benchmarkFolder;
  label(dc,x,524,w,26,message,navFont,ink);
  label(dc,x,552,w,24,L"Windows and device caching can affect speeds. The temporary file is removed after testing.",smallFont,dim);
 }else{
  subtitle(L"Recent transfers on this device, newest first.");
  outline(dc,x,107,w-132,42,bg,line,14);
  label(dc,x+6,107,32,42,L"\uE721",icon,dim,true);
  panel(dc,x,169,w,historyBody()+56,L"Transfer history  ("+to_wstring(historyRows.size())+L")",L"\uE81C");
  if(historyRows.empty())label(dc,x,216,w,historyHeight,get(Find).empty()?L"No transfers yet":L"No matching transfers",normal,dim,true);
 }
}
deque<S> sessionRows;
void records(){
 ifstream f(history,ios::binary);
 S filter=get(Find),all;
 historyRows.clear();
 auto list=fields[HistoryList];
 SendMessage(list,LB_RESETCONTENT,0,0);
 if(f){
  f.seekg(0,ios::end);auto len=streamoff(f.tellg());
  f.seekg(max<streamoff>(0,len-200000));
  string row;
  while(getline(f,row)){
   S t(row.begin(),row.end());
   if(!t.empty()&&t.back()==L'\r')t.pop_back();
   if(!t.empty()&&(filter.empty()||FindStringOrdinal(FIND_FROMSTART,t.c_str(),-1,filter.c_str(),-1,TRUE)>=0))historyRows.push_back(t);
  }
 }
 if(product::portable)for(auto& entry:sessionRows)
  if(filter.empty()||FindStringOrdinal(FIND_FROMSTART,entry.c_str(),-1,filter.c_str(),-1,TRUE)>=0)historyRows.push_back(entry);
 reverse(historyRows.begin(),historyRows.end());
 for(auto& entry:historyRows){
  SendMessage(list,LB_ADDSTRING,0,(LPARAM)entry.c_str());
  all+=entry+L"\r\n";
 }
 set(Records,all);layout();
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
 EnableWindow(fields[RetryMissing],!running&&retryJob.has_value());
 EnableWindow(fields[Clear],!pending.empty());
 for(int i:{DevicePick,Mount,OpenMobile})EnableWindow(fields[i],running!=5&&running!=7);
 volumeSelection();EnableWindow(fields[CheckDuplicates],!running);
 EnableWindow(fields[Scan],!running);EnableWindow(fields[StopScan],running==5);
 set(Go,(running||queueHeld||!pending.empty())?L"Queue backup":L"Start backup");
 for(int id:{TestDir,Choose,Size})EnableWindow(fields[id],running!=3);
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
  PROCESS_MEMORY_COUNTERS counters{};
  if(GetProcessMemoryInfo(GetCurrentProcess(),&counters,sizeof counters))memoryMiB=counters.WorkingSetSize/1048576.;
  auto cpu=processCpu();if(cpu>=startCpu)cpuPercent=(cpu-startCpu)/(elapsed*100000.*max(1u,thread::hardware_concurrency()));
  graph.push_back(rate);if(graph.size()>120)graph.pop_front();
 }
 status=control.cancel?L"Cancelling":control.pause?L"Pause requested":running==7?L"Comparing SHA-256":live.scanning?L"Scanning":L"Transferring and checking files";
 if(bar&&live.total)bar->SetProgressValue(window,live.done,live.total);
 if(page==Queue||page==Home)repaint();
}
void launch(int kind,fc::Job job,shared_ptr<Import> source){
 running=kind;control.pause=false;control.cancel=false;issues.clear();output.clear();
 auto path=get(TestDir);int count=64<<(2*indexOf(Size));
 if(kind==3){
  benchmarkFolder=path;benchmarkSize=count;workerRates={};repaint();
 }
 if(kind==5){
  status=L"Scanning accessible files";set(PhoneInfo,L"Reading accessible files…");navigate(Phone);
 }else if(kind==1||kind==6||kind==7){
  operation=kind==7?L"Review":kind==6?L"Backup":job.mode==fc::Mode::Move?L"Move":job.mode==fc::Mode::Update?L"Update":L"Copy"; sample=live={};graph.clear();rate=peak=avg=elapsed=lastBytes=0;
  started=lastTick=GetTickCount64();status=L"Scanning";
  startCpu=processCpu();cpuPercent=memoryMiB=0;hover=-1;lastReport.clear();retryJob.reset();
  if(kind==1){
   failedPaths.clear();
   job.onFailure=[](const auto& pair){failedPaths.push_back(pair);};
  }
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
   }else if(kind==2)output=diskReport(&scannedDrives);
   else if(kind==3)output=benchmark(path,count,control.cancel,&workerRates);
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
  if(running==1&&currentWork&&currentWork->job.mode==fc::Mode::Copy&&!failedPaths.empty()){
   retryJob=currentWork->job;
   retryJob->retryOnly=move(failedPaths);retryJob->conflict=fc::Conflict::Skip;retryJob->verify=true;
  }
  rate=0;status=control.cancel?L"Cancelled":live.errors?L"Finished with errors":L"Complete";
  SYSTEMTIME t;GetLocalTime(&t);wchar_t date[60];
  swprintf(date,60,L"%04d-%02d-%02d %02d:%02d   ",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute);
  S row=S(date)+operation+L"   "+status+L"   "+to_wstring(live.copied)+L" copied, "+to_wstring(live.skipped)+L" skipped, "+to_wstring(live.errors)+L" errors";
  if(product::portable){
   sessionRows.push_back(row);
   if(sessionRows.size()>1000)sessionRows.pop_front();
  }else if(!history.empty()){
   ofstream f(history,ios::app);f<<string(row.begin(),row.end())<<endl;
   if(!f)issues+=L"History could not be saved.";
  }
  lastReport=row+L"\r\n"+issues;
  notes=(row+L"\r\n"+issues+L"\r\n"+notes).substr(0,240000);
  set(Details,notes);if(page==History)records();
 }else if(running==4){
  status=L"Preview only";set(Details,output);
 }else{
  status=running==2?L"Drive report ready":L"See Benchmark for results";if(running==2){
   driveInfo=output;
   auto list=fields[DriveList];
   SendMessage(list,LB_RESETCONTENT,0,0);
   drives=move(scannedDrives);
   if(output.empty())drives.clear();
   for(auto& row:drives){
    S text=row.root+L" "+row.type+L" "+row.capacity+L" "+row.hardware;
    SendMessage(list,LB_ADDSTRING,0,(LPARAM)text.c_str());
   }
   if(page==Drives)layout();
  }else{
   lastRates=workerRates;
   testResult=output.empty()?L"Benchmark failed.":output;
  }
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
 if(j.mode!=fc::Mode::Copy&&j.conflict>fc::Conflict::Replace){warn(L"Content comparison requires Copy.");return;}
 if(dry){launch(4,j);return;}
 if(j.mode!=fc::Mode::Copy||j.conflict==fc::Conflict::Replace||j.conflict==fc::Conflict::Different){
  S m=j.mode==fc::Mode::Move?L"Delete each original file after successful verified transfer?\n":L"";
  if(j.mode==fc::Mode::Update)m+=L"Replace older destination files? Equal or newer files will be skipped.\n";
  else if(j.conflict==fc::Conflict::Replace||j.conflict==fc::Conflict::Different)m+=L"Replace existing files at the destination?\n";
  m+=L"\nSource\n"+get(Source)+L"\n\nDestination\n"+get(Dest);
  if(!yes(m))return;
 }
 Work work(j);work.after=completion();work.due=scheduled();
 if(running||queueHeld||!pending.empty()||work.due){pending.push_back(move(work));controls();navigate(Jobs);dispatchWaiting();}
 else beginWork(move(work));
}
void action(int);
#include "menus.inc"
void action(int i){
 if(i==About){DialogBox(GetModuleHandle(nullptr),MAKEINTRESOURCE(201),window,product::dialog);return;}
 if(i>=PickMode){designAction(i);return;}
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
S pendingBackup;
void init(){
 INITCOMMONCONTROLSEX ic{sizeof(ic),ICC_LISTVIEW_CLASSES};InitCommonControlsEx(&ic);
 DWORD light=1,len=sizeof(light);
 RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&len);
 dark=!light;palette();
 wchar_t local[MAX_PATH];
 if(!product::portable&&SUCCEEDED(SHGetFolderPath(window,CSIDL_LOCAL_APPDATA,nullptr,0,local))){
  auto folder=fs::path(local)/L"FlashCopy";
  error_code e;fs::create_directories(folder,e);
  if(!e)history=folder/L"history.txt";
 }
 for(int i:navigation)button(i,names[i]);
 edit(Source,true);edit(Dest,true);edit(TestDir);edit(Find);
 for(int i:{Report,Records,Details})edit(i,true,true);
 fields[DriveList]=CreateWindow(L"LISTBOX",L"Local drives",WS_CHILD|WS_TABSTOP|WS_VSCROLL|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT,0,0,0,0,window,(HMENU)DriveList,nullptr,nullptr);
 button(About,L"About FlashCopy");
 button(Theme,dark?L"Light mode":L"Dark mode");
 button(Files,L"Files");button(Folder,L"Folder");button(Browse,L"Browse");
 button(PickMode,L"Operation");button(PickConflict,L"Existing files");button(PickVerify,L"Verification");button(PickWorkers,L"Parallel files");button(Profiles,L"Profiles");
 newPathEdit(Source,L"Drop files and folders here, or enter paths");
 newPathEdit(Dest,L"Choose a folder or enter its path");
 combo(Mode,{L"Copy",L"Move",L"Update older files"});
 combo(Conflict,{L"Skip",L"Keep both",L"Replace",L"Replace if different",L"Keep both if different"});
 combo(Workers,{L"Automatic",L"1",L"2",L"4",L"8",L"16"});
 combo(Verify,{L"Compare every byte",L"Size only",L"Compare bytes + SHA-256"});
 button(LoadForm,L"Open profile");button(SaveForm,L"Save profile");
 button(Start,L"Start transfer");button(Preview,L"Preview");button(Pause,L"Pause");button(Cancel,L"Cancel active");
 button(Clear,L"Clear waiting");button(Refresh,L"Refresh");button(Choose,L"Choose folder");
 combo(Size,{L"64 MiB",L"256 MiB",L"1 GiB"});button(Test,L"Run benchmark");button(Search,L"Search");
 initMobile();initOptions();
 fields[HistoryList]=CreateWindow(L"LISTBOX",L"Transfer history",WS_CHILD|WS_TABSTOP|WS_VSCROLL|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT,0,0,0,0,window,(HMENU)HistoryList,nullptr,nullptr);
 SendMessage(fields[TestDir],EM_SETCUEBANNER,TRUE,(LPARAM)L"Choose a folder or paste its path");
 SendMessage(fields[Find],EM_SETCUEBANNER,TRUE,(LPARAM)L"Search by date, operation or result");
 SendMessage(fields[Query],EM_SETCUEBANNER,TRUE,(LPARAM)L"Search files");
 for(int id:{Cap,Minimum,Maximum})SendMessage(fields[id],EM_SETCUEBANNER,TRUE,(LPARAM)L"No limit");
 SendMessage(fields[Ext],EM_SETCUEBANNER,TRUE,(LPARAM)L"All file types");
 dpi=GetDpiForWindow(window);fonts();layout();controls();DragAcceptFiles(window,TRUE);
 int argc;auto argv=CommandLineToArgvW(GetCommandLine(),&argc);
 if(argv){
  if(argc==3&&S(argv[1])==L"--backup-profile"&&fs::path(argv[2]).extension()==L".fcb"){
   pendingBackup=argv[2];navigate(Phone);
  }else if(argc>1){
   navigate(Transfer);
   for(int i=1;i<argc;i++)append(Source,argv[i]);
  }
  LocalFree(argv);
 }
 SetTimer(window,1,250,nullptr);
}
LRESULT CALLBACK proc(HWND hwnd,UINT m,WPARAM w,LPARAM l){
 switch(m){
 case WM_CREATE:window=hwnd;init();return 0;
 case WM_GETMINMAXINFO:{
  auto p=(MINMAXINFO*)l;p->ptMinTrackSize={px(880),px(768)};return 0;}
 case WM_DPICHANGED:{
  dpi=HIWORD(w);fonts();SendMessage(fields[VolumeList],LB_SETITEMHEIGHT,0,px(rowHeight()));auto r=(RECT*)l;SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER);layout();return 0;}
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
 case WM_MEASUREITEM:if(w==HistoryList){((MEASUREITEMSTRUCT*)l)->itemHeight=px(historyHeight);return TRUE;}if(w==DriveList){((MEASUREITEMSTRUCT*)l)->itemHeight=px(driveHeight);return TRUE;}if(w==VolumeList){((MEASUREITEMSTRUCT*)l)->itemHeight=px(54);return TRUE;}break;
 case WM_DRAWITEM:if(w==HistoryList){drawHistory(*(DRAWITEMSTRUCT*)l);return TRUE;}if(w==DriveList){drawDrive(*(DRAWITEMSTRUCT*)l);return TRUE;}if(w==VolumeList){drawVolume(*(DRAWITEMSTRUCT*)l);return TRUE;}drawButton(*(DRAWITEMSTRUCT*)l);return TRUE;
 case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:case WM_CTLCOLORLISTBOX:
  SetBkColor((HDC)w,bg);SetTextColor((HDC)w,ink);return (LRESULT)brush;
 case thumbs::Ready:thumbs::refresh();return 0;
 case WM_MOUSEMOVE:{
  int mx=MulDiv(short(LOWORD(l)),96,dpi),my=MulDiv(short(HIWORD(l)),96,dpi);
  int k=page==Queue&&mx>=leftEdge()+17&&mx<leftEdge()+contentWidth()-17&&my>=156&&my<=246?(mx-leftEdge()-17)*119/max(1,contentWidth()-34):-1;
  if(hover!=k){hover=k;repaint();}break;
 }
 case WM_NOTIFY:if(((NMHDR*)l)->idFrom==MediaList)return mediaNotify((NMHDR*)l);break;
 case WM_DEVICECHANGE:SetTimer(window,8,1100,nullptr);break;
 case product::checked:product::finish(hwnd);return 0;
 case WM_APP+1:
  if(detector.joinable())discovered();
  if(!pendingBackup.empty()){
   auto path=exchange(pendingBackup,S{});
   if(page==Phone&&!running)mobileProfile(false,path.c_str());
  }
  return 0;
 case WM_COMMAND:
  if(LOWORD(w)==VolumeList){
   if(HIWORD(w)==LBN_SELCHANGE){volumeSelection();if(page==Home)layout();}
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
  int target=page==Transfer&&p.y>=px(targetTop())&&p.y<=px(targetTop()+pathHeight())?Dest:Source;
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
 if(!CreateWindow(wc.lpszClassName,L"FlashCopy " FC_VERSION_W,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,px(1010),px(812),nullptr,nullptr,h,nullptr))return 1;
 if(SUCCEEDED(CoCreateInstance(CLSID_TaskbarList,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&bar))))bar->HrInit();
 discover();ShowWindow(window,show);
 if(show!=SW_HIDE&&!IsIconic(window)){
  auto splash=CreateDialog(h,MAKEINTRESOURCE(203),window,product::splash);
  if(splash)ShowWindow(splash,SW_SHOWNOACTIVATE);
 }
 if(product::automatic())product::check(window,true);
 MSG msg;
 while(GetMessage(&msg,nullptr,0,0)>0){
  if(msg.message==WM_KEYDOWN&&msg.hwnd==fields[HistoryList]&&(GetKeyState(VK_CONTROL)&0x8000)&&msg.wParam=='C'){
   int selectedRow=SendMessage(msg.hwnd,LB_GETCURSEL,0,0);
   int start=0;
   for(int i=0;i<selectedRow;i++)start+=int(historyRows[i].size())+2;
   SendMessage(fields[Records],EM_SETSEL,start,selectedRow<0?-1:start+int(historyRows[selectedRow].size()));
   SendMessage(fields[Records],WM_COPY,0,0);continue;
  }
  if(msg.message==WM_KEYDOWN&&msg.wParam==VK_RETURN&&GetDlgCtrlID(msg.hwnd)==Find){records();continue;}
  if(msg.message==WM_KEYDOWN&&msg.wParam==VK_RETURN&&GetDlgCtrlID(msg.hwnd)!=Source&&GetDlgCtrlID(msg.hwnd)!=Dest){
   SendMessage(msg.hwnd,BM_CLICK,0,0);continue;
  }
  if(!IsDialogMessage(window,&msg)){TranslateMessage(&msg);DispatchMessage(&msg);}
 }
 if(product::worker.joinable())product::worker.join();
 if(bar)bar->Release();
 CoUninitialize();return 0;
}

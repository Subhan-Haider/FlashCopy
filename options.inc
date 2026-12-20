// All scheduler state is owned by the window thread.

std::optional<Work> currentWork;
bool completing=false;
void initOptions(){
 combo(Speed,{L"Smart Auto",L"Maximum speed",L"Balanced",L"Background",L"Small-file turbo",L"Large-file turbo",L"Safe verified",L"Custom"});
 combo(Buffer,{L"Automatic",L"64 KiB",L"256 KiB",L"1 MiB",L"2 MiB",L"4 MiB",L"8 MiB"});
 for(int i:{Cap,Ext,Minimum,Maximum})edit(i);
 combo(ResumeFiles,{L"Discard incomplete files",L"Keep and resume copies ≥ 16 MiB"});
 combo(Delay,{L"Immediately",L"In 5 minutes",L"In 15 minutes",L"In 1 hour",L"In 4 hours",L"In 8 hours"});
 int id=OpenSource;
 for(auto t:{L"Open source folder",L"Open destination folder",L"Play completion sound",L"Show transfer report"}){
  fields[id]=CreateWindow(L"BUTTON",t,WS_CHILD|WS_TABSTOP|BS_AUTOCHECKBOX,0,0,0,0,window,(HMENU)(INT_PTR)id,nullptr,nullptr);id++;
 }
 combo(EndAction,{L"Stay open",L"Close FlashCopy",L"Lock Windows",L"Sleep",L"Hibernate",L"Shut down",L"Restart"});
 button(GoBack,L"Back to transfer");button(More,L"Performance");button(ResetOptions,L"Reset");
 button(Manage,L"Manage queue");button(Export,L"Export report");
 fields[WaitList]=CreateWindowEx(WS_EX_CLIENTEDGE,L"LISTBOX",L"",WS_CHILD|WS_TABSTOP|WS_VSCROLL|WS_HSCROLL|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY,0,0,0,0,window,(HMENU)WaitList,nullptr,nullptr);
 button(Up,L"Up");button(Down,L"Down");button(Hold,L"Hold / release");button(RemoveJob,L"Remove");
 button(HoldAll,L"Pause all");button(SaveJobs,L"Save queue");button(ReadJobs,L"Load queue");button(RunNow,L"Run next");
}
void paintOptions(HDC dc,int x,int w,int h){
 if(page==Jobs){
  label(dc,x,67,w,32,(queueHeld?S(L"Queue paused"):running?S(L"Worker busy"):S(L"Ready"))+L"    •    "+to_wstring(pending.size())+L" waiting    •    See Activity for the running job",normal,dim);
  label(dc,x,h-125,w,33,L"Saved queues include waiting, non-replacing file copies only. Restored jobs start on hold.",normal,dim);
  return;
 }
 label(dc,x,67,w,26,L"File transfers only. Leave numeric fields empty for no limit.",normal,dim);
 const wchar_t* labels[]={L"Performance profile",L"Buffer per block",L"Bandwidth limit (MiB/s)",L"Include extensions (jpg, mp4)",L"Minimum file size (bytes)",L"Maximum file size (bytes)",L"Interruption recovery",L"Start time while FlashCopy is open"};
 for(int i=0;i<8;i++){
  int col=(w+16)/2,left=x+i%2*col,y=106+i/2*71;
  label(dc,left,y,col-16,24,labels[i],bold,ink);
  if(i>=2&&i<=5){box(dc,left,y+28,col-16,36,line,10);box(dc,left+1,y+29,col-18,34,bg,9);}
 }
 label(dc,x,398,w,28,L"After a successful file transfer",bold,ink);
 label(dc,x,515,w,25,L"Final action if the queue is empty (asks again)",bold,ink);
 label(dc,x,592,w,24,L"Resume requires Copy and verification. Move always verifies before removal.",normal,dim);
}
bool configureJob(fc::Job& j){
 j.profile=indexOf(Speed);j.extensions=get(Ext);j.resume=indexOf(ResumeFiles)==1;
 unsigned sizes[]={0,64,256,1024,2048,4096,8192};
 j.bufferKiB=sizes[indexOf(Buffer)];
 auto read=[](int id,uint64_t& value){
  S s=get(id);if(s.empty()){value=0;return true;}
  if(s.find_first_not_of(L"0123456789")!=S::npos)return false;
  try{value=stoull(s);return true;}catch(...){return false;}
 };
 uint64_t limit;
 if(!read(Cap,limit)||limit>65535||!read(Minimum,j.minBytes)||!read(Maximum,j.maxBytes)||(j.maxBytes&&j.minBytes>j.maxBytes)){
  warn(L"Check Performance. Enter whole numbers, a limit up to 65535 MiB/s and a valid size range.");return false;
 }
 j.limitMiB=unsigned(limit);
 if(j.resume&&j.mode!=fc::Mode::Copy){warn(L"Turn off recovery or choose Copy.");return false;}
 if(j.resume||j.profile==6)j.verify=true;
 if(j.profile==6)j.sha256=true;
 return true;
}
unsigned completion(){
 unsigned flags=indexOf(EndAction)<<4;
 for(int k=0;k<4;k++)if(SendMessage(fields[OpenSource+k],BM_GETCHECK,0,0)==BST_CHECKED)flags|=1u<<k;
 return flags;
}
uint64_t scheduled(){
 unsigned minutes[]={0,5,15,60,240,480};
 int i=indexOf(Delay);return i?GetTickCount64()+60000ull*minutes[i]:0;
}
int selectedJob(){return SendMessage(fields[WaitList],LB_GETCURSEL,0,0);}
void queueList(int selectedIndex=-1){
 HWND list=fields[WaitList];
 if(selectedIndex<0)selectedIndex=selectedJob();
 SendMessage(list,LB_RESETCONTENT,0,0);int n=0;size_t extent=0;
 for(auto& w:pending){
  auto now=GetTickCount64();
  S row=to_wstring(++n)+L"    "+(w.held?L"Held":w.due>now?L"In "+to_wstring(1+(w.due-now)/60000)+L" min":S(L"Ready"))+L"    ";
  if(w.source)row+=L"Backup    "+w.source->device.name+L"  →  "+w.source->destination;
  else row+=(w.job.mode==fc::Mode::Copy?S(L"Copy"):w.job.mode==fc::Mode::Move?S(L"Move"):S(L"Update"))+L"    "+w.job.sources.front()+L"  →  "+w.job.destinations.front();
  SendMessage(list,LB_ADDSTRING,0,(LPARAM)row.c_str());extent=max(extent,row.size());
 }
 SendMessage(list,LB_SETHORIZONTALEXTENT,px(int(min<size_t>(extent,50000))*10),0);
 if(n)SendMessage(list,LB_SETCURSEL,clamp(selectedIndex,0,n-1),0);
 set(HoldAll,queueHeld?L"Resume all":L"Pause all");repaint();
}
void beginWork(Work item){
 currentWork=move(item);
 if(currentWork->source)launch(6,{},currentWork->source);
 else launch(1,currentWork->job);
}
void dispatchWaiting(){
 if(running||completing||queueHeld||pending.empty())return;
 auto now=GetTickCount64();
 auto it=find_if(pending.begin(),pending.end(),[&](auto& item){return !item.held&&item.due<=now;});
 if(it==pending.end())return;
 auto item=move(*it);pending.erase(it);beginWork(move(item));
}
void completeWork(const Work& w){
 if(!w.after||w.source)return;
 completing=true;
 auto show=[](fs::path path){
  error_code ec;if(!fs::is_directory(path,ec))path=path.parent_path();
  if(!path.empty()&&GetFileAttributes(path.c_str())!=INVALID_FILE_ATTRIBUTES)
   ShellExecute(window,L"explore",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
 };
 if(w.after&1)show(w.job.sources.front());
 if(w.after&2)show(w.job.destinations.front());
 if(w.after&4)MessageBeep(MB_OK);
 if(w.after&8)navigate(Queue);
 unsigned a=w.after>>4;
 const wchar_t* action[]={L"",L"Close FlashCopy",L"Lock Windows",L"Sleep",L"Hibernate",L"Shut down Windows",L"Restart Windows"};
 if(a&&a<7&&!live.skipped&&live.copied&&pending.empty()&&!running&&yes(S(action[a])+L" now? Save work in other applications first.")&&!running&&pending.empty()){
  BOOL ok=TRUE;
  if(a==1)PostMessage(window,WM_CLOSE,0,0);
  else if(a==2)ok=LockWorkStation();
  else if(a==3||a==4)ok=SetSuspendState(a==4,FALSE,FALSE);
  else ok=ExitWindowsEx(a==5?EWX_POWEROFF:EWX_REBOOT,SHTDN_REASON_MAJOR_APPLICATION|SHTDN_REASON_FLAG_PLANNED);
  if(!ok)warn(L"Windows declined the power action. Check permissions and power settings.");
 }
 completing=false;
}

bool queueFile(const fs::path& file,bool save){
 // A restored job cannot replace, move or run a completion action.
 try{
  if(save){
   if(pending.empty()||pending.size()>1024)return false;
   for(auto& w:pending)if(w.source||w.job.mode!=fc::Mode::Copy||w.job.conflict==fc::Conflict::Replace)return false;
   ofstream out(file,ios::binary);out.exceptions(ios::badbit|ios::failbit);
   auto num=[&](uint64_t n){out.write((char*)&n,8);};
   auto str=[&](const S& s){num(s.size());out.write((const char*)s.data(),s.size()*2);};
   out.write("FCQ1",4);num(pending.size());
   for(auto& w:pending){
    auto& j=w.job;
    num(j.workers);num(j.profile);num(j.bufferKiB);num(j.limitMiB);num(j.minBytes);num(j.maxBytes);
    num(j.sha256);num(j.resume);num(j.conflict==fc::Conflict::Rename);str(j.extensions);
    for(auto vec:{&j.sources,&j.destinations}){num(vec->size());for(auto& p:*vec)str(p);}
   }
   out.close();return true;
  }
  if(fs::file_size(file)>16777216)return false;
  ifstream in(file,ios::binary);in.exceptions(ios::badbit|ios::failbit);
  auto num=[&](uint64_t maxVal=UINT64_MAX){uint64_t n;in.read((char*)&n,8);if(n>maxVal)throw 1;return n;};
  auto str=[&](){S v(size_t(num(32768)),0);in.read((char*)v.data(),v.size()*2);
   if(v.find_first_of(L"\r\n")!=S::npos||v.find(L'\0')!=S::npos)throw 1;return v;};
  char tag[4];in.read(tag,4);if(string(tag,4)!="FCQ1")return false;
  deque<Work> loaded;
  for(auto n=num(1024);n;n--){
   fc::Job j;
   j.workers=num(16);j.profile=num(7);j.bufferKiB=num(8192);j.limitMiB=num(65535);
   j.minBytes=num();j.maxBytes=num();j.sha256=num(1);j.resume=num(1);
   if(num(1))j.conflict=fc::Conflict::Rename;
   j.extensions=str();
   for(auto v:{&j.sources,&j.destinations}){
    auto count=num(32768);if(!count)return false;
    while(count--){auto p=str();if(!fs::path(p).is_absolute())return false;v->push_back(move(p));}
   }
   loaded.emplace_back(move(j));loaded.back().held=true;
  }
  if(loaded.empty()||in.peek()!=EOF)return false;
  for(auto& item:loaded)pending.push_back(move(item));
  return true;
 }catch(...){return false;}
}
bool exportReport(const fs::path& path){
 S report=get(Details)+L"\r\n"+live.strategy+L"\r\nBytes written  "+to_wstring(live.written)+
  L"\r\nElapsed seconds  "+fmt(elapsed)+L"\r\nAverage MiB/s  "+fmt(avg)+
  L"\r\nPeak sample MiB/s  "+fmt(peak)+L"\r\nFiltered  "+to_wstring(live.filtered)+
  L"\r\nFlush and verification seconds (summed)  "+fmt(live.verifyNs/1e9)+L"\r\n";
 ofstream f(path,ios::binary);f.write("\xff\xfe",2);f.write((const char*)report.data(),report.size()*2);f.close();return bool(f);
}
void optionCommand(int i){
 if(i==GoBack){navigate(Transfer);return;}
 if(i==Manage){navigate(Jobs);return;}
 if(i==More){navigate(Tuning);return;}
 if(i==ResetOptions){
  for(int k:{Speed,Buffer,ResumeFiles,Delay,EndAction})SendMessage(fields[k],CB_SETCURSEL,0,0);
  for(int k:{Cap,Ext,Minimum,Maximum})set(k,L"");
  for(int k=OpenSource;k<=ReportDone;k++)SendMessage(fields[k],BM_SETCHECK,BST_UNCHECKED,0);
  controls();repaint();return;
 }
 if(i==Export||i==ReadJobs||i==SaveJobs){
  wchar_t path[32768]{};OPENFILENAME of{sizeof(of)};
  of.hwndOwner=window;of.lpstrFile=path;of.nMaxFile=32768;
  of.lpstrFilter=i==Export?L"Text report\0*.txt\0":L"FlashCopy queue\0*.fcq\0";of.lpstrDefExt=i==Export?L"txt":L"fcq";
  of.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT;
  if(i==ReadJobs)of.Flags|=OFN_FILEMUSTEXIST;
  if(!(i==ReadJobs?GetOpenFileName(&of):GetSaveFileName(&of)))return;
  if(fs::path(path).extension()!=(i==Export?L".txt":L".fcq")){warn(L"Use the indicated extension.");return;}
  if(i==Export){if(!exportReport(path))warn(L"Report write failed.");}
  else if(!queueFile(path,i==SaveJobs))warn(L"Cannot read or save queue. Only waiting Copy jobs with Skip or Keep both can be saved.");
  queueList();controls();return;
 }
 if(i==HoldAll){
  queueHeld=!queueHeld;
  if(running==1||running==6||running==7)control.pause=queueHeld;
  queueList();controls();dispatchWaiting();return;
 }
 if(i<Up||i>RunNow)return;
 int k=selectedJob();
 if(size_t(k)>=pending.size())return;
 if(i==Up&&k>0){swap(pending[k],pending[k-1]);k--;}
 if(i==Down&&size_t(k+1)<pending.size()){swap(pending[k],pending[k+1]);k++;}
 if(i==Hold)pending[k].held=!pending[k].held;
 if(i==RemoveJob)pending.erase(pending.begin()+k);
 if(i==RunNow){
  auto item=move(pending[k]);pending.erase(pending.begin()+k);
  item.due=0;item.held=false;pending.push_front(move(item));k=0;
 }
 queueList(k);controls();dispatchWaiting();
}

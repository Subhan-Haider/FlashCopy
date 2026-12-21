// UI-thread catalog. Workers return immutable snapshots via posted completion messages.
void navigate(int);
void warn(S);
bool yes(S);
void choose(int,bool,S initial={});
void controls();
struct Import {
 mobile::Device device;
 S folder,destination;
 mobile::Items items;
 mobile::Layout layout{};
 bool incremental=true;
};
bool queueHeld=false;
struct Work {
 unsigned after=0;uint64_t due=0;bool held=false;
 fc::Job job;
 shared_ptr<Import> source;
 Work(fc::Job j):job(move(j)){}
 Work(shared_ptr<Import> p):source(move(p)){}
};
deque<Work> pending;
void launch(int,fc::Job={},shared_ptr<Import> = {});
thread detector;
vector<mobile::Device> connected,found;
struct Endpoint {S name,detail,root;int device=0;double fraction=-1;};
vector<Endpoint> endpoints,scanned;
S errorDiscovery,folder;
void volumeSelection(){
 int i=SendMessage(fields[VolumeList],LB_GETCURSEL,0,0);
 bool valid=size_t(i)<endpoints.size();
 EnableWindow(fields[UseSource],valid&&running!=5&&running!=7);
 EnableWindow(fields[UseTarget],valid&&!endpoints[i].root.empty());
}
void drawVolume(DRAWITEMSTRUCT& d){
 if(d.itemID>=endpoints.size())return;
 auto& ep=endpoints[d.itemID];auto dc=d.hDC;
 auto saved=SaveDC(dc);SetViewportOrgEx(dc,0,d.rcItem.top,nullptr);
 int w=MulDiv(d.rcItem.right,96,dpi),h=MulDiv(d.rcItem.bottom-d.rcItem.top,96,dpi);
 bool chosen=d.itemState&ODS_SELECTED;
 box(dc,0,0,w,h,chosen?selected:bg);
 int mid=w*36/100,bar=w*72/100;
 box(dc,11,(h-34)/2,34,34,chosen?bg:ep.device?selected:side,13);
 label(dc,11,0,34,h,ep.device?L"\uE88E":L"\uEDA2",icon,ep.device?accent:dim,true);
 label(dc,58,0,mid-64,h,ep.name,bold,ink);
 label(dc,mid,0,bar-mid-8,h,ep.detail,navFont,dim);
 if(ep.fraction>=0){
  int len=w-bar-63;
  box(dc,bar,h/2-3,len,6,line,6);
  if(ep.fraction>0)box(dc,bar,h/2-3,max(1,int(ep.fraction*len)),6,ep.fraction>.9?RGB(219,126,44):accent,6);
  label(dc,w-51,0,48,h,to_wstring(int(ep.fraction*100+.5))+L"%",bold,ink,true);
 }else if(ep.device){
  box(dc,bar,h/2-12,84,24,chosen?bg:selected,22);
  label(dc,bar,0,84,h,L"Portable",smallFont,accent,true);
 }else{
  label(dc,bar,0,w-bar-8,h,L"Unavailable",smallFont,dim);
 }
 box(dc,0,h-1,w,1,line);
 if((d.itemState&ODS_FOCUS)&&!(d.itemState&ODS_NOFOCUSRECT)){RECT r{0,0,d.rcItem.right,d.rcItem.bottom-d.rcItem.top};DrawFocusRect(dc,&r);}
 RestoreDC(dc,saved);
}
bool detecting=false,rediscover=false;
shared_ptr<Import> catalog,scanning;
vector<size_t> visible;
vector<unsigned> groups,stagedGroups;
int orderColumn=0;
bool descending=false;
S readable(uint64_t bytes){
 return bytes>=(1ull<<30)?fmt(bytes/1073741824.)+L" GiB":bytes>=(1<<20)?fmt(bytes/1048576.)+L" MiB":to_wstring(bytes)+L" B";
}
S dateOf(uint64_t t){
 FILETIME ft{DWORD(t),DWORD(t>>32)};SYSTEMTIME dt;
 if(!t||!FileTimeToSystemTime(&ft,&dt))return L"Unknown";
 wchar_t result[40];swprintf(result,40,L"%04d-%02d-%02d",dt.wYear,dt.wMonth,dt.wDay);return result;
}
void discover(){
 if(detecting){rediscover=true;return;}
 detecting=true;
 EnableWindow(fields[Discover],FALSE);
 detector=thread([]{
  HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
  found.clear();errorDiscovery.clear();scanned.clear();
  try{
   if(SUCCEEDED(hr))found=mobile::devices();else errorDiscovery=L"Windows device service unavailable.";
  }catch(const S& err){errorDiscovery=err;}catch(...){errorDiscovery=L"Device enumeration failed. Check the Windows portable device driver.";}
  for(size_t i=0;i<found.size();i++)scanned.push_back({found[i].name,found[i].details,L"",int(i+1)});
  SetThreadErrorMode(SEM_FAILCRITICALERRORS,nullptr);
  DWORD drives=GetLogicalDrives();
  for(int n=0;n<26;n++)if(drives&(1u<<n)){
   S root=L"A:\\";root[0]+=n;
   auto kind=GetDriveType(root.c_str());
   if(kind!=DRIVE_FIXED&&kind!=DRIVE_REMOVABLE&&kind!=DRIVE_REMOTE)continue;
   Endpoint row{root,kind==DRIVE_REMOTE?L"Network drive":L"Capacity unavailable",root};
   if(kind!=DRIVE_REMOTE){
    wchar_t volumeName[256]{};GetVolumeInformation(root.c_str(),volumeName,256,nullptr,nullptr,nullptr,nullptr,0);
    row.name=(volumeName[0]?S(volumeName):kind==DRIVE_REMOVABLE?S(L"USB drive"):S(L"Local disk"))+L"  ("+root.substr(0,2)+L")";
    ULARGE_INTEGER avail{},total{};
    if(GetDiskFreeSpaceEx(root.c_str(),&avail,&total,nullptr)&&total.QuadPart){
     row.detail=readable(avail.QuadPart)+L" free of "+readable(total.QuadPart);
     row.fraction=clamp(1.-double(avail.QuadPart)/total.QuadPart,0.,1.);
    }
   }
   scanned.push_back(row);
  }
  if(SUCCEEDED(hr))CoUninitialize();
  PostMessage(window,WM_APP+1,0,0);
 });
}
void discovered(){
 detector.join();detecting=false;
 auto pick=fields[DevicePick];int old=indexOf(DevicePick);
 S id=old>0&&old<=int(connected.size())?connected[old-1].id:L"";
 connected=move(found);int sel=0;
 SendMessage(pick,CB_RESETCONTENT,0,0);
 S local=folder.empty()?L"Choose a phone or browse a folder":folder;
 SendMessage(pick,CB_ADDSTRING,0,(LPARAM)local.c_str());
 for(auto& d:connected){
  int k=SendMessage(pick,CB_ADDSTRING,0,(LPARAM)d.name.c_str());
  if(id==d.id)sel=k;
 }

 SendMessage(pick,CB_SETCURSEL,sel,0);
 auto list=fields[VolumeList];SendMessage(list,LB_RESETCONTENT,0,0);
 endpoints=move(scanned);
 for(auto& row:endpoints)SendMessage(list,LB_ADDSTRING,0,(LPARAM)row.name.c_str());
 volumeSelection();EnableWindow(fields[Discover],TRUE);if(page==Home)layout();
 if(!running&&!catalog)set(PhoneInfo,sel?connected[sel-1].details+L"\r\nSelect Scan to read accessible files.":L"Select Browse folder for a mounted card or exported phone files.\r\n"+errorDiscovery);
 if(rediscover){rediscover=false;discover();}
 repaint();
}
bool matches(const mobile::Item& f){
 return !indexOf(Group)||mobile::category(f)==get(Group);
}
bool reviewNeedsScan(){return !catalog;}
bool hasMediaRows(){return !visible.empty();}
void filterItems(){
 auto view=fields[MediaList];
 ListView_SetItemCount(view,0);visible.clear();
 if(!catalog){layout();return;}
 auto& rows=catalog->items;S group=indexOf(Group)?get(Group):L"";
 S query=get(Query);int mode=indexOf(Large);
 map<uint64_t,int> sizes;
 if(mode==3)for(auto& f:rows)if(f.size)sizes[f.size]++;
 for(size_t i=0;i<rows.size();i++){
  auto& f=rows[i];
  if(!group.empty()&&mobile::category(f)!=group)continue;
  if(!query.empty()&&FindStringOrdinal(FIND_FROMSTART,f.relative.c_str(),-1,query.c_str(),-1,TRUE)<0&&dateOf(f.filetime).find(query)==S::npos)continue;
  if(mode==1&&f.size<100*1024*1024ull)continue;
  if(mode==2&&f.size<(1ull<<30))continue;
  if(mode==3&&sizes[f.size]<2)continue;
  if(mode==4&&(groups.size()!=rows.size()||!groups[i]))continue;
  visible.push_back(i);
 }
 sort(visible.begin(),visible.end(),[&](size_t a,size_t b){
  if(mode==4&&groups[a]!=groups[b])return groups[a]<groups[b];
  if(descending)swap(a,b);
  auto &x=rows[a],&y=rows[b];
  if(orderColumn==1&&x.size!=y.size)return x.size<y.size;
  if(orderColumn==2&&x.filetime!=y.filetime)return x.filetime<y.filetime;
  return x.relative<y.relative;
 });
 ListView_SetItemCount(view,visible.size());layout();
}
LRESULT mediaNotify(NMHDR* hdr){
 if(hdr->code==LVN_GETDISPINFO&&catalog){
  auto& it=((NMLVDISPINFO*)hdr)->item;
  if((it.mask&LVIF_IMAGE)&&size_t(it.iItem)<visible.size()){
   auto& f=catalog->items[visible[it.iItem]];
   it.iImage=thumbs::active()&&mobile::category(f)==L"Photos"?thumbs::image(f):0;
  }
  if((it.mask&LVIF_TEXT)&&size_t(it.iItem)<visible.size()){
   auto& f=catalog->items[visible[it.iItem]];
   S t=it.iSubItem==0?f.relative:it.iSubItem==1?readable(f.size):dateOf(f.filetime);
   if(!it.iSubItem&&groups.size()==catalog->items.size()&&groups[visible[it.iItem]])t=L"[Group "+to_wstring(groups[visible[it.iItem]])+L"] "+t;
   lstrcpyn(it.pszText,t.c_str(),it.cchTextMax);
  }
 }else if(hdr->code==LVN_COLUMNCLICK){
  int col=((NMLISTVIEW*)hdr)->iSubItem;
  descending=orderColumn==col?!descending:col==1;orderColumn=col;filterItems();
 }else if(hdr->code==LVN_ITEMCHANGED||hdr->code==LVN_ODSTATECHANGED)repaint();
 return 0;
}
void initMobile(){
 combo(DevicePick,{L"Choose a phone or browse a folder"});
 combo(Group,{L"All files",L"Photos",L"Videos",L"Documents",L"Music",L"Other"});
 combo(Organize,{L"Original folders",L"By category",L"Year and month"});
 combo(Policy,{L"Incremental",L"New copy"});
 combo(Large,{L"All sizes",L"100 MiB or more",L"1 GiB or more",L"Same size",L"Matched hashes"});
 edit(PhoneInfo,true,true);edit(OutPath);edit(Query);
 fields[VolumeList]=CreateWindow(L"LISTBOX",L"",WS_CHILD|WS_TABSTOP|LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT|WS_VSCROLL,0,0,0,0,window,(HMENU)VolumeList,nullptr,nullptr);
 button(UseSource,L"Use as source");button(UseTarget,L"Set destination");
 set(PhoneInfo,L"Use File Transfer mode on Android. Unlock your iPhone and approve Trust if prompted.\r\nMounted cards and exported folders are also supported.");
 button(Discover,L"Refresh");button(Mount,L"Browse folder");button(Scan,L"Scan");button(StopScan,L"Cancel scan");
 button(OutPick,L"Choose folder");button(Go,L"Start backup");button(ViewItems,L"Browse files");
 button(CheckDuplicates,L"Find duplicates");button(Thumbnails,L"Thumbnails");button(SelectAll,L"Select all");button(ImportSelected,L"Back up selected");button(BackPhone,L"Backup settings");
 button(OpenMobile,L"Open profile");button(SaveMobile,L"Save profile");
 auto v=fields[MediaList]=CreateWindowEx(0,WC_LISTVIEW,L"",WS_CHILD|WS_TABSTOP|LVS_REPORT|LVS_SHAREIMAGELISTS|LVS_OWNERDATA|LVS_SHOWSELALWAYS,0,0,0,0,window,(HMENU)MediaList,nullptr,nullptr);
 ListView_SetExtendedListViewStyle(v,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
 int i=0;
 for(auto name:{L"Relative path",L"Size",L"Modified UTC"}){
  LVCOLUMN col{};col.mask=LVCF_TEXT|LVCF_WIDTH;col.pszText=const_cast<wchar_t*>(name);col.cx=px(125);
  ListView_InsertColumn(v,i,&col);++i;
 }
}

void paintMobile(HDC dc,int x,int w,int h){
 auto lineOf=[&](int y,S t){label(dc,x,y,w,24,t,normal,dim);};
 auto field=[&](int y,int len){box(dc,x,y,len,43,line,10);box(dc,x+1,y+1,len-2,41,bg,10);};
 if(page==Home){
  outline(dc,x,94,w,tableHeight()+90,bg,line,22);
  label(dc,x+16,101,23,36,L"\uEDA2",icon,accent,true);
  label(dc,x+47,101,w-350,36,detecting?L"Scanning storage…":L"Connected storage",sectionFont,ink);
  box(dc,x+1,146,w-2,32,side);
  box(dc,x+1,177,w-2,1,line);
  label(dc,x+16,146,w/3,32,L"DEVICE",caption,dim);
  label(dc,x+w*36/100,146,w/3,32,L"CAPACITY  /  MODEL",caption,dim);
  label(dc,x+w*72/100,146,w/4,32,L"USAGE  /  TYPE",caption,dim);
  if((running||!pending.empty()||live.copied||live.errors)&&h>=tableHeight()+231)
   label(dc,x,tableHeight()+195,w,28,status+L"     •     "+to_wstring(live.copied)+L" copied     •     "+to_wstring(pending.size())+L" waiting",normal,dim);
 }else if(page==Phone){
  outline(dc,x,94,w,h-468,bg,line,22);
  label(dc,x+16,101,23,32,L"\uE8EA",icon,accent,true);
  label(dc,x+47,101,w-60,32,L"Phone or mounted folder",sectionFont,ink);
  box(dc,x+17,188,w-34,1,line);
  outline(dc,x,h-360,w,176,bg,line,22);
  for(int i=0;i<3;i++)label(dc,x+17+i*(w-24)/3,h-353,(w-54)/3,26,i==0?L"Content":i==1?L"Organization":L"Existing files",bold,ink);
  label(dc,x+17,h-278,w-34,25,L"Backup destination",bold,ink);
  outline(dc,x+17,h-244,w-180,43,bg,line,14);
  label(dc,x,h-174,24,47,L"\uE73E",icon,accent,true);
  label(dc,x+32,h-174,w-32,24,L"SHA-256 verification keeps both versions when files differ. Originals stay in place.",navFont,ink);
  label(dc,x+32,h-149,w-32,24,L"Only accessible files are included. Cloud-only files may be unavailable.",navFont,dim);
  box(dc,x,h-106,w,1,line);
 }else{
  label(dc,x,55,w,23,page==Cleanup?L"Equal sizes alone do not prove files are duplicates.":L"Search by path, extension or UTC date (YYYY-MM-DD). Select a column to sort.",navFont,dim);
  if(page==Cleanup&&!catalog){
   outline(dc,x,94,w,312,bg,line,22);
   box(dc,x+w/2-30,141,60,60,selected,30);
   label(dc,x,141,w,60,glyph[Cleanup],bigGlyph,accent,true);
   label(dc,x,215,w,34,L"Scan a device or folder",sectionFont,ink,true);
   label(dc,x,252,w,25,L"Start a scan in Phone backup to review files and find duplicates.",normal,dim,true);
   return;
  }
  if(page==Cleanup)label(dc,x,76,w,19,L"Review only. Synced deletions may affect cloud copies.",smallFont,dim);
  outline(dc,x,98,w,h-201,bg,line,22);
  x+=17;w-=34;
  field(109,w-332);
  label(dc,x+3,109,32,43,L"\uE721",icon,dim,true);
  box(dc,x,193,w,1,line);
  if(visible.empty()){
   label(dc,x,h/2-10,w,34,catalog?L"No matching files":L"No scan results yet",sectionFont,ink,true);
   label(dc,x,h/2+28,w,26,catalog?L"Try another search or change the filters.":L"Open Phone backup to scan a device or folder.",normal,dim,true);
  }
  lineOf(162,indexOf(Large)==4&&groups.empty()?L"Run Find duplicates in Storage review first.":catalog?to_wstring(visible.size())+L" shown    •    "+to_wstring(ListView_GetSelectedCount(fields[MediaList]))+L" selected    •    "+catalog->device.name:L"Scan a device or folder in Phone backup first.");
 }
}
void clearCatalog(){
 groups.clear();SendMessage(fields[Large],CB_SETCURSEL,0,0);
 thumbs::stop();set(Thumbnails,L"Thumbnails");
 ListView_SetItemCount(fields[MediaList],0);visible.clear();catalog.reset();
 set(PhoneInfo,L"Select Scan to refresh the catalog.");repaint();
}
void chooseDevice(int k){
 SendMessage(fields[DevicePick],CB_SETCURSEL,k,0);clearCatalog();
 if(k>0)set(PhoneInfo,connected.at(k-1).details+L"\r\nScan reads metadata. For a mounted drive, use Browse folder.");
}
void useFolder(const S& path){
 folder=path;auto pick=fields[DevicePick];
 SendMessage(pick,CB_DELETESTRING,0,0);SendMessage(pick,CB_INSERTSTRING,0,(LPARAM)path.c_str());chooseDevice(0);
}
void mobileProfile(bool save,const wchar_t* profile=nullptr){
 wchar_t path[32768]{};OPENFILENAME of{sizeof(of)};
 of.hwndOwner=window;of.lpstrFile=path;of.nMaxFile=32768;
 of.lpstrFilter=L"Backup profiles\0*.fcb\0";of.lpstrDefExt=L"fcb";
 of.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT;
 profiles::Form f;
 if(save){
  int k=indexOf(DevicePick);
  if(k<0||(!k&&folder.empty())){warn(L"Choose a source first.");return;}
  f.source=k?connected.at(k-1).id:folder;f.destination=get(OutPath);
  f.options={unsigned(k>0),unsigned(indexOf(Organize)),unsigned(indexOf(Group)),unsigned(indexOf(Policy)*2)};
  if(GetSaveFileName(&of)&&(fs::path(path).extension()!=L".fcb"||!profiles::save(path,f)))warn(L"Could not save .fcb profile.");
 }else{
  of.Flags|=OFN_FILEMUSTEXIST;if(!profile&&!GetOpenFileName(&of))return;
  if(!profiles::load(profile?profile:path,f)||f.options[0]>1||(f.options[3]!=0&&f.options[3]!=2)){warn(L"Invalid profile.");return;}
  if(f.options[0]){
   auto it=find_if(connected.begin(),connected.end(),[&](auto& d){return d.id==f.source;});
   if(it==connected.end()){warn(L"Reconnect the saved device and refresh before opening this profile.");return;}
   chooseDevice(1+int(it-connected.begin()));
  }else useFolder(f.source);
  f.options[3]/=2;set(OutPath,f.destination);int k=1;
  for(int i:{Organize,Group,Policy})SendMessage(fields[i],CB_SETCURSEL,f.options[k++],0);
 }
}
void startImport(bool selectedOnly){
 if(!catalog){warn(L"Scan the source first.");return;}
 int kDevice=indexOf(DevicePick);
 if(catalog->folder.empty()&&(kDevice<1||connected.at(kDevice-1).id!=catalog->device.id)){warn(L"Device selection changed. Reconnect and rescan.");return;}
 S dest=get(OutPath);
 if(!fs::path(dest).is_absolute()){warn(L"Choose an existing destination in Phone backup.");return;}
 auto p=make_shared<Import>();p->device=catalog->device;p->folder=catalog->folder;
 p->destination=dest;p->layout=mobile::Layout(indexOf(Organize));p->incremental=!indexOf(Policy);
 if(selectedOnly){
  int k=-1;
  while((k=ListView_GetNextItem(fields[MediaList],k,LVNI_SELECTED))!=-1)p->items.push_back(catalog->items[visible[k]]);
 }else for(auto& item:catalog->items)if(matches(item))p->items.push_back(item);
 if(p->items.empty()){warn(L"No matching files. Check the category or selection.");return;}
 uint64_t bytes=0;for(auto& item:p->items)bytes+=item.size;
 if(!yes(L"Back up "+to_wstring(p->items.size())+L" accessible files ("+readable(bytes)+L")?\n\nFrom  "+p->device.name+L"\nTo  "+dest+L"\n\n"+get(Organize)+L"  /  "+get(Policy)+L"\nOriginals will remain on the source."))return;
 if(running||queueHeld||!pending.empty()){pending.emplace_back(p);controls();navigate(Jobs);}else launch(6,{},p);
}
void mobileAction(int i){
 switch(i){
 case CheckDuplicates:
  if(!catalog){warn(L"Scan the source in Phone backup first.");break;}
  if(yes(L"Compare nonempty files with matching sizes across the entire scan? This reads those files from "+catalog->device.name+L". Nothing will be deleted.")){
   stagedGroups.clear();launch(7,{},catalog);
  }break;
 case Thumbnails:
  if(!catalog){warn(L"Scan a phone or folder before opening previews.");break;}
  if(thumbs::active())thumbs::stop();
  else if(catalog->folder.empty()){
   thumbs::start(fields[MediaList],[device=catalog->device](fc::Control& cancel){
    return mobile::wpdPreviewReader(device,cancel);
   });
  }else thumbs::start(fields[MediaList]);
  set(Thumbnails,thumbs::active()?L"Compact list":L"Thumbnails");break;
 case BackPhone:navigate(Phone);break;
 case Discover:discover();break;
 case DevicePick:chooseDevice(indexOf(i));break;
 case Mount:choose(Mount,false);break;
 case UseTarget:case UseSource:{
  int k=SendMessage(fields[VolumeList],LB_GETCURSEL,0,0);
  if(size_t(k)>=endpoints.size())break;
  auto ep=endpoints[k];navigate(Phone);
  if(i==UseTarget)choose(OutPath,false,ep.root);
  else if(ep.device)chooseDevice(ep.device);
  else choose(Mount,false,ep.root);
  break;
 }
 case Scan:{
  int k=indexOf(DevicePick);
  if(k<0||(!k&&folder.empty())){warn(L"Choose a portable device or folder first.");return;}
  clearCatalog();scanning=make_shared<Import>();
  if(k)scanning->device=connected.at(k-1);
  else{scanning->folder=folder;scanning->device.name=folder;}
  launch(5,{},scanning);break;
 }
 case StopScan:control.cancel=true;break;
 case OutPick:choose(OutPath,false);break;
 case ViewItems:navigate(Gallery);break;
 case Group:case Large:if(page==Gallery||page==Cleanup)filterItems();break;
 case SelectAll:ListView_SetItemState(fields[MediaList],-1,LVIS_SELECTED,LVIS_SELECTED);break;
 case Go:case ImportSelected:startImport(i==ImportSelected);break;
 case SaveMobile:case OpenMobile:mobileProfile(i==SaveMobile);break;
 }
}
void runMobile(int kind,const shared_ptr<Import>& p){
 HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 if(FAILED(hr))throw S(L"Could not initialize Windows device access");
 struct Apartment{~Apartment(){CoUninitialize();}} apartment;
 auto log=[](const S& s){
  if(s.starts_with(L"Verified: "))return;
  if(issues.size()<120000)issues+=s+L"\r\n";
 };
 if(kind==7){
  auto reader=p->folder.empty()?mobile::wpdReader(p->device,control):mobile::folderReader(control);
  stagedGroups=mobile::duplicateGroups(p->items,reader,control,[](auto& s){lock_guard lock(guard);sample=s;},log);
 }else if(kind==5){
  auto emit=[&](const mobile::Item& i){p->items.push_back(i);};
  if(p->folder.empty())mobile::scanWpd(p->device,control,emit,log);
  else mobile::scanFolder(p->folder,control,emit,log);
  uint64_t bytes=0;map<S,int> count;
  for(auto& f:p->items){count[mobile::category(f)]++;bytes+=f.size;}
  output=p->device.name+L"\r\n"+to_wstring(p->items.size())+L" accessible files    •    "+readable(bytes)+L"\r\n";
  for(auto& [cat,n]:count)output+=cat+L"  "+to_wstring(n)+L"    ";
  output+=L"\r\n"+issues;
 }else{
  auto progress=[](auto& s){lock_guard lock(guard);sample=s;};
  auto stats=p->folder.empty()
    ?mobile::backup(p->items,p->destination,p->layout,p->incremental,mobile::wpdReader(p->device,control),control,progress,log)
    :mobile::importFolder(p->folder,p->items,p->destination,p->layout,p->incremental,control,progress,log);
  lock_guard lock(guard);sample=stats;
 }
}

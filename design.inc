// Shared visual layout in logical pixels.
int contentWidth(){return min(width-268,page==Home?1080:1000);}
int leftEdge(){return 196+(width-196-contentWidth())/2;}
int rowHeight(){return clamp((height-368)/7,50,68);}
int tableHeight(){return min(height-192,max(1,int(SendMessage(fields[VolumeList],LB_GETCOUNT,0,0)))*rowHeight());}
int rulesTop(){return height-410;}
int targetTop(){return height-275;}
int pathHeight(){return 91;}
COLORREF workspaceColor(){return !dark?RGB(248,250,252):bg;}
COLORREF railColor(){return dark?RGB(19,29,49):RGB(255,255,255);}
COLORREF actionColor(bool press,bool hover){
 if(dark)return press?RGB(20,61,160):hover?RGB(34,77,192):RGB(39,91,224);
 return press?RGB(0,77,58):hover?RGB(0,99,74):RGB(4,120,87);
}
HFONT navFont,smallFont,sectionFont,brandFont,bigGlyph,caption;
int hot=0;
void layout();
LRESULT CALLBACK watchButton(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
 if(msg==WM_SETCURSOR&&IsWindowEnabled(h)){SetCursor(LoadCursor(nullptr,IDC_HAND));return TRUE;}
 if(msg==WM_MOUSEMOVE&&hot!=int(id)){
  int old=hot;hot=int(id);
  TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,h,0};TrackMouseEvent(&tracking);
  if(old&&fields[old])InvalidateRect(fields[old],nullptr,FALSE);
  InvalidateRect(h,nullptr,FALSE);
 }
 if(msg==WM_MOUSELEAVE&&hot==int(id)){hot=0;InvalidateRect(h,nullptr,FALSE);}
 if(msg==WM_NCDESTROY)RemoveWindowSubclass(h,watchButton,id);
 return DefSubclassProc(h,msg,w,l);
}
void box(HDC,int,int,int,int,COLORREF,int radius=0);
void label(HDC,int,int,int,int,S,HFONT,COLORREF,bool center=false);
void outline(HDC dc,int x,int y,int w,int h,COLORREF fill,COLORREF stroke,int r=16){
 box(dc,x,y,w,h,stroke,r);box(dc,x+1,y+1,w-2,h-2,fill,r-2);
}
void panel(HDC dc,int x,int y,int w,int h,S heading,S symbol){
 outline(dc,x,y,w,h,bg,line,22);
 label(dc,x+15,y+9,24,30,symbol,icon,accent,true);
 label(dc,x+47,y+9,w-62,30,heading,sectionFont,ink);
 box(dc,x+17,y+46,w-34,1,line);
}
void drawButton(DRAWITEMSTRUCT& d){
 int i=d.CtlID,w=MulDiv(d.rcItem.right,96,dpi),h=MulDiv(d.rcItem.bottom,96,dpi);
 HDC dc=d.hDC;
 bool nav=i<=Jobs||i==Theme||i==About;
 bool disabled=d.itemState&ODS_DISABLED,hovered=hot==i&&!disabled,press=d.itemState&ODS_SELECTED;
 bool primary=(i==BackPhone&&page==Cleanup&&reviewNeedsScan())||i==RunNow||i==Search||i==Start||i==Test||i==Go||i==ImportSelected||i==Scan||i==GoBack;
 box(dc,0,0,w,h,nav?railColor():workspaceColor());
 if(nav){
  bool active=page==i;
  if(active||press)box(dc,0,0,w,h,selected,15);
  else if(hovered)box(dc,0,0,w,h,dark?side:RGB(243,247,249),15);
  if(active)box(dc,0,(h-19)/2,3,19,accent,3);
  auto c=active?accent:hovered?ink:dark?RGB(203,214,233):RGB(47,68,101);
  label(dc,9,0,20,h,i==About?L"\uE946":i==Theme?(dark?L"\uE706":L"\uE708"):glyph[i],icon,dark?c:RGB(63,69,74),true);
  label(dc,39,0,w-43,h,get(i),active?bold:navFont,c);
 }else if(i==PickMode||i==PickConflict||i==PickVerify||i==PickWorkers){
  int actual=i==PickMode?Mode:i==PickConflict?Conflict:i==PickVerify?Verify:Workers;
  outline(dc,0,0,w,h,hovered?side:bg,hovered?accent:dark?line:RGB(185,185,185),2);
  label(dc,5,0,w-27,h,get(actual),normal,disabled?dim:ink);
  label(dc,w-22,0,21,h,L"\uE70D",icon,dim,true);
 }else{
  S symbol;
  switch(i){
   case Search:symbol=L"\uE721";break;
   case RunNow:symbol=L"\uE768";break;
   case Test:symbol=L"\uE945";break;
   case Scan:symbol=L"\uE721";break;
   case Go:symbol=L"\uE896";break;
   case ViewItems:symbol=L"\uE8A9";break;
   case Files:symbol=L"\uE710";break;
   case OutPick:case Folder:case Browse:symbol=L"\uE8B7";break;
   case More:symbol=L"\uE9E9";break;
   case Discover:case Refresh:symbol=L"\uE72C";break;
   case Profiles:symbol=L"\uE8B7";break;
   case Start:symbol=L"\uE72A";break;
   case Preview:symbol=L"\uE7B3";break;
  }
  COLORREF fill=disabled?side:primary?actionColor(press,hovered):press?selected:hovered?side:bg;
  bool subtle=i==More||i==Files||i==Folder||i==Browse;
  if(subtle&&!hovered)fill=bg;
  outline(dc,0,0,w,h,fill,primary?fill:hovered?accent:line,15);
  COLORREF c=disabled?dim:primary?RGB(255,255,255):hovered?accent:ink;
  auto text=get(i);
  if(!symbol.empty()){
   auto old=SelectObject(dc,bold);SIZE extent{};GetTextExtentPoint32(dc,text.c_str(),int(text.size()),&extent);SelectObject(dc,old);
   int tw=MulDiv(extent.cx,96,dpi),a=max(3,(w-tw-26)/2);
   label(dc,a,0,20,h,symbol,icon,c,true);
   label(dc,a+26,0,w-a-28,h,text,bold,c);
  }else label(dc,3,0,w-6,h,text,bold,c,true);
 }
 if((d.itemState&ODS_FOCUS)&&!(d.itemState&ODS_NOFOCUSRECT)){RECT r=d.rcItem;InflateRect(&r,-4,-4);DrawFocusRect(dc,&r);}
}
void paintRail(HDC dc,int h){
 box(dc,0,0,196,h,railColor());
 box(dc,195,0,1,h,line);
 DrawIconEx(dc,px(14),px(16),LoadIcon(GetModuleHandle(nullptr),MAKEINTRESOURCE(1)),px(32),px(32),0,nullptr,DI_NORMAL);
 label(dc,56,12,132,40,L"FlashCopy",brandFont,ink);
 auto muted=dark?dim:RGB(68,92,129);
 label(dc,15,66,156,21,L"WORKSPACE",caption,muted);
 label(dc,15,249,156,21,L"TRANSFERS",caption,muted);
 label(dc,15,361,156,21,L"TOOLS",caption,muted);
 box(dc,6,h-55,183,1,line);
}
void drawTransfer(HDC dc,int x,int w){
 int top=rulesTop(),y=targetTop();
 outline(dc,x,94,w,top-108,bg,GetFocus()==fields[Source]?accent:line,22);
 label(dc,x+16,107,23,34,L"\uE898",icon,accent,true);
 label(dc,x+47,107,w-295,34,L"Source",sectionFont,ink);
 box(dc,x+17,153,w-34,1,line);
 outline(dc,x,top,w,226,bg,line,22);
 int col=(w-24)/2;
 const wchar_t* titles[]={L"Operation",L"Existing files",L"Verification",L"Parallel files"};
 for(int i=0;i<4;i++)label(dc,x+17+i%2*col,top+8+i/2*62,col-12,24,titles[i],bold,ink);
 label(dc,x+17,y,w-34,25,L"Transfer destination",bold,ink);
 outline(dc,x+17,y+31,w-180,43,bg,GetFocus()==fields[Dest]?accent:line,14);
 bool warning=indexOf(Mode)||indexOf(Conflict)==2;
 label(dc,x,height-174,24,47,warning?L"\uE7BA":L"\uE73E",icon,warning?(dark?RGB(255,176,100):RGB(167,73,12)):accent,true);
 label(dc,x+32,height-174,w-32,24,indexOf(Mode)==1?L"Verified originals will be removed":indexOf(Mode)==2?L"Replace older files only":indexOf(Conflict)==2?L"Existing files may be replaced":L"Originals stay in place",navFont,ink);
 label(dc,x+32,height-149,w-32,24,L"Use Preview to review changes before starting the transfer.",navFont,dim);
 box(dc,x,height-106,w,1,line);
}

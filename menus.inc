LRESULT CALLBACK pathProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR hint){
 if(msg==WM_NCDESTROY)RemoveWindowSubclass(h,pathProc,id);
 auto res=DefSubclassProc(h,msg,w,l);
 if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS){InvalidateRect(h,nullptr,TRUE);repaint();}
 if(msg==WM_PAINT&&GetWindowTextLength(h)==0&&GetFocus()!=h){
  auto dc=GetDC(h);RECT r{};GetClientRect(h,&r);
  label(dc,0,1,MulDiv(r.right,96,dpi),22,(LPCWSTR)hint,normal,dim);
  ReleaseDC(h,dc);
 }
 return res;
}
void newPathEdit(int id,LPCWSTR hint){SetWindowSubclass(fields[id],pathProc,id,(DWORD_PTR)hint);}
void designAction(int id){
 HMENU m=CreatePopupMenu();int controlId=id==PickMode?Mode:id==PickConflict?Conflict:id==PickVerify?Verify:Workers;
 if(id==Profiles){
  AppendMenu(m,MF_STRING,1,L"Open profile…");AppendMenu(m,MF_STRING,2,L"Save profile…");
 }else{
  for(int k=0;k<SendMessage(fields[controlId],CB_GETCOUNT,0,0);k++){
   wchar_t name[128]{};SendMessage(fields[controlId],CB_GETLBTEXT,k,(LPARAM)name);
   bool unavailable=(id==PickConflict&&((indexOf(Mode)==2)||(indexOf(Mode)==1&&k>2)))||
    (id==PickVerify&&((k==1&&(indexOf(Mode)||indexOf(ResumeFiles)))||indexOf(Speed)==6));
   AppendMenu(m,MF_STRING|(k==indexOf(controlId)?MF_CHECKED:0)|(unavailable?MF_GRAYED:0),k+1,name);
  }
 }
 RECT pos;GetWindowRect(fields[id],&pos);
 int choice=TrackPopupMenu(m,TPM_RETURNCMD|TPM_LEFTALIGN,pos.left,pos.bottom,0,window,nullptr);
 DestroyMenu(m);
 if(!choice)return;
 if(id==Profiles)action(choice==1?LoadForm:SaveForm);
 else{
  SendMessage(fields[controlId],CB_SETCURSEL,choice-1,0);
  if(controlId==Mode)action(Mode);
 }
 layout();RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}

// Exercise the real window procedure and asynchronous job lifecycle in a hidden window.
#include "app.cpp"
#include <iostream>
void require(bool ok){if(!ok)throw runtime_error("Desktop check failed");}
void waitUntilIdle(){
 MSG msg;
 while(running&&GetMessage(&msg,nullptr,0,0)>0){
  TranslateMessage(&msg);DispatchMessage(&msg);
 }
}
int main(){
 CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 WNDCLASS wc{};wc.hInstance=GetModuleHandle(nullptr);wc.lpszClassName=L"FlashCopyTest";wc.lpfnWndProc=proc;
 require(RegisterClass(&wc));
 require(CreateWindow(wc.lpszClassName,L"FlashCopy Test",WS_OVERLAPPEDWINDOW,0,0,1010,812,nullptr,nullptr,wc.hInstance,nullptr));
 auto root=fs::temp_directory_path()/("FC-GUI-"+to_string(chrono::steady_clock::now().time_since_epoch().count()));
 require(fs::create_directory(root));
 history=root/"log";
 auto input=root/L"input sample.txt",dst=root/L"target";
 fs::create_directory(dst);
 ofstream(input)<<"test";
 profiles::Form original{{2,2,4,2},input.native(),dst.native()},loaded;
 require(profiles::save(root/"test.fcp",original));
 require(profiles::load(root/"test.fcp",loaded)&&loaded.source==input.native()&&loaded.options==original.options);
 require(!profiles::load(input,loaded));
 set(Source,input.native());set(Dest,dst.native());
 auto click=[](int i){SendMessage(fields[i],BM_CLICK,0,0);};
 click(Preview);waitUntilIdle();
 require(page==Queue&&fs::is_empty(dst)&&get(Details).find(L"Planned writes  1")!=S::npos);
 click(Transfer);click(Start);click(Transfer);click(Start);
 require(pending.size()==1);
 waitUntilIdle();
 require(fs::file_size(dst/input.filename())==4&&live.skipped==1);
 click(History);require(get(Records).find(L"Complete")!=S::npos);
 click(Theme);click(Bench);
 auto result=benchmark(dst.native(),2,control.cancel);
 require(result.find(L"Sequential read")!=S::npos);
 require(distance(fs::directory_iterator(dst),fs::directory_iterator())==1);
 click(Drives);waitUntilIdle();require(!get(Report).empty());
 DestroyWindow(window);
 fs::remove_all(root);CoUninitialize();
 cout<<"Desktop checks passed\n";
}


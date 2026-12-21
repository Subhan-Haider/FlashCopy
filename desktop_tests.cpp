// Exercise the real window procedure and asynchronous job lifecycle in a hidden window.
#include "app.cpp"
#include <iostream>
#define require(ok) do{ if(!(ok))throw runtime_error("Failed at " #ok); }while(false)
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
 require(product::parse(L"0.10.0")>product::parse(L"0.4.0"));
 require(!product::parse(L"1.0.0-beta")&&!product::parse(L"1.5")&&!product::parse(L"1.0.99999"));
 require(product::document(101).find(L"LEGAL REVIEW")!=S::npos);
 require(product::document(102).find(L"GNU GENERAL PUBLIC LICENSE")!=S::npos);
 require(product::document(103).find(L"MinGW")!=S::npos);
 require(product::document(104).find(FC_VERSION_W)!=S::npos);
 auto about=CreateDialog(GetModuleHandle(nullptr),MAKEINTRESOURCE(201),window,product::dialog);
 require(about&&GetDlgItem(about,308));DestroyWindow(about);
 auto licenseDialog=CreateDialogParam(GetModuleHandle(nullptr),MAKEINTRESOURCE(202),window,product::reader,302);
 require(licenseDialog);
 auto textBox=GetDlgItem(licenseDialog,310);
 S licenseText(GetWindowTextLength(textBox)+1,0);
 GetWindowText(textBox,licenseText.data(),int(licenseText.size()));
 require(licenseText.find(product::document(102))!=S::npos);
 DestroyWindow(licenseDialog);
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
 click(Transfer);require(page==Transfer);click(Preview);waitUntilIdle();
 require(page==Queue&&fs::is_empty(dst)&&get(Details).find(L"Planned writes  1")!=S::npos);
 click(Transfer);click(Start);click(Transfer);click(Start);
 require(pending.size()==1);
 waitUntilIdle();
 require(fs::file_size(dst/input.filename())==4&&live.skipped==1);
 click(History);require(get(Records).find(L"Complete")!=S::npos);
 set(Find,L"complete");click(Search);require(!historyRows.empty());
 require(SendMessage(fields[HistoryList],LB_GETCOUNT,0,0)==int(historyRows.size()));
 set(Find,L"no-such-transfer");click(Search);require(historyRows.empty());
 set(Find,L"");click(Search);require(!historyRows.empty());
 click(Cleanup);require(reviewNeedsScan()&&!(GetWindowLong(fields[MediaList],GWL_STYLE)&WS_VISIBLE));
 click(BackPhone);require(page==Phone);
 click(Theme);click(Bench);
 BenchmarkRates rates;
 auto result=benchmark(dst.native(),2,control.cancel,&rates);
 require(rates.write>=0&&rates.read>=0);
 atomic_bool stopTest{true};
 require(benchmark(dst.native(),2,stopTest,&rates)==L"Test cancelled.");
 require(rates.write==-1&&rates.read==-1);
 require(result.find(L"Sequential read")!=S::npos);
 require(distance(fs::directory_iterator(dst),fs::directory_iterator())==1);
 click(Drives);waitUntilIdle();require(!get(Report).empty());
 require(!drives.empty()&&SendMessage(fields[DriveList],LB_GETCOUNT,0,0)==int(drives.size()));
 require(GetWindowLong(fields[DriveList],GWL_STYLE)&WS_VISIBLE);
 auto testDrive=root.root_path().native();
 auto driveType=GetDriveTypeW(testDrive.c_str());
 if(driveType==DRIVE_FIXED||driveType==DRIVE_REMOVABLE)
  require(any_of(drives.begin(),drives.end(),[&](const DriveRow& row){return _wcsicmp(row.root.c_str(),testDrive.c_str())==0;}));
 for(const auto& row:drives)require(!row.capacity.empty()&&row.usedPercent>=-1&&row.usedPercent<=100);
 click(Refresh);waitUntilIdle();
 require(SendMessage(fields[DriveList],LB_GETCOUNT,0,0)==int(drives.size()));
 auto card=root/"camera",backup=root/"backup";fs::create_directory(card);fs::create_directory(backup);
 ofstream(card/"photo.heic")<<"sample";ofstream(card/"clip.mov")<<"motion";
 click(Phone);useFolder(card.native());click(Scan);waitUntilIdle();
 require(catalog&&catalog->items.size()==2);
 click(Cleanup);require(hasMediaRows()&&(GetWindowLong(fields[MediaList],GWL_STYLE)&WS_VISIBLE));
 set(Query,L"no-such-file");filterItems();require(!hasMediaRows());
 set(Query,L"");click(Phone);click(ViewItems);require(visible.size()==2);
 set(Query,L"mov");filterItems();require(visible.size()==1);
 click(SelectAll);require(ListView_GetSelectedCount(fields[MediaList])==1);
 click(Thumbnails);require(thumbs::active());click(Thumbnails);
 // Exercise the phone preview worker with an in-memory 1x1 BMP.
 thumbs::start(fields[MediaList],[](fc::Control&)->mobile::Reader{
  return [](const mobile::Item&,const mobile::Sink& sink){
   char bmp[58]={'B','M',58};
   bmp[10]=54;bmp[14]=40;bmp[18]=1;bmp[22]=1;bmp[26]=1;bmp[28]=24;bmp[55]=127;
   sink({bmp,sizeof bmp});
  };
 });
 mobile::Item photo{L"object-1",L"camera.jpg",58};
 int previewIndex=thumbs::image(photo);
 for(int i=0;!previewIndex&&i<200;i++){
  Sleep(10);thumbs::refresh();previewIndex=thumbs::image(photo);
 }
 thumbs::stop();
 require(previewIndex>0);
 auto batch=make_shared<Import>(*catalog);batch->destination=backup.native();
 launch(6,{},batch);pending.emplace_back(batch);waitUntilIdle();
 require(live.skipped==2&&live.errors==0&&fs::file_size(backup/"photo.heic")==6);
 click(History);require(get(Records).find(L"Backup")!=S::npos);
 click(Tuning);
 SendMessage(fields[Speed],CB_SETCURSEL,6,0);set(Ext,L"txt");set(Cap,L"30");
 fc::Job tuned;require(configureJob(tuned)&&tuned.sha256&&tuned.limitMiB==30&&tuned.extensions==L"txt");
 click(ResetOptions);click(GoBack);
 auto group=root/"group";fs::create_directory(group);
 auto blocked=group/"busy.txt";ofstream(blocked)<<"locked";ofstream(group/"ok.txt")<<"ok";
 auto lock=CreateFileW(blocked.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
 require(lock!=INVALID_HANDLE_VALUE);
 set(Source,group.native());set(Dest,dst.native());click(Start);waitUntilIdle();
 require(live.errors==1&&live.copied==1&&retryJob&&IsWindowEnabled(fields[RetryMissing]));
 CloseHandle(lock);
 ofstream(group/"new.txt")<<"new";
 click(RetryMissing);waitUntilIdle();
 require(live.errors==0&&live.copied==1&&live.files==1&&!fs::exists(dst/"group"/"new.txt"));
 require(exportReport(root/"report.txt")&&fs::file_size(root/"report.txt")>20);
 click(Jobs);click(HoldAll);click(Transfer);click(Start);require(queueHeld&&pending.size()==1&&!running);
 auto queueFilePath=root/"queue.fcq";
 require(queueFile(queueFilePath,true));
 pending.clear();require(queueFile(queueFilePath,false)&&pending.front().held);
 queueList();click(HoldAll);require(!running);
 click(RunNow);waitUntilIdle();
 require(!running&&pending.empty()&&live.copied==1&&live.skipped==2);
 DestroyWindow(window);
 fs::remove_all(root);CoUninitialize();
 cout<<"Desktop checks passed\n";
}

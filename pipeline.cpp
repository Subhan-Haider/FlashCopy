#include "pipeline.h"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <algorithm>
#include <string>

namespace pipeline {
namespace {
using Clock=std::chrono::steady_clock;
struct Slot {
    char* data;
    DWORD bytes=0;
    uint64_t readNs=0;
    bool ready=false;
};
uint64_t elapsed(Clock::time_point start){
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
}
void readBlock(HANDLE source,Slot& slot,DWORD bytes){
    DWORD got=0;
    auto start=Clock::now();
    if(!ReadFile(source,slot.data,bytes,&got,nullptr))
        throw std::wstring(L"Read failed, Windows error ")+std::to_wstring(GetLastError());
    slot.readNs=elapsed(start);
    if(got!=bytes)throw std::wstring(L"Short read during transfer");
    slot.bytes=bytes;
}
void writeBlock(HANDLE destination,const Slot& slot,const Progress& progress){
    DWORD sent=0;
    auto start=Clock::now();
    if(!WriteFile(destination,slot.data,slot.bytes,&sent,nullptr))
        throw std::wstring(L"Write failed, Windows error ")+std::to_wstring(GetLastError());
    auto writeNs=elapsed(start);
    if(sent!=slot.bytes)throw std::wstring(L"Short write during transfer");
    if(progress)progress(sent,slot.readNs,writeNs);
}
}
void copy(HANDLE source,HANDLE destination,uint64_t bytes,Buffers& buffers,
          DWORD blockSize,bool overlap,Gate gate,Progress progress){
    if(!blockSize||blockSize>(16u<<20))throw std::wstring(L"Invalid transfer block size");
    if(gate)gate();
    if(!bytes)return;
    if(buffers.first.size()<blockSize)buffers.first.resize(blockSize);
    if(!overlap||bytes<=blockSize){
        Slot slot{buffers.first.data()};
        for(uint64_t left=bytes;left;left-=slot.bytes){
            if(gate)gate();
            readBlock(source,slot,DWORD(std::min<uint64_t>(left,blockSize)));
            writeBlock(destination,slot,progress);
        }
        return;
    }
    if(buffers.second.size()<blockSize)buffers.second.resize(blockSize);
    Slot slots[]={{buffers.first.data()},{buffers.second.data()}};
    std::mutex guard;
    std::condition_variable cv;
    bool stopping=false;
    std::exception_ptr failure;
    // ready means exclusive ownership by the writer. Neither read nor write
    // holds the queue lock during I/O, and the producer cannot lap the writer.
    std::thread reader([&]{
        try{
            unsigned next=0;
            for(uint64_t left=bytes;left;next^=1){
                auto& slot=slots[next];
                std::unique_lock lock(guard);
                cv.wait(lock,[&]{return stopping||!slot.ready;});
                if(stopping)return;
                lock.unlock();
                readBlock(source,slot,DWORD(std::min<uint64_t>(left,blockSize)));
                left-=slot.bytes;
                lock.lock();
                slot.ready=true;
                lock.unlock();
                cv.notify_one();
            }
        }catch(...){
            {std::lock_guard lock(guard);failure=std::current_exception();}
            cv.notify_one();
        }
    });
    try{
        unsigned next=0;
        for(uint64_t left=bytes;left;next^=1){
            auto& slot=slots[next];
            std::unique_lock lock(guard);
            while(!slot.ready&&!failure)cv.wait(lock);
            if(failure)std::rethrow_exception(failure);
            lock.unlock();
            if(gate)gate();
            writeBlock(destination,slot,progress);
            left-=slot.bytes;
            lock.lock();
            slot.ready=false;
            lock.unlock();
            cv.notify_one();
        }
    }catch(...){
        {std::lock_guard lock(guard);stopping=true;}
        cv.notify_one();
        reader.join();
        throw;
    }
    reader.join();
}
}

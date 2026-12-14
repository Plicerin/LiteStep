#pragma once
#include "../nCore/FileSystemLoader.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <deque>
#include <memory>
#include <Thumbcache.h>
#include <CommonControls.h>
#include <shellapi.h>
#include "icon-folder-binding.hpp"
#include "icon-thumbnail-loader.inc"
#include "icon-image-cache.hpp"

// Keep STL containers on this side of the original nCore binary boundary.
// Transfer the folder identity, then bind a worker-local shell object so icon
// handlers never need to cross apartments. UI polling owns all tile updates.
class IconFolderLoader {
public:
  struct Batch {
    bool initial=false;
    LoadFolderResponse response;
    ~Batch() { for(auto& item:response.items) {
      CoTaskMemFree(item.id);
      if(item.thumbnail.type==LoadThumbnailResponse::Type::HBITMAP)DeleteObject(item.thumbnail.thumbnail.bitmap);
      else DestroyIcon(item.thumbnail.thumbnail.icon);
    } }
  };
private:
  std::thread worker;
  std::mutex mutex;
  std::condition_variable wake;
  std::atomic<bool> stop{false};
  std::atomic<bool> invalidateImages{false};
  IconImageCache images;
  std::deque<PITEMID_CHILD> jobs;
  std::deque<std::unique_ptr<Batch>> completed;
public:
  void InvalidateImages(){invalidateImages=true;}
  ~IconFolderLoader(){Stop();}
  void Stop(){
    stop=true;wake.notify_all();
    if(worker.joinable()){
      // Shell extensions may still call back into the UI STA during shutdown.
      HANDLE thread=worker.native_handle();DWORD index=0;
      CoWaitForMultipleHandles(COWAIT_DISPATCH_CALLS,INFINITE,1,&thread,&index);
      worker.join();
    }
    for(auto id:jobs)CoTaskMemFree(id);jobs.clear();completed.clear();
  }
  void Start(IShellFolder2* folder,UINT size,const StringKeyedSets<std::wstring>::UnorderedSet& hidden){
    Stop();stop=false;
    PIDLIST_ABSOLUTE id=nullptr;
    if(FAILED(SHGetIDListFromObject(folder,&id))||!id)return;
    std::shared_ptr<void> identity(static_cast<void*>(id),CoTaskMemFree);
    worker=std::thread([this,identity,size,hidden]{
      HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
      IShellFolder2* shell=nullptr;
      HRESULT bound=SUCCEEDED(init)?BindIconWorkerFolder(static_cast<PCIDLIST_ABSOLUTE>(identity.get()),&shell):init;
      if(SUCCEEDED(bound)){
        unsigned reused=0;
        auto append=[&](Batch& batch,PITEMID_CHILD id){
          if(invalidateImages.exchange(false))images.clear();
          LoadItemResponse item={};item.id=id;LPCITEMIDLIST child=id;
          if(images.load(item.thumbnail,size,shell,&child))++reused;
          batch.response.items.push_back(item);
        };
        std::unique_ptr<Batch> initial(new Batch);initial->initial=true;
        IEnumIDList* items=nullptr;
        if(SUCCEEDED(shell->EnumObjects(nullptr,SHCONTF_FOLDERS|SHCONTF_NONFOLDERS,&items))&&items){
          PITEMID_CHILD id=nullptr;
          while(!stop&&items->Next(1,&id,nullptr)==S_OK){
            STRRET value={};wchar_t name[32768]={};
            if(SUCCEEDED(shell->GetDisplayNameOf(id,SHGDN_FORPARSING,&value))&&SUCCEEDED(StrRetToBufW(&value,id,name,_countof(name)))&&!hidden.count(name))append(*initial,id);
            else CoTaskMemFree(id);
          }
          items->Release();
        }
        printf("nIcon folder enumeration: items=%zu cached=%u\n",initial->response.items.size(),reused);
        {std::lock_guard<std::mutex> lock(mutex);completed.push_back(std::move(initial));}
        while(!stop){
          PITEMID_CHILD id=nullptr;
          {std::unique_lock<std::mutex> lock(mutex);wake.wait(lock,[this]{return stop||!jobs.empty();});if(stop)break;id=jobs.front();jobs.pop_front();}
          std::unique_ptr<Batch> batch(new Batch);append(*batch,id);
          {std::lock_guard<std::mutex> lock(mutex);completed.push_back(std::move(batch));}
        }
        shell->Release();
      }
      if(SUCCEEDED(init))CoUninitialize();
    });
  }
  void Add(PITEMID_CHILD id){std::lock_guard<std::mutex> lock(mutex);jobs.push_back(id);wake.notify_one();}
  std::unique_ptr<Batch> Take(){
    std::lock_guard<std::mutex> lock(mutex);if(completed.empty())return {};
    auto batch=std::move(completed.front());completed.pop_front();return batch;
  }
};

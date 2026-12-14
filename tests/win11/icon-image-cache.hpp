#pragma once
#include <list>
// Owned by the folder worker. Keep independent GDI handles; a tile batch
// releases its own copy when it has uploaded the image to its render target.
class IconImageCache {
    struct Entry {
        std::wstring path;
        UINT size;
        WIN32_FILE_ATTRIBUTE_DATA version;
        ULONGLONG created;
        LoadThumbnailResponse image{};
        ~Entry(){
            if(image.type==LoadThumbnailResponse::Type::HBITMAP)DeleteObject(image.thumbnail.bitmap);
            else DestroyIcon(image.thumbnail.icon);
        }
    };
    std::list<Entry> recent;
    static bool clone(const LoadThumbnailResponse& source,LoadThumbnailResponse& dest){
        dest=source;
        if(source.type==LoadThumbnailResponse::Type::HBITMAP){
            dest.thumbnail.bitmap=static_cast<HBITMAP>(CopyImage(source.thumbnail.bitmap,IMAGE_BITMAP,0,0,LR_CREATEDIBSECTION));
            return dest.thumbnail.bitmap!=nullptr;
        }
        dest.thumbnail.icon=CopyIcon(source.thumbnail.icon);
        return dest.thumbnail.icon!=nullptr;
    }
public:
    void clear(){recent.clear();}
    bool load(LoadThumbnailResponse& result,UINT size,IShellFolder2* folder,LPCITEMIDLIST* item){
        STRRET display{};
        wchar_t path[32768]={};
        WIN32_FILE_ATTRIBUTE_DATA version{};
        const bool regular=SUCCEEDED(folder->GetDisplayNameOf(*item,SHGDN_FORPARSING,&display))
            &&SUCCEEDED(StrRetToBufW(&display,*item,path,_countof(path)))&&!PathIsRelativeW(path)
            &&GetFileAttributesExW(path,GetFileExInfoStandard,&version)
            &&!(version.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY);
        if(regular){
            for(auto it=recent.begin();it!=recent.end();++it){
                if(it->size!=size||_wcsicmp(it->path.c_str(),path))continue;
                if(!CompareFileTime(&it->version.ftLastWriteTime,&version.ftLastWriteTime)
                    &&it->version.nFileSizeLow==version.nFileSizeLow&&it->version.nFileSizeHigh==version.nFileSizeHigh
                    &&GetTickCount64()-it->created<300000&&clone(it->image,result)){
                    recent.splice(recent.begin(),recent,it);return true;
                }
                recent.erase(it);break;
            }
        }
        LoadThumbnail(result,size,folder,item);
        if(!regular||!result.thumbnail.icon||result.size.width>256||result.size.height>256)return false;
        recent.emplace_front();
        auto& slot=recent.front();
        if(!clone(result,slot.image)){recent.pop_front();return false;}
        slot.path=path;slot.size=size;slot.version=version;slot.created=GetTickCount64();
        if(recent.size()>96)recent.pop_back();
        return false;
    }
};

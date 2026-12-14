#pragma once
#include <windows.h>
#include <vector>
#include <algorithm>

// Keep usable positions first, then relocate only colliding/out-of-bounds tiles.
// Return in the original item order. A transient tiny surface leaves them alone.
inline std::vector<POINT> FitIconLayout(const std::vector<POINT>& original,
    int width,int height,int tileWidth,int tileHeight) {
    auto result=original;
    if(tileWidth<=0||tileHeight<=0||width<tileWidth||height<tileHeight)return result;
    std::vector<bool> placed(original.size(),false);
    auto free=[&](POINT p){
        RECT a={p.x,p.y,p.x+tileWidth,p.y+tileHeight};
        for(size_t i=0;i<result.size();++i)if(placed[i]){
            RECT b={result[i].x,result[i].y,result[i].x+tileWidth,result[i].y+tileHeight},overlap;
            if(IntersectRect(&overlap,&a,&b))return false;
        }
        return true;
    };
    for(size_t i=0;i<result.size();++i){
        auto p=result[i];
        if(p.x>=0&&p.y>=0&&p.x+tileWidth<=width&&p.y+tileHeight<=height&&free(p))placed[i]=true;
    }
    for(size_t i=0;i<result.size();++i)if(!placed[i]){
        POINT p={(std::max)(0L,(std::min)(original[i].x,LONG(width-tileWidth))),
                 (std::max)(0L,(std::min)(original[i].y,LONG(height-tileHeight)))};
        if(!free(p)){
            bool found=false;
            for(int x=0;x+tileWidth<=width&&!found;x+=tileWidth)
                for(int y=0;y+tileHeight<=height;y+=tileHeight)
                    if(free({x,y})){p={x,y};found=true;break;}
        }
        result[i]=p;placed[i]=true;
    }
    return result;
}

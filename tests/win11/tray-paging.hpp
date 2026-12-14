#pragma once
#include <algorithm>
struct TrayPage {
    int slots,perPage,pages,page,first,count;
    bool overflow;
    TrayPage(int icons,int columns,int rows,int requested){
        slots=(std::max)(2,columns*rows);overflow=icons>slots;
        perPage=overflow?slots-1:slots;pages=(std::max)(1,(icons+perPage-1)/perPage);
        page=(std::max)(0,(std::min)(requested,pages-1));first=page*perPage;
        count=(std::max)(0,(std::min)(perPage,icons-first));
    }
};

#pragma once
#include <windows.h>
namespace SessionMinimizedWindows {
inline bool readMetrics(MINIMIZEDMETRICS& metrics) {
    metrics.cbSize=sizeof(metrics);
    return SystemParametersInfoW(SPI_GETMINIMIZEDMETRICS,sizeof(metrics),&metrics,0)!=FALSE;
}
inline bool writeMetrics(MINIMIZEDMETRICS metrics) {
    // Apply to this session only; never persist a shell experiment in the registry.
    return SystemParametersInfoW(SPI_SETMINIMIZEDMETRICS,sizeof(metrics),&metrics,0)!=FALSE;
}
class Manager {
    using Read=bool(*)(MINIMIZEDMETRICS&);using Write=bool(*)(MINIMIZEDMETRICS);
    Read read;Write write;bool captured=false;int originalHide=0;
    bool setHide(int hide) {
        MINIMIZEDMETRICS current={};if(!read(current))return false;
        int desired=(current.iArrange&~ARW_HIDE)|hide;
        if(current.iArrange==desired)return true;
        current.iArrange=desired;return write(current);
    }
public:
    Manager(Read reader=readMetrics,Write writer=writeMetrics):read(reader),write(writer){}
    bool capture() {
        if(captured)return true;
        MINIMIZEDMETRICS current={};if(!read(current))return false;
        originalHide=current.iArrange&ARW_HIDE;captured=true;return true;
    }
    bool enable(){return captured&&setHide(ARW_HIDE);}
    bool restore() {
        if(!captured)return true;
        // Also used by the independent watchdog, which captures before the
        // controller enables hiding. Preserve unrelated metrics changed meanwhile.
        if(!setHide(originalHide))return false;
        captured=false;return true;
    }
};
}

#pragma once
#include "theme.hpp"
// Compatibility fixture only. Managed distribution adapters MUST load a data
// file. Keep old standalone previews/reference tests independent of packaging.
#ifndef SLATE_MANAGED
namespace DecorationTheme {
inline bool legacyTheme=[](){current.name="Legacy fixture";current.title=RGB(32,42,53);current.selectedTab=RGB(52,73,94);current.hoverTab=RGB(42,56,71);current.highlight=RGB(255,255,255);current.shadow=RGB(0,0,0);current.inactive=RGB(31,41,53);current.hover=RGB(245,250,255);current.disabledInk=RGB(133,146,156);current.face[0]=RGB(69,88,109);current.face[1]=RGB(49,89,123);current.face[2]=RGB(184,158,99);current.ink[0]=current.ink[1]=RGB(241,247,252);current.ink[2]=RGB(25,39,49);return true;}();
}
#endif

// SPDX-License-Identifier: MIT
#pragma once
#include "../core/cpu_timing.hpp"
#include <Windows.h>
#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

namespace wuwa::background_cursor {
// USER32 forwards its public cursor functions through these imports. Keeping
// the public entry points intact also preserves ReShade's input hooks.
inline std::atomic<bool> enabled=false;
inline std::mutex mutex;
inline decltype(&::ClipCursor) original_clip=nullptr;
inline decltype(&::SetCursorPos) original_move=nullptr;
inline decltype(&::SetForegroundWindow) original_foreground=nullptr;
inline decltype(&::SetWindowPos) original_position=nullptr;
inline decltype(&::ShowWindow) original_show=nullptr;
inline decltype(&::SendInput) original_input=nullptr;

inline bool Background(){
  cpu_timing::Scope timing(cpu_timing::Feature::Input);
  DWORD pid=0;
  GetWindowThreadProcessId(GetForegroundWindow(),&pid);
  return pid!=GetCurrentProcessId();
}
inline bool CursorOutsideGame(){
  if(Background())return true;
  POINT point{};
  if(!GetPhysicalCursorPos(&point))return false;
  DWORD owner=0;
  GetWindowThreadProcessId(WindowFromPhysicalPoint(point),&owner);
  return owner!=GetCurrentProcessId();
}
inline BOOL WINAPI Clip(const RECT* rect){
  if(rect && enabled.load(std::memory_order_relaxed) && CursorOutsideGame())return TRUE;
  return original_clip(rect);
}
inline BOOL WINAPI Move(int x,int y){
  if(enabled.load(std::memory_order_relaxed) && CursorOutsideGame())return TRUE;
  return original_move(x,y);
}

inline UINT WINAPI Input(UINT count,INPUT* inputs,int size){
  constexpr DWORD buttons=MOUSEEVENTF_LEFTDOWN|MOUSEEVENTF_LEFTUP;
  if(!enabled.load(std::memory_order_relaxed) || !inputs || size!=sizeof(INPUT))
    return original_input(count,inputs,size);
  UINT first=0;
  while(first<count && (inputs[first].type!=INPUT_MOUSE || !(inputs[first].mi.dwFlags&buttons)))++first;
  if(first==count || !CursorOutsideGame())return original_input(count,inputs,size);
  // A plain click, including a down/up pair, requires no allocation.
  std::vector<INPUT> pass;
  for(UINT i=0;i<count;++i){
    INPUT event=inputs[i];
    if(event.type==INPUT_MOUSE && (event.mi.dwFlags&buttons)){
      event.mi.dwFlags &= ~buttons;
      if(!(event.mi.dwFlags & ~(MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK|MOUSEEVENTF_MOVE_NOCOALESCE)))continue;
    }
    pass.push_back(event);
  }
  if(pass.empty())return count;
  const auto sent=original_input(static_cast<UINT>(pass.size()),pass.data(),size);
  return sent==pass.size()?count:sent;
}

// Only filter activation requested from this process for one of its own windows.
// Windows and other processes can still activate the game via Alt-Tab or the taskbar.
inline bool ProtectFocus(HWND target){
  if(!enabled.load(std::memory_order_relaxed) || !target || !Background())return false;
  DWORD owner=0;
  GetWindowThreadProcessId(target,&owner);
  return owner==GetCurrentProcessId() && !(GetWindowLongPtrW(target,GWL_STYLE)&WS_CHILD);
}
inline BOOL WINAPI Foreground(HWND target){
  return ProtectFocus(target)?FALSE:original_foreground(target);
}
inline BOOL WINAPI Position(HWND target,HWND after,int x,int y,int w,int h,UINT flags){
  if(!(flags&SWP_NOACTIVATE) && ProtectFocus(target))flags|=SWP_NOACTIVATE;
  return original_position(target,after,x,y,w,h,flags);
}
inline BOOL WINAPI Show(HWND target,int command){
  if((command==SW_SHOW || command==SW_SHOWNORMAL) && ProtectFocus(target))
    command=command==SW_SHOW?SW_SHOWNA:SW_SHOWNOACTIVATE;
  return original_show(target,command);
}

struct CursorImport {
  const char* name;
  void* filter;
  void** slot=nullptr;
  void* original=nullptr;
};
inline CursorImport imports[]={
  {"NtUserClipCursor",reinterpret_cast<void*>(&Clip)},
  {"NtUserSetCursorPos",reinterpret_cast<void*>(&Move)},
  {"NtUserSetForegroundWindow",reinterpret_cast<void*>(&Foreground)},
  {"NtUserSetWindowPos",reinterpret_cast<void*>(&Position)},
  {"NtUserShowWindow",reinterpret_cast<void*>(&Show)},
  {"NtUserSendInput",reinterpret_cast<void*>(&Input)}
};
inline bool Bind(){
  auto* base=reinterpret_cast<BYTE*>(GetModuleHandleW(L"user32.dll"));
  const auto native=GetModuleHandleW(L"win32u.dll");
  if(!base || !native)return false;
  const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
  const auto directory=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  if(!directory.VirtualAddress)return false;
  const auto* descriptors=reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base+directory.VirtualAddress);
  for(size_t i=0;i<directory.Size/sizeof(*descriptors) && descriptors[i].Name;++i){
    if(_stricmp(reinterpret_cast<const char*>(base+descriptors[i].Name),"win32u.dll") || !descriptors[i].OriginalFirstThunk)continue;
    auto* names=reinterpret_cast<const IMAGE_THUNK_DATA64*>(base+descriptors[i].OriginalFirstThunk);
    auto** slots=reinterpret_cast<void**>(base+descriptors[i].FirstThunk);
    for(size_t j=0;names[j].u1.AddressOfData;++j){
      if(IMAGE_SNAP_BY_ORDINAL64(names[j].u1.Ordinal))continue;
      const auto* name=reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base+names[j].u1.AddressOfData)->Name;
      for(auto& entry:imports)if(!std::strcmp(name,entry.name))entry.slot=slots+j;
    }
    break;
  }
  for(auto& entry:imports){
    entry.original=reinterpret_cast<void*>(GetProcAddress(native,entry.name));
    if(!entry.slot || !entry.original)return false;
  }
  original_clip=reinterpret_cast<decltype(original_clip)>(imports[0].original);
  original_move=reinterpret_cast<decltype(original_move)>(imports[1].original);
  original_foreground=reinterpret_cast<decltype(original_foreground)>(imports[2].original);
  original_position=reinterpret_cast<decltype(original_position)>(imports[3].original);
  original_show=reinterpret_cast<decltype(original_show)>(imports[4].original);
  original_input=reinterpret_cast<decltype(original_input)>(imports[5].original);
  return true;
}

inline bool Swap(void** slot,void* from,void* to){
  if(*slot==to)return true;
  DWORD protection=0;
  if(*slot!=from || !VirtualProtect(slot,sizeof(*slot),PAGE_READWRITE,&protection))return false;
  const auto previous=InterlockedCompareExchangePointer(slot,to,from);
  DWORD unused=0;
  VirtualProtect(slot,sizeof(*slot),protection,&unused);
  return previous==from;
}

inline bool Set(bool on){
  const std::lock_guard lock(mutex);
  if(!on){
    enabled.store(false);
    for(auto& entry:imports)if(entry.slot && *entry.slot==entry.filter)Swap(entry.slot,entry.filter,entry.original);
    return true;
  }
  if(enabled.load())return true;
  if(!original_show && !Bind())return false;
  HMODULE pinned=nullptr;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
      reinterpret_cast<LPCWSTR>(&Clip),&pinned))return false;
  for(auto& entry:imports)if(!Swap(entry.slot,entry.original,entry.filter)){
    for(auto& installed:imports)if(*installed.slot==installed.filter)Swap(installed.slot,installed.filter,installed.original);
    return false;
  }
  enabled.store(true);
  return true;
}
}

#define NOMINMAX
#include <Windows.h>
#include <array>
#include <atomic>
#include <cassert>
#include <cstring>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include "../../camera/camera_tool_aim_math.hpp"
#include "../../ui/tool_reticle.hpp"
using namespace endfield::camera;
using Il2CppMethod = void*;
struct MethodInfo {};
namespace reshade::log {enum class level {info};}
void Log(reshade::log::level, const char*) {}
struct Values { bool isometric = true, first_person = false; } values;
Values ReadValues() { return values; }
int camera, tool, system_object, ability_object, transform;
bool context = true, cursor_shown = true, hit_found = true, fail = false;
int frame = 10, native_calls = 0;
std::wstring_view action_id=L"water_drone_attack_start";
bool pointer_ui=false, seen_cursor=false;
const wchar_t* string_chars(void*) {return action_id.data();}
int string_length(void*) {return static_cast<int>(action_id.size());}
Vec3 mouse{750, 500, 0}, target{4, 0, 8}, source{0, 1, 0};
ToolAimRay observed{}, returned{};
const ToolAimRay native_ray{{9,9,9},{0,1,0}};
ToolAimRect rect{0,0,1000,1000};
std::array<unsigned char, 32> throw_info{};
std::atomic_bool cleanup_requested = false;
void* Context(const Values&) { return context ? &camera : nullptr; }
void* gc_target(unsigned) { return &camera; }
void* object_unbox(void* p) { return p; }
void* FindImage(const char*) { return nullptr; }
void* class_from_name(void*,const char*,const char*) { return nullptr; }
void* FindUniqueMethod(void*,const char*,int) { return nullptr; }
void* class_get_field_from_name(void*,const char*) { return nullptr; }
size_t field_get_offset(void*) { return 0; }
void* NativePointer(void* p) { return p; }
bool throwing=false, spraying=false, archery_active=false, cursor_request_state=false;
int cursor_requests=0;
bool using_special=false, temporary=true;
void static_get(void*,void* out) {*static_cast<void**>(out)=&system_object;}
template<class T> bool ResolveExport(HMODULE,const char*,T*) { return false; }
template<class T> T Read(const void* p,size_t offset) { T v;std::memcpy(&v,static_cast<const char*>(p)+offset,sizeof(v));return v; }
namespace compatibility { bool ExecutableTarget(HMODULE,void*) { return true; } }
namespace isometric_input {
std::atomic_bool allowed=true; std::atomic_int modifiers=1024;
bool actions_resolved=true;
void* binding_action_field=nullptr;
void* field_object(void*,void*) {return &tool;}
}
namespace freecam { std::atomic_bool requested=false,active=false; }
namespace motion {
unsigned camera_root=1;
bool rendered_view_valid=true,isometric_capture=true;
int captured_frame=10;
void* frame_number=reinterpret_cast<void*>(1);
FreeCameraView rendered_view{{0,20,0},AxisAngle({1,0,0},90)};
}
namespace movement {
struct Root { void* p=nullptr;explicit Root(void* v=nullptr):p(v){}void* Get()const{return p;} };
void* new_string(const char*) {return &tool;}
void* component_transform=reinterpret_cast<void*>(2);
void* world_rotation=reinterpret_cast<void*>(3);
void* Call(void* method,void* =nullptr,void** args=nullptr) {
 if(fail)throw std::runtime_error("scene lost");
 if(method==reinterpret_cast<void*>(18)){cursor_request_state=*static_cast<bool*>(args[1]);++cursor_requests;return nullptr;}
 if(method==reinterpret_cast<void*>(8))return &mouse;
 if(method==reinterpret_cast<void*>(10))return throw_info.data();
 return &transform;
}
template<class T>T Value(void* method,void*,void** args=nullptr) {
 if(fail)throw std::runtime_error("scene lost");
 if constexpr(std::is_same_v<T,int>)return frame;
 else if constexpr(std::is_same_v<T,Quat>)return motion::rendered_view.rotation;
 else if constexpr(std::is_same_v<T,ToolAimRect>)return rect;
 else if constexpr(std::is_same_v<T,Vec3>)return source;
 else if constexpr(std::is_same_v<T,float>)return method==reinterpret_cast<void*>(5)?90.f:1.f;
 else if constexpr(std::is_same_v<T,bool>) {
  if(method==reinterpret_cast<void*>(20))return using_special;
  if(method==reinterpret_cast<void*>(21))return temporary;
  if(method==reinterpret_cast<void*>(15))return throwing;
  if(method==reinterpret_cast<void*>(16))return spraying;
  if(method==reinterpret_cast<void*>(17))return archery_active;
  if(method==reinterpret_cast<void*>(7))return false;
  if(method==reinterpret_cast<void*>(9))return cursor_shown;
  if(method==reinterpret_cast<void*>(14))return pointer_ui;
  observed={*static_cast<Vec3*>(args[0]),*static_cast<Vec3*>(args[1])};
  if(hit_found)std::memcpy(args[2],&target,sizeof(target));
  return hit_found;
 }
}
}
#include "../../camera/camera_tool_state.hpp"
#include "../../camera/camera_tool_aim.hpp"
bool Close(Vec3 a,Vec3 b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<.0001f;}
void ReadRay() { Vec3 pixel{500,500,0};tool_aim::HookedScreenRay(&returned,&camera,&pixel,nullptr); }
int main() {
  static int native_guard = 0, enabled_guard = 0;
  tool_aim::distance_guard = [](void*, MethodInfo*) { ++native_guard; };
  tool_aim::toggle_shoot = [](void*, bool enabled, MethodInfo*) { assert(enabled); ++enabled_guard; };
  tool_aim::HookedDistanceGuard(&tool, nullptr); // Isometric retains native test.
  assert(native_guard == 1 && enabled_guard == 0);
  values = {false, true}; motion::isometric_capture = false;
  tool_aim::HookedDistanceGuard(&tool, nullptr);
  assert(native_guard == 1 && enabled_guard == 1);
  cleanup_requested = true;
  tool_aim::HookedDistanceGuard(&tool, nullptr);
  cleanup_requested = false; context = false;
  tool_aim::HookedDistanceGuard(&tool, nullptr);
  context = true; values = {false, false};
  tool_aim::HookedDistanceGuard(&tool, nullptr);
  assert(native_guard == 4 && enabled_guard == 1);
  values = {true, false}; motion::isometric_capture = true;

 tool_state::resolved=true;tool_state::special_resolved=true;
 tool_state::using_tool=reinterpret_cast<void*>(20);tool_state::is_special=reinterpret_cast<void*>(21);
 tool_state::using_field=reinterpret_cast<void*>(22);tool_state::using_value=4;
 tool_state::field_get=[](void*,void* field,void* out){
   if(field==reinterpret_cast<void*>(22)){*static_cast<bool*>(out)=true;int id=7;std::memcpy(static_cast<char*>(out)+4,&id,4);}
   else *static_cast<void**>(out)=&system_object;
 };
 tool_state::throwing=reinterpret_cast<void*>(15);tool_state::spraying=reinterpret_cast<void*>(16);
 tool_state::cursor_request=reinterpret_cast<void*>(18);
 tool_state::Update(true);assert(!tool_state::cursor_owned);
 throwing=true;tool_state::Update(true,false);assert(!tool_state::cursor_owned);
 tool_state::Update(true);assert(tool_state::cursor_owned&&cursor_request_state);
 tool_state::Update(true);assert(cursor_requests==1);
 throwing=false;spraying=true;tool_state::Update(true);assert(cursor_requests==1);
 using_special=true;tool_state::Update(true);assert(tool_state::special_active&&!tool_state::cursor_owned&&!cursor_request_state);
 using_special=false;tool_state::Update(true);assert(tool_state::cursor_owned);
 isometric_input::allowed=false;tool_state::Update(true);assert(!tool_state::cursor_owned);
 isometric_input::allowed=true;tool_state::Update(true);assert(tool_state::cursor_owned);
 tool_state::Update(false);assert(!tool_state::cursor_owned&&!cursor_request_state);
 spraying=false;
 using_special=true;tool_state::Update(true);assert(tool_state::special_active&&!tool_state::cursor_owned);
 temporary=false;tool_state::Update(true);assert(!tool_state::special_active);
 temporary=true;using_special=false;tool_state::Update(true);assert(!tool_state::special_active);
 ToolAimRay ray{};
 for(float pitch:{55.f,90.f})for(float yaw:{-135.f,0.f,90.f}) {
  FreeCameraView view{{0,20,0},AxisAngle({0,1,0},yaw)*AxisAngle({1,0,0},pitch)};
  assert(ToolScreenRay(view,rect,60,2,{500,500,0},&ray));
  assert(Close(ray.direction,Rotate(view.rotation,{0,0,1})));
  assert(ToolScreenRay(view,rect,60,2,{750,500,0},&ray));
  assert(std::abs(std::hypot(ray.direction.x,ray.direction.y,ray.direction.z)-1)<.0001f);
 }
 assert(!ToolScreenRay(motion::rendered_view,rect,0,1,mouse,&ray));
 assert(!ToolScreenRay(motion::rendered_view,rect,60,1,{-1,500,0},&ray));
 assert(!ToolRayToTarget(source,source,&ray));
 assert(!ToolRayToTarget(source,{NAN,0,0},&ray));
 tool_aim::resolved=true;
 tool_aim::native_cursor_visible=[](MethodInfo*){return true;};
 tool_aim::pixel_rect=reinterpret_cast<void*>(4);tool_aim::field_of_view=reinterpret_cast<void*>(5);
 tool_aim::aspect=reinterpret_cast<void*>(6);tool_aim::orthographic=reinterpret_cast<void*>(7);
 tool_aim::mouse_position=reinterpret_cast<void*>(8);tool_aim::cursor_visible=reinterpret_cast<void*>(9);
 tool_aim::throw_data=reinterpret_cast<void*>(10);tool_aim::node_position=reinterpret_cast<void*>(11);
 tool_aim::drone_start=reinterpret_cast<void*>(12);tool_aim::raycast=reinterpret_cast<void*>(13);
 tool_aim::mouse_size=12;tool_aim::throw_offset=4;
 tool_aim::field_get=[](void*,void*,void* out){*static_cast<void**>(out)=&ability_object;};
 tool_aim::screen_ray=[](ToolAimRay* out,void*,const Vec3*,MethodInfo*) {++native_calls;*out=native_ray;return out;};
 tool_aim::update={[](void*,MethodInfo*){ReadRay();},[](void*,MethodInfo*){ReadRay();}};
 ReadRay();assert(Close(returned.origin,native_ray.origin));
 tool_aim::HookedUpdate<0>(&tool,nullptr);
 assert(Close(returned.origin,source));assert(Close(observed.origin,motion::rendered_view.position));
 assert(std::abs(observed.direction.x)>.1f);assert(tool_aim::owner==nullptr&&tool_aim::kind==-1);
 ToolRayToTarget(source,target,&ray);assert(Close(returned.direction,ray.direction));
 isometric_input::modifiers=0;tool_aim::HookedUpdate<0>(&tool,nullptr);assert(Close(returned.origin,native_ray.origin));
 tool_state::cursor_owned=true;tool_aim::HookedUpdate<0>(&tool,nullptr);assert(Close(returned.origin,source));
 tool_state::cursor_owned=false;
 isometric_input::modifiers=1024;cursor_shown=false;tool_aim::HookedUpdate<1>(&tool,nullptr);assert(Close(returned.origin,native_ray.origin));cursor_shown=true;
 values={false,true};motion::isometric_capture=false;motion::rendered_view={{0,1,0},{0,0,0,1}};
 tool_aim::HookedUpdate<0>(&tool,nullptr);assert(Close(returned.origin,native_ray.origin)); // FP bombs untouched.
 tool_aim::HookedUpdate<1>(&tool,nullptr);assert(Close(returned.origin,source));assert(Close(returned.direction,{0,0,1}));
 source={2,2,1};
 tool_aim::HookedUpdate<1>(&tool,nullptr);
 assert(Close(returned.origin,{0,1,1})&&Close(returned.direction,{0,0,1}));
 source={0,1,0};tool_aim::HookedUpdate<1>(&tool,nullptr);
 // Camera distance does not reduce the native spray range.
 assert(Close(returned.origin,source));
 // The tool camera wrapper can differ from the rendered output camera.
 tool_aim::owner=&tool;tool_aim::kind=1;
 tool_aim::HookedScreenRay(&returned,&ability_object,&mouse,nullptr);
 assert(Close(returned.origin,source));tool_aim::owner=nullptr;tool_aim::kind=-1;
 hit_found=false;tool_aim::HookedUpdate<1>(&tool,nullptr);assert(Close(returned.direction,{0,0,1}));hit_found=true;
 for(int blocked=0;blocked<7;++blocked){
  context=blocked!=0;isometric_input::allowed=blocked!=1;cleanup_requested=blocked==2;
  freecam::active=blocked==3;frame=blocked==4?14:10;fail=blocked==5;motion::rendered_view_valid=blocked!=6;
  tool_aim::HookedUpdate<1>(&tool,nullptr);assert(Close(returned.origin,native_ray.origin));
 }
 context=true;isometric_input::allowed=true;cleanup_requested=false;freecam::active=false;frame=10;fail=false;
 values={true,false};motion::isometric_capture=true;motion::rendered_view_valid=true;
 tool_aim::cursor_aim_stamp[1].store(GetTickCount64());
 auto dispatch=[](void*,bool repeat,bool delay,MethodInfo*){assert(!repeat && delay);seen_cursor=tool_aim::HookedCursorVisible(nullptr);return true;};
 assert(tool_aim::DispatchInput(&tool,false,true,nullptr,dispatch));assert(!seen_cursor && !tool_aim::tool_input);
 assert(tool_aim::HookedCursorVisible(nullptr)); // Only the callback query is overridden.
 action_id=L"battle_throw_mode_throw_show_only";tool_aim::cursor_aim_stamp[0]=GetTickCount64();
 assert(tool_aim::DispatchInput(&tool,false,true,nullptr,dispatch));assert(!seen_cursor);
 action_id=L"water_drone_attack_start";
 pointer_ui=true;assert(tool_aim::DispatchInput(&tool,false,true,nullptr,dispatch));assert(!seen_cursor);pointer_ui=false;
 action_id=L"battle_attack_start";assert(tool_aim::DispatchInput(&tool,false,true,nullptr,dispatch));assert(seen_cursor);
 action_id=L"water_drone_attack_start";tool_aim::cursor_aim_stamp[1]=0;
 assert(tool_aim::DispatchInput(&tool,false,true,nullptr,dispatch));assert(seen_cursor);
 tool_aim::update[1]=[](void*,MethodInfo*){throw std::runtime_error("native failure");};
 try{tool_aim::HookedUpdate<1>(&tool,nullptr);assert(false);}catch(const std::runtime_error&){}
 assert(tool_aim::owner==nullptr&&tool_aim::kind==-1);
}

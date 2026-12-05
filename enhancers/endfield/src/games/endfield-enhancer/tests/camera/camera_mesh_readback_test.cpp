#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <type_traits>
#include <initializer_list>
using Il2CppMethod = void*;
namespace reshade::log { enum class level { warning, info }; }
void Log(reshade::log::level, const char*) {}
namespace compatibility { bool ExecutableTarget(HMODULE, void*) { return true; } }
template<class T> bool ResolveExport(HMODULE, const char*, T*) { return false; }
void* class_from_name(void*, const char*, const char*) { return nullptr; }
void* class_get_field_from_name(void*, const char*) { return nullptr; }
size_t field_get_offset(void*) { return 0; }
void* FindImage(const char*) { return nullptr; }
void* FindMethod(void*, const char*, const char*, const char*, int) { return nullptr; }
void* resolve(const char*) { return nullptr; }
struct Buffer { int count, stride, offset; uint8_t data[256]; } source, staging;
static uint8_t array[160];
static void* roots[4]{};
static int disposed = 0, copies = 0, reads = 0, failure = 0;
uint32_t gc_new(void* p, bool) { for(uint32_t i=1;i<4;++i)if(!roots[i]){roots[i]=p;return i;} return 0; }
void* gc_target(uint32_t root) { return roots[root]; }
void gc_free(uint32_t root) { assert(roots[root]); roots[root]=nullptr; }
void* Invoke(void*, void* p) { assert(p==&source || p==&staging); ++disposed; return nullptr; }
void* runtime_invoke(void*, void* p, void** args, void** exception) {
  assert(p==&staging && *static_cast<int*>(args[0])==8);
  staging.count=*static_cast<int*>(args[1]); staging.stride=*static_cast<int*>(args[2]);
  if(failure==1)*exception=&source;
  return nullptr;
}
#include "../../camera/mesh/camera_mesh_api.hpp"
void* Vertex(void*,int stream) { assert(stream==0); return &source; }
void* Index(void*) { return &source; }
void* NewObject(void*) { return &staging; }
void* NewArray(void*,uintptr_t bytes) { assert(bytes<=128); return array; }
int Target(void* p) { return p==&source ? (failure==4 ? 1 : 4) : (failure==5 ? 0 : 8); }
int Offset(void* p) { return static_cast<Buffer*>(p)->offset; }
int Count(void* p) { return static_cast<Buffer*>(p)->count; }
int Stride(void* p) { return static_cast<Buffer*>(p)->stride; }
void Copy(void* a,int source_offset,void* b,int destination_offset,int bytes) {
  assert(a==&source && b==&staging);
  assert(source.count*source.stride==staging.count*staging.stride);
  assert(source_offset==source.offset && destination_offset==staging.offset);
  assert(bytes==source.count*source.stride);
  ++copies;
  if(failure==2)RaiseException(EXCEPTION_ACCESS_VIOLATION,0,0,nullptr);
  std::memcpy(staging.data+destination_offset,source.data+source_offset,bytes);
  for(int i=0;i<destination_offset;++i)assert(staging.data[i]==0xcd);
  for(size_t i=destination_offset+bytes;i<sizeof(staging.data);++i)assert(staging.data[i]==0xcd);
}
void Read(void* b,void* a,int offset,int start,int bytes,int size) {
  assert(b==&staging && a==array && offset==0 && start==0 && size==1);
  assert(staging.stride==2 || staging.stride==4);
  ++reads;
  if(failure==3)RaiseException(EXCEPTION_ACCESS_VIOLATION,0,0,nullptr);
  std::memcpy(array+32,staging.data+staging.offset,bytes);
}
int main() {
  mesh_api_ready=true; mesh_array_header=32; mesh_copy_target=8; mesh_source_target=4; mesh_buffer_target=Target;
  mesh_object_new=NewObject; mesh_array_new=NewArray;
  mesh_vertex_buffer=Vertex; mesh_index_buffer=Index;
  mesh_buffer_count=Count; mesh_buffer_stride=Stride;
  mesh_copy_buffer_range=Copy; mesh_buffer_offset=Offset; mesh_read_buffer=Read;
  std::vector<uint8_t> out;
  source.offset=32; staging.offset=16;
  for(int stride : {2,4,8,12,16}) {
    std::memset(staging.data,0xcd,sizeof(staging.data));
    source.count=3;source.stride=stride;
    for(int i=0;i<3*stride;++i)source.data[source.offset+i]=uint8_t(i+1);
    assert(ReadMeshBytes(&source,stride<=4?-1:0,&out));
    assert(out==std::vector<uint8_t>(source.data+source.offset,source.data+source.offset+3*stride));
    assert(!roots[1]&&!roots[2]&&!roots[3]);
  }
  assert(copies==5 && reads==5 && disposed==10);
  for(failure=1;failure<=3;++failure) {
    assert(!ReadMeshBytes(&source,0,&out));
    assert(!roots[1]&&!roots[2]&&!roots[3]);
  }
  assert(disposed==16);
  for(failure=4;failure<=5;++failure) {
    const int previous_copies=copies, previous_reads=reads;
    assert(!ReadMeshBytes(&source,0,&out));
    assert(copies==previous_copies && reads==previous_reads);
    assert(!roots[1]&&!roots[2]&&!roots[3]);
  }
  failure=0;
  assert(ReadMeshBytes(&source,0,&out));
  const int previous_copies=copies;
  source.offset=-1;
  assert(!ReadMeshBytes(&source,0,&out));
  source.offset=INT32_MAX-4;
  assert(!ReadMeshBytes(&source,0,&out));
  source.offset=32; staging.offset=-1;
  assert(!ReadMeshBytes(&source,0,&out));
  staging.offset=INT32_MAX-4;
  assert(!ReadMeshBytes(&source,0,&out));
  assert(copies==previous_copies);
  assert(!roots[1]&&!roots[2]&&!roots[3]);
  staging.offset=16;
  source.count=0;
  assert(!ReadMeshBytes(&source,0,&out));
  assert(!roots[1]&&!roots[2]&&!roots[3]);
  assert(!ReadMeshBytes(nullptr,0,&out));
}

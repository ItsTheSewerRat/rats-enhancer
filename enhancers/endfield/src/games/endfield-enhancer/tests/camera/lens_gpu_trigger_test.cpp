#define NOMINMAX
#include <Windows.h>
#include <glad/vulkan.h>
#include <include/reshade.hpp>
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

extern "C" __declspec(dllexport) const char* NAME = "Lens query lifecycle tests";
extern "C" __declspec(dllexport) void ReShadeLogMessage(void*, int, const char*) {}

// Compile the production query scheduler against a deterministic GPU model.
// Fence completion and result availability advance independently, reproducing
// the stale-availability race without running the game or issuing native calls.
namespace harness {
using namespace reshade::api;
struct device {
  std::unordered_map<uint64_t, uint64_t> completed;
  uint64_t next_fence = 300;
  uint64_t samples = 1;
  unsigned reads = 0;
  device_api get_api() { return device_api::vulkan; }
  uint64_t get_native() { return 1; }
  bool create_query_heap(query_type, uint32_t, query_heap* value) { value->handle = 100; return true; }
  bool create_fence(uint64_t, fence_flags, fence* value) { value->handle = ++next_fence; return true; }
  bool create_pipeline(pipeline_layout, uint32_t, const pipeline_subobject*, pipeline* value) { value->handle = 99; return true; }
  uint64_t get_completed_fence_value(fence value) { return completed[value.handle]; }
  bool get_query_heap_results(query_heap, uint32_t, uint32_t count, void* output, uint32_t stride) {
    assert(count == 1 && stride == 8); ++reads; *static_cast<uint64_t*>(output) = samples; return true;
  }
};
struct command_list {
  device* owner;
  bool has_commands = false;
  unsigned pending_resets = 0;
  device* get_device() { return owner; }
  uint64_t get_native() { return reinterpret_cast<uint64_t>(this); }
  void barrier(resource value, resource_usage before, resource_usage after) {
    assert(!value.handle && before == resource_usage::undefined && after == resource_usage::undefined);
    has_commands = true;
  }
  void bind_pipeline(pipeline_stage, pipeline) {}
  void bind_pipeline_states(uint32_t, const dynamic_state*, const uint32_t*) {}
};
struct command_queue {
  command_list immediate;
  unsigned flushes = 0, submitted_resets = 0;
  std::unordered_map<uint64_t, uint64_t> signals;
  device* get_device() { return immediate.owner; }
  command_list* get_immediate_command_list() { return &immediate; }
  void flush_immediate_command_list() {
    // Match ReShade: a native command does not mark the list for submission.
    if (!immediate.has_commands) return;
    ++flushes;
    submitted_resets += immediate.pending_resets;
    immediate.pending_resets = 0;
    immediate.has_commands = false;
  }
  bool signal(fence value, uint64_t ticket) {
    flush_immediate_command_list();
    assert(immediate.pending_resets == 0);
    signals[value.handle] = ticket; return true;
  }
};
struct Layout { pipeline_layout handle{1}; pipeline original{2}, query{3}; uint32_t query_dynamic = 0; };
struct Command { Layout layout; };
std::mutex mutex;
std::unordered_map<command_list*, Command> commands;
std::array<float, 48> current_pose{};
float applied_mode = 0;
unsigned resets = 0, begins = 0, ends = 0;
bool in_query = false;
void Apply(command_list*, float mode = 0, std::array<float, 48>* pose = nullptr) {
  applied_mode = mode;
  if (pose) *pose = current_pose;
}
#include "lens_gpu_trigger.hpp"

void Test() {
  device dev;
  command_queue queue{{&dev}};
  command_list cmd{&dev};
  auto& state = gpu_trigger::states[&dev];
  state.heap.handle = 100;
  state.reset_fence.handle = 200;
  state.slots.resize(gpu_trigger::kSlots);
  state.reset = [](VkCommandBuffer cmd, VkQueryPool, uint32_t, uint32_t) {
    assert(!in_query); ++resets;
    ++reinterpret_cast<command_list*>(cmd)->pending_resets;
  };
  state.begin = [](VkCommandBuffer, VkQueryPool, uint32_t, VkQueryControlFlags) { assert(!in_query); in_query = true; ++begins; };
  state.end = [](VkCommandBuffer, VkQueryPool, uint32_t) { assert(in_query); in_query = false; ++ends; };
  gpu_trigger::Present(&queue, true);
  assert(resets == gpu_trigger::kSlots && state.available.empty());
  assert(queue.submitted_resets == resets && queue.flushes == 1);
  gpu_trigger::Present(&queue, true);
  assert(state.available.empty());
  dev.completed[200] = 1;
  gpu_trigger::Present(&queue, true);
  assert(state.available.size() == gpu_trigger::kSlots);
  commands[&cmd] = {};
  current_pose[0] = 1;
  current_pose[32] = .45f;
  state.buffers[&cmd].vertices[0] = 101;
  state.buffers[&cmd].tables[2] = 102;
  unsigned draws = 0;
  auto draw = [&](uint32_t) { ++draws; };
  // Unclassified/secondary command buffers cannot acquire a query slot.
  assert(!gpu_trigger::Render(&cmd, 12, 1, 0, 0, 0, true, draw));
  assert(draws == 0);
  gpu_trigger::Submit(&queue, &cmd);
  assert(gpu_trigger::Render(&cmd, 12, 1, 0, 0, 0, true, draw));
  assert(draws == 2 && begins == 1 && ends == 1 && applied_mode == 0);
  const auto slot_index = gpu_trigger::kSlots - 1;
  assert(state.slots[slot_index].recorded && !state.slots[slot_index].submitted);
  gpu_trigger::Submit(&queue, &cmd);
  const auto submitted_fence = state.slots[slot_index].reset_done.handle;
  assert(state.slots[slot_index].submitted && resets == gpu_trigger::kSlots + 1);
  assert(queue.submitted_resets == resets && queue.flushes == 2);
  // Old query availability must not be consumed before the reset fence.
  gpu_trigger::Present(&queue, true);
  assert(dev.reads == 0 && !state.slots[slot_index].completed);
  dev.completed[submitted_fence] = 1;
  gpu_trigger::Present(&queue, true);
  assert(dev.reads == 1 && state.slots[slot_index].completed);
  assert(state.hits.at(state.slots[slot_index].key).hit);
  // Re-execution resets again and invalidates the previous availability.
  gpu_trigger::Submit(&queue, &cmd);
  assert(queue.submitted_resets == resets && queue.flushes == 3);
  gpu_trigger::Present(&queue, true);
  assert(dev.reads == 1 && !state.slots[slot_index].completed);
  dev.completed[submitted_fence] = 2;
  dev.samples = 0;
  gpu_trigger::Present(&queue, true);
  assert(dev.reads == 2 && !state.hits.at(state.slots[slot_index].key).hit);
  // A completed query is still owned by its recording until reset/destroy.
  assert(state.available.size() == gpu_trigger::kSlots - 1);
  gpu_trigger::Reset(&cmd);
  gpu_trigger::Present(&queue, true);
  assert(state.available.size() == gpu_trigger::kSlots - 1);
  dev.completed[200] = queue.signals[200];
  gpu_trigger::Present(&queue, true);
  assert(state.available.size() == gpu_trigger::kSlots);
  assert(!in_query);
}
}
int main() {
  reshade::internal::get_reshade_module_handle(GetModuleHandleW(nullptr));
  harness::Test();
}

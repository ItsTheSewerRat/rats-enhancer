#include "../graphics/ssr/ssr_depth.hpp"
#include <array>
#include <cassert>

using namespace endfield::enhancer::ssr_depth;
static std::array<uint8_t, 0x100> graph{};
static int reads = 0, registrations = 0;
static uint64_t expected = 20;
static bool intervene = false;
static void Register(void* owner, int32_t pass, void* input) {
  assert(owner == graph.data() && pass == 42);
  auto* value = reinterpret_cast<uint64_t*>(static_cast<uint8_t*>(input) + 0x50);
  assert(*value == expected);
  if (intervene) *value = 99;
  ++registrations;
}
int main() {
  std::array<uint8_t, 0x100> input{};
  *reinterpret_cast<uint64_t*>(input.data() + 0x50) = 10;
  input[0x90] = 1;
  Context context{graph.data(), 1920, 1080};
  active = &context;
  epoch = 7;
  depth = {graph.data(), 7, 10, 20, 1920, 1080};
  add_read = [](void* vector, const int32_t* pass, void* unused, const int32_t* mip, const uint64_t* source) {
    assert(vector == graph.data() + 0x20 && *pass == 42 && unused == nullptr);
    assert(*mip == -1 && *source == 20);
    ++reads;
  };
  RegisterWithFullDepth(Register, graph.data(), 42, input.data());
  assert(reads == 1 && registrations == 1);
  assert(*reinterpret_cast<uint64_t*>(input.data() + 0x50) == 10);
  expected = 10;
  for (int mismatch = 0; mismatch < 5; ++mismatch) {
    depth = {graph.data(), 7, 10, 20, 1920, 1080};
    input[0x90] = 1;
    input[0xb8] = 0;
    if (mismatch == 0) depth.epoch = 6;
    if (mismatch == 1) depth.graph = nullptr;
    if (mismatch == 2) depth.width = 960;
    if (mismatch == 3) input[0x90] = 0;
    if (mismatch == 4) input[0xb8] = 1;
    RegisterWithFullDepth(Register, graph.data(), 42, input.data());
    assert(reads == 1);
  }
  input[0xb8] = 0;
  expected = 20;
  intervene = true;
  RegisterWithFullDepth(Register, graph.data(), 42, input.data());
  assert(reads == 2 && *reinterpret_cast<uint64_t*>(input.data() + 0x50) == 99);
}

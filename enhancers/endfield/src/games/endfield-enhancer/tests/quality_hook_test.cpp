#include "../core/enhancer.hpp"
#include <cassert>

static bool intervene = false;
int main() {
  using namespace endfield::enhancer::detail;
  std::array<uint8_t, 0x300> parameters{}, before{}, dof{}, settings{};
  std::array<int32_t, 3> gtao{7, 960, 540};
  render_params_gtao_offset = 0x1b0;
  gtao_width_offset = 4;
  gtao_height_offset = 8;
  render_params_dof_offset = 0x1c8;
  before_culling_settings_offset = 0x28;
  dof_scale_offset = 0x28;
  dof_scale_adjust_offset = 0xac;
  *reinterpret_cast<void**>(parameters.data() + render_params_gtao_offset) = gtao.data();
  *reinterpret_cast<void**>(parameters.data() + render_params_dof_offset) = dof.data();
  *reinterpret_cast<void**>(before.data() + before_culling_settings_offset) = settings.data();
  *reinterpret_cast<float*>(dof.data() + 0x28) = .5f;
  settings[0xac] = 1;
  dof[1] = 1;  // New near/far controls belong to the game.
  dof[2] = 0;
  dof[0x72] = 1;
  dof_resolution_ready = true;
  render_path = [](int64_t, void* params, void* cull, void*, void*, void*) {
    auto* gtao = *reinterpret_cast<int32_t**>(static_cast<uint8_t*>(params) + render_params_gtao_offset);
    auto* dof = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(params) + render_params_dof_offset);
    auto* settings = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(cull) + before_culling_settings_offset);
    assert(gtao[0] == 7);
    assert(gtao[1] == (gtao_resolution_multiplier == 2 ? 1920 : 960));
    assert(gtao[2] == (gtao_resolution_multiplier == 2 ? 1080 : 540));
    assert(*reinterpret_cast<float*>(dof + 0x28) == (dof_resolution_override == 1 ? 1.f : .5f));
    assert(settings[0xac] == (dof_resolution_override == 1 ? 0 : 1));
    assert(dof[0] == 0 && dof[1] == 1 && dof[2] == 0 && dof[0x72] == 1);
    if (intervene) *reinterpret_cast<float*>(dof + 0x28) = .75f;
  };
  for (unsigned mask = 0; mask < 4; ++mask) {
    gtao_resolution_multiplier = mask & 1 ? 2 : 1;
    dof_resolution_override = mask & 2 ? 1.f : 0.f;
    HookedRenderPath(0, parameters.data(), before.data(), nullptr, nullptr, nullptr);
    assert(gtao[0] == 7 && gtao[1] == 960 && gtao[2] == 540);
    assert(*reinterpret_cast<float*>(dof.data() + 0x28) == .5f && settings[0xac] == 1);
  }
  intervene = true;
  HookedRenderPath(0, parameters.data(), before.data(), nullptr, nullptr, nullptr);
  assert(*reinterpret_cast<float*>(dof.data() + 0x28) == .75f);
}

// SPDX-License-Identifier: MIT
#include <imgui.h>
#include <reshade.hpp>
#include <rats/addon.hpp>
#include <rats/system_page.hpp>

namespace rats::game {
void attach(HMODULE) { reshade::register_overlay(addon::name, ui::BaseOverlay); }
void detach(HMODULE) { reshade::unregister_overlay(addon::name, ui::BaseOverlay); }
}
#include <rats/entry.hpp>

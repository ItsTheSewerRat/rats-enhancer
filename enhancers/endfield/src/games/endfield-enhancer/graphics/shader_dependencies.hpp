#pragma once

#include <renodx/src/utils/command_action.hpp>

namespace endfield::shader_dependencies {

enum class Consumer : unsigned { Ssr = 1 };
inline unsigned consumers = 0;

// RenoDX utility registration is per addon, not per feature. Keep the shared
// callbacks installed until the last local consumer has finished its cleanup.
inline void Use(Consumer consumer, DWORD reason) {
  const auto bit = static_cast<unsigned>(consumer);
  if (reason == DLL_PROCESS_ATTACH) {
    if ((consumers & bit) != 0) return;
    if (consumers == 0) renodx::utils::shader::Use(reason);
    consumers |= bit;
    renodx::utils::command_action::Use(reason);
  } else if (reason == DLL_PROCESS_DETACH) {
    if ((consumers & bit) == 0) return;
    consumers &= ~bit;
    // Refresh command event selection after the departing consumer unregisters
    // its callbacks, preserving the remaining consumer's draw/dispatch events.
    renodx::utils::command_action::Use(consumers == 0 ? reason : DLL_PROCESS_ATTACH);
    if (consumers == 0) renodx::utils::shader::Use(reason);
  }
}

}  // namespace endfield::shader_dependencies

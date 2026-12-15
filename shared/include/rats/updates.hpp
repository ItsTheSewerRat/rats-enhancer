// SPDX-License-Identifier: MIT
#pragma once
#include <string>
#include <string_view>

namespace rats::updates {
// The arguments are generated addon metadata with static storage duration.
const char* Available(const char* game, const char* installed);
std::string ReleaseUrl(const char* game, const char* version, bool download);

namespace detail {
unsigned Select(std::string_view json, const char* game, std::string& latest);
}
}

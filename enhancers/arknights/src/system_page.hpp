#pragma once

#include <string_view>

namespace reshade::api
{
    struct effect_runtime;
}

namespace arknights
{
    bool menu_matches(std::string_view text, std::string_view query);
    bool draw_system_page(reshade::api::effect_runtime *runtime, std::string_view query);
    void reset_system_page() noexcept;
}

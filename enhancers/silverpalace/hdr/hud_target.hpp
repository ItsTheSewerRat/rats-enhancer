// SPDX-License-Identifier: MIT
#pragma once
#include "label_order.hpp"
#include <include/reshade.hpp>

namespace renodx::utils::resource { struct SharedData; }

namespace silverpalace::hdr {
using Registry = renodx::utils::resource::SharedData;
Registry* FindRegistry();
Surface HudTarget(Registry* registry, reshade::api::device* dev, reshade::api::resource_view rtv,
                  const Surface& ui);
}

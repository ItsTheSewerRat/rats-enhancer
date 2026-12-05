#pragma once
#include "../../native_menu.hpp"

// Example consumer: no Enhancer settings, tracker, hooks or ReShade dependency.
namespace photo_menu_example {
struct Settings {
  bool grid = false;
  double exposure = 1;
  int captures = 0;
};

inline void Build(renodx::mods::native_menu::Menu* menu, Settings* settings) {
  menu->BeginRows();
  menu->Add({.id = "grid", .page = "Photo", .section = "Composition", .label = "Show grid", .kind = "toggle", .value = settings->grid ? 1. : 0., .reset = true, .set = [settings](double value) { settings->grid = value != 0; }});
  menu->Add({.id = "exposure", .page = "Photo", .section = "Composition", .label = "Exposure", .kind = "number", .value = settings->exposure, .min = .1, .max = 4, .step = .01, .display = std::to_string(settings->exposure), .reset = true, .default_value = 1, .set = [settings](double value) { settings->exposure = value; }});
  menu->Add({.id = "capture", .page = "Photo", .label = "Take photo", .kind = "action"});
  menu->OnAction("capture", [settings](const std::string& action) { if (action == "1") ++settings->captures; });
  menu->Add({.id = "about", .page = "About", .label = "Photo Tools", .display = "Example menu"});
}
}  // namespace photo_menu_example

#include <cassert>
#include "../../ui/native_menu/endfield.hpp"
#include "../../ui/native_menu/endfield_wheel.hpp"
#include <limits>
#include "../../ui/native_menu/examples/photo_menu.hpp"

int main() {
  using renodx::mods::native_menu::Hex;
  using renodx::mods::native_menu::Menu;
  photo_menu_example::Settings first, second;
  Menu a({"Photo", "About"}), b({"Photo", "About"});
  photo_menu_example::Build(&a, &first);
  photo_menu_example::Build(&b, &second);
  assert(a.Dispatch("1\n1 " + Hex("grid") + " 1\n2 " + Hex("exposure") + " 1.25\n3 " + Hex("capture") + " 1"));
  assert(a.visible && first.grid && first.exposure == 1.25 && first.captures == 1);
  assert(!second.grid && second.exposure == 1 && second.captures == 0);
  assert(!a.Dispatch("1\n3 " + Hex("capture") + " 1"));  // Replay is acknowledged once.
  assert(first.captures == 1);
  a.Dispatch("1\n4 " + Hex("exposure") + " nan\n5 " + Hex("exposure") + " 2,5\n6 " + Hex("exposure") + " 5\n7 " + Hex("grid") + " .5");
  assert(first.exposure == 1.25 && first.grid);
  a.Dispatch("1\n8 @search EXPOSURE");
  photo_menu_example::Build(&a, &first);
  assert(a.Rows().find(Hex("Exposure")) != std::string::npos && a.Rows().find(Hex("Show grid")) == std::string::npos);
  a.Dispatch("1\n9 @reset_all About");
  assert(first.grid && first.exposure == 1.25);
  a.Dispatch("1\n10 @reset_all Photo");
  assert(!first.grid && first.exposure == 1);
  a.Dispatch("1\n11 @page Bogus");
  assert(a.selected_page == "Photo");
  a.Dispatch("1\n12 @page About\n13 " + Hex("capture") + " 1");
  assert(a.selected_page == "About" && first.captures == 1);
  photo_menu_example::Build(&a, &first);
  a.Dispatch("1\n14 " + Hex("grid") + " 1");
  assert(!first.grid);
  b.BeginRows();  // Removed controls cannot retain setters or reset callbacks.
  b.Dispatch("1\n1 " + Hex("grid") + " 1\n2 @reset_all Photo");
  assert(!second.grid);
  b.Add({.id = "disabled", .page = "Photo", .kind = "action", .enabled = false});
  b.OnAction("disabled", [&second](const std::string&) { ++second.captures; });
  b.OnReset("disabled", [&second] { ++second.captures; });
  b.Dispatch("1\n3 " + Hex("disabled") + " 1\n4 " + Hex("disabled") + " reset");
  assert(second.captures == 0);
  b.BeginRows();
  b.Add({.id = "quoted", .page = "Photo", .section = "Group", .label = "a'\\\n\xe2\x98\x83", .display = "</script>"});
  assert(b.Rows().find("a'\\") == std::string::npos && b.Rows().find(Hex("</script>")) != std::string::npos);
  b.Dispatch("1\n5 @section " + Hex("Photo/Group") + " 0");
  b.BeginRows();
  b.Add({.id = "quoted", .page = "Photo", .section = "Group", .label = "Hidden"});
  b.Add({.id = "popup", .page = "Photo", .section = "Group", .kind = "toggle", .auxiliary = true});
  assert(b.Rows().find(Hex("Hidden")) == std::string::npos && b.Rows().find(Hex("popup")) != std::string::npos);
  int selected = -1;
  b.Add({.id = "choice", .page = "Photo", .kind = "choice", .max = 10, .options = {"One", "Two"}, .set = [&selected](double value) { selected = static_cast<int>(value); }});
  b.Dispatch("1\n6 " + Hex("choice") + " 2\n7 " + Hex("choice") + " .5");
  assert(selected == -1);
  b.Dispatch("1\n8 " + Hex("choice") + " 1");
  assert(selected == 1);
  bool rejected = false;
  try {
    b.Add({.id = "popup", .page = "Photo"});
  } catch (const std::invalid_argument&) {
    rejected = true;
  }
  assert(rejected);
  rejected = false;
  try {
    Menu duplicate({"A", "A"});
  } catch (const std::invalid_argument&) {
    rejected = true;
  }
  assert(rejected);
  rejected = false;
  try {
    b.Add({.id = "unsafe", .page = "Photo", .kind = "x'"});
  } catch (const std::invalid_argument&) {
    rejected = true;
  }
  assert(rejected);
  rejected = false;
  try {
    b.Add({.id = "infinity", .page = "Photo", .value = std::numeric_limits<double>::infinity()});
  } catch (const std::invalid_argument&) {
    rejected = true;
  }
  assert(rejected);
}

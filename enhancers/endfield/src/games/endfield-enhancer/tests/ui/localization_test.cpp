#include <cassert>
#include <limits>
#include <iostream>
#include <string>

#include "../../ui/localization/localization.hpp"

int main(int argc, char** argv) {
  using namespace endfield::localization;
  if (argc == 2 && std::string_view(argv[1]) == "--lua") {
    constexpr const char* unsafe[] = {"quote'\\\n; injected=true --"};
    std::cout << "hud_cn=" << LuaTable(lua_hud_keys, 1) << "\nhud_en=" << LuaTable(lua_hud_keys, 0)
              << "\nwheel_cn=" << LuaTable(lua_wheel_keys, 1) << "\nwheel_en=" << LuaTable(lua_wheel_keys, 0)
              << "\nunsafe=" << LuaTable(unsafe, 0);
    return 0;
  }
  language = 0;
  assert(std::string(Translate("Camera")) == "Camera");
  const auto english_id = Label("Camera").substr(Label("Camera").find("###"));
  language = 1;
  assert(std::string(Translate("Camera")) != "Camera");
  assert(Label("Camera").ends_with(english_id));
  assert(Label("Camera###camera_tab").ends_with("###camera_tab"));
  assert(Label("Camera##secondary").ends_with("###Camera##secondary"));
  assert(Label("##hidden").starts_with("###"));
  assert(std::string(Translate("Future untranslated setting")) == "Future untranslated setting");
  assert(Translate(static_cast<const char*>(nullptr)) == nullptr);
  assert(Message("Room / Slot 2 - Native crop").find("Native crop") != std::string::npos);
  assert(Message("C:\\Games\\Endfield.exe") == "C:\\Games\\Endfield.exe");
  assert(Message("arbitrary_identifier_123") == "arbitrary_identifier_123");
  assert(Message("Ctrl + Left Mouse").find("Left Mouse") == std::string::npos);
  assert(Message("Ctrl + arbitrary_identifier_123").find("arbitrary_identifier_123") != std::string::npos);
  assert(Message("Invalid snapshot row at line 123.").find("123") != std::string::npos);
  assert(Format("{0} / {1} remaining", {"a'\\\n", "100%"}).find("a'\\\n") != std::string::npos);
  const std::string long_text(4096, 'x');
  assert(Printf("%s Claimable", long_text.c_str()).size() > long_text.size());
  assert(Printf("%s Claimable", long_text.c_str()).starts_with(long_text));
  language = 0;
  assert(std::string_view(Translate("Camera", 1.f)) != "Camera");
  for (size_t i = 1; i < std::size(catalogs); ++i) {
    language = static_cast<float>(i);
    for (size_t j = 0; j < catalogs[i].size; ++j) {
      const auto& entry = catalogs[i].entries[j];
      assert(std::string_view(Translate(entry.english.data())) == entry.translated);
      if (j) assert(catalogs[i].entries[j - 1].english < entry.english);
    }
  }
  for (float invalid : {-1.f, 999.f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
    language = invalid;
    assert(LanguageIndex() == 0);
    assert(std::string(Translate("Camera")) == "Camera");
  }
}

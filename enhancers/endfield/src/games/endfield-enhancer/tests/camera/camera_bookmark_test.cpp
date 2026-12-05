#include <cassert>
#include <sstream>
#include "../../camera/camera_bookmark_model.hpp"
using namespace endfield::camera;
int main() {
  bookmarks::Saved saved;
  saved.name = "Camera \"A\"";
  saved.relative = true;
  saved.pose = {{12, 4, -8}, 135, -20, 15};
  const auto local = bookmarks::Relative(saved.pose, {10, 2, -10}, 90);
  const auto world = bookmarks::World(local, {10, 2, -10}, 90);
  assert(std::abs(world.position.x - 12) < .0001f && std::abs(world.position.z + 8) < .0001f);
  assert(std::abs(world.position.y - 4) < .0001f && world.yaw == 135 && world.pitch == -20 && world.roll == 15);
  const auto moved = bookmarks::World(local, {0, 0, 0}, 180);
  assert(std::abs(moved.position.x - 2) < .0001f && std::abs(moved.position.z + 2) < .0001f);
  std::stringstream stream;
  bookmarks::Write(stream, {saved});
  std::vector<bookmarks::Saved> loaded;
  assert(bookmarks::Read(stream, &loaded) && loaded.size() == 1 && loaded[0].name == saved.name);
  assert(loaded[0].pose.roll == 15 && loaded[0].relative && loaded[0].parts == 31);
  std::stringstream broken("ENDFIELD_CAMERAS 1 200");
  assert(!bookmarks::Read(broken, &loaded) && loaded.size() == 1);
  saved.tags = {{1, "Endministrator"}, {0, "Portrait"}};
  assert(bookmarks::Matches(saved, 2, "endMIN", {{0, "Portrait"}}));
  assert(!bookmarks::Matches(saved, 1, "", {}));
  assert(!bookmarks::Matches(saved, 0, "", {{2, "Valley IV"}}));
  std::stringstream tagged;
  bookmarks::Write(tagged, {saved});
  assert(bookmarks::Read(tagged, &loaded) && loaded[0].tags == saved.tags);
  std::stringstream legacy("ENDFIELD_CAMERAS 1 1\n\"Old view\" 0 7 1 2 3 4 5 6 0 0 0 0 0 0 0 0 0 0 0 0\n");
  assert(bookmarks::Read(legacy, &loaded) && loaded[0].parts == 15 && loaded[0].tags.empty());
  saved.parts = 8;
  assert(!bookmarks::Valid(saved));
  saved.parts = 3;
  saved.offsets[6] = .5f;
  assert(!bookmarks::Valid(saved));
  bookmarks::SettingsSession session;
  std::array<float,16> original{};
  original[0]=2; original[12]=75; original[13]=80;
  session.Remember(original,7);
  auto changed=original;changed[0]=9;changed[12]=100;
  session.Remember(changed,31);
  assert(session.original[0]==2 && session.original[12]==75 && session.parts==28);
  assert(bookmarks::SettingsPart(0)==4 && bookmarks::SettingsPart(9)==8 && bookmarks::SettingsPart(15)==16);
  saved.parts=31; saved.offsets[6]=0; saved.offsets[12]=95; saved.offsets[13]=85; saved.offsets[14]=1;
  std::stringstream fov;
  bookmarks::Write(fov,{saved});
  assert(bookmarks::Read(fov,&loaded) && loaded[0].offsets[12]==95 && loaded[0].offsets[14]==1);

  // Omitted FoV and rotation settings disable prior overrides, even for old presets.
  std::array<float,16> previous{2,3,4,5,6,7,1,1,1,1,1,1,95,85,1,1};
  saved.parts=7;
  saved.offsets[0]=8; saved.offsets[6]=1;
  auto exact=bookmarks::PresetSettings(saved,previous);
  assert(exact[0]==8 && exact[6]==1 && exact[9]==0 && exact[10]==0 && exact[11]==0);
  assert(exact[14]==0 && exact[15]==0 && exact[12]==95);
  bookmarks::SettingsSession exact_session;
  exact_session.Remember(previous,28);
  saved.parts=3;
  exact_session.Remember(exact,28);
  exact=bookmarks::PresetSettings(saved,exact);
  for (size_t index : {6u,7u,8u,9u,10u,11u,14u,15u}) assert(exact[index]==0);
  assert(exact_session.original==previous && exact_session.parts==28);
  saved.parts=31;
  exact=bookmarks::PresetSettings(saved,exact);
  assert(exact==saved.offsets);

}

#include <cassert>
#include <fstream>
#include <sstream>
#include "../graphics/fps_state.hpp"

int main(int argc, char** argv) {
  using namespace endfield::fps;
  Registrations log;
  log.Observe(R"log(| INFO  | Loading add-on from "renodx-endfield.addon64" ...)log");
  log.Observe(R"log(| INFO  | Registered add-on "RenoDX DevKit" v1.)log");
  log.Observe(R"log(| INFO  | Registered add-on "RenoDX: Arknights Endfield Extra" v1.)log");
  assert(!log.production && !log.debug);
  log.Observe(R"log(| INFO  | Loading add-on from "renamed.addon64" ...)log");
  log.Observe(R"log(13:37:09:618 [ 8428] | INFO  | Registered add-on "RenoDX: Arknights Endfield" v0.2026.1206.1104 using ReShade API version 18.)log");
  assert(log.production);
  log.Observe(R"log(| INFO  | Registered add-on "RenoDX: Arknights Endfield (Shader Debug)" v1.)log");
  log.Observe(R"log(| INFO  | Unregistered add-on "RenoDX: Arknights Endfield".)log");
  assert(!log.production && log.debug);
  log.Observe(R"log(| INFO  | Unregistered add-on "RenoDX: Arknights Endfield (Shader Debug)".)log");
  assert(!log.debug);

  SessionLog session;
  std::istringstream stale("| INFO  | Registered add-on \"RenoDX: Arknights Endfield\" v1.\r\nold marker\r\n");
  assert(!session.Read(stale, "current marker"));
  assert(!session.registrations.production && session.offset == 0);
  std::string current = "current marker\r\n| INFO  | Registered add-on \"RenoDX: Arknights";
  std::istringstream partial(current);
  assert(session.Read(partial, "current marker") && !session.registrations.production);
  std::istringstream complete(current + " Endfield\" v1.\r\n");
  assert(session.Read(complete, "") && session.registrations.production);
  if (argc == 2) {
    std::ifstream capture(argv[1], std::ios::binary);
    SessionLog recorded;
    assert(recorded.Read(capture, "") && recorded.registrations.production);
  }

  int value = 60;
  Override rate{9999};
  const auto write = [&](int v) { value = v; return true; };
  const auto fail = [](int) { return false; };
  assert(!rate.Update(value, true, fail) && !rate.original);
  assert(rate.Update(value, true, write) && value == 9999);
  assert(rate.Update(value, true, fail));
  value = 120;
  assert(rate.Update(value, true, write) && value == 9999);
  assert(!rate.Update(value, false, fail) && rate.original == 120);
  assert(rate.Update(value, false, write) && value == 120);
  assert(rate.Update(value, true, write));
  value = 30;
  assert(rate.Update(value, false, fail) && !rate.original);
  Override sync{0};
  assert(sync.Update(0, true, fail) && !sync.original);
  assert(sync.Update(1, true, write) && value == 0);
  assert(sync.Update(value, false, write) && value == 1);
}

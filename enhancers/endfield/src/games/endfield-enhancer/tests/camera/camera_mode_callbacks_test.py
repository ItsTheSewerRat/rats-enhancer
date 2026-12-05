from pathlib import Path
import re,subprocess,sys
root=Path('src/games/endfield-enhancer')
addon=(root/'addon.cpp').read_text();shortcuts=(root/'input/shortcuts.hpp').read_text()
setter=shortcuts.split('inline void Set(Setting* setting, float value) {',1)[1].split('\ninline void OnFrame',1)[0]
callbacks=[]
for key in ['CameraFirstPerson','CameraIsometric']:
 block=addon.split('.key = "'+key+'",',1)[1].split('\n    },',1)[0]
 found=re.search(r'\.on_change_value = (\[\]\(float, float current\) \{.*?\}(?=,\s*\.is_visible))',block,re.S)
 assert found,key+' must use post-write callback'
 callbacks.append(found[1])
source=r'''
#include <functional>
#include <string>
#include <mutex>
#include <cassert>
namespace renodx::utils::mutex { inline std::mutex global_mutex; }
namespace renodx::utils::settings {
struct Setting {
 float value=0; float* binding;
 std::function<bool()> is_enabled=[] {return true;};
 std::function<void()> on_change=[] {};
 std::function<void(float,float)> on_change_value=[](float,float) {};
 float GetValue()const{return value;}
 Setting* Set(float v){value=v;return this;}
 void Write(){*binding=value;}
};
inline float fp=0,iso=0;
inline Setting first{.binding=&fp},isometric{.binding=&iso};
inline Setting* FindSetting(const std::string& k){return k=="CameraFirstPerson"?&first:&isometric;}
}
namespace endfield::shortcuts {
using renodx::utils::settings::Setting;
inline void Set(Setting* setting, float value) {
'''+setter+r'''
}
int main(){
 using namespace renodx::utils::settings;
 first.on_change_value='''+callbacks[0]+''';
 isometric.on_change_value='''+callbacks[1]+r''';
 using endfield::shortcuts::Set;
 for(int i=0;i<100;++i){
  Set(&first,1);assert(fp==1 && iso==0);
  Set(&isometric,1);assert(fp==0 && iso==1);
  Set(&first,1);assert(fp==1 && iso==0);
  Set(&isometric,0);Set(&first,0);assert(fp==0 && iso==0);
 }
 // Recover the invalid persisted combination produced by the old callbacks.
 first.Set(1)->Write();isometric.Set(1)->Write();
 Set(&isometric,0);Set(&first,0);assert(fp==0 && iso==0);
}
'''
out=Path('build/endfield-tests');out.mkdir(exist_ok=True)
cpp=out/'camera_mode_callbacks_test.cpp';cpp.write_text(source)
exe=out/'camera_mode_callbacks_test.exe'
subprocess.run(['clang-cl','/nologo','/std:c++20','/EHsc','/O2','/MT',str(cpp),'/Fo'+str(out/'camera_mode_callbacks_test.obj'),'/Fe'+str(exe)],check=True)
subprocess.run([str(exe)],check=True,timeout=10)
print('PASS actual mode callbacks: repeated switching, Reset, invalid saved-state recovery')

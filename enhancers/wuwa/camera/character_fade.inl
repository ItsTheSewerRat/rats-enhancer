// SPDX-License-Identifier: MIT
bool fade_pending=false;
int fade_result=0;
bool FadeWorkNeeded() {return disable_camera_fade.load() || disable_npc_fade || fade_pending;}
void ApplyCameraFade(const wuwa::camera_motion::Binding& binding) {
  if(!FadeWorkNeeded() || !binding.fade_control)return;
  // Mutate managed camera state only on the acknowledged game thread.
  static int last_request=-1;
  static uint64_t next_check=0;
  const int request=(disable_camera_fade.load()?1:0) | (disable_npc_fade?2:0);
  const auto now=GetTickCount64();
  if(request==last_request && now<next_check)return;
  last_request=request;
  fade_result=binding.fade_control(request);
  fade_pending=request!=0 || fade_result<0;
  next_check=now+(fade_result<0?1000:100);
}

// Included within camera::detail; lookups run on the camera callback thread.
inline void ReleaseHead() {
  efmi::requested = false;
  efmi::Restore();
  motion::Reset();
  if (head_root) gc_free(head_root);
  if (model_root) gc_free(model_root);
  head_root = model_root = 0;
  retry_head_after = 0;
}
inline void* Head(void* controller) {
  void* character = dialogue::Character(controller);
  void* model = character ? Invoke(model_method, character) : nullptr;
  void* go = model ? Invoke(model_go_method, model) : nullptr;
  if (!go) {
    ReleaseHead();
    return nullptr;
  }
  if (model_root && gc_target(model_root) == go) {
    if (head_root) return gc_target(head_root);
    if (GetTickCount64() < retry_head_after) return nullptr;
  }
  ReleaseHead();
  model_root = gc_new(go, false);
  if (!model_root) return nullptr;
  head_root = FindHead(go);
  if (!head_root) retry_head_after = GetTickCount64() + 100;
  return head_root ? gc_target(head_root) : nullptr;
}
inline uint32_t FindHead(void* go) {
  uint32_t found = 0;

  if (void* transform = Invoke(transform_method, go)) {
    const uint32_t transform_root = gc_new(transform, false);
    const uint32_t path_root = head_path_string ? gc_new(head_path_string(
                                                             "Root/Bip001/Bip001_Pelvis/Bip001_Spine/Bip001_Spine1/Bip001_Spine2/Bip001_Neck/Bip001_Head"),
                                                         false)
                                                : 0;
    if (transform_root && path_root) {
      void* args[]{gc_target(path_root)};
      if (void* head = Invoke(head_path_method, gc_target(transform_root), args)) found = gc_new(head, false);
    }
    if (path_root) gc_free(path_root);
    if (transform_root) gc_free(transform_root);
    if (found) return found;
  }

  std::vector<uint32_t> pending;
  if (void* transform = Invoke(transform_method, go)) pending.push_back(gc_new(transform, false));
  unsigned visited = 0;
  while (!pending.empty() && visited++ < 1024) {
    const uint32_t root = pending.back();
    pending.pop_back();
    void* transform = root ? gc_target(root) : nullptr;
    if (transform) {
      void* name = Invoke(name_method, transform);
      std::wstring text;
      if (name && string_length(name) > 0 && string_length(name) < 256) {
        text.assign(string_chars(name), string_length(name));
        std::transform(text.begin(), text.end(), text.begin(), [](wchar_t c) { return std::towlower(c); });
      }
      if (text == L"head" || text == L"bip001 head" || text == L"bip001_head"
          || text == L"bip_head" || text == L"j_head" || text == L"head_m") {
        found = root;
        break;
      }
      if (void* count = Invoke(child_count_method, transform)) {
        const int n = *static_cast<int*>(object_unbox(count));
        for (int i = 0; i < std::clamp(n, 0, 128); ++i) {
          void* args[] = {&i};
          if (void* child = Invoke(child_method, transform, args)) pending.push_back(gc_new(child, false));
        }
      }
    }
    if (root) gc_free(root);
  }
  for (uint32_t root : pending)
    if (root) gc_free(root);
  return found;
}

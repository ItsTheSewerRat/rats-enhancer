// Restore owned state before retaining or releasing detached mesh cache data.
inline bool ResetTarget(bool keep_prepared = false) {
  try {
    for (auto& b : bindings) RestoreBinding(&b);
    for (auto& item : seen) UpdateSkinningPolicy(item.renderer, false, &item.owns_offscreen_update);
    auto destroy = resolve ? reinterpret_cast<void (*)(void*, float)>(resolve("UnityEngine.Object::Destroy")) : nullptr;
    if (!keep_prepared)
      for (auto& b : bindings) {
        if (destroy && NativeAlive(b.filtered)) destroy(gc_target(b.filtered), 0.f);
        for (auto root : {b.renderer, b.source, b.filtered, b.proxy, b.model, b.bones})
          if (root) gc_free(root);
        b = {};
      }
    if (!keep_prepared) bindings.clear();
    for (auto& item : pending) {
      gc_free(item.mesh);
    }
    pending.clear();
    for (auto& item : candidates)
      for (auto root : {item.mesh, item.renderer, item.model, item.bones})
        if (root) gc_free(root);
    if (!keep_prepared) {
      for (auto& item : seen)
        for (auto root : {item.renderer, item.mesh, item.bones, item.model})
          if (root) gc_free(root);
      seen.clear();
      for (auto& item : rejected)
        for (auto root : {item.renderer, item.mesh, item.bones, item.model})
          if (root) gc_free(root);
      rejected.clear();
      for (auto root : recent_models) gc_free(root);
      recent_models.clear();
    }
    last_scan = 0;
    settling_until = GetTickCount64() + 1500;
    candidates.clear();
    captures.clear();
    if (session_model) gc_free(session_model);
    session_model = 0;
    started = false;
    return true;
  } catch (...) {
    reset_failed = true;
    return false;
  }
}

#pragma once
#include <cstdio>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include "../core/native_hooks.hpp"
#include "./npc_distance.hpp"
#include "./npc_loading.hpp"

namespace endfield::npc_offcamera {
inline float enabled = 0.f, delay = 2.f, margin = 25.f, protection = 15.f;
inline float npcs_enabled = 0.f, refresh_interval = 0.1f;
inline float closest_first = 1.f;
inline bool unavailable = false;
namespace detail {
using namespace enhancer::detail;
struct Vec3 {
  float x, y, z;
};
using Check = bool (*)(void*, void*);
inline Check blocked = nullptr, in_dialog = nullptr, can_load = nullptr, can_unload = nullptr;
using Cache = bool (*)(void*, const void*, float, void*);
inline Cache rebuild_cache = nullptr;
inline thread_local uint64_t last_reevaluate = 0;
inline thread_local void* reevaluate_manager = nullptr;
inline void* (*main_camera)() = nullptr;
inline void (*project)(void*, const Vec3*, int, Vec3*) = nullptr;
inline size_t lod_offset = 0;
inline bool installed = false;
inline std::atomic_bool active{false}, npc_active{false}, failed{false};
inline std::atomic<float> requested_refresh{0.1f};
inline std::atomic<float> requested_delay{2}, requested_margin{25}, requested_protection{15};
inline std::atomic_uint64_t generation{1};
inline std::atomic_uint64_t recovery_until{0};
struct Entry {
  uintptr_t agent = 0, data = 0, camera = 0, lod = 0;
  int id = 0;
  uint64_t seen = 0, since = 0, checked = 0;
  bool outside = false, denying = false, model_hidden = false;
  uint64_t transition = 0;
};
inline thread_local std::unordered_map<uintptr_t, Entry> entries;
inline thread_local std::unordered_map<uintptr_t, uintptr_t> lod_agents;
inline thread_local uint64_t local_generation = 0;
inline thread_local std::unordered_map<uintptr_t, Entry> model_entries;
using LodTick = void (*)(void*, float, void*, int, void*);
inline LodTick lod_tick = nullptr, downgrade_lod_tick = nullptr;
using ModelTransition = void (*)(void*, void*);
inline ModelTransition hide_model = nullptr, show_model = nullptr;
inline void* (*get_avatar)(void*, void*) = nullptr;
inline Check avatar_visible = nullptr;

struct QueueEnumerator {
  void* dictionary;
  int version, index, key, padding;
  void* value;
  int kind, tail;
};
static_assert(sizeof(QueueEnumerator) == 40 && offsetof(QueueEnumerator, value) == 24);
using QueueTick = void (*)(void*, void*);
using MoveNext = bool (*)(QueueEnumerator*, void*);
using Fade = void (*)(void*, int, float, void*);
inline QueueTick process_queue = nullptr;
inline MoveNext move_next = nullptr;
inline Fade avatar_fade = nullptr;
inline std::atomic_bool nearest{true};
inline thread_local void* pending_queue = nullptr;
inline thread_local void* creating_queue = nullptr;
inline thread_local bool restoring_model = false;
struct QueueSelection {
  void* dictionary = nullptr;
  QueueEnumerator* enumerator = nullptr;
  int version = 0;
  std::unordered_set<int> visited;
};
inline thread_local QueueSelection queue_selection;

inline thread_local std::unordered_map<int, uintptr_t> serviced_jobs;
inline thread_local void* serviced_controller = nullptr;
inline thread_local uint64_t serviced_generation = 0;

inline bool SelectQueueNext(QueueEnumerator* iterator, void* method) {
  if (!iterator || !iterator->dictionary || (iterator->dictionary != pending_queue && iterator->dictionary != creating_queue))
    return move_next(iterator, method);

  const int count = *reinterpret_cast<int*>(static_cast<uint8_t*>(iterator->dictionary) + 0x20);
  if (count < 0 || count > 4096) return move_next(iterator, method);
  auto& selection = queue_selection;
  if (!iterator->index || selection.dictionary != iterator->dictionary || selection.enumerator != iterator || selection.version != iterator->version) {
    selection.dictionary = iterator->dictionary;
    selection.enumerator = iterator;
    selection.version = iterator->version;
    selection.visited.clear();
  }

  QueueEnumerator scan = *iterator, best{};
  scan.index = 0;
  bool found = false, best_serviced = true;
  float best_distance = std::numeric_limits<float>::infinity();
  while (move_next(&scan, method)) {
    if (selection.visited.contains(scan.key)) continue;
    auto* agent = static_cast<uint8_t*>(scan.value);
    const bool creating = iterator->dictionary == creating_queue;
    if (creating && agent) agent = *reinterpret_cast<uint8_t**>(agent + 0x10);
    float distance = agent ? *reinterpret_cast<float*>(agent + 0x58) : std::numeric_limits<float>::infinity();
    if (!std::isfinite(distance) || distance < 0) distance = std::numeric_limits<float>::infinity();
    const auto serviced_entry = serviced_jobs.find(scan.key);
    const bool serviced = creating && serviced_entry != serviced_jobs.end()
                          && serviced_entry->second == reinterpret_cast<uintptr_t>(scan.value);
    if (!found || serviced < best_serviced
        || (serviced == best_serviced && nearest.load() && distance < best_distance)) {
      best = scan;
      best_distance = distance;
      best_serviced = serviced;
      found = true;
    }
  }
  if (!found) {
    *iterator = scan;
    return false;
  }
  if (iterator->dictionary == creating_queue) {
    if (best_serviced || serviced_jobs.size() >= 4096) serviced_jobs.clear();
    serviced_jobs.insert_or_assign(best.key, reinterpret_cast<uintptr_t>(best.value));
  }
  selection.visited.insert(best.key);
  *iterator = best;
  return true;
}
inline bool HookedMoveNext(QueueEnumerator* iterator, void* method) {
  if (failed.load() || (!pending_queue && !creating_queue)) return move_next(iterator, method);
  bool result = false;
  __try {
    result = SelectQueueNext(iterator, method);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    failed = true;
    return move_next(iterator, method);
  }
  return result;
}
inline void HookedProcessQueue(void* self, void* method) {
  if (pending_queue || creating_queue) {
    process_queue(self, method);
    return;
  }
  if (!active.load() || failed.load() || !self) {
    serviced_jobs.clear();
    serviced_controller = nullptr;
    process_queue(self, method);
    return;
  }
  if (serviced_controller != self || serviced_generation != generation.load()) {
    serviced_jobs.clear();
    serviced_controller = self;
    serviced_generation = generation.load();
  }
  __try {
    pending_queue = *reinterpret_cast<void**>(static_cast<uint8_t*>(self) + 0x148);
    creating_queue = *reinterpret_cast<void**>(static_cast<uint8_t*>(self) + 0x188);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    failed = true;
  }
  queue_selection.visited.clear();
  queue_selection.enumerator = nullptr;
  __try {
    process_queue(self, method);
  } __finally {
    pending_queue = nullptr;
    creating_queue = nullptr;
    queue_selection.visited.clear();
  }
}
inline void HookedAvatarFade(void* self, int visible, float seconds, void* method) {
  if (restoring_model && visible > 0) seconds = 0.f;
  avatar_fade(self, visible, seconds, method);
}
inline void SyncGeneration() {
  const auto current = generation.load();
  if (local_generation == current) return;
  entries.clear();
  lod_agents.clear();

  for (auto& [key, entry] : model_entries) {
    entry.since = 0;
    entry.checked = 0;
    entry.outside = false;
    entry.denying = false;
  }
  local_generation = current;
}

inline Entry* IdentityEntry(std::unordered_map<uintptr_t, Entry>* map, void* object, void* data, int id, uint64_t now) {
  const auto key = reinterpret_cast<uintptr_t>(object);
  if (map->size() >= 4096 && !map->contains(key)) {
    std::erase_if(*map, [now](const auto& item) { return now - item.second.seen > 2000 && !item.second.model_hidden; });
    if (map->size() >= 4096) return nullptr;
  }
  auto& entry = (*map)[key];
  if (entry.agent != key || entry.data != reinterpret_cast<uintptr_t>(data) || entry.id != id
      || (entry.seen && now - entry.seen > 2000 && !entry.model_hidden)) {
    entry = {};
    entry.agent = key;
    entry.data = reinterpret_cast<uintptr_t>(data);
    entry.id = id;
  }
  entry.seen = now;
  return &entry;
}

inline Entry* FindEntry(uintptr_t address, bool create, uint64_t now) {
  auto found = entries.find(address);
  if (found != entries.end()) return &found->second;
  if (!create) return nullptr;
  if (entries.size() >= 4096) {
    std::erase_if(entries, [now](const auto& item) { return now - item.second.seen > 2000; });
    if (entries.size() >= 4096) return nullptr;
  }
  return &entries.try_emplace(address).first->second;
}

inline bool Outside(const std::array<Vec3, 8>& points, float padding) {
  bool behind = true, left = true, right = true, below = true, above = true;
  for (const auto& p : points) {
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
    behind &= p.z < -0.1f;
    left &= p.x < -padding;
    right &= p.x > 1.f + padding;
    below &= p.y < -padding;
    above &= p.y > 1.f + padding;
  }
  if (behind) return true;
  for (const auto& p : points)
    if (p.z <= 0.1f) return false;
  return left || right || below || above;
}
inline bool Advance(Entry* entry, bool outside, uint64_t now, uint64_t delay_ms) {
  if (!outside) {
    entry->since = 0;
    entry->denying = false;
    return false;
  }
  if (!entry->since) entry->since = now;
  entry->denying = now - entry->since >= delay_ms;
  return entry->denying;
}
inline bool ProjectEntry(Entry* entry, const Vec3& position, float extent, uint64_t now) {
  void* camera = main_camera();
  if (!camera) return Advance(entry, false, now, 0);
  if (entry->camera != reinterpret_cast<uintptr_t>(camera)) {
    entry->camera = reinterpret_cast<uintptr_t>(camera);
    entry->checked = 0;
    entry->since = 0;
  }
  if (!entry->checked || now - entry->checked >= static_cast<uint64_t>(requested_refresh.load() * 1000.f)) {
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
      return Advance(entry, false, now, 0);
    std::array<Vec3, 8> viewport;
    for (size_t i = 0; i < viewport.size(); ++i) {
      const Vec3 corner{position.x + (i & 1 ? extent : -extent), position.y + (i & 2 ? extent * 2.f : -0.5f), position.z + (i & 4 ? extent : -extent)};
      project(camera, &corner, 2, &viewport[i]);
    }

    entry->outside = Outside(viewport, requested_margin.load() * 0.01f);
    entry->checked = now;
  }
  return Advance(entry, entry->outside, now, static_cast<uint64_t>(requested_delay.load() * 1000.f));
}
inline bool Reject(void* agent) {
  SyncGeneration();
  if (!agent) return false;
  auto* bytes = static_cast<uint8_t*>(agent);
  auto* data = *reinterpret_cast<uint8_t**>(bytes + 0x28);
  if (!data || bytes[0x51]) return false;
  const auto address = reinterpret_cast<uintptr_t>(agent);
  const uint64_t now = GetTickCount64();
  auto* timer = FindEntry(address, true, now);
  if (!timer) return false;
  auto& entry = *timer;
  const bool loaded = *reinterpret_cast<void**>(bytes + 0x30) != nullptr;
  const int id = *reinterpret_cast<int*>(bytes + 0x18);
  if (entry.agent != address || entry.data != reinterpret_cast<uintptr_t>(data) || entry.id != id
      || (entry.seen && now - entry.seen > 2000)) {
    entry = {};
    entry.agent = address;
    entry.data = reinterpret_cast<uintptr_t>(data);
    entry.id = id;
  }
  entry.seen = now;

  if (!loaded && (*reinterpret_cast<void**>(bytes + 0x40) || *reinterpret_cast<void**>(bytes + 0x68))) {
    return Advance(&entry, false, now, 0);
  }
  const float distance_sq = *reinterpret_cast<float*>(bytes + 0x58);
  const float near_distance = requested_protection.load();
  if (!std::isfinite(distance_sq) || distance_sq < 0 || distance_sq <= near_distance * near_distance) {
    return Advance(&entry, false, now, 0);
  }
  if (loaded) {
    auto* crowd = *reinterpret_cast<uint8_t**>(bytes + 0x48);
    if (!crowd) crowd = *reinterpret_cast<uint8_t**>(*reinterpret_cast<uint8_t**>(bytes + 0x30) + 0x218);
    if (!crowd) return Advance(&entry, false, now, 0);
    auto* lod = *reinterpret_cast<uint8_t**>(crowd + lod_offset);
    if (!lod) return Advance(&entry, false, now, 0);
    if (entry.lod && entry.lod != reinterpret_cast<uintptr_t>(lod)) lod_agents.erase(entry.lod);
    entry.lod = reinterpret_cast<uintptr_t>(lod);
    if (lod_agents.size() >= 4096 && !lod_agents.contains(entry.lod)) lod_agents.clear();
    lod_agents.insert_or_assign(entry.lod, address);
    if (lod[0x38]) return Advance(&entry, false, now, 0);
    if (lod[0x4f]) return Advance(&entry, false, now, 0);
    if (in_dialog(lod, nullptr)) return Advance(&entry, false, now, 0);
  }
  Vec3 position;
  std::memcpy(&position, data + 0x3c, sizeof(position));
  return ProjectEntry(&entry, position, 1.5f, now);
}
inline bool HookedBlocked(void* agent, void* method) {
  const bool original = blocked(agent, method);
  if (original || !active.load() || failed.load()) return original;
  bool result = false;
  __try {
    result = Reject(agent);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    failed = true;
  }
  return original || result;
}
inline bool HookedCache(void* self, const void* position, float radius, void* method) {
  const bool original = rebuild_cache(self, position, radius, method);
  const uint64_t now = GetTickCount64();
  if (failed.load() || (!active.load() && now >= recovery_until.load())) return original;
  if (original || self != reevaluate_manager || now - last_reevaluate >= static_cast<uint64_t>(requested_refresh.load() * 1000.f)) {
    last_reevaluate = now;
    reevaluate_manager = self;

    return true;
  }
  return false;
}
inline bool RejectModel(void* self) {
  SyncGeneration();
  if (!self) return false;
  auto* bytes = static_cast<uint8_t*>(self);
  const bool atmospheric = bytes[0x4c] != 0;
  if (!(atmospheric ? active.load() : npc_active.load())) return false;
  auto* comp = *reinterpret_cast<uint8_t**>(bytes + 0x20);
  if (!comp) return false;
  const uint64_t now = GetTickCount64();
  auto* entry = IdentityEntry(&model_entries, self, comp, 0, now);
  if (!entry) return false;
  const float distance = *reinterpret_cast<float*>(bytes + 0x2c);
  if (bytes[0x38] || bytes[0x4f] || in_dialog(self, nullptr)
      || !std::isfinite(distance) || distance <= requested_protection.load())
    return Advance(entry, false, now, 0);

  auto* entity = *reinterpret_cast<uint8_t**>(comp + 0x50);
  auto* transform = entity ? *reinterpret_cast<uint8_t**>(entity + 0xb0) : nullptr;
  if (!transform) return Advance(entry, false, now, 0);
  Vec3 position;
  std::memcpy(&position, transform + 0x90, sizeof(position));
  return ProjectEntry(entry, position, 1.5f, now);
}
inline bool CameraRejectsLod(void* self) {
  if (failed.load() || (!active.load() && !npc_active.load())) return false;
  __try {
    if (active.load() && local_generation == generation.load()) {
      const auto found = lod_agents.find(reinterpret_cast<uintptr_t>(self));
      if (found != lod_agents.end()) {
        const auto* entry = FindEntry(found->second, false, GetTickCount64());
        if (entry && entry->lod == reinterpret_cast<uintptr_t>(self) && GetTickCount64() - entry->seen < 2000) {
          auto* bytes = static_cast<uint8_t*>(self);
          return entry->denying && !bytes[0x38] && !bytes[0x4f] && !in_dialog(self, nullptr);
        }
      }
    }
    return RejectModel(self);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    failed = true;
    return false;
  }
}
inline void ApplyModelTransition(void* self) {
  SyncGeneration();
  auto* bytes = static_cast<uint8_t*>(self);
  if (!bytes) return;
  if (bytes[0x4c]) return;
  const bool reject = !failed.load() && npc_active.load() && RejectModel(self);
  const auto found = model_entries.find(reinterpret_cast<uintptr_t>(self));
  if (found == model_entries.end()) return;
  auto& entry = found->second;
  if (entry.data != reinterpret_cast<uintptr_t>(*reinterpret_cast<void**>(bytes + 0x20))) return;
  void* avatar = get_avatar(self, nullptr);
  if (!avatar) return;
  const uint64_t now = GetTickCount64();
  if (reject) {
    if ((!entry.model_hidden || bytes[0x3d] || avatar_visible(avatar, nullptr))
        && (!entry.transition || now - entry.transition >= 100)) {
      hide_model(self, nullptr);
      entry.model_hidden = true;
      entry.transition = now;
    }
  } else if (entry.model_hidden) {
    if (can_load(self, nullptr) || !can_unload(self, nullptr)) {
      const bool previous = restoring_model;
      restoring_model = true;
      __try {
        show_model(self, nullptr);
      } __finally {
        restoring_model = previous;
      }

      if (bytes[0x3d]) {
        entry.model_hidden = false;
        entry.transition = 0;
      }
    }
  }
}

using LodManagerTick = void (*)(void*, void*, float, void*);
inline LodManagerTick lod_manager_tick = nullptr;
inline void* (*get_lod_manager)(void*) = nullptr;
inline int (*cpu_budget)(void*) = nullptr;
inline const int* budget_model_cap = nullptr;
inline const int* budget_crowd_cap = nullptr;
inline const int* budget_moving_reserve = nullptr;
inline void** budget_npc_manager = nullptr;
inline thread_local void* ranking_manager = nullptr;
inline thread_local void* ranking_list = nullptr;
inline thread_local int ranking_version = 0;
inline thread_local std::vector<int> rank_credits, crowd_rank_credits;
inline thread_local void* ranking_crowd_list = nullptr;
inline thread_local int ranking_crowd_version = 0;

inline bool ReleasesModelSlot(void* self) {
  if (!self || failed.load()) return false;
  auto* bytes = static_cast<uint8_t*>(self);
  if (bytes[0x3d]) return false;
  if (bytes[0x4c]) {
    const float distance = *reinterpret_cast<float*>(bytes + 0x2c);
    if (!active.load() || !std::isfinite(distance) || distance <= requested_protection.load()
        || !CameraRejectsLod(self)) return false;
  } else {
    if (!npc_active.load()) return false;
    const auto found = model_entries.find(reinterpret_cast<uintptr_t>(self));
    if (found == model_entries.end() || !found->second.model_hidden
        || found->second.data != reinterpret_cast<uintptr_t>(*reinterpret_cast<void**>(bytes + 0x20))) return false;

    if (!RejectModel(self)) return false;
  }
  void* avatar = get_avatar(self, nullptr);
  return avatar && !avatar_visible(avatar, nullptr);
}

inline int BuildRankCredits(void* manager, std::vector<int>* credits, size_t list_offset = 0x20) {
  auto* list = manager ? *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(manager) + list_offset) : nullptr;
  if (!list) return -1;
  const int count = *reinterpret_cast<int*>(list + 0x18);
  auto* items = *reinterpret_cast<uint8_t**>(list + 0x10);
  if (count < 0 || count > 4096 || (count && (!items || *reinterpret_cast<uintptr_t*>(items + 0x18) < static_cast<uintptr_t>(count)))) return -1;
  const int version = *reinterpret_cast<int*>(list + 0x1c);
  credits->clear();
  credits->reserve(count + 1);
  credits->push_back(0);
  for (int i = 0; i < count; ++i) {
    void* lod = *reinterpret_cast<void**>(items + 0x20 + i * sizeof(void*));
    credits->push_back(credits->back() + (ReleasesModelSlot(lod) ? 1 : 0));
  }
  if (*reinterpret_cast<int*>(list + 0x1c) != version || *reinterpret_cast<int*>(list + 0x18) != count) {
    credits->clear();
    return -1;
  }
  return count;
}
inline int EffectiveModelRank(void* self, int rank) {
  if (!ranking_manager || rank < 0 || (!npc_active.load() && !active.load()) || failed.load()) return rank;
  if (rank_credits.empty()) {
    if (BuildRankCredits(ranking_manager, &rank_credits) < 0) return rank;
    ranking_list = *reinterpret_cast<void**>(static_cast<uint8_t*>(ranking_manager) + 0x20);
    ranking_version = *reinterpret_cast<int*>(static_cast<uint8_t*>(ranking_list) + 0x1c);
  }
  auto* list = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(ranking_manager) + 0x20);
  if (list != ranking_list || *reinterpret_cast<int*>(list + 0x1c) != ranking_version
      || *reinterpret_cast<int*>(list + 0x18) != static_cast<int>(rank_credits.size()) - 1) return rank;
  const int count = static_cast<int>(rank_credits.size()) - 1;
  int reclaimed = 0;
  if (rank < count) {
    auto* items = *reinterpret_cast<uint8_t**>(list + 0x10);
    if (*reinterpret_cast<void**>(items + 0x20 + rank * sizeof(void*)) != self) return rank;
    reclaimed = rank_credits[rank];
  } else {
    if (crowd_rank_credits.empty()) {
      if (BuildRankCredits(ranking_manager, &crowd_rank_credits, 0x30) < 0) return rank;
      ranking_crowd_list = *reinterpret_cast<void**>(static_cast<uint8_t*>(ranking_manager) + 0x30);
      ranking_crowd_version = *reinterpret_cast<int*>(static_cast<uint8_t*>(ranking_crowd_list) + 0x1c);
    }
    auto* crowd_list = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(ranking_manager) + 0x30);
    const int index = rank - count;
    if (crowd_list != ranking_crowd_list || *reinterpret_cast<int*>(crowd_list + 0x1c) != ranking_crowd_version
        || *reinterpret_cast<int*>(crowd_list + 0x18) != static_cast<int>(crowd_rank_credits.size()) - 1
        || index >= static_cast<int>(crowd_rank_credits.size()) - 1) return rank;
    auto* items = *reinterpret_cast<uint8_t**>(crowd_list + 0x10);
    if (*reinterpret_cast<void**>(items + 0x20 + index * sizeof(void*)) != self) return rank;
    reclaimed = rank_credits.back() + crowd_rank_credits[index];
  }
  return rank - reclaimed;
}
inline void HookedDowngradeLodTick(void* self, float delta, void* camera, int rank, void* method) {
  int effective_rank = rank;
  __try {
    if (self) effective_rank = EffectiveModelRank(self, rank);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    failed = true;
  }
  downgrade_lod_tick(self, delta, camera, effective_rank, method);
}
inline void HookedLodManagerTick(void* self, void* all_entities, float delta, void* method) {
  if ((!npc_active.load() && !active.load()) || failed.load() || ranking_manager) {
    lod_manager_tick(self, all_entities, delta, method);
    return;
  }
  ranking_manager = self;
  ranking_list = nullptr;
  ranking_crowd_list = nullptr;
  rank_credits.clear();
  crowd_rank_credits.clear();
  __try {
    lod_manager_tick(self, all_entities, delta, method);
  } __finally {
    ranking_manager = nullptr;
    ranking_list = nullptr;
    ranking_crowd_list = nullptr;
    rank_credits.clear();
    crowd_rank_credits.clear();
  }
}
inline int ReclaimCrowdBudget(int original) {
  void* manager = get_lod_manager(nullptr);
  static thread_local std::vector<int> credits;
  const int regular_count = BuildRankCredits(manager, &credits);
  if (regular_count < 0 || credits.back() == 0) return original;
  auto* npc_manager = static_cast<uint8_t*>(*budget_npc_manager);
  if (!npc_manager) return original;
  const int cap = *budget_model_cap, crowd_cap = *budget_crowd_cap;
  const int moving = *budget_moving_reserve, other = *reinterpret_cast<int*>(npc_manager + 0xb8);
  if (cap < 0 || cap > 10000 || crowd_cap < 0 || crowd_cap > 10000 || moving < 0 || moving > 10000 || other < 0 || other > 10000) return original;
  const int other_capacity = crowd_cap - moving - other;

  if (original != std::max(0, std::min(other_capacity, cap - regular_count))) return original;
  return std::max(0, std::min(other_capacity, cap - (regular_count - credits.back())));
}
inline int HookedCpuBudget(void* method) {
  const int original = cpu_budget(method);
  if (!npc_active.load() || failed.load()) return original;
  __try {
    return ReclaimCrowdBudget(original);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    failed = true;
    return original;
  }
}
inline void HookedLodTick(void* self, float delta, void* camera, int rank, void* method) {
  if (!failed.load() && self) {
    __try {
      auto* bytes = static_cast<uint8_t*>(self);
      const bool selected = bytes[0x4c] ? active.load() : npc_active.load();
      if (selected || GetTickCount64() < recovery_until.load()) {
        auto* countdown = reinterpret_cast<float*>(bytes + 0x14);
        const float interval = requested_refresh.load();
        if (std::isfinite(*countdown) && *countdown > interval) {
          *countdown = interval;
        }
        CameraRejectsLod(self);
      }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
      failed = true;
    }
  }
  int effective_rank = rank;
  __try {
    if (self) effective_rank = EffectiveModelRank(self, rank);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    failed = true;
  }
  lod_tick(self, delta, camera, effective_rank, method);
  __try {
    ApplyModelTransition(self);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    failed = true;
  }
}
inline bool HookedCanLoad(void* self, void* method) {
  const bool original = can_load(self, method);
  return original && !CameraRejectsLod(self);
}
inline bool HookedCanUnload(void* self, void* method) {
  const bool original = can_unload(self, method);
  return original || CameraRejectsLod(self);
}
inline std::array<void*, 11> hook_entries{};
inline std::array<std::array<uint8_t, 16>, 11> hook_patched{};
inline bool UpdateHooks(bool attach) {
  if (!attach) {
    for (size_t i = 0; i < hook_entries.size(); ++i)
      if (std::memcmp(hook_entries[i], hook_patched[i].data(), hook_patched[i].size())) return false;
  } else {
    hook_entries = {reinterpret_cast<void*>(blocked), reinterpret_cast<void*>(rebuild_cache), reinterpret_cast<void*>(can_load), reinterpret_cast<void*>(can_unload), reinterpret_cast<void*>(lod_tick), reinterpret_cast<void*>(downgrade_lod_tick), reinterpret_cast<void*>(lod_manager_tick), reinterpret_cast<void*>(cpu_budget), reinterpret_cast<void*>(process_queue), reinterpret_cast<void*>(move_next), reinterpret_cast<void*>(avatar_fade)};
  }
  const bool updated = native_hooks::Update(attach ? "Off-camera entities install" : "Off-camera entities removal", [attach]() -> LONG {
    LONG result = attach ? native_hooks::Attach(&blocked, HookedBlocked) : native_hooks::Detach(&blocked, HookedBlocked);
    if (result == NO_ERROR) result = attach ? native_hooks::Attach(&rebuild_cache, HookedCache) : native_hooks::Detach(&rebuild_cache, HookedCache);
    if (result == NO_ERROR) result = attach ? native_hooks::Attach(&can_load, HookedCanLoad) : native_hooks::Detach(&can_load, HookedCanLoad);
    if (result == NO_ERROR) result = attach ? native_hooks::Attach(&can_unload, HookedCanUnload) : native_hooks::Detach(&can_unload, HookedCanUnload);
    if (result == NO_ERROR) result = attach ? native_hooks::Attach(&lod_tick, HookedLodTick) : native_hooks::Detach(&lod_tick, HookedLodTick);
    if (result == NO_ERROR) result = attach ? native_hooks::Attach(&downgrade_lod_tick, HookedDowngradeLodTick) : native_hooks::Detach(&downgrade_lod_tick, HookedDowngradeLodTick);
    if (result == NO_ERROR) result = attach ? native_hooks::Attach(&lod_manager_tick, HookedLodManagerTick) : native_hooks::Detach(&lod_manager_tick, HookedLodManagerTick);
    if (result == NO_ERROR) result = attach ? native_hooks::Attach(&cpu_budget, HookedCpuBudget) : native_hooks::Detach(&cpu_budget, HookedCpuBudget);
    if (result == NO_ERROR) result = attach ? native_hooks::Attach(&process_queue, HookedProcessQueue) : native_hooks::Detach(&process_queue, HookedProcessQueue);
    if (result == NO_ERROR) result = attach ? native_hooks::Attach(&move_next, HookedMoveNext) : native_hooks::Detach(&move_next, HookedMoveNext);
    if (result == NO_ERROR) result = attach ? native_hooks::Attach(&avatar_fade, HookedAvatarFade) : native_hooks::Detach(&avatar_fade, HookedAvatarFade);
    return result;
  });
  if (updated && attach)
    for (size_t i = 0; i < hook_entries.size(); ++i)
      std::memcpy(hook_patched[i].data(), hook_entries[i], hook_patched[i].size());
  return updated;
}
inline bool Resolve() {
  const char* stage = "camera API";
  const auto refuse = [&](const char* reason) {
    Log(reshade::log::level::warning, (std::string("Endfield NPC unloading: ") + stage + ": " + reason).c_str());
    return false;
  };
  if (!compatibility::Require(compatibility::Feature::OffCamera)) return false;
  auto module = GetModuleHandleW(L"GameAssembly.dll");
  void* (*resolve_icall)(const char*) = nullptr;
  if (!ResolveExport(module, "il2cpp_resolve_icall", &resolve_icall)) return refuse("il2cpp_resolve_icall unavailable");
  main_camera = reinterpret_cast<decltype(main_camera)>(resolve_icall("UnityEngine.Camera::get_main()"));
  project = reinterpret_cast<decltype(project)>(resolve_icall("UnityEngine.Camera::WorldToViewportPoint_Injected(UnityEngine.Vector3&,UnityEngine.Camera/MonoOrStereoscopicEye,UnityEngine.Vector3&)"));
  auto image = FindImage("Gameplay.Beyond.dll");
  if (!image || !main_camera || !project) return refuse("Gameplay.Beyond or camera projection API unavailable");
  void* (*nested_types)(void*, void**) = nullptr;
  const char* (*class_name)(void*) = nullptr;
  int (*field_flags)(void*) = nullptr;
  if (!ResolveExport(module, "il2cpp_class_get_nested_types", &nested_types)
      || !ResolveExport(module, "il2cpp_class_get_name", &class_name)
      || !ResolveExport(module, "il2cpp_field_get_flags", &field_flags)) return refuse("nested-type metadata exports unavailable");
  const auto nested = [&](void* parent, const char* name) -> void* {
    void* found = nullptr;
    void* iterator = nullptr;
    if (parent) {
      while (void* candidate = nested_types(parent, &iterator)) {
        if (std::strcmp(class_name(candidate), name) != 0) continue;
        if (found) {
          Log(reshade::log::level::warning, (std::string("Endfield NPC unloading: duplicate nested class ") + name).c_str());
          return nullptr;
        }
        found = candidate;
      }
    }
    if (!found) {
      Log(reshade::log::level::warning, (std::string("Endfield NPC unloading: missing nested class ") + name).c_str());
    }
    return found;
  };
  void* controller = nested(class_from_name(image, "Beyond.Gameplay.Core", "AtmosphereNpcMgr"), "AtmosphereNpcAoiController");
  if (!controller) return false;
  void* agent = nested(controller, "AtmosphereNpcAoiAgent");
  void* creation_job = nested(controller, "AtmosphereNpcCpuCreateJob");
  if (!agent || !creation_job) return false;
  const auto resolve_method = [&](void* type, const char* name, int count, bool is_static, auto* target) {
    if (ResolveNativeMethod(type, name, count, is_static, target)) return true;
    char message[320];
    std::snprintf(message, sizeof(message), "Endfield NPC unloading: method resolution failed: %s.%s (arguments=%d, static=%d).",
                  type ? class_name(type) : "<missing class>", name, count, static_cast<int>(is_static));
    Log(reshade::log::level::warning, message);
    return false;
  };
  if (!resolve_method(class_from_name(image, "Beyond.NPC.Lod", "NpcCrowdLODDowngrade"), "PreUpdateLOD2", 3, false, &downgrade_lod_tick)
      || !resolve_method(class_from_name(image, "Beyond.NPC.Lod", "NPCCrowdLodManager"), "PreUpdate", 2, false, &lod_manager_tick)
      || !resolve_method(class_from_name(image, "Beyond.NPC.Lod", "NPCCrowdLodManager"), "Get", 0, true, &get_lod_manager)
      || !resolve_method(controller, "_GetAtmosphereCpuVisualBudget", 0, true, &cpu_budget)
      || !resolve_method(controller, "_ProcessAgentCreateAndDelete", 0, false, &process_queue)
      || !resolve_method(class_from_name(image, "Beyond.NPC.Avatar", "NPCAvatar"), "SetLodVisibleWithFade", 2, false, &avatar_fade)
      || !resolve_method(class_from_name(image, "Beyond.NPC.Lod", "NPCCrowdLOD"), "_SetLodInvisibleImmediately", 0, false, &hide_model)
      || !resolve_method(class_from_name(image, "Beyond.NPC.Lod", "NPCCrowdLOD"), "SetLodVisible", 0, false, &show_model)
      || !resolve_method(class_from_name(image, "Beyond.NPC.Lod", "NPCCrowdLOD"), "get_avatar", 0, false, &get_avatar)
      || !resolve_method(class_from_name(image, "Beyond.NPC.Avatar", "NPCAvatar"), "get_bIsVisible", 0, false, &avatar_visible)
      || !resolve_method(class_from_name(image, "Beyond.NPC.Lod", "NPCCrowdLOD"), "PreUpdateLOD2", 3, false, &lod_tick)
      || !resolve_method(controller, "_TryRebuildNearbyNpcCache", 2, false, &rebuild_cache)
      || !resolve_method(class_from_name(image, "Beyond.NPC.Lod", "NPCCrowdLOD"), "CanLoadModel", 0, false, &can_load)
      || !resolve_method(class_from_name(image, "Beyond.NPC.Lod", "NPCCrowdLOD"), "_CanUnloadModel", 0, false, &can_unload)
      || !resolve_method(controller, "_IsCpuVisualBlocked", 1, true, &blocked)
      || !resolve_method(class_from_name(image, "Beyond.NPC.Lod", "NPCCrowdLOD"), "GetIsDialogOrCutsceneEntity", 0, false, &in_dialog)) return false;

  stage = "NPC LOD layout";
  auto lod_type = class_from_name(image, "Beyond.NPC.Lod", "NPCCrowdLOD");
  if (!lod_type) return refuse("required field, layout or native method did not match");
  for (const auto& field : {std::pair{"<nextRenderLODTick>k__BackingField", 0x14},
                            std::pair{"<npcComp>k__BackingField", 0x20}, std::pair{"<playerDistance>k__BackingField", 0x2c},
                            std::pair{"<isLockLOD>k__BackingField", 0x38}, std::pair{"<isLoadedModel>k__BackingField", 0x3d}, std::pair{"<isAtmospheric>k__BackingField", 0x4c},
                            std::pair{"m_tempCloseUnloadMode", 0x4f}}) {
    auto handle = class_get_field_from_name(lod_type, field.first);
    if (!handle || (field_flags(handle) & 0x10) || field_get_offset(handle) != field.second) return refuse(field.first);
  }
    stage = "creation job layout";
  auto job_agent = class_get_field_from_name(creation_job, "agent");
  if (!job_agent || (field_flags(job_agent) & 0x10) || field_get_offset(job_agent) != 0x10) return refuse("required field, layout or native method did not match");
  // Resolve the inflated dictionary enumerator through each queue field's
  // actual generic type. Shared IL2CPP code is hooked only when both contracts
  // agree on the same implementation and the unboxed ABI matches.
  stage = "queue metadata exports";
  void* (*field_type)(void*) = nullptr;
  void* (*class_for_type)(void*) = nullptr;
  void* (*return_type)(void*) = nullptr;
  int32_t (*value_size)(void*, uint32_t*) = nullptr;
  if (!ResolveExport(module, "il2cpp_field_get_type", &field_type)
      || !ResolveExport(module, "il2cpp_class_from_type", &class_for_type)
      || !ResolveExport(module, "il2cpp_method_get_return_type", &return_type)
      || !ResolveExport(module, "il2cpp_class_value_size", &value_size)) return refuse("required field, layout or native method did not match");
  stage = "queue enumerator layout and implementation";
  move_next = nullptr;
  for (const char* name : {"m_agentsToCreate", "m_agentsCreating"}) {
    void* field = class_get_field_from_name(controller, name);
    void* dictionary = field ? class_for_type(field_type(field)) : nullptr;
    void* get_enumerator = FindUniqueMethod(dictionary, "GetEnumerator", 0);
    void* enumerator = get_enumerator ? class_for_type(return_type(get_enumerator)) : nullptr;
    uint32_t alignment = 0;
    if (!enumerator || value_size(enumerator, &alignment) != sizeof(QueueEnumerator)) return refuse("required field, layout or native method did not match");
    for (const auto& item : {std::pair{"_dictionary", 0x10}, std::pair{"_version", 0x18},
                             std::pair{"_index", 0x1c}, std::pair{"_current", 0x20}, std::pair{"_getEnumeratorRetType", 0x30}}) {
      void* member = class_get_field_from_name(enumerator, item.first);
      if (!member || field_get_offset(member) != item.second) return refuse(item.first);
    }
    MoveNext resolved = nullptr;
    if (!resolve_method(enumerator, "MoveNext", 0, false, &resolved)
        || (move_next && move_next != resolved)) return refuse("required field, layout or native method did not match");
    move_next = resolved;
  }
  for (const auto& field : {std::pair{"m_agentsToCreate", 0x148}, std::pair{"m_agentsCreating", 0x188}}) {
    auto handle = class_get_field_from_name(controller, field.first);
    if (!handle || (field_flags(handle) & 0x10) || field_get_offset(handle) != field.second) return refuse(field.first);
  }
  stage = "budget metadata exports";
  void* (*static_data)(void*) = nullptr;
  void (*class_init)(void*) = nullptr;
  if (!ResolveExport(module, "il2cpp_class_get_static_field_data", &static_data)
      || !ResolveExport(module, "il2cpp_runtime_class_init", &class_init)) return refuse("required field, layout or native method did not match");
  stage = "budget classes";
  auto lod_manager_type = class_from_name(image, "Beyond.NPC.Lod", "NPCCrowdLodManager");
  auto atmosphere_type = class_from_name(image, "Beyond.Gameplay.Core", "AtmosphereNpcMgr");
  auto npc_manager_type = class_from_name(image, "Beyond.Gameplay.Core", "NpcManager");
  auto world_type = class_from_name(image, "Beyond.Gameplay.Core", "GameWorld");
  auto settings_type = class_from_name(image, "Beyond.NPC.Lod", "NPCCrowdLODSetting");
  auto aoi_type = class_from_name(image, "Beyond.Gameplay.Core", "AtmosphereNpcAoiSetting");
  if (!lod_manager_type || !atmosphere_type || !npc_manager_type || !world_type || !settings_type || !aoi_type) return refuse("required field, layout or native method did not match");
  struct BudgetField {
    void* type;
    const char* name;
    size_t offset;
    bool is_static;
  };
  for (const auto& field : {BudgetField{lod_manager_type, "m_lods", 0x20, false}, BudgetField{lod_manager_type, "m_standOnlyNpcLods", 0x30, false},
                            BudgetField{npc_manager_type, "m_proxyMissionNpcCount", 0xb8, false},
                            BudgetField{atmosphere_type, "s_movingNpcCountLimit", 0x24, true},
                            BudgetField{world_type, "npcManager", 0x70, true},
                            BudgetField{settings_type, "s_maxNPCRenderNum", 0x1c, true},
                            BudgetField{aoi_type, "s_maxAtmosphereCpuNpcCount", 0x24, true}}) {
    auto handle = class_get_field_from_name(field.type, field.name);
    if (!handle || ((field_flags(handle) & 0x10) != 0) != field.is_static || field_get_offset(handle) != field.offset) {
      char message[256];
      std::snprintf(message, sizeof(message), "Endfield enhancer: NPC budget field validation failed: %s.%s expected_offset=%zu actual_offset=%td expected_static=%d actual_static=%d.",
                    class_name(field.type), field.name, field.offset, handle ? static_cast<ptrdiff_t>(field_get_offset(handle)) : -1,
                    static_cast<int>(field.is_static), handle ? static_cast<int>((field_flags(handle) & 0x10) != 0) : -1);
      Log(reshade::log::level::warning, message);
      return refuse("required field, layout or native method did not match");
    }
  }
  stage = "budget static storage";
  class_init(atmosphere_type);
  class_init(world_type);
  class_init(settings_type);
  class_init(aoi_type);
  auto* atmosphere_data = static_cast<uint8_t*>(static_data(atmosphere_type));
  auto* world_data = static_cast<uint8_t*>(static_data(world_type));
  auto* settings_data = static_cast<uint8_t*>(static_data(settings_type));
  auto* aoi_data = static_cast<uint8_t*>(static_data(aoi_type));
  if (!atmosphere_data || !world_data || !settings_data || !aoi_data) return refuse("required field, layout or native method did not match");
  budget_model_cap = reinterpret_cast<int*>(settings_data + 0x1c);
  budget_crowd_cap = reinterpret_cast<int*>(aoi_data + 0x24);
  budget_moving_reserve = reinterpret_cast<int*>(atmosphere_data + 0x24);
  budget_npc_manager = reinterpret_cast<void**>(world_data + 0x70);
  stage = "agent and crowd layouts";
  auto crowd = class_from_name(image, "Beyond.NPC", "NPCCrowdEntityComponent");
  if (!agent || !crowd) return refuse("required field, layout or native method did not match");
  struct Field {
    const char* name;
    size_t offset;
  };
  for (auto field : {Field{"nameHash", 0x18}, Field{"runtimeData", 0x28}, Field{"entity", 0x30}, Field{"m_cachedCrowd", 0x48}, Field{"m_cpuCreateJob", 0x40}, Field{"preloadHandle", 0x68}, Field{"isCreature", 0x51}, Field{"currentDistanceSq", 0x58}}) {
    auto handle = class_get_field_from_name(agent, field.name);
    if (!handle || (field_flags(handle) & 0x10) || field_get_offset(handle) != field.offset) return refuse(field.name);
  }
  auto entity_type = class_from_name(image, "Beyond.Gameplay.Core", "Entity");
  if (!entity_type) return refuse("required field, layout or native method did not match");
  auto crowd_field = class_get_field_from_name(entity_type, "<npcCrowd>k__BackingField");
  if (!crowd_field || (field_flags(crowd_field) & 0x10) || field_get_offset(crowd_field) != 0x218) return refuse("required field, layout or native method did not match");
  auto lod_field = class_get_field_from_name(crowd, "lod");
  if (!lod_field) return refuse("required field, layout or native method did not match");
  lod_offset = field_get_offset(lod_field);
  if (lod_offset < 0x100 || lod_offset > 0x400 || lod_offset % 8) return refuse("required field, layout or native method did not match");
  return true;
}
}  // namespace detail
inline void Shutdown();
inline void OnPresent() {
  using namespace detail;
  nearest = closest_first >= 0.5f;
  npc_loading::automatic_loading = false;
  static std::array<float, 6> previous{-1, -1, -1, -1, -1, -1};
  const std::array<float, 6> values{enabled, delay, margin, protection, npcs_enabled, refresh_interval};
  if (values != previous) {
    if ((previous[0] >= 0.5f && enabled < 0.5f) || (previous[4] >= 0.5f && npcs_enabled < 0.5f)) recovery_until = GetTickCount64() + 5000;
    active = false;
    npc_active = false;
    requested_refresh = std::isfinite(refresh_interval) ? std::clamp(refresh_interval, 0.05f, 1.f) : 0.1f;
    requested_delay = std::isfinite(delay) ? std::clamp(delay, 0.5f, 10.f) : 2.f;
    requested_margin = std::isfinite(margin) ? std::clamp(margin, 0.f, 100.f) : 25.f;
    requested_protection = std::isfinite(protection) ? std::clamp(protection, 5.f, 100.f) : 15.f;
    ++generation;
    previous = values;
  }
  if (failed) {
    if (!unavailable) Log(reshade::log::level::warning, "Endfield enhancer: off-camera entity override stopped after an invalid runtime read; vanilla eligibility restored.");
    unavailable = true;
    active = false;
    npc_active = false;
    return;
  }
  if (enabled < 0.5f && npcs_enabled < 0.5f) {
    if (GetTickCount64() >= recovery_until.load()) Shutdown();
    active = false;
    npc_active = false;
    return;
  }
  if (!installed) {
    if (!compatibility::Allowed(compatibility::Feature::OffCamera)) return;
    if (!enhancer::detail::ResolveApi()) return;
    bool ok = false;
    __try {
      ok = compatibility::Validate(compatibility::Feature::OffCamera, Resolve);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (!ok || !UpdateHooks(true)) {
      failed = true;
      unavailable = true;
      Log(reshade::log::level::warning, "Endfield enhancer: off-camera entity unload refused unsupported build, fields or hooks.");
      return;
    }
    installed = true;
    compatibility::Activated(compatibility::Feature::OffCamera, true);
  }
  active = enabled >= 0.5f;
  npc_active = npcs_enabled >= 0.5f;
  npc_loading::automatic_loading = active.load();
}
inline void Shutdown() {
  npc_loading::automatic_loading = false;
  detail::active = false;
  detail::npc_active = false;
  if (detail::installed && !detail::UpdateHooks(false))
    enhancer::detail::Log(reshade::log::level::error, "Endfield enhancer: off-camera entity hook detach failed.");
  else
    detail::installed = false;
}
}  // namespace endfield::npc_offcamera

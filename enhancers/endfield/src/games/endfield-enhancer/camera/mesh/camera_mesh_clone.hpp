inline void (*native_awake)(void*) = nullptr;
inline void* clone_awake_return = nullptr;
inline bool clone_unavailable = false;
struct CloneAwakeScope {
  void* source = nullptr;
  void* deferred = nullptr;
  bool unexpected = false;
  inline static thread_local CloneAwakeScope* current = nullptr;
  explicit CloneAwakeScope(void* native_source) : source(native_source) {
    if (!source || current) throw std::runtime_error("Invalid or nested mesh clone");
    current = this;
  }
  ~CloneAwakeScope() { current = nullptr; }
  CloneAwakeScope(const CloneAwakeScope&) = delete;
  CloneAwakeScope& operator=(const CloneAwakeScope&) = delete;
};
inline void HookedMeshAwake(void* mesh) {
  auto* scope = CloneAwakeScope::current;
  if (scope && _ReturnAddress() == clone_awake_return && mesh != scope->source) {
    if (scope->deferred && scope->deferred != mesh) scope->unexpected = true;
    scope->deferred = mesh;
    return;
  }
  native_awake(mesh);
}
inline bool ResolveCloneAwake() {
  if (native_awake) return true;
  if (!ResolveExport(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_resolve_icall", &resolve)) return false;
  const auto module = GetModuleHandleW(L"UnityPlayer.dll");
  // Reviewed 1.6 Mesh awake: registration, optional-data branch, and upload.
  // Defer the entire initializer; restoration invokes it after buffer repair.
  constexpr auto awake = native_resolver::Pattern(
      "40534883ec2080797c00488bd9752a83b9e001000000488b054307d701751a448b4108488d542430488b4810e89f0000008b08898be0010000488d8b98010000e88bb506004885c074654883bb80010000007408488bcbe84412000083bb54010000007512488b0db412df01e83ff64400898354010000807b7c00752c488b0dcc4dd9018b5308488b8998000000e88db4f8ff83bbe001000000740d488bcb4883c4205be9b7acf8ff4883c4205bc3807b7c0075a7807b7900488bcb0f94c2e81c080000eb96",
      "ffffffffffffffffffffffffffff00ffffffffffffffffffff00000000ff00ffffffffffffffffffffffffffff00000000ffffffffffffffffffffffffffffffff00000000ffffffff00ffffffffffffffffff00ffffffff00000000ffffffffffffffff00ffffff00000000ff00000000ffffffffffffffffffffff00ffffff00000000ffffffffffffffffffffff00000000ffffffffffffffff00ffffffffffffffffff00000000ffffffffffffffffffffff00ffffffffffffffffffffff00000000ff00");
  constexpr auto caller = native_resolver::Pattern(
      "41ffd04983c6184883ed010f8585fdffff4c8bbc24b80000004c8b642420",
      "ffffffffffffffffffffffffff00000000ffffffffffffffffffffffffff");
  const auto* target = static_cast<const uint8_t*>(native_resolver::FindUnique(module, awake));
  const auto* call = static_cast<const uint8_t*>(native_resolver::FindUnique(module, caller));
  if (!target || !call) return MeshFailure("clone initialization code missing or ambiguous");
  DWORD64 image_base = 0;
  auto* function = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(target), &image_base, nullptr);
  if (!function || image_base + function->BeginAddress != reinterpret_cast<DWORD64>(target))
    return MeshFailure("clone initializer is not a function entry");
  // Independently anchor its upload callee to the named Unity upload wrapper.
  const auto* wrapper = static_cast<const uint8_t*>(resolve("UnityEngine.Mesh::UploadMeshDataImpl"));
  if (!compatibility::ExecutableTarget(module, wrapper)) return false;
  const auto relative = [](const uint8_t* instruction) {
    int32_t displacement = 0;
    std::memcpy(&displacement, instruction + 1, sizeof(displacement));
    return instruction + 5 + displacement;
  };
  bool upload_matches = false;
  for (size_t i = 0; i < 128; ++i) {
    if (!compatibility::ExecutableTarget(module, wrapper + i + 10)) break;
    constexpr uint8_t prefix[]{0x48, 0x8b, 0xc8, 0x0f, 0x95, 0xc2, 0xe8};
    if (!std::memcmp(wrapper + i, prefix, sizeof(prefix))
        && relative(wrapper + i + 6) == relative(target + 0xbf)) upload_matches = true;
  }
  const auto core = FindImage("UnityEngine.CoreModule.dll");
  auto* type = class_from_name(core, "UnityEngine", "Object");
  auto* field = type ? class_get_field_from_name(type, "m_CachedPtr") : nullptr;
  if (!upload_matches || !field || field_get_offset(field) != 0x10)
    return MeshFailure("clone initialization ABI validation failed");
  native_awake = reinterpret_cast<decltype(native_awake)>(const_cast<uint8_t*>(target));
  clone_awake_return = const_cast<uint8_t*>(call + 3);
  return true;
}

// Named Unity buffer APIs used only while head hiding is requested.
// Buffer copies honor the source and destination allocation offsets.
inline size_t mesh_array_header = 0;
inline bool mesh_api_ready = false;
inline void* mesh_buffer_class = nullptr;
inline void* mesh_byte_class = nullptr;
inline Il2CppMethod mesh_buffer_ctor = nullptr, mesh_buffer_dispose = nullptr;
inline void* (*mesh_object_new)(void*) = nullptr;
inline void* (*mesh_array_new)(void*, uintptr_t) = nullptr;
inline void* (*mesh_vertex_buffer)(void*, int) = nullptr;
inline void* (*mesh_index_buffer)(void*) = nullptr;
inline int (*mesh_buffer_count)(void*) = nullptr, (*mesh_buffer_stride)(void*) = nullptr;
inline void (*mesh_copy_buffer_range)(void*, int, void*, int, int) = nullptr;
inline int (*mesh_buffer_offset)(void*) = nullptr;
inline void (*mesh_read_buffer)(void*, void*, int, int, int, int) = nullptr;
inline int mesh_copy_target = 0, mesh_source_target = 0;
inline int (*mesh_buffer_target)(void*) = nullptr;

inline bool MeshFailure(const std::string& reason) {
  static std::string previous;
  if (previous != reason) {
    previous = reason;
    Log(reshade::log::level::warning, ("Endfield head hiding: " + reason).c_str());
  }
  return false;
}

inline bool ResolveMeshApi(void* core) {
  if (mesh_api_ready) return true;
  size_t (*header_size)() = nullptr;
  int32_t (*value_size)(void*, uint32_t*) = nullptr;
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  if (!ResolveExport(module, "il2cpp_array_object_header_size", &header_size)
      || !ResolveExport(module, "il2cpp_class_value_size", &value_size)) return MeshFailure("array header/value size export missing");
  mesh_array_header = header_size();
  if (mesh_array_header < 16 || mesh_array_header > 128 || mesh_array_header % sizeof(void*)) return MeshFailure("invalid array header size: " + std::to_string(mesh_array_header));
  void* vector = class_from_name(core, "UnityEngine", "Vector3");
  void* x = vector ? class_get_field_from_name(vector, "x") : nullptr;
  uint32_t alignment = 0;
  if (!x || value_size(vector, &alignment) != 12) return MeshFailure("Vector3 layout mismatch");
  // Array copies and injected native calls use these value-type layouts.
  const auto layout = [&](const char* ns, const char* name, int size,
                          std::initializer_list<const char*> names, std::initializer_list<size_t> offsets) {
    void* type = class_from_name(core, ns, name);
    if (!type || value_size(type, &alignment) != size || names.size() != offsets.size()) return MeshFailure(std::string("value type size mismatch: ") + name);
    auto expected = offsets.begin();
    for (const char* field_name : names) {
      void* field = class_get_field_from_name(type, field_name);
      if (!field || field_get_offset(field) != field_get_offset(x) + *expected++) return MeshFailure(std::string("field layout mismatch: ") + name + "." + field_name);
    }
    return true;
  };
  if (field_get_offset(x) != 0x10
      || !layout("UnityEngine", "Vector3", 12, {"x", "y", "z"}, {0, 4, 8})
      || !layout("UnityEngine", "Matrix4x4", 64, {"m00", "m10", "m20", "m30", "m01", "m11", "m21", "m31", "m02", "m12", "m22", "m32", "m03", "m13", "m23", "m33"},
                 {0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 44, 48, 52, 56, 60})
      || !layout("UnityEngine", "Bounds", 24, {"m_Center", "m_Extents"}, {0, 12})
      || !layout("UnityEngine.Rendering", "VertexAttributeDescriptor", 16,
                 {"<attribute>k__BackingField", "<format>k__BackingField", "<dimension>k__BackingField", "<stream>k__BackingField"}, {0, 4, 8, 12})) return false;
  const auto bind = [](auto* target, const char* name) {
    *target = reinterpret_cast<std::remove_reference_t<decltype(*target)>>(resolve(name));
    return compatibility::ExecutableTarget(GetModuleHandleW(L"UnityPlayer.dll"), reinterpret_cast<void*>(*target))
           || MeshFailure(std::string("missing/non-executable Unity internal call: ") + name);
  };
  mesh_buffer_class = class_from_name(core, "UnityEngine", "GraphicsBuffer");
  mesh_byte_class = class_from_name(FindImage("mscorlib.dll"), "System", "Byte");
  mesh_buffer_ctor = FindMethod(core, "UnityEngine", "GraphicsBuffer", ".ctor", 3);
  mesh_buffer_dispose = FindMethod(core, "UnityEngine", "GraphicsBuffer", "Dispose", 0);
  void* (*nested)(void*, void**) = nullptr;
  const char* (*class_name)(void*) = nullptr;
  void (*get_static)(void*, void*) = nullptr;
  if (!mesh_buffer_class || !mesh_byte_class || !mesh_buffer_ctor || !mesh_buffer_dispose
      || !ResolveExport(module, "il2cpp_object_new", &mesh_object_new)
      || !ResolveExport(module, "il2cpp_array_new", &mesh_array_new)
      || !ResolveExport(module, "il2cpp_class_get_nested_types", &nested)
      || !ResolveExport(module, "il2cpp_class_get_name", &class_name)
      || !ResolveExport(module, "il2cpp_field_static_get_value", &get_static)) return MeshFailure("staging buffer metadata unavailable");
  mesh_copy_target = mesh_source_target = 0;
  void* iterator = nullptr;
  while (void* type = nested(mesh_buffer_class, &iterator)) {
    if (std::strcmp(class_name(type), "Target") != 0) continue;
    void* field = class_get_field_from_name(type, "CopyDestination");
    if (field) get_static(field, &mesh_copy_target);
    field = class_get_field_from_name(type, "CopySource");
    if (field) get_static(field, &mesh_source_target);
  }
  if (mesh_copy_target <= 0 || mesh_source_target <= 0) return MeshFailure("CopyDestination enum metadata unavailable");
  mesh_api_ready = bind(&mesh_vertex_buffer, "UnityEngine.Mesh::GetVertexBufferImpl")
      && bind(&mesh_index_buffer, "UnityEngine.Mesh::GetIndexBufferImpl")
      && bind(&mesh_buffer_count, "UnityEngine.GraphicsBuffer::get_count")
      && bind(&mesh_buffer_target, "UnityEngine.GraphicsBuffer::get_target")
      && bind(&mesh_buffer_stride, "UnityEngine.GraphicsBuffer::get_stride")
      && bind(&mesh_buffer_offset, "UnityEngine.GraphicsBuffer::get_offset")
      && bind(&mesh_copy_buffer_range, "UnityEngine.Graphics::CopyBufferOffsetImpl")
      && bind(&mesh_read_buffer, "UnityEngine.GraphicsBuffer::InternalGetData");
  return mesh_api_ready;
}
// Source wrappers reference the game's GPU allocation. Only the addon-owned
// CopyDestination buffer is read; no MeshData/CPU snapshot pointers are used.
inline bool CopyMeshBytes(void* mesh, int stream, std::vector<uint8_t>* output) {
  uint32_t source_root = 0, staging_root = 0, array_root = 0;
  bool copied = false;
  __try {
    __try {

      void* source = stream < 0 ? mesh_index_buffer(mesh) : mesh_vertex_buffer(mesh, stream);

      if (!source) return false;
      source_root = gc_new(source, false);
      if (!source_root) { Invoke(mesh_buffer_dispose, source); return false; }
      // Match Graphics.CopyBuffer validation before issuing any GPU command.
      const int source_target = mesh_buffer_target(gc_target(source_root));
      if ((source_target & mesh_source_target) == 0) {
        MeshFailure("source buffer lacks CopySource target (target=" + std::to_string(source_target) + "); mesh retained");
        return false;
      }
      const int count = mesh_buffer_count(gc_target(source_root));
      const int stride = mesh_buffer_stride(gc_target(source_root));
      const int source_offset = mesh_buffer_offset(gc_target(source_root));
      const uint64_t bytes = count > 0 && stride > 0 ? uint64_t(count) * stride : 0;
      if (!bytes || bytes > 8 * 1024 * 1024 || bytes % 2
          || source_offset < 0 || bytes > uint64_t(INT32_MAX - source_offset)) return false;
      void* staging = mesh_object_new(mesh_buffer_class);
      if (!staging) return false;
      staging_root = gc_new(staging, false);
      if (!staging_root) return false;
      int staging_stride = bytes % 4 ? 2 : 4;
      int staging_count = static_cast<int>(bytes / staging_stride);
      void* args[]{&mesh_copy_target, &staging_count, &staging_stride};
      void* exception = nullptr;

      runtime_invoke(mesh_buffer_ctor, gc_target(staging_root), args, &exception);

      if (exception) return false;
      if ((mesh_buffer_target(gc_target(staging_root)) & mesh_copy_target) == 0
          || mesh_buffer_count(gc_target(staging_root)) != staging_count
          || mesh_buffer_stride(gc_target(staging_root)) != staging_stride) return false;
      const int staging_offset = mesh_buffer_offset(gc_target(staging_root));
      if (staging_offset < 0 || bytes > uint64_t(INT32_MAX - staging_offset)) return false;
      // Mesh GraphicsBuffers are slices of pooled allocations in this engine.
      // CopyBufferImpl copies the backing allocation and ignores the slice.
      // The offset variant takes absolute byte offsets and an explicit byte size.
      mesh_copy_buffer_range(gc_target(source_root), source_offset, gc_target(staging_root),
                             staging_offset, static_cast<int>(bytes));

      void* array = mesh_array_new(mesh_byte_class, static_cast<uintptr_t>(bytes));
      if (!array) return false;
      array_root = gc_new(array, true);
      if (!array_root) return false;

      mesh_read_buffer(gc_target(staging_root), gc_target(array_root), 0, 0, static_cast<int>(bytes), 1);

      output->resize(static_cast<size_t>(bytes));
      std::memcpy(output->data(), static_cast<const uint8_t*>(gc_target(array_root)) + mesh_array_header, static_cast<size_t>(bytes));
      copied = true;
    } __finally {

      if (array_root) gc_free(array_root);
      if (staging_root) { Invoke(mesh_buffer_dispose, gc_target(staging_root)); gc_free(staging_root); }
      if (source_root) { Invoke(mesh_buffer_dispose, gc_target(source_root)); gc_free(source_root); }

    }
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    copied = false;
  }
  return copied;
}
inline bool ReadMeshBytes(void* mesh, int stream, std::vector<uint8_t>* output) {
  if (!mesh_api_ready || !mesh || stream < -1 || stream > 3) return false;
  return CopyMeshBytes(mesh, stream, output) || MeshFailure("staged GPU buffer copy/read failed; original mesh retained");
}

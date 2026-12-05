#pragma once

// User-requested, bounded diagnostic. No buffer targets, mesh data or visibility
// are changed. Requests and their source wrappers stay on the camera thread.
namespace lens_probe::geometry_readback {
inline std::vector<uint32_t> candidates;
inline std::atomic_bool active{false};
struct Pending {
  movement::Root mesh, buffer;
  alignas(8) std::array<uint8_t, 16> request{};
  uint32_t geometry = 0;
  int stream = 0, bytes = 0;
  ULONGLONG serial = 0;
  bool submitted = false, consumed = false, warned = false;
};
inline std::vector<Pending> pending;
inline void (*request_buffer)(void*, int, int, void*, void*) = nullptr;
inline bool (*is_done)(void*) = nullptr, (*has_error)(void*) = nullptr;
inline int (*layer_count)(void*) = nullptr, (*layer_size)(void*) = nullptr;
inline void* (*data_raw)(void*, int) = nullptr;

inline void Resolve() {
  if (request_buffer) return;
  const auto core = FindImage("UnityEngine.CoreModule.dll");
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  const auto type = class_from_name(core, "UnityEngine.Rendering", "AsyncGPUReadbackRequest");
  int32_t (*value_size)(void*, uint32_t*) = nullptr;
  uint32_t (*header_size)() = nullptr;
  size_t (*field_offset)(void*) = nullptr;
  const void* (*field_type)(void*) = nullptr;
  int (*kind)(const void*) = nullptr;
  if (!type || !ResolveExport(module, "il2cpp_class_value_size", &value_size)
      || !ResolveExport(module, "il2cpp_object_header_size", &header_size)
      || !ResolveExport(module, "il2cpp_field_get_offset", &field_offset)
      || !ResolveExport(module, "il2cpp_field_get_type", &field_type)
      || !ResolveExport(module, "il2cpp_type_get_type", &kind))
    throw std::runtime_error("Lens readback metadata unavailable");
  uint32_t alignment = 0;
  const auto pointer = class_get_field_from_name(type, "m_Ptr");
  const auto version = class_get_field_from_name(type, "m_Version");
  if (value_size(type, &alignment) != 16 || alignment != 8 || !pointer || !version
      || kind(field_type(pointer)) != 24 || kind(field_type(version)) != 8
      || field_offset(pointer) != header_size() || field_offset(version) != header_size() + 8)
    throw std::runtime_error("Lens readback request layout mismatch");
  if (!ResolveExport(module, "il2cpp_resolve_icall", &mesh_runtime::resolve))
    throw std::runtime_error("Lens named binding resolver unavailable");
  if (!movement::Value<bool>(freecam::look::Method(class_from_name(core, "UnityEngine", "SystemInfo"), "get_supportsAsyncGPUReadback", 2, true), nullptr))
    throw std::runtime_error("Lens readback refused: graphics backend reports async GPU readback unsupported; no requests submitted");
  if (!mesh_runtime::ResolveMeshApi(core))
    throw std::runtime_error("Lens readback refused: required mesh buffer API unavailable; no requests submitted");
  const auto bind = [](auto* destination, const char* name) {
    auto address = mesh_runtime::resolve(name);
    if (!address || !compatibility::ExecutableTarget(GetModuleHandleW(L"UnityPlayer.dll"), address))
      throw std::runtime_error("Lens readback named binding unavailable");
    *destination = reinterpret_cast<std::remove_reference_t<decltype(*destination)>>(address);
  };
  bind(&is_done, "UnityEngine.Rendering.AsyncGPUReadbackRequest::IsDone_Injected");
  bind(&has_error, "UnityEngine.Rendering.AsyncGPUReadbackRequest::HasError_Injected");
  bind(&layer_count, "UnityEngine.Rendering.AsyncGPUReadbackRequest::GetLayerCount_Injected");
  bind(&layer_size, "UnityEngine.Rendering.AsyncGPUReadbackRequest::GetLayerDataSize_Injected");
  bind(&data_raw, "UnityEngine.Rendering.AsyncGPUReadbackRequest::GetDataRaw_Injected");
  // Set the ready sentinel last, after every dependency has validated.
  pending.reserve(4);
  bind(&request_buffer, "UnityEngine.Rendering.AsyncGPUReadback::Request_Internal_GraphicsBuffer_2_Injected");
}

inline void Poll() {
  for (auto it = pending.begin(); it != pending.end();) {
    try {
      if (it->submitted && !it->consumed) {
        if (!is_done(it->request.data())) {
          if (!it->warned && GetTickCount64() - it->serial > 10000) {
            Log(reshade::log::level::warning, "Lens readback still pending; retaining source, no GPU wait");
            it->warned = true;
          }
          ++it;
          continue;
        }
        // Data expires after completion. Never retry reading it on later frames.
        it->consumed = true;
        if (has_error(it->request.data()) || layer_count(it->request.data()) != 1
            || layer_size(it->request.data()) != it->bytes)
          throw std::runtime_error("Lens readback failed or returned unexpected data size");
        std::vector<uint8_t> bytes(it->bytes);
        SIZE_T copied = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), data_raw(it->request.data(), 0), bytes.data(), bytes.size(), &copied)
            || copied != bytes.size()) throw std::runtime_error("Lens readback data unavailable");
        wchar_t executable[MAX_PATH]{};
        const auto length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
        if (!length || length >= MAX_PATH) throw std::runtime_error("Lens capture path unavailable");
        std::wstring directory(executable, length);
        const auto slash = directory.find_last_of(L"\\/");
        if (slash == std::wstring::npos) throw std::runtime_error("Lens capture directory unavailable");
        directory.resize(slash);
        directory += L"\\renodx-dev";
        CreateDirectoryW(directory.c_str(), nullptr);
        directory += L"\\lens-geometry";
        CreateDirectoryW(directory.c_str(), nullptr);
        const auto path = directory + L"\\" + std::to_wstring(it->serial) + L"-" + std::to_wstring(it->geometry)
            + L"-stream" + std::to_wstring(it->stream) + L".bin";
        const auto file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Lens capture file unavailable");
        DWORD written = 0;
        const bool saved = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) && written == bytes.size();
        CloseHandle(file);
        if (!saved) throw std::runtime_error("Lens capture write failed");
        Log(reshade::log::level::info, ("Lens geometry saved: serial=" + std::to_string(it->serial)
            + " geometry=" + std::to_string(it->geometry) + " stream=" + std::to_string(it->stream)
            + " bytes=" + std::to_string(it->bytes)).c_str());
      }
      // The Mesh getter creates a disposable GraphicsBuffer wrapper. Release
      // only after completion, while keeping the Mesh rooted through cleanup.
      if (it->buffer.Get()) movement::Call(mesh_runtime::mesh_buffer_dispose, it->buffer.Get());
      it = pending.erase(it);
    } catch (const std::exception& error) {
      Log(reshade::log::level::warning, error.what());
      // Completed reads proceed to cleanup next frame. Failed disposal retains
      // both roots and retries; no unfinished request loses its source wrapper.
      ++it;
    }
  }
  active.store(!pending.empty(), std::memory_order_release);
}

inline void Queue(void* mesh, uint32_t geometry) {
  if (std::find(candidates.begin(), candidates.end(), geometry) == candidates.end()) return;
  Resolve();
  const auto core = FindImage("UnityEngine.CoreModule.dll");
  const auto mesh_type = class_from_name(core, "UnityEngine", "Mesh");
  int32_t (*value_size)(void*, uint32_t*) = nullptr;
  if (!ResolveExport(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_class_value_size", &value_size))
    throw std::runtime_error("Lens mesh descriptor size unavailable");
  // Managed calls box their actual return type; copy its checked value size
  // instead of inventing a native ABI for the game's descriptor structs.
  for (const auto& methods : {std::array<const char*, 2>{"get_vertexAttributeCount", "GetVertexAttribute"},
                              std::array<const char*, 2>{"get_subMeshCount", "GetSubMesh"}}) {
    const int count = movement::Value<int>(freecam::look::Method(mesh_type, methods[0], 8), mesh);
    const auto getter = FindUniqueMethod(mesh_type, methods[1], 1);
    if (count < 0 || count > 64 || !getter) throw std::runtime_error("Lens mesh descriptor count unavailable");
    for (int i = 0; i < count; ++i) {
      void* args[]{&i};
      movement::Root descriptor(movement::Call(getter, mesh, args));
      uint32_t alignment = 0;
      const int size = descriptor.Get() ? value_size(object_class(descriptor.Get()), &alignment) : 0;
      if (size <= 0 || size > 128) throw std::runtime_error("Lens mesh descriptor layout unavailable");
      const auto* bytes = static_cast<const uint8_t*>(object_unbox(descriptor.Get()));
      std::string hex;
      for (int byte = 0; byte < size; ++byte) {
        hex += "0123456789ABCDEF"[bytes[byte] >> 4];
        hex += "0123456789ABCDEF"[bytes[byte] & 15];
      }
      Log(reshade::log::level::info, ("Lens geometry descriptor: geometry=" + std::to_string(geometry)
          + " method=" + methods[1] + " index=" + std::to_string(i) + " bytes=" + hex).c_str());
    }
  }
  for (int stream : {0, -1}) {
    if (pending.size() >= 4) return;
    pending.emplace_back();
    active.store(true, std::memory_order_release);
    auto& item = pending.back();
    item.geometry = geometry;
    item.stream = stream;
    item.serial = GetTickCount64();
    item.mesh = movement::Root(mesh);
    item.buffer = movement::Root(stream < 0 ? mesh_runtime::mesh_index_buffer(mesh) : mesh_runtime::mesh_vertex_buffer(mesh, stream));
    if (!item.buffer.Get()) throw std::runtime_error("Lens mesh buffer unavailable");
    const int count = mesh_runtime::mesh_buffer_count(item.buffer.Get());
    const int stride = mesh_runtime::mesh_buffer_stride(item.buffer.Get());
    if (count <= 0 || stride <= 0 || static_cast<uint64_t>(count) * stride > 2 * 1024 * 1024)
      throw std::runtime_error("Lens diagnostic buffer exceeds 2 MiB bound");
    item.bytes = count * stride;
    Log(reshade::log::level::info, ("Lens geometry request: serial=" + std::to_string(item.serial)
        + " geometry=" + std::to_string(geometry) + " stream=" + std::to_string(stream)
        + " count=" + std::to_string(count) + " stride=" + std::to_string(stride)
        + " source offset=" + std::to_string(mesh_runtime::mesh_buffer_offset(item.buffer.Get()))).c_str());
    request_buffer(item.buffer.Get(), item.bytes, 0, nullptr, item.request.data());
    item.submitted = true;
  }
}
}

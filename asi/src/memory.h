#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace nmp::mem {
// true si [address, address+size) es memoria legible del proceso.
inline bool isReadable(std::uintptr_t address, std::size_t size) {
  MEMORY_BASIC_INFORMATION mbi{};
  if (!VirtualQuery(reinterpret_cast<LPCVOID>(address), &mbi, sizeof(mbi))) return false;
  if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
  auto end = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
  return address + size <= end;
}

template <typename T>
bool read(std::uintptr_t address, T& out) {
  if (!isReadable(address, sizeof(T))) return false;
  out = *reinterpret_cast<const T*>(address);
  return true;
}

// Escribe en código del juego (cambia la protección temporalmente).
inline void patch(std::uintptr_t address, const void* data, std::size_t size) {
  DWORD old = 0;
  VirtualProtect(reinterpret_cast<void*>(address), size, PAGE_EXECUTE_READWRITE, &old);
  std::memcpy(reinterpret_cast<void*>(address), data, size);
  VirtualProtect(reinterpret_cast<void*>(address), size, old, &old);
  FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(address), size);
}

// Redirige una instrucción `call rel32` existente hacia `target`.
inline void redirectCall(std::uintptr_t callAddress, const void* target) {
  std::int32_t rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(target) - (callAddress + 5));
  patch(callAddress + 1, &rel, sizeof(rel));
}
}  // namespace nmp::mem

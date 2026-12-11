#pragma once
#include <windows.h>
#include <cstdint>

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
}  // namespace nmp::mem

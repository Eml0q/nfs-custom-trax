// Enganche de IDirect3DDevice9::Present y Reset mediante MinHook.
// Las direcciones se sacan de la vtable de un dispositivo temporal: es la misma para el del juego.
#include <windows.h>
#include <d3d9.h>
#include <MinHook.h>

#include "log.h"
#include "overlay/overlay_internal.h"

namespace nmp::overlay {
namespace {
using PresentFn = HRESULT(WINAPI*)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
using ResetFn = HRESULT(WINAPI*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
PresentFn g_present = nullptr;
ResetFn g_reset = nullptr;

// Present se llama una vez por fotograma: se dibuja el menú justo antes de mostrar la imagen.
HRESULT WINAPI hkPresent(IDirect3DDevice9* device, const RECT* src, const RECT* dst, HWND wnd, const RGNDATA* rgn) {
  if (SUCCEEDED(device->BeginScene())) {
    render(device);
    device->EndScene();
  }
  return g_present(device, src, dst, wnd, rgn);
}

HRESULT WINAPI hkReset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* params) {
  beforeReset();
  HRESULT hr = g_reset(device, params);
  afterReset();
  return hr;
}

bool readVtable(void*& present, void*& reset) {
  using CreateFn = IDirect3D9*(WINAPI*)(UINT);
  HMODULE d3d9 = GetModuleHandleW(L"d3d9.dll");
  if (!d3d9) d3d9 = LoadLibraryW(L"d3d9.dll");
  auto create = d3d9 ? reinterpret_cast<CreateFn>(GetProcAddress(d3d9, "Direct3DCreate9")) : nullptr;
  if (!create) return false;
  IDirect3D9* d3d = create(D3D_SDK_VERSION);
  if (!d3d) return false;

  HWND wnd = CreateWindowExW(0, L"STATIC", L"nmp_dummy", WS_OVERLAPPEDWINDOW, 0, 0, 16, 16, nullptr, nullptr,
                             nullptr, nullptr);
  D3DPRESENT_PARAMETERS pp{};
  pp.Windowed = TRUE;
  pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
  pp.hDeviceWindow = wnd;
  IDirect3DDevice9* device = nullptr;
  HRESULT hr = d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_NULLREF, wnd,
                                 D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_DISABLE_DRIVER_MANAGEMENT, &pp,
                                 &device);
  if (FAILED(hr) || !device)
    hr = d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, wnd, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp,
                           &device);
  bool ok = SUCCEEDED(hr) && device;
  if (ok) {
    void** vtable = *reinterpret_cast<void***>(device);
    reset = vtable[16];
    present = vtable[17];
    device->Release();
  }
  d3d->Release();
  DestroyWindow(wnd);
  return ok;
}
}  // namespace

bool installD3D9Hooks() {
  void* present = nullptr;
  void* reset = nullptr;
  if (!readVtable(present, reset)) {
    log::write("Custom Trax: no se pudo leer Direct3D 9.");
    return false;
  }
  MH_STATUS st = MH_Initialize();
  if (st != MH_OK && st != MH_ERROR_ALREADY_INITIALIZED) return false;
  if (MH_CreateHook(present, reinterpret_cast<void*>(&hkPresent), reinterpret_cast<void**>(&g_present)) != MH_OK ||
      MH_CreateHook(reset, reinterpret_cast<void*>(&hkReset), reinterpret_cast<void**>(&g_reset)) != MH_OK ||
      MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
    log::write("Custom Trax: no se pudo enganchar Direct3D 9.");
    return false;
  }
  log::write("Custom Trax: Direct3D 9 enganchado.");
  return true;
}
}  // namespace nmp::overlay

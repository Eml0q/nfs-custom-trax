// Añade "CUSTOM TRAX" al carrusel de Opciones de NFS Underground 2 v1.2.
// Direcciones obtenidas desensamblando speed2.exe v1.2 (SHA-1 c92e5c56...) y con ayuda de nfsu2-re.
//
// - 0x4B63F9: dentro de la función que llena el carrusel, justo después de añadir EA TRAX.
//   Aquí se añade nuestro elemento (mismo icono que EA TRAX, texto propio).
// - 0x4B6173: al aceptar un elemento, el juego mira el índice en 0x83AA04 (0..8) y abre su pantalla.
//   Nuestro elemento usa el índice 9.
// - 0x4FF9D0: GetLanguageStringOrNull. Recibe el hash en EDX (no en la pila) y devuelve el texto en EAX.
//   Devolvemos nuestro texto para nuestro hash; el resto sigue a la función original.
#include "games/ug2_menu.h"

#include <windows.h>
#include <MinHook.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "log.h"
#include "memory.h"
#include "config.h"
#include "games/ug2_jukebox.h"
#include "overlay/overlay.h"

namespace nmp::ug2::menu {
namespace {
constexpr std::uintptr_t kAfterEaTraxItem = 0x004B63F9;  // push 0x48 ; call operator_new  (7 bytes)
constexpr std::uintptr_t kAfterEaTraxResume = 0x004B6400;
constexpr std::uintptr_t kAcceptSwitch = 0x004B6173;     // mov eax,[83AA04] ; cmp eax,8 ; ja ; jmp [tabla]
constexpr std::uintptr_t kAcceptTable = 0x004B620C;
constexpr std::uintptr_t kAcceptNothing = 0x004B6206;
constexpr std::uintptr_t kGetLanguageStringOrNull = 0x004FF9D0;
constexpr std::uintptr_t kOperatorNew = 0x00575620;
constexpr std::uintptr_t kSwitchPackage = 0x00537980;  // cdecl(const char* desde, const char* hacia, int)
constexpr std::uintptr_t kCarouselItemCtor = 0x0051F670;  // __thiscall(item, iconHash, labelHash, 0)
constexpr std::uintptr_t kCarouselItemDtor = 0x004AEB70;
constexpr std::uintptr_t kSelectedOption = 0x0083AA04;
constexpr std::uint32_t kMsgSelect = 0x0C407210;
constexpr std::uint32_t kEaTraxIcon = 0xC52CCBF6;

constexpr std::uint32_t kLabelCustomTrax = 0x4E4D5001;  // hash inventado (no existe en el juego)
constexpr int kCustomTraxIndex = 9;

bool g_nativeScreen = false;
// Llamado por el gancho con `jmp`: la función original (trampolín de MinHook).
void* g_origGetString = nullptr;
const char g_customTraxLabel[] = "CUSTOM TRAX";

// Manejador del elemento del carrusel: al seleccionarlo, marca nuestro índice (como hacen los del juego).
void __fastcall itemHandler(void* /*self*/, void* /*edx*/, int, std::uint32_t msg, int, int, int) {
  if (msg == kMsgSelect) *reinterpret_cast<volatile int*>(kSelectedOption) = kCustomTraxIndex;
}

void* g_itemVtable[2] = {reinterpret_cast<void*>(kCarouselItemDtor), reinterpret_cast<void*>(&itemHandler)};

void __cdecl addCustomTraxItem(void* carousel) {
  using NewFn = void*(__cdecl*)(std::uint32_t);
  using CtorFn = void(__thiscall*)(void*, std::uint32_t, std::uint32_t, std::uint32_t);
  using AddFn = void(__thiscall*)(void*, void*);
  void* item = reinterpret_cast<NewFn>(kOperatorNew)(0x48);
  if (!item) return;
  reinterpret_cast<CtorFn>(kCarouselItemCtor)(item, kEaTraxIcon, kLabelCustomTrax, 0);
  *reinterpret_cast<void***>(item) = g_itemVtable;
  void** vtable = *reinterpret_cast<void***>(carousel);
  reinterpret_cast<AddFn>(vtable[0x18 / 4])(carousel, item);
}

// Al aceptar, el juego ya ha hecho la animación de salida de la pantalla de Opciones y espera que el caso
// abra otra pantalla con 0x537980(desde, hacia, 0). Si no se abre nada, Opciones queda oculta hasta pulsar
// Atrás. Por eso se vuelve a abrir la misma pantalla (sirve igual en el menú principal y en el de pausa).
void __cdecl onCustomTraxAccepted(const char* package) {
  log::write(std::string("Opciones: CUSTOM TRAX seleccionado (") + (package ? package : "?") + ").");
  if (!package) return;
  using SwitchFn = void(__cdecl*)(const char*, const char*, int);
  bool native = g_nativeScreen && config::get().nativeScreen;
  if (native && jukebox::prepare()) {
    // La pantalla del EA Trax, llenada con nuestras canciones.
    reinterpret_cast<SwitchFn>(kSwitchPackage)(package, "EA_Trax_Jukebox.fng", 0);
    return;
  }
  if (native) log::write("Custom Trax: aun no hay canciones de la extension; se abre el menu superpuesto.");
  overlay::open();
  reinterpret_cast<SwitchFn>(kSwitchPackage)(package, package, 0);
}

// Cualquier otra opción (EA TRAX incluido): la pantalla del EA Trax vuelve a ser la original.
void __cdecl onOtherAccepted() { jukebox::setActive(false); }
int __cdecl jukeboxActive() { return jukebox::active() ? 1 : 0; }

// Los números en ensamblador son las mismas direcciones de arriba (el ensamblador en línea no admite constexpr).
#ifdef _MSC_VER
__declspec(naked) void afterEaTraxStub() {
  __asm {
    pushad
    push esi
    call addCustomTraxItem
    add esp, 4
    popad
    // Instrucciones originales que sobrescribimos: push 0x48 ; call operator_new
    push 0x48
    mov eax, 0x00575620
    call eax
    push 0x004B6400
    ret
  }
}

__declspec(naked) void acceptStub() {
  __asm {
    mov eax, dword ptr ds:[0x0083AA04]
    cmp eax, 9
    je custom
    pushad
    call onOtherAccepted
    popad
    cmp eax, 8
    ja nothing
    jmp dword ptr [eax*4 + 0x004B620C]
  custom:
    pushad
    push dword ptr [esi + 4]
    call onCustomTraxAccepted
    add esp, 4
    popad
  nothing:
    push 0x004B6206
    ret
  }
}
// GetLanguageStringOrNull: hash en EDX. Solo EAX/ECX/EDX se pueden tocar (como en la original).
__declspec(naked) void hkGetLanguageStringOrNull() {
  __asm {
    cmp edx, 0x4E4D5001
    je ours
    cmp edx, 0x22FCCA3C  // JUKEBOX_EATRAX_TITLE
    je maybe
    cmp edx, 0xDCFB6B36  // OPT_EATRAX
    je maybe
  original:
    jmp dword ptr [g_origGetString]
  maybe:  // en la pantalla Custom Trax nativa, el título dice CUSTOM TRAX
    push ecx
    push edx
    call jukeboxActive
    pop edx
    pop ecx
    test eax, eax
    jz original
  ours:
    mov eax, offset g_customTraxLabel
    ret
  }
}
#else
void hkGetLanguageStringOrNull() {}
void afterEaTraxStub() {}
void acceptStub() {}
#endif

void writeJump(std::uintptr_t at, void* to, std::size_t totalBytes) {
  std::uint8_t buf[32];
  buf[0] = 0xE9;
  std::int32_t rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(to) - (at + 5));
  std::memcpy(buf + 1, &rel, 4);
  for (std::size_t i = 5; i < totalBytes; ++i) buf[i] = 0x90;
  mem::patch(at, buf, totalBytes);
}

bool bytesAre(std::uintptr_t at, const char* hex) {
  for (std::size_t i = 0; hex[i * 2]; ++i) {
    unsigned v = 0;
    sscanf_s(hex + i * 2, "%2x", &v);
    if (*reinterpret_cast<const std::uint8_t*>(at + i) != v) return false;
  }
  return true;
}
}  // namespace

void install() {
  // Comprobar que el código es el esperado antes de tocarlo.
  if (!bytesAre(kAfterEaTraxItem, "6a48e820f20b00") ||
      !bytesAre(kAcceptSwitch, "a104aa830083f8080f8785000000ff24850c624b00") ||
      !bytesAre(kGetLanguageStringOrNull, "538b1dd8838300")) {
    log::write("Menu nativo: el codigo no coincide con v1.2, no se instala.");
    return;
  }
  MH_STATUS st = MH_Initialize();
  if ((st != MH_OK && st != MH_ERROR_ALREADY_INITIALIZED) ||
      MH_CreateHook(reinterpret_cast<void*>(kGetLanguageStringOrNull), reinterpret_cast<void*>(&hkGetLanguageStringOrNull),
                    &g_origGetString) != MH_OK ||
      MH_EnableHook(reinterpret_cast<void*>(kGetLanguageStringOrNull)) != MH_OK) {
    log::write("Menu nativo: no se pudo enganchar los textos del juego.");
    return;
  }
  writeJump(kAfterEaTraxItem, reinterpret_cast<void*>(&afterEaTraxStub), 7);
  writeJump(kAcceptSwitch, reinterpret_cast<void*>(&acceptStub), 21);
  g_nativeScreen = jukebox::install();  // el .ini se lee después; se mira al aceptar
  log::write("Menu nativo: CUSTOM TRAX anadido a Opciones.");
}
}  // namespace nmp::ug2::menu

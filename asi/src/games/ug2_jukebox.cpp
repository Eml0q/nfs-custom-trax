// Pantalla Custom Trax nativa para NFS Underground 2 v1.2 (speed2.exe SHA-1 c92e5c56...).
// Se reutiliza la pantalla del EA Trax: mientras está abierta desde CUSTOM TRAX,
// - 0x54B994: dentro de la función que crea las filas (0x54B310), el bucle de las 27 canciones del EA Trax
//   se sustituye por el nuestro (mismas funciones del juego: filas 0x20 con vtable 0x795CB0 y columnas
//   con 0x4AEA60).
// - 0x53DEB0: izquierda/derecha sobre una fila (teclado y ratón). Cambia la combinación de contextos.
// - vtable 0x79CB74[2] (0x56B1C0): mensajes de la pantalla. Aceptar reproduce la canción, reordenar se
//   desactiva y al salir se vuelve a la pantalla normal.
#include "games/ug2_jukebox.h"

#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "library.h"
#include "log.h"
#include "memory.h"
#include "player.h"
#include "text.h"

namespace nmp::ug2::jukebox {
namespace {
constexpr std::uintptr_t kBuildLoop = 0x0054B994;       // mov ebx,[esp+10] ; xor edi,edi ; add ebx,4C
constexpr std::uintptr_t kBuildLoopBody = 0x0054B99D;
constexpr std::uintptr_t kBuildLoopEnd = 0x0054BB3F;
constexpr std::uintptr_t kLeftRight = 0x0053DEB0;        // __thiscall(screen, msg)
constexpr std::uintptr_t kVtable = 0x0079CB74;
constexpr std::uintptr_t kNotify = 0x0056B1C0;           // vtable[2]: __thiscall(screen, msg, a, b, c)
constexpr std::uintptr_t kOperatorNew = 0x00575620;
constexpr std::uintptr_t kAddColumn = 0x004AEA60;        // __thiscall(row, fmt, 0, 0)
constexpr std::uintptr_t kRowVtable = 0x00795CB0;
constexpr std::uintptr_t kRefreshExtra = 0x00538490;     // __thiscall(list)
constexpr std::uintptr_t kSoundMgr = 0x0082B884;
constexpr std::uintptr_t kPlaySound = 0x00458520;        // __thiscall(mgr, id)
constexpr std::uintptr_t kSoundLeft = 0x0083804E;        // char: id del sonido (o -1)
constexpr std::uintptr_t kSoundRight = 0x00838069;

constexpr std::uint32_t kMsgLeft = 0x9120409E;
constexpr std::uint32_t kMsgRight = 0xB5971BF1;
constexpr std::uint32_t kMsgAccept = 0x0C407210;
constexpr std::uint32_t kMsgAccept2 = 0x406415E3;
constexpr std::uint32_t kMsgReorder = 0xC519BFC0;
constexpr std::uint32_t kMsgBack = 0x911AB364;

std::atomic<bool> g_active{false};
std::vector<library::Song> g_rows;  // canciones de las filas, en orden (el índice va en fila+0x18)

using library::bit;
using library::Contexts;
using library::Mode;
struct Preset {
  Contexts contexts;
  const char* label;
};
const Contexts kRaces = Contexts(bit(Mode::Race) | bit(Mode::FreeRoam));
const Preset kPresets[] = {
    {library::kAll, "Todas"},
    {Contexts(bit(Mode::Menus) | bit(Mode::Race) | bit(Mode::FreeRoam)), "Menu+Carrera+Libre"},
    {bit(Mode::Menus), "Menus"},
    {kRaces, "Carrera+Libre"},
    {bit(Mode::Race), "Carrera"},
    {bit(Mode::FreeRoam), "Libre"},
    {bit(Mode::Drift), "Drift"},
    {bit(Mode::Drag), "Drag"},
    {Contexts(bit(Mode::Drift) | bit(Mode::Drag)), "Drift+Drag"},
    {library::kNever, "Nunca"},
};
constexpr int kPresetCount = int(sizeof(kPresets) / sizeof(kPresets[0]));

int presetOf(Contexts c) {
  for (int i = 0; i < kPresetCount; ++i)
    if (kPresets[i].contexts == c) return i;
  return -1;
}
const char* labelOf(Contexts c) {
  int p = presetOf(c);
  return p < 0 ? "Personal" : kPresets[p].label;
}

// El juego trata el texto de las columnas como formato de sprintf, en un búfer de 0x80.
std::string columnText(const std::wstring& w, bool quotes) {
  std::string s = text::toGameText(w);
  if (s.size() > 90) s = s.substr(0, 87) + "...";
  if (quotes) s = "\"" + s + "\"";
  std::string out;
  for (char c : s) {
    out += c;
    if (c == '%') out += '%';
  }
  return out;
}

void addColumn(void* row, const std::string& text) {
  reinterpret_cast<void(__thiscall*)(void*, const char*, int, int)>(kAddColumn)(row, text.c_str(), 0, 0);
}

template <typename T>
T& at(void* base, std::uintptr_t off) {
  return *reinterpret_cast<T*>(reinterpret_cast<std::uint8_t*>(base) + off);
}

// Crea una fila igual que el bucle original y la añade al final de la lista (pantalla + 0x4C).
void addRow(std::uint8_t* list, int index, const library::Song& s) {
  auto* row = static_cast<std::uint8_t*>(reinterpret_cast<void*(__cdecl*)(std::uint32_t)>(kOperatorNew)(0x20));
  if (!row) return;
  at<void*>(row, 0xC) = row + 0xC;  // lista de columnas vacía
  at<void*>(row, 0x10) = row + 0xC;
  at<std::uint8_t>(row, 0x14) = 1;
  at<std::uintptr_t>(row, 0) = kRowVtable;
  at<int>(row, 0x18) = index;
  at<std::uint8_t>(row, 0x1C) = 0;

  void** node = reinterpret_cast<void**>(row + 4);
  void** head = reinterpret_cast<void**>(list + 0x10);
  void** tail = at<void**>(list, 0x14);
  tail[0] = node;
  head[1] = node;
  node[1] = tail;
  node[0] = head;
  ++at<int>(list, 0x1C);
  auto firstRow = [&]() -> void* { return head[0] ? static_cast<std::uint8_t*>(head[0]) - 4 : nullptr; };
  if (!at<void*>(list, 0x28)) {
    at<void*>(list, 0x28) = firstRow();
    at<int>(list, 0x20) = 1;
  }
  if (!at<void*>(list, 0x24)) at<void*>(list, 0x24) = firstRow();

  char num[16];
  wsprintfA(num, index + 1 < 10 ? "0%d" : "%d", index + 1);
  addColumn(row, num);
  addColumn(row, columnText(s.artist, false));
  addColumn(row, columnText(s.title, true));
  addColumn(row, columnText(s.album, false));
  addColumn(row, labelOf(s.contexts));
}

// Devuelve 1 si ha llenado la lista (entonces se salta el bucle del EA Trax).
int __cdecl buildRows(std::uint8_t* screen) {
  if (!g_active) return 0;
  g_rows = library::snapshot();
  std::uint8_t* list = screen + 0x4C;
  for (int i = 0; i < (int)g_rows.size(); ++i) addRow(list, i, g_rows[i]);
  log::write("Custom Trax nativo: " + std::to_string(g_rows.size()) + " canciones en la pantalla.");
  return 1;
}

#ifdef _MSC_VER
__declspec(naked) void buildLoopStub() {
  __asm {
    mov ebx, dword ptr [esp + 0x10]
    pushad
    push ebx
    call buildRows
    add esp, 4
    mov dword ptr [esp + 0x1C], eax  // eax de pushad
    popad
    test eax, eax
    jne built
    xor edi, edi
    add ebx, 0x4C
    push 0x0054B99D
    ret
  built:
    add ebx, 0x4C
    mov edi, 0x1B
    mov ebp, 0x1B
    push 0x0054BB3F
    ret
  }
}
#else
void buildLoopStub() {}
#endif

library::Song* selectedSong(void* screen, std::uint8_t** rowOut) {
  auto* row = at<std::uint8_t*>(screen, 0x70);
  if (!row) return nullptr;
  int i = at<int>(row, 0x18);
  if (i < 0 || i >= (int)g_rows.size()) return nullptr;
  if (rowOut) *rowOut = row;
  return &g_rows[i];
}

void playSound(std::uintptr_t idAddr) {
  int id = *reinterpret_cast<const signed char*>(idAddr);
  void* mgr = *reinterpret_cast<void**>(kSoundMgr);
  if (id != -1 && mgr) reinterpret_cast<void(__thiscall*)(void*, int)>(kPlaySound)(mgr, id);
}

using LeftRightFn = void(__thiscall*)(void*, std::uint32_t);
LeftRightFn g_origLeftRight = nullptr;

void __fastcall hkLeftRight(void* screen, void*, std::uint32_t msg) {
  if (!g_active) return g_origLeftRight(screen, msg);
  std::uint8_t* row = nullptr;
  library::Song* s = selectedSong(screen, &row);
  if (!s || (msg != kMsgLeft && msg != kMsgRight)) return;
  int p = presetOf(s->contexts);
  if (msg == kMsgRight) p = p < 0 ? 0 : (p + 1) % kPresetCount;
  else p = p <= 0 ? kPresetCount - 1 : p - 1;
  s->contexts = kPresets[p].contexts;
  library::setContexts(s->key, s->contexts);
  playSound(msg == kMsgRight ? kSoundRight : kSoundLeft);
  // La última columna de la fila es la del valor: su texto está en nodo + 8 (objeto 0x94, texto en +0xC).
  if (auto* last = at<std::uint8_t*>(row, 0x10); last && last != row + 0xC) {
    char* buf = reinterpret_cast<char*>(last + 8);
    lstrcpynA(buf, kPresets[p].label, 0x80);
  }
  std::uint8_t* list = static_cast<std::uint8_t*>(screen) + 0x4C;
  void** vtbl = *reinterpret_cast<void***>(list);
  reinterpret_cast<void(__thiscall*)(void*)>(vtbl[1])(list);
  if (at<std::uint8_t>(list, 0x9C)) reinterpret_cast<void(__thiscall*)(void*)>(kRefreshExtra)(list);
}

using NotifyFn = void(__thiscall*)(void*, std::uint32_t, int, int, int);
const NotifyFn g_origNotify = reinterpret_cast<NotifyFn>(kNotify);

void __fastcall hkNotify(void* screen, void*, std::uint32_t msg, int a, int b, int c) {
  if (!g_active) return g_origNotify(screen, msg, a, b, c);
  switch (msg) {
    case kMsgAccept:
    case kMsgAccept2:
      if (library::Song* s = selectedSong(screen, nullptr)) {
        log::write("Custom Trax nativo: reproducir " + text::toUtf8(s->artist) + " - " + text::toUtf8(s->title));
        player::playSong(s->key);
      }
      return;
    case kMsgReorder:
      return;  // reordenar no tiene sentido aquí (el orden lo pone la playlist)
    case kMsgBack:
      g_origNotify(screen, msg, a, b, c);
      g_active = false;
      g_rows.clear();
      log::write("Custom Trax nativo: cerrado.");
      return;
    default:
      return g_origNotify(screen, msg, a, b, c);
  }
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

bool install() {
  if (!bytesAre(kBuildLoop, "8b5c241033ff83c34c") || !bytesAre(kLeftRight, "83ec1c55568bf1") ||
      *reinterpret_cast<std::uintptr_t*>(kVtable + 8) != kNotify) {
    log::write("Custom Trax nativo: el codigo no coincide con v1.2, se usara el menu superpuesto.");
    return false;
  }
  MH_STATUS st = MH_Initialize();
  if ((st != MH_OK && st != MH_ERROR_ALREADY_INITIALIZED) ||
      MH_CreateHook(reinterpret_cast<void*>(kLeftRight), reinterpret_cast<void*>(&hkLeftRight),
                    reinterpret_cast<void**>(&g_origLeftRight)) != MH_OK ||
      MH_EnableHook(reinterpret_cast<void*>(kLeftRight)) != MH_OK) {
    log::write("Custom Trax nativo: no se pudo enganchar izquierda/derecha.");
    return false;
  }
  std::uint8_t jmp[9] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90};
  std::int32_t rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&buildLoopStub) - (kBuildLoop + 5));
  std::memcpy(jmp + 1, &rel, 4);
  mem::patch(kBuildLoop, jmp, sizeof(jmp));
  void* notify = reinterpret_cast<void*>(&hkNotify);
  mem::patch(kVtable + 8, &notify, 4);
  log::write("Custom Trax nativo: listo.");
  return true;
}

bool prepare() {
  if (library::availableCount() == 0) return false;
  g_active = true;
  return true;
}

bool active() { return g_active; }
void setActive(bool on) { g_active = on; }
}  // namespace nmp::ug2::jukebox

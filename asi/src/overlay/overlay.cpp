#include "overlay/overlay.h"

#include <windows.h>
#include <d3d9.h>
#include <atomic>
#include <set>
#include <algorithm>
#include <string>
#include <vector>

#include <imgui.h>
#include <imgui_impl_dx9.h>
#include <imgui_impl_win32.h>

#include "config.h"
#include "library.h"
#include "log.h"
#include "media/browser.h"
#include "overlay/overlay_internal.h"
#include "player.h"
#include "text.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace nmp::overlay {
namespace {
std::atomic<bool> g_open{false};
bool g_ready = false;
HWND g_hwnd = nullptr;
WNDPROC g_origWndProc = nullptr;
char g_filter[128] = {};
bool g_changeAll = false;
std::set<std::string> g_selected;  // canciones marcadas para cambiarlas juntas

// Colores al estilo de la interfaz de UG2.
const ImVec4 kGreen(0.71f, 0.94f, 0.35f, 1.0f);
const ImVec4 kGreenDim(0.71f, 0.94f, 0.35f, 0.35f);
const ImVec4 kPanel(0.02f, 0.03f, 0.02f, 0.88f);

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (g_ready && (g_open || g_changeAll)) {
    ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp);
    // Mientras el menú está abierto, el ratón y el texto son para el menú.
    switch (msg) {
      case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_RBUTTONDOWN: case WM_RBUTTONUP:
      case WM_MOUSEWHEEL: case WM_CHAR:
        return 0;
      default: break;
    }
  }
  return CallWindowProcW(g_origWndProc, hwnd, msg, wp, lp);
}

std::string utf8(const std::wstring& w) { return text::toUtf8(w); }

void applyStyle(float scale) {
  ImGuiStyle& s = ImGui::GetStyle();
  s.WindowRounding = 6.0f;
  s.FrameRounding = 4.0f;
  s.WindowBorderSize = 2.0f;
  s.FramePadding = ImVec2(8, 5);
  s.ItemSpacing = ImVec2(8, 6);
  s.ScaleAllSizes(scale);
  ImVec4* c = s.Colors;
  c[ImGuiCol_WindowBg] = kPanel;
  c[ImGuiCol_Border] = kGreen;
  c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = c[ImGuiCol_TitleBgCollapsed] = ImVec4(0, 0, 0, 0.95f);
  c[ImGuiCol_Text] = ImVec4(0.95f, 0.95f, 0.95f, 1);
  c[ImGuiCol_TextDisabled] = ImVec4(0.6f, 0.6f, 0.6f, 1);
  c[ImGuiCol_FrameBg] = ImVec4(0.12f, 0.14f, 0.12f, 1);
  c[ImGuiCol_FrameBgHovered] = ImVec4(0.2f, 0.26f, 0.15f, 1);
  c[ImGuiCol_Button] = ImVec4(0.12f, 0.14f, 0.12f, 1);
  c[ImGuiCol_ButtonHovered] = kGreenDim;
  c[ImGuiCol_ButtonActive] = kGreen;
  c[ImGuiCol_Header] = kGreenDim;
  c[ImGuiCol_HeaderHovered] = kGreenDim;
  c[ImGuiCol_CheckMark] = kGreen;
  c[ImGuiCol_Separator] = kGreenDim;
  c[ImGuiCol_TableHeaderBg] = ImVec4(0, 0, 0, 0.6f);
  c[ImGuiCol_TableRowBgAlt] = ImVec4(1, 1, 1, 0.03f);
  c[ImGuiCol_ScrollbarGrab] = kGreenDim;
}

void init(IDirect3DDevice9* device) {
  D3DDEVICE_CREATION_PARAMETERS params{};
  device->GetCreationParameters(&params);
  g_hwnd = params.hFocusWindow;
  RECT rc{};
  GetClientRect(g_hwnd, &rc);
  float scale = (rc.bottom - rc.top) / 1080.0f;
  if (scale < 0.75f) scale = 0.75f;

  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;

  // Fuente con acentos (Latin-1). Si no está, la de ImGui.
  wchar_t winDir[MAX_PATH]{};
  GetWindowsDirectoryW(winDir, MAX_PATH);
  std::string font = text::toUtf8(std::wstring(winDir) + L"\\Fonts\\segoeuib.ttf");
  if (GetFileAttributesA(font.c_str()) == INVALID_FILE_ATTRIBUTES || !io.Fonts->AddFontFromFileTTF(font.c_str(), 20.0f * scale))
    io.FontGlobalScale = scale;

  applyStyle(scale);
  ImGui_ImplWin32_Init(g_hwnd);
  ImGui_ImplDX9_Init(device);
  g_origWndProc = reinterpret_cast<WNDPROC>(
      SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&wndProc)));
  g_ready = true;
  log::write("Custom Trax listo (" + std::to_string(rc.right - rc.left) + "x" + std::to_string(rc.bottom - rc.top) + ").");
}

// Botones Menus / Carreras / Drift / Drag / Libre: cada uno se enciende o apaga.
bool contextButtons(const char* id, library::Contexts current, library::Contexts& chosen) {
  static const char* labels[] = {"Menus", "Carreras", "Drift", "Drag", "Libre"};
  bool clicked = false;
  ImGui::PushID(id);
  for (int i = 0; i < library::kModeCount; ++i) {
    if (i) ImGui::SameLine(0, 3);
    bool on = (current & (1u << i)) != 0;
    if (on) {
      ImGui::PushStyleColor(ImGuiCol_Button, kGreen);
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 1));
    }
    if (ImGui::SmallButton(labels[i])) {
      chosen = library::Contexts(current ^ (1u << i));
      clicked = true;
    }
    if (on) ImGui::PopStyleColor(2);
  }
  ImGui::PopID();
  return clicked;
}

bool matches(const library::Song& e, const std::string& filter) {
  if (filter.empty()) return true;
  std::wstring hay = e.artist + L" " + e.title;
  CharLowerBuffW(hay.data(), (DWORD)hay.size());
  std::string h = utf8(hay), f = filter;
  for (auto& ch : f) ch = (char)tolower((unsigned char)ch);
  return h.find(f) != std::string::npos;
}

const char* serviceName(const std::string& s) {
  if (s == "spotify") return "Spotify";
  if (s == "ytmusic") return "YT Music";
  if (s == "tidal") return "TIDAL";
  return s.c_str();
}

void drawWindow() {
  ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing,
                          ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x * 0.62f, io.DisplaySize.y * 0.72f), ImGuiCond_Appearing);
  bool open = true;
  if (!ImGui::Begin("CUSTOM TRAX", &open, ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return;
  }

  // Canción actual.
  library::Song now;
  bool has = false;
  player::nowPlaying(now, has);
  ImGui::TextColored(kGreen, "SONANDO AHORA");
  if (!browser::connected()) {
    ImGui::TextDisabled("La extension NFS Custom Trax no esta conectada: suena el EA Trax.");
  } else if (!browser::tabOpen()) {
    ImGui::TextDisabled("Abre una de tus playlists en el navegador (Spotify, YouTube Music o TIDAL).");
  } else if (!has) {
    std::string st = player::status();
    ImGui::TextDisabled("%s", st.empty() ? "Nada por ahora." : st.c_str());
  } else {
    ImGui::Text("%s", utf8(now.artist).c_str());
    ImGui::TextDisabled("%s", utf8(now.title).c_str());
    library::Contexts chosen;
    if (contextButtons("now", now.contexts, chosen)) library::setContexts(now.key, chosen);
    ImGui::SameLine();
    if (ImGui::SmallButton("Siguiente >>")) player::skip();
  }
  ImGui::Separator();

  // Canciones de las playlists de la extensión.
  auto songs = library::snapshot();
  ImGui::TextColored(kGreen, "CANCIONES (%d)", (int)songs.size());
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
  ImGui::InputTextWithHint("##filtro", "Buscar artista o cancion", g_filter, sizeof(g_filter));
  ImGui::TextDisabled("Las playlists se agregan desde la extension. Marca donde puede sonar cada cancion.");
  if (ImGui::SmallButton("Agregar todas a Carreras y Modo libre") && !songs.empty()) g_changeAll = true;
  ImGui::SameLine();
  if (ImGui::SmallButton("Releer playlists")) browser::refresh();

  std::string filter = g_filter;
  std::vector<const library::Song*> visible;
  for (const auto& e : songs)
    if (matches(e, filter)) visible.push_back(&e);
  // Quitar de la selección las que ya no están.
  for (auto it = g_selected.begin(); it != g_selected.end();) {
    bool found = std::any_of(songs.begin(), songs.end(), [&](const library::Song& e) { return e.key == *it; });
    it = found ? std::next(it) : g_selected.erase(it);
  }

  // Barra para las seleccionadas: cada botón pone o quita ese contexto a todas.
  if (!g_selected.empty()) {
    std::vector<std::string> keys(g_selected.begin(), g_selected.end());
    library::Contexts all = library::kAll, any = 0;
    for (const auto& e : songs)
      if (g_selected.count(e.key)) {
        all &= e.contexts;
        any |= e.contexts;
      }
    ImGui::TextColored(kGreen, "%d SELECCIONADAS:", (int)keys.size());
    static const char* labels[] = {"Menus", "Carreras", "Drift", "Drag", "Libre"};
    for (int i = 0; i < library::kModeCount; ++i) {
      ImGui::SameLine(0, i ? 3.0f : -1.0f);
      library::Contexts b = library::Contexts(1u << i);
      bool on = (all & b) != 0, partial = !on && (any & b);
      if (on || partial) {
        ImGui::PushStyleColor(ImGuiCol_Button, on ? kGreen : kGreenDim);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 1));
      }
      ImGui::PushID(i);
      if (ImGui::SmallButton(labels[i])) library::changeContexts(keys, on ? 0 : b, on ? b : 0);
      ImGui::PopID();
      if (on || partial) ImGui::PopStyleColor(2);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Como su playlist")) library::resetToPlaylist(keys);
    ImGui::SameLine();
    if (ImGui::SmallButton("Quitar seleccion")) g_selected.clear();
  }

  if (ImGui::BeginTable("trax", 5,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH |
                            ImGuiTableFlags_SizingStretchProp,
                        ImVec2(0, ImGui::GetContentRegionAvail().y))) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Artista", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("Cancion", ImGuiTableColumnFlags_WidthStretch, 1.3f);
    ImGui::TableSetupColumn("Donde suena", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
    // Cabecera: casilla para marcar o desmarcar todas las visibles.
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    ImGui::TableNextColumn();
    bool allSel = !visible.empty() && std::all_of(visible.begin(), visible.end(),
                                                  [](const library::Song* e) { return g_selected.count(e->key) > 0; });
    if (ImGui::Checkbox("##todas", &allSel)) {
      for (const auto* e : visible)
        if (allSel) g_selected.insert(e->key);
        else g_selected.erase(e->key);
    }
    const char* headers[] = {"Artista", "Cancion", "Donde suena", ""};
    for (const char* h : headers) {
      ImGui::TableNextColumn();
      ImGui::TableHeader(h);
    }
    ImGuiListClipper clipper;
    clipper.Begin((int)visible.size());
    while (clipper.Step()) {
      for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
        const library::Song& e = *visible[row];
        ImGui::PushID(row);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        bool sel = g_selected.count(e.key) > 0;
        if (ImGui::Checkbox("##sel", &sel)) {
          if (sel) g_selected.insert(e.key);
          else g_selected.erase(e.key);
        }
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(utf8(e.artist).c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(utf8(e.title).c_str());
        if (ImGui::IsItemHovered())
          ImGui::SetTooltip("%s%s", serviceName(e.service), e.custom ? " - clasificada a mano" : " - como su playlist");
        ImGui::TableNextColumn();
        library::Contexts chosen;
        if (contextButtons("ctx", e.contexts, chosen)) library::setContexts(e.key, chosen);
        ImGui::TableNextColumn();
        if (ImGui::SmallButton(">")) player::playSong(e.key);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Reproducir ahora");
        ImGui::PopID();
      }
    }
    ImGui::EndTable();
  }
  ImGui::End();
  if (!open) g_open = false;
}
}  // namespace

// Ventana modal centrada al estilo de los avisos del juego.
bool beginDialog(const char* id, float widthFrac) {
  ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always,
                          ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x * widthFrac, 0), ImGuiCond_Always);
  return ImGui::Begin(id, nullptr,
                      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                          ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize);
}

void centeredText(const char* text) {
  float w = ImGui::GetContentRegionAvail().x;
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
  ImGui::TextWrapped("%s", text);
  ImGui::PopTextWrapPos();
}

bool wideButton(const char* label, float frac) {
  return ImGui::Button(label, ImVec2(ImGui::GetContentRegionAvail().x * frac, 0));
}

void drawChangeAllDialog() {
  if (!g_changeAll) return;
  if (beginDialog("##agregar_todas", 0.45f)) {
    // X para cancelar, arriba a la derecha.
    float x = ImGui::GetWindowContentRegionMax().x - ImGui::CalcTextSize("X").x - ImGui::GetStyle().FramePadding.x * 2;
    ImGui::SetCursorPosX(x);
    if (ImGui::SmallButton("X")) g_changeAll = false;
    centeredText("Agregar todas las canciones a Carreras y Modo libre?\n\n"
                 "Se suman a lo que ya tenga cada cancion (no se quita nada).");
    ImGui::Dummy(ImVec2(0, 8));
    if (wideButton("Agregar", 1.0f)) {
      library::addToAll(library::bit(library::Mode::Race) | library::bit(library::Mode::FreeRoam));
      g_changeAll = false;
    }
  }
  ImGui::End();
}

bool install() { return installD3D9Hooks(); }

void toggle() {
  g_open = !g_open;
  log::write(g_open ? "Custom Trax abierto." : "Custom Trax cerrado.");
}

bool isOpen() { return g_open; }

void open() {
  if (!g_open) toggle();
}

void render(IDirect3DDevice9* device) {
  if (!g_ready) init(device);
  if (!g_open && !g_changeAll) return;
  ImGui::GetIO().MouseDrawCursor = true;
  ImGui_ImplDX9_NewFrame();
  ImGui_ImplWin32_NewFrame();
  ImGui::NewFrame();
  if (g_open) drawWindow();
  drawChangeAllDialog();
  ImGui::EndFrame();
  ImGui::Render();
  ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
}

void beforeReset() {
  if (g_ready) ImGui_ImplDX9_InvalidateDeviceObjects();
}
void afterReset() {
  if (g_ready) ImGui_ImplDX9_CreateDeviceObjects();
}
}  // namespace nmp::overlay

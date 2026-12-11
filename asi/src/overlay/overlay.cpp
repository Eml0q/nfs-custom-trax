#include "overlay/overlay.h"

#include <windows.h>
#include <d3d9.h>
#include <atomic>
#include <string>
#include <vector>

#include <imgui.h>
#include <imgui_impl_dx9.h>
#include <imgui_impl_win32.h>

#include "config.h"
#include "director.h"
#include "library.h"
#include "log.h"
#include "media/smtc.h"
#include "overlay/overlay_internal.h"
#include "scanner.h"
#include "text.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace nmp::overlay {
namespace {
std::atomic<bool> g_open{false};
bool g_ready = false;
HWND g_hwnd = nullptr;
WNDPROC g_origWndProc = nullptr;
char g_filter[128] = {};
bool g_confirmScan = false;
bool g_changeAll = false;

// Colores al estilo de la interfaz de UG2.
const ImVec4 kGreen(0.71f, 0.94f, 0.35f, 1.0f);
const ImVec4 kGreenDim(0.71f, 0.94f, 0.35f, 0.35f);
const ImVec4 kPanel(0.02f, 0.03f, 0.02f, 0.88f);

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (g_ready && (g_open || g_confirmScan || g_changeAll || scanner::isRunning() || scanner::progress().finished)) {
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

bool categoryButtons(const char* id, library::Category current, library::Category& chosen) {
  static const library::Category cats[] = {library::Category::Menus, library::Category::Races,
                                           library::Category::Both, library::Category::Never};
  static const char* labels[] = {"Menus", "Carreras", "Ambos", "Nunca"};
  bool clicked = false;
  ImGui::PushID(id);
  for (int i = 0; i < 4; ++i) {
    if (i) ImGui::SameLine();
    bool active = current == cats[i];
    if (active) {
      ImGui::PushStyleColor(ImGuiCol_Button, kGreen);
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 1));
    }
    if (ImGui::SmallButton(labels[i])) {
      chosen = cats[i];
      clicked = true;
    }
    if (active) ImGui::PopStyleColor(2);
  }
  ImGui::PopID();
  return clicked;
}

bool matches(const library::Entry& e, const std::string& filter) {
  if (filter.empty()) return true;
  std::wstring hay = e.artist + L" " + e.title;
  CharLowerBuffW(hay.data(), (DWORD)hay.size());
  std::string h = utf8(hay), f = filter;
  for (auto& ch : f) ch = (char)tolower((unsigned char)ch);
  return h.find(f) != std::string::npos;
}

void drawWindow() {
  ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing,
                          ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x * 0.55f, io.DisplaySize.y * 0.7f), ImGuiCond_Appearing);
  bool open = true;
  if (!ImGui::Begin("CUSTOM TRAX", &open, ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return;
  }

  // Canción actual.
  TrackInfo track;
  smtc::current(track);
  ImGui::TextColored(kGreen, "SONANDO AHORA");
  if (track.empty()) {
    ImGui::TextDisabled("No hay musica sonando en ninguna app.");
  } else {
    ImGui::Text("%s", utf8(track.artist).c_str());
    ImGui::TextDisabled("%s", utf8(track.title).c_str());
    library::Category chosen;
    if (categoryButtons("now", library::get(track), chosen)) library::set(track, chosen);
    ImGui::SameLine();
    if (ImGui::SmallButton("Siguiente >>")) smtc::next();
    if (director::isSkipping()) {
      ImGui::SameLine();
      ImGui::TextDisabled("(saltando...)");
    }
  }
  ImGui::Separator();

  // Lista de canciones conocidas.
  auto entries = library::snapshot();
  ImGui::TextColored(kGreen, "CANCIONES (%d)", (int)entries.size());
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
  ImGui::InputTextWithHint("##filtro", "Buscar artista o cancion", g_filter, sizeof(g_filter));
  ImGui::TextDisabled("Aparecen las canciones que ya han sonado. Sin clasificar = Ambos.");
  if (ImGui::SmallButton("Agregar canciones") && !scanner::isRunning()) g_confirmScan = true;
  ImGui::SameLine();
  if (ImGui::SmallButton("Cambiar todas las canciones a...") && !entries.empty()) g_changeAll = true;

  if (ImGui::BeginTable("trax", 3,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH |
                            ImGuiTableFlags_SizingStretchProp,
                        ImVec2(0, ImGui::GetContentRegionAvail().y))) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Artista", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("Cancion", ImGuiTableColumnFlags_WidthStretch, 1.3f);
    ImGui::TableSetupColumn("Donde suena", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableHeadersRow();
    std::string filter = g_filter;
    int row = 0;
    for (const auto& e : entries) {
      if (!matches(e, filter)) continue;
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(utf8(e.artist).c_str());
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(utf8(e.title).c_str());
      ImGui::TableNextColumn();
      library::Category chosen;
      if (categoryButtons(std::to_string(row).c_str(), e.category, chosen)) library::set(e.artist, e.title, chosen);
      ++row;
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
  if (beginDialog("##cambiar_todas", 0.45f)) {
    // X para cancelar, arriba a la derecha.
    float x = ImGui::GetWindowContentRegionMax().x - ImGui::CalcTextSize("X").x - ImGui::GetStyle().FramePadding.x * 2;
    ImGui::SetCursorPosX(x);
    if (ImGui::SmallButton("X")) g_changeAll = false;
    centeredText("Cambiar todas las canciones a...");
    ImGui::Dummy(ImVec2(0, 8));
    static const library::Category cats[] = {library::Category::Races, library::Category::Menus,
                                             library::Category::Both, library::Category::Never};
    static const char* labels[] = {"Carrera", "Menu", "Ambas", "Ninguno"};
    for (int i = 0; i < 4; ++i) {
      if (wideButton(labels[i], 1.0f)) {
        library::setAll(cats[i]);
        g_changeAll = false;
      }
    }
  }
  ImGui::End();
}

void drawScanDialogs() {
  if (g_confirmScan) {
    if (beginDialog("##confirmar", 0.5f)) {
      ImGui::Dummy(ImVec2(0, 8));
      centeredText(
          "Esta funcion comenzara a explorar su playlist para agregar las canciones a esta lista. "
          "Para garantizar los mejores resultados, recomendamos desactivar el aleatorio (shuffle) y "
          "activar la repeticion (loop) antes de comenzar el proceso.\n\n"
          "Tambien es recomendable tener cuenta Premium de Spotify o un bloqueador de anuncios en "
          "YouTube para evitar errores o pausas.");
      ImGui::Dummy(ImVec2(0, 8));
      if (wideButton("Comenzar", 0.49f)) {
        scanner::start();
        g_confirmScan = false;
      }
      ImGui::SameLine();
      if (wideButton("Cancelar", 1.0f)) g_confirmScan = false;
    }
    ImGui::End();
  }

  scanner::Progress p = scanner::progress();
  if (p.running) {
    if (beginDialog("##explorando", 0.4f)) {
      ImGui::Dummy(ImVec2(0, 8));
      static const char* dots[] = {"", ".", "..", "..."};
      char buf[160];
      snprintf(buf, sizeof(buf), "Explorando playlist%s\n\n%d canciones recorridas, %d nuevas",
               dots[(GetTickCount() / 400) % 4], p.seen, p.added);
      centeredText(buf);
      ImGui::Dummy(ImVec2(0, 8));
      if (wideButton("Cancelar", 1.0f)) scanner::cancel();
    }
    ImGui::End();
  } else if (p.finished) {
    if (beginDialog("##resultado", 0.4f)) {
      ImGui::Dummy(ImVec2(0, 8));
      centeredText(p.message.c_str());
      ImGui::Dummy(ImVec2(0, 8));
      if (wideButton("OK", 1.0f)) scanner::dismiss();
    }
    ImGui::End();
  }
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
  scanner::Progress p = scanner::progress();
  bool dialogs = g_confirmScan || g_changeAll || p.running || p.finished;
  if (!g_open && !dialogs) return;
  ImGui::GetIO().MouseDrawCursor = true;
  ImGui_ImplDX9_NewFrame();
  ImGui_ImplWin32_NewFrame();
  ImGui::NewFrame();
  if (g_open) drawWindow();
  drawScanDialogs();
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

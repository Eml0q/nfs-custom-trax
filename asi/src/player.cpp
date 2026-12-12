#include "player.h"

#include <windows.h>
#include <objbase.h>
#include <algorithm>
#include <atomic>
#include <deque>
#include <mutex>
#include <random>
#include <set>

#include "config.h"
#include "log.h"
#include "media/audio.h"
#include "media/browser.h"
#include "text.h"

namespace nmp::player {
namespace {
ModeFn g_modeFn = nullptr;
std::atomic<int> g_hold{(int)Hold::None};
std::atomic<bool> g_active{false};
std::atomic<bool> g_skip{false};

std::mutex g_mutex;  // protege lo de abajo
std::string g_requestedKey;
library::Song g_now;
bool g_hasNow = false;
std::uint32_t g_nowSeq = 0;
std::string g_status;

constexpr DWORD kPendingTimeoutMs = 8000;  // tiempo para que la extensión empiece la canción pedida
constexpr int kMaxFailures = 3;            // fallos seguidos antes de esperar a que algo cambie

const char* holdName(Hold h) {
  switch (h) {
    case Hold::Pause: return "pausa";
    case Hold::Duck: return "volumen bajo";
    case Hold::Load: return "carga (pausa)";
    default: return "normal";
  }
}

std::string describe(const library::Song& s) { return text::toUtf8(s.artist) + " - " + text::toUtf8(s.title); }

void setStatus(const std::string& s) {
  std::lock_guard lock(g_mutex);
  if (s != g_status && !s.empty()) log::write("Musica: " + s);
  g_status = s;
}

void announce(const library::Song& s, const TrackInfo& t) {
  std::lock_guard lock(g_mutex);
  g_now = s;
  if (g_now.album.empty()) g_now.album = t.album;
  g_hasNow = true;
  ++g_nowSeq;
}

void clearNow() {
  std::lock_guard lock(g_mutex);
  g_hasNow = false;
}

class Queue {
 public:
  void run() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    for (;;) {
      Sleep(100);
      tick();
    }
  }

 private:
  const config::Settings& cfg_ = config::get();
  // Petición en curso (playTrack enviado, esperando a que el reproductor la confirme).
  bool pending_ = false;
  library::Song pendingSong_;
  DWORD pendingSince_ = 0;
  int failures_ = 0;
  bool gaveUp_ = false;
  std::set<std::string> failed_;  // canciones que la extensión no pudo reproducir en esta sesión

  // Siguiente canción ya avisada a la extensión (setNext): la pone ella sola al terminar la actual.
  library::Song next_;
  std::string nextFor_;  // canción actual para la que se planificó
  library::Mode nextMode_ = library::Mode::Other;
  unsigned nextRevision_ = 0;
  DWORD graceUntil_ = 0;  // esperando a que la extensión pase sola a la siguiente

  std::string currentKey_;  // canción nuestra que suena
  std::uint32_t lastSeq_ = 0;
  bool wasActive_ = false;
  bool muted_ = false;
  DWORD unmuteAt_ = 0;
  DWORD mutedSince_ = 0;
  bool wePaused_ = false;
  bool resumePending_ = false;
  bool afterLoad_ = false;  // hubo pantalla de carga: al volver, canción nueva
  bool userPaused_ = false;
  bool wasPlaying_ = false;
  bool idle_ = false;  // no hay canciones para este estado: no suena nada
  Hold applied_ = Hold::None;
  library::Mode lastMode_ = library::Mode::Other;
  unsigned lastRevision_ = 0;
  std::deque<std::string> recent_;
  std::mt19937 rng_{GetTickCount()};

  void mute() {
    if (!muted_) audio::setAppMuted(browser::browserExe(), true);
    muted_ = true;
    unmuteAt_ = 0;
    mutedSince_ = GetTickCount();
  }
  void unmute() {
    if (muted_) audio::setAppMuted(L"", false);
    muted_ = false;
    unmuteAt_ = 0;
  }

  void clearNext() {
    if (!next_.key.empty()) browser::setNext("", "", "");
    next_ = library::Song{};
    nextFor_.clear();
    graceUntil_ = 0;
  }

  void reset() {
    unmute();
    if (applied_ == Hold::Duck) audio::setAppDucked(L"", -1.0f);
    applied_ = Hold::None;
    pending_ = false;
    wePaused_ = resumePending_ = userPaused_ = idle_ = afterLoad_ = gaveUp_ = false;
    failures_ = 0;
    currentKey_.clear();
    clearNext();
    clearNow();
  }

  void remember(const std::string& key, size_t total) {
    recent_.push_back(key);
    size_t keep = std::max<size_t>(1, std::min<size_t>(15, total / 2));
    while (recent_.size() > keep) recent_.pop_front();
  }

  // Elige una canción para `mode` (sin la actual ni `exclude`). false si no hay ninguna.
  // `takeRequest`: usar la que pidió el jugador desde el menú, si hay.
  bool choose(library::Mode mode, library::Song& out, bool takeRequest, const std::string& exclude = "") {
    if (takeRequest) {
      std::lock_guard lock(g_mutex);
      if (!g_requestedKey.empty()) {
        std::string key;
        key.swap(g_requestedKey);
        for (const auto& s : library::snapshot())
          if (s.key == key) {
            out = s;
            return true;
          }
      }
    }
    std::vector<library::Song> all = library::playable(mode), cands;
    for (const auto& s : all)
      if (!failed_.count(s.key)) cands.push_back(s);
    if (cands.empty()) return false;
    auto drop = [&](const std::string& key) {
      if (cands.size() <= 1 || key.empty()) return;
      cands.erase(std::remove_if(cands.begin(), cands.end(), [&](const library::Song& s) { return s.key == key; }),
                  cands.end());
    };
    drop(currentKey_);  // no repetir la que acaba de sonar
    drop(exclude);
    if (!cfg_.shuffle) {
      // Orden de la playlist: la siguiente a la actual.
      int curOrder = -1;
      for (const auto& s : library::snapshot())
        if (s.key == currentKey_) curOrder = s.order;
      for (const auto& s : cands)
        if (s.order > curOrder) {
          out = s;
          return true;
        }
      out = cands.front();
      return true;
    }
    std::vector<library::Song> fresh;
    for (const auto& s : cands)
      if (std::find(recent_.begin(), recent_.end(), s.key) == recent_.end()) fresh.push_back(s);
    if (!fresh.empty()) cands.swap(fresh);
    out = cands[std::uniform_int_distribution<size_t>(0, cands.size() - 1)(rng_)];
    return true;
  }

  void pick(library::Mode mode, const TrackInfo& t, bool currentOk) {
    library::Song s;
    if (!choose(mode, s, true)) {
      if (!idle_) {
        setStatus(std::string("no hay canciones para ") + library::modeName(mode) + ": no suena nada");
        idle_ = true;
      }
      if (t.playing) {
        browser::pause();
        wePaused_ = false;  // no reanudar solos: no hay nada que deba sonar
      }
      unmute();
      clearNow();
      clearNext();
      currentKey_.clear();
      return;
    }
    idle_ = false;
    graceUntil_ = 0;
    // Lo que suena ahora no debe oírse mientras cambia (autoplay, otra categoría...).
    if (t.playing && !currentOk) mute();
    log::write("Musica (" + std::string(library::modeName(mode)) + "): " + describe(s));
    remember(s.key, library::playable(mode).size());
    browser::playTrack(s.service, s.playlistId, s.id);
    pending_ = true;
    pendingSong_ = s;
    pendingSince_ = GetTickCount();
  }

  // Avisa a la extensión de cuál será la siguiente, para que enlace sin esperar al juego.
  void planNext(library::Mode mode) {
    unsigned rev = library::revision();
    if (currentKey_.empty() || (nextFor_ == currentKey_ && nextMode_ == mode && nextRevision_ == rev)) return;
    nextFor_ = currentKey_;
    nextMode_ = mode;
    nextRevision_ = rev;
    library::Song s;
    if (!choose(mode, s, false, currentKey_)) {
      clearNext();
      nextFor_ = currentKey_;
      return;
    }
    if (s.key == next_.key) return;
    next_ = s;
    browser::setNext(s.service, s.playlistId, s.id);
    log::write("Musica: siguiente en cola " + describe(s));
  }

  void giveUp(const TrackInfo& t) {
    if (gaveUp_) return;
    gaveUp_ = true;
    setStatus("la extension no consigue reproducir canciones; revisa la pestana de musica");
    if (t.playing) browser::pause();
    unmute();
  }

  void tick() {
    library::Mode mode = g_modeFn ? g_modeFn() : library::Mode::Other;
    bool active = cfg_.browser && browser::tabOpen() && library::availableCount() > 0;
    g_active = active;
    if (!active) {
      if (wasActive_) {
        log::write("Musica: la extension no tiene pestana de musica o canciones; vuelve el EA Trax.");
        reset();
      }
      wasActive_ = false;
      setStatus("");
      return;
    }

    TrackInfo t;
    std::uint32_t seq = browser::current(t);
    bool fresh = seq != lastSeq_;
    lastSeq_ = seq;
    library::Song song;
    bool known = !t.empty() && library::find(t, song);
    bool ok = known && library::allowed(song.contexts, mode);
    bool needPick = false;
    DWORD now = GetTickCount();

    if (!wasActive_) {
      wasActive_ = true;
      lastMode_ = mode;
      lastRevision_ = library::revision();
      log::write("Musica: extension lista, el juego elige las canciones.");
      if (ok) {
        currentKey_ = song.key;
        announce(song, t);
      } else {
        needPick = mode != library::Mode::Other;
      }
    }

    // 1) Pausa / carga / volumen bajo según lo que pide el juego.
    Hold hold = (Hold)g_hold.load();
    bool holding = [](Hold h) { return h == Hold::Pause || h == Hold::Load; }(hold);
    if (hold != applied_) {
      log::write(std::string("Musica: ") + holdName(hold));
      bool wasHolding = applied_ == Hold::Pause || applied_ == Hold::Load;
      if (applied_ == Hold::Duck) audio::setAppDucked(L"", -1.0f);
      if (hold == Hold::Load) afterLoad_ = true;
      if (wasHolding && !holding && wePaused_) resumePending_ = true;
      if (holding && !wasHolding) {
        if (t.playing) {
          browser::pause();
          wePaused_ = true;
        }
        pending_ = false;  // lo que estuviera pendiente se decide al volver
      }
      if (hold == Hold::Duck) audio::setAppDucked(browser::browserExe(), cfg_.duckLevel);
      applied_ = hold;
    }
    if (holding || mode == library::Mode::Other) return;

    // 2) Cambios que obligan a elegir: estado del juego, carga, clasificación, tecla de siguiente.
    if (mode != lastMode_) {
      lastMode_ = mode;
      idle_ = gaveUp_ = false;
      failures_ = 0;
      if (!ok && !userPaused_) needPick = true;
      else if (ok) setStatus("");
    }
    if (afterLoad_) {
      // Después de una pantalla de carga siempre empieza una canción nueva, aunque la anterior valga aquí.
      afterLoad_ = false;
      resumePending_ = false;
      if (wePaused_ || t.playing) {
        log::write("Musica: fin de la carga, cancion nueva.");
        needPick = true;
      }
      wePaused_ = false;
    }
    if (unsigned rev = library::revision(); rev != lastRevision_) {
      lastRevision_ = rev;
      if (idle_) {
        idle_ = false;
        needPick = true;
      }
    }
    bool requested;
    {
      std::lock_guard lock(g_mutex);
      requested = !g_requestedKey.empty();
    }
    if (g_skip.exchange(false) || requested) {
      userPaused_ = idle_ = gaveUp_ = false;
      failures_ = 0;
      needPick = true;
      if (t.playing) mute();
    }

    if (resumePending_) {
      resumePending_ = false;
      wePaused_ = false;
      if (ok) browser::play();
      else needPick = true;
    }

    // 3) Esperando a que empiece la canción pedida.
    if (pending_ && !needPick) {
      std::string failedId;
      bool isPending = known && song.key == pendingSong_.key;
      if (browser::takeFailedTrack(failedId)) {
        log::write("Musica: la extension no pudo reproducir " + describe(pendingSong_));
        failed_.insert(pendingSong_.key);
        pending_ = false;
        if (++failures_ < kMaxFailures) needPick = true;
        else giveUp(t);
      } else if (isPending && t.playing) {
        pending_ = false;
        failures_ = 0;
        currentKey_ = song.key;
        userPaused_ = false;
        announce(song, t);
        setStatus("");
        if (muted_) unmuteAt_ = now + 300;  // que no se oiga la cola de la anterior
      } else if (now - pendingSince_ > kPendingTimeoutMs) {
        log::write("Musica: la extension no empezo " + describe(pendingSong_) + " a tiempo.");
        pending_ = false;
        if (++failures_ < kMaxFailures) needPick = true;
        else giveUp(t);
      } else {
        return;
      }
    }

    if (muted_ && unmuteAt_ && now >= unmuteAt_) unmute();
    if (muted_ && !pending_ && !needPick && !graceUntil_ && now - mutedSince_ > 10000) unmute();  // nunca dejarlo callado

    // 4) Lo que hace el reproductor por su cuenta.
    if (!needPick && fresh && !t.empty()) {
      bool inGrace = graceUntil_ && now < graceUntil_;
      if (known && song.key != currentKey_ && song.key == next_.key && ok) {
        // La extensión pasó sola a la siguiente que le dijimos.
        log::write("Musica: siguiente (enlazada por la extension): " + describe(song));
        currentKey_ = song.key;
        remember(song.key, library::playable(mode).size());
        next_ = library::Song{};
        graceUntil_ = 0;
        failures_ = 0;
        userPaused_ = false;
        announce(song, t);
        if (muted_) unmuteAt_ = now + 300;
      } else if (t.ended || (song.key != currentKey_ || !known)) {
        bool waitForExtension = !next_.key.empty() && !gaveUp_;
        if (!t.ended && ok) {  // el servicio pasó a otra canción válida de la playlist: se acepta
          currentKey_ = song.key;
          announce(song, t);
          if (muted_) unmuteAt_ = now + 300;
        } else if (waitForExtension && !graceUntil_) {
          graceUntil_ = now + 4000;  // la extensión tiene la siguiente: darle tiempo a ponerla
          if (t.playing && !ok) mute();
        } else if (!inGrace && (t.ended || (t.playing && !idle_))) {
          if (!known && !t.ended) log::write("Musica: cortando una cancion que no es de la playlist: " + text::toUtf8(t.title));
          needPick = true;
        }
      } else if (!ok && t.playing && !idle_) {
        needPick = true;  // se reclasificó la que suena
      }
      // ¿Pausó el usuario?
      if (!t.playing && wasPlaying_ && !wePaused_ && !t.ended && !graceUntil_) userPaused_ = true;
      if (t.playing && !wasPlaying_) {
        userPaused_ = false;
        if (idle_ && !ok) needPick = true;  // volvió a darle a play: sigue sin haber canciones aquí
      }
      wasPlaying_ = t.playing;
    }
    if (graceUntil_ && now >= graceUntil_ && !needPick) {
      graceUntil_ = 0;
      log::write("Musica: la extension no puso la siguiente; la elige el juego.");
      needPick = true;
    }

    if (needPick && !gaveUp_) pick(mode, t, ok);
    if (!pending_ && !idle_ && !gaveUp_) planNext(mode);
  }
};

DWORD WINAPI thread(LPVOID) {
  static Queue q;
  q.run();
  return 0;
}
}  // namespace

void start(ModeFn modeFn) {
  g_modeFn = modeFn;
  if (HANDLE h = CreateThread(nullptr, 0, thread, nullptr, 0, nullptr)) CloseHandle(h);
}

void setHold(Hold hold) { g_hold = (int)hold; }
bool active() { return g_active; }

std::uint32_t nowPlaying(library::Song& out, bool& has) {
  std::lock_guard lock(g_mutex);
  out = g_now;
  has = g_hasNow && g_active;
  return g_nowSeq;
}

std::string status() {
  std::lock_guard lock(g_mutex);
  return g_status;
}

void skip() {
  log::write("Musica: siguiente cancion (tecla o menu)");
  g_skip = true;
}

void playSong(const std::string& key) {
  std::lock_guard lock(g_mutex);
  g_requestedKey = key;
}
}  // namespace nmp::player

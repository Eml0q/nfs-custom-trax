// Puente entre el script de la página (mundo MAIN, ve el reproductor de YouTube Music)
// y el service worker de la extensión (que habla con el juego).
(() => {
  let port = null;

  function connect() {
    try {
      port = chrome.runtime.connect({ name: "site" });
    } catch (e) {
      return; // la extensión se recargó: esta pestaña ya no puede hablar con ella
    }
    port.onMessage.addListener((msg) => window.postMessage({ source: "nfsct-ext", msg }, location.origin));
    port.onDisconnect.addListener(() => {
      port = null;
      setTimeout(connect, 1000); // el service worker se durmió: despertarlo y seguir
    });
  }

  window.addEventListener("message", (event) => {
    if (event.source !== window || event.data?.source !== "nfsct-page") return;
    if (port) port.postMessage(event.data.msg);
  });

  connect();
})();

// Vena LiveView client (standalone copy of the inline client the
// server embeds). Include it on any page with a live mount point:
//
//   <div id="vena-live" data-live-path="/counter">...server HTML...</div>
//   <script type="module" src="/live.js"></script>
//
// Buttons with data-vena-event="inc" data-vena-value="1" send events;
// the server re-renders and pushes {"type":"patch",...} frames that
// replace the mount point's HTML. Also exposes window.venaLive.send.
(() => {
  const el = document.getElementById("vena-live");
  if (!el) return;
  const path = el.dataset.livePath;
  const proto = location.protocol === "https:" ? "wss" : "ws";
  const ws = new WebSocket(
    proto + "://" + location.host + "/__vena/live?path=" + encodeURIComponent(path)
  );
  ws.onmessage = (e) => {
    try {
      const m = JSON.parse(e.data);
      if (m.type === "patch") {
        const t = document.getElementById(m.id);
        if (t) t.innerHTML = m.html;
      }
    } catch (_) {}
  };
  document.addEventListener("click", (e) => {
    const b = e.target.closest("[data-vena-event]");
    if (b && ws.readyState === 1) {
      ws.send("event:" + b.dataset.venaEvent + ":" + (b.dataset.venaValue || ""));
    }
  });
  window.venaLive = {
    send: (name, value) => ws.send("event:" + name + ":" + (value || "")),
    socket: ws,
  };
})();

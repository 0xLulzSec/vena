// Vena LiveView client (standalone copy of the inline client the
// server embeds). Include it on any page with a live mount point:
//
//   <div id="vena-live" data-live-path="/counter">...server HTML...</div>
//   <script type="module" src="/live.js"></script>
//
// Bindings:
//   <button data-vena-event="inc" data-vena-value="1">  click event
//   <input data-vena-input="search" data-vena-debounce="300">
//        input event with the field value (debounced, ms)
//   <form data-vena-submit="save">...</form>
//        submit event with a JSON object of named fields
//        (server: vena.live_form_field(event, "title"))
//
// The server re-renders and pushes patch frames. Nodes with id
// attributes are patched individually
// ({"type":"patch","patches":[{"id":"count","html":"4"}]}), so focus
// and input state outside changed nodes survive; otherwise the whole
// mount point is replaced. Also exposes window.venaLive.send.
(() => {
  const el = document.getElementById("vena-live");
  if (!el) return;
  const path = el.dataset.livePath;
  const proto = location.protocol === "https:" ? "wss" : "ws";
  const ws = new WebSocket(
    proto + "://" + location.host + "/__vena/live?path=" + encodeURIComponent(path)
  );
  const send = (name, value) => {
    if (ws.readyState === 1) ws.send("event:" + name + ":" + (value || ""));
  };
  ws.onmessage = (e) => {
    try {
      const m = JSON.parse(e.data);
      if (m.type !== "patch") return;
      if (m.patches) {
        for (const p of m.patches) {
          const t = document.getElementById(p.id);
          if (t) t.innerHTML = p.html;
        }
      } else {
        const t = document.getElementById(m.id);
        if (t) t.innerHTML = m.html;
      }
    } catch (_) {}
  };
  document.addEventListener("click", (e) => {
    const b = e.target.closest("[data-vena-event]");
    if (b) send(b.dataset.venaEvent, b.dataset.venaValue || "");
  });
  document.addEventListener("submit", (e) => {
    const f = e.target.closest("[data-vena-submit]");
    if (!f) return;
    e.preventDefault();
    const data = {};
    for (const [k, v] of new FormData(f)) data[k] = String(v);
    send(f.dataset.venaSubmit, JSON.stringify(data));
  });
  const timers = new WeakMap();
  document.addEventListener("input", (e) => {
    const f = e.target.closest("[data-vena-input]");
    if (!f) return;
    const wait = parseInt(f.dataset.venaDebounce || "0", 10);
    clearTimeout(timers.get(f));
    timers.set(f, setTimeout(() => send(f.dataset.venaInput, f.value), wait));
  });
  window.venaLive = { send, socket: ws };
})();

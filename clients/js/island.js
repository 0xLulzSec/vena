// Vena islands client (Astro-style partial hydration).
//
// The server renders static HTML with island placeholders:
//   <div data-island="counter" data-props='{"start":3}'><button>3</button></div>
// Only islands hydrate; the rest of the page ships no JS.
//
//   <script type="module" src="/island.js"></script>
//   <script type="module">
//     VenaIslands.register("counter", (el, props) => { ... });
//   </script>
//
// data-island-lazy="1" hydrates on scroll into view.
// data-wasm="/sim.wasm" instantiates a WASM module and passes it as
// the third factory argument (or calls its `hydrate` export when no
// factory is registered). Honest status: Blood has no WASM compile
// target upstream yet, so islands are JS/TS components today; the
// placeholder/loader API is ready for Blood-compiled WASM modules.
(() => {
  const registry = new Map();

  async function loadWasm(url) {
    try {
      const { instance } = await WebAssembly.instantiateStreaming(fetch(url), {});
      return instance;
    } catch (_) {
      const bytes = await (await fetch(url)).arrayBuffer();
      const { instance } = await WebAssembly.instantiate(bytes, {});
      return instance;
    }
  }

  async function hydrateOne(el) {
    if (el.dataset.hydrated) return;
    el.dataset.hydrated = "1";
    let props = {};
    try {
      props = JSON.parse(el.dataset.props || "{}");
    } catch (_) {}
    const factory = registry.get(el.dataset.island);
    if (el.dataset.wasm) {
      const mod = await loadWasm(el.dataset.wasm);
      if (factory) return factory(el, props, mod);
      if (mod.exports.hydrate) return mod.exports.hydrate(el, props);
      return;
    }
    if (factory) factory(el, props);
  }

  function hydrate(root) {
    (root || document).querySelectorAll("[data-island]").forEach((el) => {
      if (el.dataset.islandLazy && "IntersectionObserver" in window) {
        const io = new IntersectionObserver((entries) => {
          entries.forEach((e) => {
            if (e.isIntersecting) {
              io.disconnect();
              hydrateOne(el);
            }
          });
        });
        io.observe(el);
      } else {
        hydrateOne(el);
      }
    });
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", () => hydrate());
  } else {
    hydrate();
  }

  window.VenaIslands = {
    register(name, factory) {
      registry.set(name, factory);
      hydrate();
    },
    hydrate,
  };
})();

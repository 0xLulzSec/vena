// Svelte / SvelteKit adapter: venaStore readable store.
//   const notes = venaStore(client, "/api/notes");  // {#await $notes}...{/await}
import { readable } from "svelte/store";

export function venaStore(client, path) {
  return readable({ data: null, error: null, loading: true }, (set) => {
    let live = true;
    client.get(path)
      .then((data) => live && set({ data, error: null, loading: false }))
      .catch((error) => live && set({ data: null, error, loading: false }));
    return () => { live = false; };
  });
}

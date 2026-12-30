// Vue 3 / Nuxt adapter: useVena composable.
//   const { data, error, loading } = useVena(client, "/api/notes");
import { ref, onMounted } from "vue";

export function useVena(client, path) {
  const data = ref(null), error = ref(null), loading = ref(true);
  onMounted(async () => {
    try { data.value = await client.get(path); }
    catch (e) { error.value = e; }
    finally { loading.value = false; }
  });
  return { data, error, loading };
}

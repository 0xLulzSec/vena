// React adapter: useVena hook (no JSX, works with React 18+).
//   const { data, error, loading } = useVena(client, "/api/notes");
import { useEffect, useState } from "react";

export function useVena(client, path, deps = []) {
  const [state, setState] = useState({ data: null, error: null, loading: true });
  useEffect(() => {
    let live = true;
    setState((s) => ({ ...s, loading: true }));
    client.get(path)
      .then((data) => live && setState({ data, error: null, loading: false }))
      .catch((error) => live && setState({ data: null, error, loading: false }));
    return () => { live = false; };
  }, [path, ...deps]);
  return state;
}

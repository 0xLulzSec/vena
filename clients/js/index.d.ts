export class VenaError extends Error {
  status: number;
  body: unknown;
  constructor(status: number, body: unknown);
}
export interface ClientOptions {
  baseUrl?: string;
  headers?: Record<string, string>;
  fetch?: typeof fetch;
}
export interface RequestOptions {
  headers?: Record<string, string>;
  credentials?: RequestCredentials;
  signal?: AbortSignal;
}
export interface VenaClient {
  request<T = unknown>(method: string, path: string, body?: unknown, opts?: RequestOptions): Promise<T>;
  get<T = unknown>(path: string, opts?: RequestOptions): Promise<T>;
  post<T = unknown>(path: string, body?: unknown, opts?: RequestOptions): Promise<T>;
  put<T = unknown>(path: string, body?: unknown, opts?: RequestOptions): Promise<T>;
  patch<T = unknown>(path: string, body?: unknown, opts?: RequestOptions): Promise<T>;
  delete<T = unknown>(path: string, opts?: RequestOptions): Promise<T>;
  ws(path: string, onMessage: (data: string) => void,
     handlers?: { onOpen?: () => void; onClose?: () => void }):
    { send(msg: string | object): void; close(): void; socket: WebSocket };
  sse(path: string, onEvent: (name: string, data: string) => void):
    { close(): void; source: EventSource; on(name: string): void };
}
export function createClient(options?: ClientOptions): VenaClient;
export function validateBaseUrl(baseUrl: string): string;
export function validatePath(path: string): string;

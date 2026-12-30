// Angular adapter: injectable service wrapping @vena/client.
//   providers: [{ provide: VENA_BASE_URL, useValue: "http://127.0.0.1:3000" }]
import { Injectable, InjectionToken, inject } from "@angular/core";
import { from, type Observable } from "rxjs";
import { createClient, type VenaClient } from "../js/index.js";

export const VENA_BASE_URL = new InjectionToken<string>("VENA_BASE_URL");

@Injectable({ providedIn: "root" })
export class VenaService {
  private client: VenaClient = createClient({ baseUrl: inject(VENA_BASE_URL) });
  get<T>(path: string): Observable<T> { return from(this.client.get<T>(path)); }
  post<T>(path: string, body?: unknown): Observable<T> { return from(this.client.post<T>(path, body)); }
  delete<T>(path: string): Observable<T> { return from(this.client.delete<T>(path)); }
}

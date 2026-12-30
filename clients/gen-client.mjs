#!/usr/bin/env node
// Generate a typed TS client from a Vena app's OpenAPI document.
// Usage: node gen-client.mjs http://127.0.0.1:3000/api/openapi.json > vena-client.ts
//    or: node gen-client.mjs openapi.json > vena-client.ts
import { readFile } from "node:fs/promises";

const src = process.argv[2];
if (!src) { console.error("usage: gen-client.mjs <openapi-url-or-file>"); process.exit(1); }
const spec = JSON.parse(src.startsWith("http") ? await (await fetch(src)).text() : await readFile(src, "utf8"));

const camel = (s) => s.replace(/[^a-zA-Z0-9]+(.)/g, (_, c) => c.toUpperCase());
const lines = [
  `// Generated from ${spec.info?.title ?? "Vena"} OpenAPI ${spec.info?.version ?? ""} — do not edit.`,
  `import { createClient, type VenaClient } from "@vena/client";`,
  ``,
  `export function createApi(baseUrl = "") {`,
  `  const client: VenaClient = createClient({ baseUrl });`,
  `  return {`,
  `    client,`,
];
for (const [path, ops] of Object.entries(spec.paths ?? {})) {
  const params = [...path.matchAll(/\{(\w+)\}/g)].map((m) => m[1]);
  const tsPath = "`" + path.replace(/\{(\w+)\}/g, "${$1}") + "`";
  for (const method of Object.keys(ops)) {
    if (!["get", "post", "put", "patch", "delete"].includes(method)) continue;
    const name = camel(`${method} ${path === "/" ? "root" : path.replace(/\{(\w+)\}/g, "by $1")}`);
    const args = params.map((p) => `${p}: string | number`);
    const hasBody = ["post", "put", "patch"].includes(method);
    if (hasBody) args.push("body: Record<string, unknown>");
    const call = hasBody
      ? `client.${method}(${tsPath}, body)`
      : `client.${method}(${tsPath})`;
    lines.push(`    /** ${ops[method].summary ?? ""} */`);
    lines.push(`    ${name}: (${args.join(", ")}) => ${call},`);
  }
}
lines.push(`  };`, `}`, ``);
process.stdout.write(lines.join("\n"));

type Scope = string | null;
type Result = { scope: Scope; ok: true; synced: number } | { scope: Scope; ok: false; reason: string };

export default {
  post(result: Result[], scopes: Scope[]): true | string {
    return result.length === scopes.length && result.every((entry, index) =>
      entry.scope === scopes[index] && (entry.ok ? Number.isSafeInteger(entry.synced) && entry.synced >= 0
        : ["unreachable", "malformed", "persistence"].includes(entry.reason)))
      || "every requested scope must have its own result";
  },
};

/**
 * Cc の変更列へ記録を送る (spec/feature/task-integration/spec.md §2.7)。
 * 記録は付随処理なので、 送れなくても API の応答を落とさず待たせもしない。 送れなかったときは警告を残す。
 * Cc 側は event_key で冪等なので、 同じ記録を送り直しても増えない。
 */

import { secretManager } from "../../../src/config/secrets.js";
import { postJson } from "../notifications/sink.js";
import type { CcLedgerEvent } from "./events.js";

export interface CcLedgerDeps {
  fetchImpl: typeof fetch;
  baseUrl: () => string;
  warn: (message: string) => void;
}

const defaultDeps: CcLedgerDeps = {
  fetchImpl: (...args) => fetch(...args),
  baseUrl: () => secretManager.getOrDefault("CONCORDIA_URL", ""),
  warn: (message) => console.warn(message),
};

export async function sendCcLedgerEvent(event: CcLedgerEvent, deps: CcLedgerDeps = defaultDeps): Promise<boolean> {
  const base = deps.baseUrl().replace(/\/+$/, "");
  if (!base) {
    deps.warn(`[cc-ledger] CONCORDIA_URL が未設定のため ${event.source}:${event.kind} を Cc に記録できません`);
    return false;
  }
  try {
    await postJson(deps.fetchImpl, `${base}/v1/management/events`, { ...event }, "Concordia");
    return true;
  } catch (error) {
    deps.warn(`[cc-ledger] ${event.source}:${event.kind} を Cc に記録できませんでした: ${error instanceof Error ? error.message : String(error)}`);
    return false;
  }
}

/** 応答を待たせない入口。 null (記録の対象外) は何もしない。 */
export function recordCcLedgerEvent(event: CcLedgerEvent | null, deps: CcLedgerDeps = defaultDeps): void {
  if (!event) return;
  void sendCcLedgerEvent(event, deps);
}

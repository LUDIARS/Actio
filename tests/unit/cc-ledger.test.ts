import { describe, expect, it, vi } from "vitest";
import { recordCcLedgerEvent, sendCcLedgerEvent, type CcLedgerDeps } from "../../modules/task/cc-ledger/client.js";
import { sprintDecisionLedgerEvent, taskStatusLedgerEvent, type TaskStatusView } from "../../modules/task/cc-ledger/events.js";

// Cc の入力検査 (Concordia src/management/domain.ts) と同じ形。
const KEY_RE = /^[A-Za-z0-9][A-Za-z0-9._:/#-]{0,199}$/;
const KIND_RE = /^[a-z][a-z0-9_-]{1,40}$/;
const SOURCE_RE = /^[a-z][a-z0-9_-]{0,31}$/;

const updatedAt = new Date("2026-12-14T00:00:00Z");
function task(overrides: Partial<TaskStatusView> = {}): TaskStatusView {
  return { id: "3f0c8a8e-0000-4000-8000-000000000001", title: "敵の出現を調整", status: "open", projectId: "Cc",
    source: "concordia.gen5.v1", sourceRef: "gen5-adoption-abc", updatedAt, ...overrides };
}

describe("taskStatusLedgerEvent", () => {
  it("records a status change of a project task in the Cc change-log shape", () => {
    const event = taskStatusLedgerEvent(task(), task({ status: "in_progress" }), "human")!;
    expect(event).toMatchObject({ source: "at", kind: "task-status", project_code: "Cc", origin: "human" });
    expect(event.event_key).toMatch(KEY_RE);
    expect(event.target_key).toMatch(KEY_RE);
    expect(event.kind).toMatch(KIND_RE);
    expect(event.source).toMatch(SOURCE_RE);
    expect(event.summary).toContain("open → in_progress");
    expect(event.summary).toContain("concordia.gen5.v1 gen5-adoption-abc");
    expect(taskStatusLedgerEvent(task(), task({ status: "in_progress" }), "human")!.event_key).toBe(event.event_key);
    expect(taskStatusLedgerEvent(task(), task({ status: "done" }), "human")!.event_key).not.toBe(event.event_key);
  });

  it("skips unchanged status and tasks without a Cc project", () => {
    expect(taskStatusLedgerEvent(task(), task({ title: "改名" }), "human")).toBeNull();
    expect(taskStatusLedgerEvent(task(), task({ status: "done", projectId: null }), "system")).toBeNull();
    expect(taskStatusLedgerEvent(task(), task({ status: "done", projectId: "bad code" }), "system")).toBeNull();
  });

  it("keeps the summary within Cc's limit", () => {
    const event = taskStatusLedgerEvent(task(), task({ status: "done", title: "長".repeat(5_000) }), "system")!;
    expect(event.summary.length).toBeLessThan(2_000);
  });
});

describe("sprintDecisionLedgerEvent", () => {
  it("emits the Gen5 step 6 signal once per Terpsichore execution", () => {
    const view = { executionId: "exec-1", projectId: "KS", callName: "dots", taskTitles: ["a", "b", "c", "d", "e", "f"],
      outcome: "accepted" as const, runId: "run-9" };
    const event = sprintDecisionLedgerEvent(view)!;
    expect(event).toMatchObject({ source: "terpsichore", kind: "sprint-decision", project_code: "KS", target_key: "terpsichore:exec-1" });
    expect(event.event_key).toBe("terpsichore:sprint-decision:exec-1");
    expect(event.summary).toContain("6 件");
    expect(event.summary).toContain("ほか 1 件");
    expect(event.summary).toContain("run-9");
    expect(sprintDecisionLedgerEvent({ ...view, outcome: "unknown", runId: null })!.summary).toContain("未確定");
  });
});

describe("sendCcLedgerEvent", () => {
  const event = taskStatusLedgerEvent(task(), task({ status: "done" }), "human")!;
  const deps = (fetchImpl: typeof fetch, base = "http://127.0.0.1:11111/"): CcLedgerDeps & { warn: ReturnType<typeof vi.fn> } =>
    ({ fetchImpl, baseUrl: () => base, warn: vi.fn() });

  it("posts the event to Cc's management intake", async () => {
    const fetchImpl = vi.fn(async () => new Response("{}", { status: 201 }));
    const d = deps(fetchImpl as unknown as typeof fetch);
    expect(await sendCcLedgerEvent(event, d)).toBe(true);
    const [url, init] = fetchImpl.mock.calls[0] as unknown as [string, RequestInit];
    expect(url).toBe("http://127.0.0.1:11111/v1/management/events");
    expect(JSON.parse(String(init.body))).toEqual(event);
    expect(d.warn).not.toHaveBeenCalled();
  });

  it("warns instead of failing when Cc is unset, down, or rejects", async () => {
    const unset = deps(vi.fn() as unknown as typeof fetch, "");
    expect(await sendCcLedgerEvent(event, unset)).toBe(false);
    expect(unset.warn).toHaveBeenCalledWith(expect.stringContaining("CONCORDIA_URL"));
    const down = deps((async () => { throw new Error("ECONNREFUSED secret-host"); }) as unknown as typeof fetch);
    expect(await sendCcLedgerEvent(event, down)).toBe(false);
    expect(down.warn.mock.calls[0][0]).not.toContain("secret-host");
    const rejected = deps((async () => new Response("{}", { status: 409 })) as unknown as typeof fetch);
    expect(await sendCcLedgerEvent(event, rejected)).toBe(false);
  });

  it("does nothing for events outside the ledger", () => {
    const fetchImpl = vi.fn();
    recordCcLedgerEvent(null, deps(fetchImpl as unknown as typeof fetch));
    expect(fetchImpl).not.toHaveBeenCalled();
  });
});

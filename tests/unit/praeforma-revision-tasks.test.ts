import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import Database from "better-sqlite3";
import type postgres from "postgres";
import { PraeformaClient } from "../../modules/task/planning/praeforma-client.js";
import { praeformaRequestHeaders } from "../../modules/task/planning/praeforma-request.js";
import { parseRevisionTaskDetail, parseRevisionTaskList, type PfRevisionTaskDetail } from "../../modules/task/planning/revision-task-schema.js";
import { revisionAnnotationLine, revisionTaskRequirements } from "../../modules/task/planning/revision-task-body.js";
import { admitRevisionRegistration, planRevisionWriteback } from "../../modules/task/planning/revision-writeback.js";
import { RevisionImportStore, revisionSourceRef } from "../../modules/task/planning/revision-import-store.js";
import { registerRevisionBacklog, RevisionRereadError, type RevisionPf } from "../../modules/task/planning/revision-backlog.js";
import { sqliteGateDatabase, postgresGateDatabase } from "../../src/db/sprint-gate-database.js";
import { PlanningPostgres } from "../../src/db/planning-postgres.js";
import type { SqliteDatabase } from "../../src/db/dialects/sqlite.js";

const PF = "http://127.0.0.1:8123/pf";
const now = new Date("2026-12-22T00:00:00Z");

function pfTask(overrides: Record<string, unknown> = {}) {
  return { id: "tid", projectId: "pid", source: "live-review", sourceEventId: "e", title: "「ホーム」への指摘 3 件", status: "open",
    layoutId: null, sceneName: "ホーム", app: { name: "AdventureCube", build: "1.4.0", platform: "windows", engine: "ergo" },
    annotationCount: 3, assignee: null, resolutionNote: "", externalRef: null, fragmentId: null, revision: 3, createdBy: "u",
    createdAt: "2026-12-22T05:00:00.000Z", updatedBy: null, updatedAt: "2026-12-22T05:00:00.000Z", resolvedAt: null, ...overrides };
}
function pfDetail(task: Record<string, unknown> = {}) {
  return {
    task: pfTask(task),
    payload: {
      shots: [{ id: "s1", scene: { name: "ホーム" }, viewport: { width: 1920, height: 1080, scale: 1 }, image: { contentType: "image/png" } }],
      annotations: [
        { id: "a1", shotId: "s1", kind: "select", note: "HP バーを\nもう少し左へ", rect: [120, 80, 2400, 300],
          target: { kind: "ui", id: "hud/hp_bar", path: "hud/hp_bar", label: "HP Bar", attrs: {} } },
        { id: "a2", shotId: "s1", kind: "layout", note: "左上へ寄せる", target: { kind: "ui", id: "hud/hp_bar", label: "HP Bar" },
          rect: [120, 80, 2400, 300], toRect: [60, 60, 2400, 300], host: { unit: "px", from: [23, 9, 461, 32], to: [12, 6, 461, 32] } },
        { id: "a3", shotId: "s1", kind: "voice", note: "ここで音が途切れる", clip: { seconds: 3 } },
      ],
    },
    images: [{ shotId: "s1", contentType: "image/png", byteLength: 10, deletedAt: null, url: "/api/projects/pid/revision-tasks/tid/images/s1" }],
  };
}

describe("PraeformaClient revision tasks", () => {
  afterEach(() => vi.unstubAllGlobals());

  it("validates the list and detail responses and keeps unknown annotation kinds", () => {
    const list = parseRevisionTaskList({ items: [pfTask()], hasMore: false, counts: { open: 1, in_progress: 0, resolved: 0, rejected: 0 } }, "pid");
    expect(list.items[0].revision).toBe(3);
    const detail = parseRevisionTaskDetail(pfDetail(), "pid", "tid");
    expect(detail.payload.annotations.map(a => a.kind)).toEqual(["select", "layout", "voice"]);
    expect(() => parseRevisionTaskList({ items: [pfTask({ projectId: "other" })], hasMore: false,
      counts: { open: 1, in_progress: 0, resolved: 0, rejected: 0 } }, "pid")).toThrow("所属");
    expect(() => parseRevisionTaskDetail(pfDetail(), "pid", "another")).toThrow("一致");
    expect(() => parseRevisionTaskDetail(pfDetail({ status: "done" }), "pid", "tid")).toThrow();
    expect(() => parseRevisionTaskDetail(pfDetail({ revision: 0 }), "pid", "tid")).toThrow();
    expect(() => parseRevisionTaskList({ items: [], hasMore: false }, "pid")).toThrow();
  });

  it("sends Origin only on writes, with the PRAEFORMA_URL origin", async () => {
    expect(praeformaRequestHeaders(PF, "secret", "GET")).toEqual({ Authorization: "Bearer secret" });
    expect(praeformaRequestHeaders(PF, undefined, "PATCH")).toEqual({ Origin: "http://127.0.0.1:8123", "Content-Type": "application/json" });
    const calls: { url: string; init: RequestInit }[] = [];
    vi.stubGlobal("fetch", async (url: string, init: RequestInit) => {
      calls.push({ url, init });
      return new Response(JSON.stringify(init.method === "PATCH" ? { task: pfTask({ status: "in_progress", revision: 4 }) } : pfDetail()), { status: 200 });
    });
    const client = new PraeformaClient(PF);
    await client.revisionTask("pid", "tid");
    const updated = await client.updateRevisionTask("pid", "tid", { expectedRevision: 3, status: "in_progress", externalRef: "actio:x" });
    expect(updated.revision).toBe(4);
    expect(calls[0].url).toBe(`${PF}/api/projects/pid/revision-tasks/tid`);
    expect(new Headers(calls[0].init.headers).get("origin")).toBeNull();
    expect(calls[1].init.method).toBe("PATCH");
    expect(new Headers(calls[1].init.headers).get("origin")).toBe("http://127.0.0.1:8123");
    expect(JSON.parse(String(calls[1].init.body))).toEqual({ expectedRevision: 3, status: "in_progress", externalRef: "actio:x" });
    expect(calls[1].init.redirect).toBe("error");
  });

  it("relays only contract image types", async () => {
    vi.stubGlobal("fetch", async () => new Response("<svg/>", { status: 200, headers: { "content-type": "image/svg+xml" } }));
    await expect(new PraeformaClient(PF).revisionTaskImage("pid", "tid", "s1")).rejects.toThrow("種類");
    vi.stubGlobal("fetch", async () => new Response(new Uint8Array([0x89, 0x50]), { status: 200, headers: { "content-type": "image/png" } }));
    expect((await new PraeformaClient(PF).revisionTaskImage("pid", "tid", "s1")).bytes.byteLength).toBe(2);
  });
});

describe("revision task body", () => {
  it("renders select, layout and unknown annotations as one line each", () => {
    const detail = parseRevisionTaskDetail(pfDetail(), "pid", "tid");
    const [select, layout, voice] = detail.payload.annotations;
    expect(revisionAnnotationLine(select, 0)).toBe("1. [選択: HP Bar (hud/hp_bar)] HP バーを もう少し左へ");
    expect(revisionAnnotationLine(layout, 1)).toBe("2. [配置: HP Bar (hud/hp_bar)] (23, 9, 461, 32) → (12, 6, 461, 32) 左上へ寄せる");
    expect(revisionAnnotationLine(voice, 2)).toBe("3. [voice] ここで音が途切れる");
    const noHost = { ...layout, host: undefined };
    expect(revisionAnnotationLine(noHost, 0)).toBe("1. [配置: HP Bar (hud/hp_bar)] (120, 80, 2400, 300) → (60, 60, 2400, 300) 左上へ寄せる");
    // A known kind with a broken shape is still shown, like an unknown kind.
    expect(revisionAnnotationLine({ ...layout, toRect: undefined }, 0)).toBe("1. [layout] 左上へ寄せる");
    const text = revisionTaskRequirements(detail, "HUD を直す", shot => `/relay/${shot}`);
    expect(text).toContain("Pf 仕様修正タスク pid/tid (revision 3)");
    expect(text).toContain("シーン: ホーム (AdventureCube 1.4.0)");
    expect(text).toContain("画像 s1: /relay/s1");
    expect(text).not.toContain("data:");
  });
});

describe("revision write-back decisions", () => {
  it("refuses closed tasks and plans the write-back per status", () => {
    expect(admitRevisionRegistration({ status: "resolved" })).toContain("対応済み");
    expect(admitRevisionRegistration({ status: "rejected" })).toContain("却下");
    expect(admitRevisionRegistration({ status: "open" })).toBeNull();
    expect(admitRevisionRegistration({ status: "in_progress" })).toBeNull();
    expect(planRevisionWriteback({ status: "open", revision: 3, externalRef: null }, "x"))
      .toEqual({ expectedRevision: 3, status: "in_progress", externalRef: "actio:x" });
    expect(planRevisionWriteback({ status: "in_progress", revision: 5, externalRef: null }, "x"))
      .toEqual({ expectedRevision: 5, externalRef: "actio:x" });
    expect(planRevisionWriteback({ status: "in_progress", revision: 5, externalRef: "actio:x" }, "x")).toBeNull();
    expect(planRevisionWriteback({ status: "resolved", revision: 5, externalRef: null }, "x")).toBeNull();
  });
});

describe("revision backlog registration", () => {
  let db: Database.Database;
  let store: RevisionImportStore;
  beforeEach(() => {
    db = new Database(":memory:");
    db.exec(`CREATE TABLE team_members(team_id TEXT, user_id TEXT);
      INSERT INTO team_members VALUES ('team', 'member');
      CREATE TABLE tasks(id TEXT PRIMARY KEY, owner_id TEXT, team_id TEXT, assignee_id TEXT, lane TEXT, sprint_id TEXT,
        title TEXT, description TEXT, requirements TEXT, status TEXT, priority TEXT, project_id TEXT, deadline INTEGER,
        estimated_minutes INTEGER, updated_at INTEGER, created_at INTEGER, source TEXT, source_ref TEXT, creator_type TEXT,
        executor_type TEXT NOT NULL DEFAULT 'human', ai_executor TEXT, kind TEXT, UNIQUE(source, source_ref));`);
    store = new RevisionImportStore(sqliteGateDatabase(db as unknown as SqliteDatabase));
  });
  afterEach(() => db.close());

  const input = { assigneeId: "member", deadline: "2026-12-29T00:00:00Z", estimatedMinutes: 90, note: "HUD の配置を直す" };
  const target = { teamId: "team", projectId: "pid", taskId: "tid", actor: "leader" };
  function fakePf(detail: Record<string, unknown>, update: () => Promise<unknown> = async () => pfTask({ status: "in_progress" })) {
    const patches: unknown[] = [];
    const pf: RevisionPf = {
      revisionTask: async (projectId, taskId) => parseRevisionTaskDetail(detail, projectId, taskId) as PfRevisionTaskDetail,
      updateRevisionTask: async (_p, _t, patch) => { patches.push(patch); return (await update()) as never; },
    };
    return { pf, patches };
  }

  it("registers once, returns the existing id for a repeat and for two concurrent requests", async () => {
    const { pf, patches } = fakePf(pfDetail());
    const [first, second] = await Promise.all([
      registerRevisionBacklog(pf, store, target, input, now), registerRevisionBacklog(pf, store, target, input, now)]);
    expect([first.created, second.created].sort()).toEqual([false, true]);
    expect(first.id).toBe(second.id);
    const row = db.prepare("SELECT * FROM tasks").all() as Record<string, unknown>[];
    expect(row).toHaveLength(1);
    expect(row[0]).toMatchObject({ source: "praeforma-revision", source_ref: revisionSourceRef("team", "pid", "tid"),
      lane: "backlog", status: "open", assignee_id: "member", estimated_minutes: 90, title: "「ホーム」への指摘 3 件" });
    expect(String(row[0].requirements)).toContain("3. [voice] ここで音が途切れる");
    expect(patches[0]).toEqual({ expectedRevision: 3, status: "in_progress", externalRef: `actio:${first.id}` });
    expect((await store.registered("team", "pid", ["tid", "other"]))).toEqual([{ pfTaskId: "tid", id: first.id, status: "open" }]);
  });

  it("refuses closed Pf tasks and a failed re-read without registering", async () => {
    for (const status of ["resolved", "rejected"]) {
      await expect(registerRevisionBacklog(fakePf(pfDetail({ status })).pf, store, target, input, now)).rejects.toMatchObject({ status: 409 });
    }
    const broken: RevisionPf = { revisionTask: async () => { throw new Error("down"); }, updateRevisionTask: async () => { throw new Error("no"); } };
    await expect(registerRevisionBacklog(broken, store, target, input, now)).rejects.toBeInstanceOf(RevisionRereadError);
    await expect(registerRevisionBacklog(fakePf(pfDetail()).pf, store, target, { ...input, assigneeId: "outsider" }, now)).rejects.toThrow("担当者");
    expect(db.prepare("SELECT COUNT(*) AS n FROM tasks").get()).toEqual({ n: 0 });
  });

  it("writes only the reference to a task already in progress and keeps the registration when the write-back fails", async () => {
    const taken = fakePf(pfDetail({ status: "in_progress", revision: 7, assignee: "ai-session" }));
    const result = await registerRevisionBacklog(taken.pf, store, target, input, now);
    expect(result.writeback).toEqual({ state: "applied" });
    expect(taken.patches).toEqual([{ expectedRevision: 7, externalRef: `actio:${result.id}` }]);

    // A response for another task than the URL one is refused by the client schema before anything is stored.
    const mismatched = await registerRevisionBacklog(fakePf(pfDetail()).pf, store, { ...target, taskId: "tid2" }, input, now)
      .catch(error => error as Error);
    expect(mismatched).toBeInstanceOf(RevisionRereadError);
    const failing = await registerRevisionBacklog(fakePf(pfDetail({ id: "tid3" }), async () => { throw new Error("409"); }).pf,
      store, { ...target, taskId: "tid3" }, input, now);
    expect(failing.created).toBe(true);
    expect(failing.writeback).toMatchObject({ state: "failed", message: expect.stringContaining("Pf への反映に失敗") });
    expect(db.prepare("SELECT COUNT(*) AS n FROM tasks WHERE source_ref = ?").get(revisionSourceRef("team", "pid", "tid3"))).toEqual({ n: 1 });

    const linked = fakePf(pfDetail({ id: "tid3", status: "in_progress", externalRef: `actio:${failing.id}` }));
    const again = await registerRevisionBacklog(linked.pf, store, { ...target, taskId: "tid3" }, input, now);
    expect(again).toEqual({ id: failing.id, created: false, writeback: { state: "skipped" } });
    expect(linked.patches).toEqual([]);
  });

  it("takes the source_ref advisory lock on PostgreSQL before looking for the existing task", async () => {
    const statements: string[] = [];
    const args: unknown[][] = [];
    const run = async (sql: string, values: unknown[] = []) => { statements.push(sql); args.push(values); return []; };
    const pool = { unsafe: run, begin: async (work: (sql: unknown) => Promise<void>) => { await work({ unsafe: run }); } };
    const pg = new RevisionImportStore(postgresGateDatabase(new PlanningPostgres(pool as unknown as postgres.Sql)));
    await pg.register("team", "pid", "tid", "leader", { assigneeId: "member", deadline: "2026-12-29T00:00:00Z", estimatedMinutes: 1,
      title: "t", description: "d", requirements: "r" }, now, "member");
    expect(args[0]).toEqual(["actio-planning:team"]);
    expect(statements[1]).toBe("SELECT pg_advisory_xact_lock(hashtextextended($1, 0))");
    expect(args[1]).toEqual(["praeforma-revision:team:pid:tid"]);
    expect(statements[2]).toMatch(/^SELECT id FROM tasks WHERE source = \$1 AND source_ref = \$2 FOR UPDATE$/);
    expect(statements.some(sql => sql.startsWith("LOCK TABLE"))).toBe(false);
    expect(statements[3]).toMatch(/^INSERT INTO tasks/);
  });
});

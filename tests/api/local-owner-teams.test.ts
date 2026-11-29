import { afterAll, beforeAll, beforeEach, describe, expect, it, vi } from "vitest";
import Database from "better-sqlite3";
import { resolve } from "node:path";
import { clearTestDatabase, initTestDatabase, insertTestTeamRef } from "../helpers.js";

type App = ReturnType<typeof import("../../src/app.js").createApp>["app"];

// The deployment mode is read once per module load, so it is set before the app is imported.
let app: App;
beforeAll(async () => {
  vi.stubEnv("ACTIO_LOCAL_MODE", "1");
  initTestDatabase();
  app = (await import("../../src/app.js")).createApp().app;
});
afterAll(() => { vi.unstubAllEnvs(); });

beforeEach(() => {
  clearTestDatabase();
  insertTestTeamRef({ id: "team-1", slug: "one", name: "Team One" });
  insertTestTeamRef({ id: "team-2", slug: "two", name: "Team Two" });
});

/** What getConnInfo() reads for a direct connection from this PC. */
const LOOPBACK_SOCKET = { incoming: { socket: { remoteAddress: "127.0.0.1" } } };

async function call(method: string, path: string, options: { body?: unknown; fromThisPc?: boolean } = {}) {
  const res = await app.request(`http://localhost${path}`, {
    method,
    headers: { host: "localhost", "Content-Type": "application/json" },
    body: options.body === undefined ? undefined : JSON.stringify(options.body),
  }, options.fromThisPc === false ? undefined : LOOPBACK_SOCKET);
  return { status: res.status, json: await res.json().catch(() => ({})) };
}

const sprint = {
  name: "Sprint 1", startsOn: "2026-09-28", endsOn: "2026-10-04", bufferEndsOn: "2026-10-06", cadenceDays: 7,
};

describe("local mode owner — teams synced from Cc", () => {
  it("creates, lists and updates an owned team task without persisting membership", async () => {
    const body = { title: "Lw handoff", teamId: "team-1", assigneeId: "actio-local", source: "concordia.taskflow.v3", sourceRef: "request-1" };
    const created = await call("POST", "/api/tasks", { body });
    expect(created.status, JSON.stringify(created.json)).toBe(201);
    expect(created.json.task).toMatchObject({ ownerId: "actio-local", assigneeId: "actio-local", teamId: "team-1" });
    const listed = await call("GET", "/api/tasks?team_id=team-1");
    expect(listed.status).toBe(200);
    expect(listed.json.tasks.map((task: { id: string }) => task.id)).toContain(created.json.task.id);
    const retry = await call("POST", "/api/tasks", { body });
    expect(retry.status).toBe(200);
    expect(retry.json.task.id).toBe(created.json.task.id);
    const updated = await call("PATCH", `/api/tasks/${created.json.task.id}`, { body: { status: "in_progress" } });
    expect(updated.status).toBe(200);
    expect(updated.json.task.status).toBe("in_progress");
    expect((await call("GET", "/api/teams/team-1/members")).json.members).toEqual([]);
  });

  it("does not grant local owner access to unknown teams or other assignees", async () => {
    expect((await call("GET", "/api/tasks?team_id=unknown")).status).toBe(403);
    const unknown = await call("POST", "/api/tasks", { body: { title: "x", teamId: "unknown", assigneeId: "actio-local" } });
    expect(unknown.status).toBe(400);
    const other = await call("POST", "/api/tasks", { body: { title: "x", teamId: "team-1", assigneeId: "other" } });
    expect(other.status).toBe(400);
    expect((await call("GET", "/api/tasks?team_id=team-1", { fromThisPc: false })).status).toBe(403);
  });

  it("lists every team_refs team as leader without membership rows", async () => {
    const res = await call("GET", "/api/teams");
    expect(res.status).toBe(200);
    expect(res.json.teams).toHaveLength(2);
    expect(res.json.teams).toEqual(expect.arrayContaining([
      { id: "team-1", slug: "one", name: "Team One", role: "leader" },
      { id: "team-2", slug: "two", name: "Team Two", role: "leader" },
    ]));
  });

  it("opens planning and sprint creation on a synced team", async () => {
    expect((await call("GET", "/api/teams/team-1/planning")).status).toBe(200);
    const created = await call("POST", "/api/teams/team-1/planning/sprints", { body: sprint });
    expect(created.status).toBe(201);
    expect(created.json.sprint.name).toBe("Sprint 1");
  });

  it("assigns and removes an owner-assigned backlog task without a membership row", async () => {
    const task = await call("POST", "/api/tasks", { body: { title: "Bug candidate", teamId: "team-1", assigneeId: "actio-local", lane: "backlog" } });
    expect(task.status, JSON.stringify(task.json)).toBe(201);
    const created = await call("POST", "/api/teams/team-1/planning/sprints", { body: sprint });
    const path = `/api/teams/team-1/planning/sprints/${created.json.sprint.id}`;
    const assigned = await call("PATCH", path, { body: { action: "assign", revision: 0, taskId: task.json.task.id, reason: "triage" } });
    expect(assigned.status, JSON.stringify(assigned.json)).toBe(200);
    const removed = await call("PATCH", path, { body: { action: "remove", revision: 1, taskId: task.json.task.id, reason: "triage" } });
    expect(removed.status, JSON.stringify(removed.json)).toBe(200);
    expect((await call("GET", "/api/teams/team-1/members")).json.members).toEqual([]);
  });

  it("returns planning when a legacy task has a millisecond deadline", async () => {
    const task = await call("POST", "/api/tasks", { body: { title: "Legacy", teamId: "team-1", assigneeId: "actio-local", lane: "backlog" } });
    const created = await call("POST", "/api/teams/team-1/planning/sprints", { body: sprint });
    const id = created.json.sprint.id;
    const assigned = await call("PATCH", `/api/teams/team-1/planning/sprints/${id}`,
      { body: { action: "assign", revision: 0, taskId: task.json.task.id, reason: "legacy" } });
    expect(assigned.status).toBe(200);
    const sqlite = new Database(process.env.DATABASE_PATH || resolve("data", "test.db"));
    try {
      sqlite.prepare("UPDATE tasks SET deadline=? WHERE id=?").run(Date.parse("2026-09-12"), task.json.task.id);
    } finally {
      sqlite.close();
    }
    const result = await call("GET", "/api/teams/team-1/planning");
    expect(result.status).toBe(200);
    expect(result.json.sprints[0].impact.overdueTaskIds).toEqual([]);
  });

  it("defaults sprint transfer to dry-run on the admin route", async () => {
    const path = "/api/teams/planning/sprint-transfers";
    const body = { fromTeamId: "team-1", toTeamId: "team-2" };
    const created = await call("POST", "/api/teams/team-1/planning/sprints", { body: sprint });
    expect((await call("POST", path, { body, fromThisPc: false })).status).toBe(403);
    const attempted = await call("POST", path, { body });
    expect(attempted.status).toBe(200);
    expect(attempted.json).toMatchObject({ dryRun: true, transferId: null, sprintIds: [created.json.sprint.id] });
    expect((await call("GET", "/api/teams/team-2/planning")).json.sprints).toEqual([]);
  });

  it("still requires membership for an assignee other than the owner", async () => {
    const task = await call("POST", "/api/tasks", { body: { title: "Bug candidate", teamId: "team-1", assigneeId: "actio-local", lane: "backlog" } });
    const sqlite = new Database(process.env.DATABASE_PATH || resolve("data", "test.db"));
    sqlite.prepare("UPDATE tasks SET assignee_id = 'someone-else' WHERE id = ?").run(task.json.task.id);
    sqlite.close();
    const created = await call("POST", "/api/teams/team-1/planning/sprints", { body: sprint });
    const assigned = await call("PATCH", `/api/teams/team-1/planning/sprints/${created.json.sprint.id}`,
      { body: { action: "assign", revision: 0, taskId: task.json.task.id, reason: "triage" } });
    expect(assigned.status).toBe(400);
    expect(assigned.json.error).toBe("有効なチーム担当者を設定してください");
  });

  it("rejects teams that are not in team_refs", async () => {
    expect((await call("GET", "/api/teams/no-such/planning")).status).toBe(403);
    expect((await call("POST", "/api/teams/no-such/planning/sprints", { body: sprint })).status).toBe(403);
  });

  it("lets the owner change members (admin equivalent)", async () => {
    const added = await call("PUT", "/api/teams/team-1/members/actio-local", { body: { role: "leader" } });
    expect(added.status).toBe(200);
    const listed = await call("GET", "/api/teams/team-1/members");
    expect(listed.json.members).toEqual([{ userId: "actio-local", role: "leader", kind: "human", callName: null }]);
    expect((await call("DELETE", "/api/teams/team-1/members/actio-local")).status).toBe(200);
    expect((await call("PUT", "/api/teams/no-such/members/actio-local", { body: { role: "member" } })).status).toBe(404);
  });

  it("still refuses requests that do not come from this PC", async () => {
    const res = await call("GET", "/api/teams", { fromThisPc: false });
    expect(res.status).toBe(403);
    expect(res.json.error).toBe("local_access_required");
  });
});

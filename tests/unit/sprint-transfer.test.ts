import Database from "better-sqlite3";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { migratePlanning } from "../../src/db/planning-migration.js";
import { sqliteGateDatabase } from "../../src/db/sprint-gate-database.js";
import { SprintStore } from "../../modules/task/planning/sprint-store.js";
import { transferTeamSprints, type SprintTransferInput } from "../../modules/task/planning/sprint-transfer.js";

const now = new Date("2026-11-29T00:00:00Z");
const input = { fromTeamId: "old", toTeamId: "new" };
let db: Database.Database;
let sprintId: string;

function transfer(options: Partial<SprintTransferInput> = {}) {
  return transferTeamSprints(sqliteGateDatabase(db), { ...input, apply: false, ...options }, "admin", now);
}

function teams() {
  return {
    sprint: db.prepare("SELECT team_id, revision FROM sprints WHERE id=?").get(sprintId),
    task: db.prepare("SELECT team_id, sprint_id FROM tasks WHERE id='task'").get(),
    group: db.prepare("SELECT team_id FROM backlog_groups WHERE id='group'").get(),
  };
}

beforeEach(() => {
  db = new Database(":memory:");
  db.pragma("foreign_keys = ON");
  db.exec(`CREATE TABLE team_refs(id TEXT PRIMARY KEY);
    INSERT INTO team_refs VALUES ('old'), ('new');
    CREATE TABLE tasks(id TEXT PRIMARY KEY, team_id TEXT, sprint_id TEXT, updated_at INTEGER,
      status TEXT, title TEXT, description TEXT, requirements TEXT);`);
  migratePlanning(db);
  sprintId = new SprintStore(db).create("old", "admin", { name: "Sprint", goal: "",
    startsOn: "2026-11-30", endsOn: "2026-12-06", bufferEndsOn: "2026-12-06", cadenceDays: 7,
    capacityMinutes: null }, now).id;
  db.prepare("INSERT INTO tasks VALUES ('task','old',?,1,'open','Task',NULL,NULL)").run(sprintId);
  db.exec(`INSERT INTO backlog_groups VALUES ('group','old','Group','related','admin',1);
    INSERT INTO backlog_placements VALUES ('task','group',1);`);
});
afterEach(() => db.close());

describe("sprint transfer", () => {
  it("previews IDs without writing and rejects a missing destination", async () => {
    const before = teams();
    await expect(transfer()).resolves.toEqual({ ...input, dryRun: true, transferId: null,
      sprintIds: [sprintId], taskIds: ["task"], groupIds: ["group"] });
    await expect(transfer({ toTeamId: "missing", apply: true })).rejects.toMatchObject({ status: 404 });
    expect(teams()).toEqual(before);
    expect(db.prepare("SELECT id FROM sprint_transfers").all()).toEqual([]);
  });

  it("preserves IDs and placements, records the source, and moves each entity once", async () => {
    const report = await transfer({ apply: true });
    expect(report).toMatchObject({ ...input, dryRun: false, transferId: expect.any(String),
      sprintIds: [sprintId], taskIds: ["task"], groupIds: ["group"] });
    expect(teams()).toEqual({ sprint: { team_id: "new", revision: 1 },
      task: { team_id: "new", sprint_id: sprintId }, group: { team_id: "new" } });
    expect(db.prepare("SELECT * FROM backlog_placements").get()).toEqual({ task_id: "task", group_id: "group", position: 1 });
    expect(db.prepare("SELECT id, from_team_id, to_team_id FROM sprint_transfers").all())
      .toEqual([{ id: report.transferId, from_team_id: "old", to_team_id: "new" }]);
    await expect(transfer({ apply: true })).resolves.toMatchObject({ transferId: null, sprintIds: [], taskIds: [], groupIds: [] });
    expect(db.prepare("SELECT id FROM sprint_transfers").all()).toHaveLength(1);
  });

  it("reverses only the recorded sprint when the destination has other sprints", async () => {
    const original = await transfer({ apply: true });
    const other = new SprintStore(db).create("new", "admin", { name: "Other", goal: "",
      startsOn: "2026-12-07", endsOn: "2026-12-13", bufferEndsOn: "2026-12-13",
      cadenceDays: 7, capacityMinutes: null }, now);
    const reverse = { fromTeamId: "new", toTeamId: "old", reverseTransferId: original.transferId! };
    await expect(transfer(reverse)).resolves.toMatchObject({ dryRun: true, sprintIds: [sprintId] });
    await expect(transfer({ ...reverse, apply: true })).resolves.toMatchObject({ sprintIds: [sprintId] });
    await expect(transfer({ ...reverse, apply: true })).resolves.toMatchObject({ transferId: null, sprintIds: [] });
    expect(new SprintStore(db).list("new").map(sprint => sprint.id)).toEqual([other.id]);
    expect(teams().task).toEqual({ team_id: "old", sprint_id: sprintId });
  });

  it("refuses a shared group and rolls back on a later write failure", async () => {
    const before = teams();
    db.exec(`INSERT INTO tasks VALUES ('unassigned','old',NULL,1,'open','Unassigned',NULL,NULL);
      INSERT INTO backlog_placements VALUES ('unassigned','group',2);`);
    await expect(transfer({ apply: true })).rejects.toThrow("移管対象外");
    db.exec(`DELETE FROM backlog_placements WHERE task_id='unassigned';
      CREATE TRIGGER reject_transfer BEFORE UPDATE ON sprints BEGIN SELECT RAISE(ABORT,'blocked'); END;`);
    await expect(transfer({ apply: true })).rejects.toThrow("blocked");
    expect(teams()).toEqual(before);
    expect(db.prepare("SELECT id FROM sprint_transfers").all()).toEqual([]);
  });
});

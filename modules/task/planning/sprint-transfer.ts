import { randomUUID } from "node:crypto";
import { all, exec, one, type GateDatabase } from "../sprint-gates/query.js";
import { PlanningError, type Sprint } from "./contracts.js";
import { planSprintTransfer, type TransferIds } from "./sprint-transfer-plan.js";
import { contract } from '../../../src/contract-runtime.js'; /* augur-inject:import:df45da70 */
import augurContract_051c5025 from '../../../contracts/sprint-transfer.contract.js'; /* augur-inject:contract-predicate:a3ccee51 */

export interface SprintTransferInput {
  fromTeamId: string;
  toTeamId: string;
  apply: boolean;
  reverseTransferId?: string;
}
export interface SprintTransferResult extends TransferIds {
  fromTeamId: string;
  toTeamId: string;
  dryRun: boolean;
  transferId: string | null;
}

interface TransferReceipt {
  fromTeamId: string;
  toTeamId: string;
  movedIdsJson: string;
}

export async function transferTeamSprints(
  db: GateDatabase, input: SprintTransferInput, actor: string, now: Date,
): Promise<SprintTransferResult> {
  const { fromTeamId, toTeamId, apply, reverseTransferId } = input;
  if (fromTeamId === toTeamId) throw new PlanningError("移管元と移管先は別のチームを指定してください", 400);
  const empty = { fromTeamId, toTeamId, dryRun: !apply, transferId: null, sprintIds: [], taskIds: [], groupIds: [] };

  return db.transaction(fromTeamId, function* () {
    for (const teamId of [fromTeamId, toTeamId].sort()) {
      if (!(yield* one("SELECT id FROM team_refs WHERE id=?" + (db.rowShareLock ?? ""), teamId))) {
        throw new PlanningError(`チームが見つかりません (${teamId})`, 404);
      }
    }

    let original: TransferIds | undefined;
    if (reverseTransferId) {
      const receipt = yield* one<TransferReceipt>(`SELECT from_team_id AS fromTeamId, to_team_id AS toTeamId,
        moved_ids_json AS movedIdsJson FROM sprint_transfers WHERE id=?`, reverseTransferId);
      if (!receipt) throw new PlanningError("移管の記録が見つかりません", 404);
      if (receipt.fromTeamId !== toTeamId || receipt.toTeamId !== fromTeamId) {
        throw new PlanningError("移管記録と逆方向のチームを指定してください", 400);
      }
      if (yield* one("SELECT id FROM sprint_transfers WHERE reverses_id=?", reverseTransferId)) return empty;
      original = JSON.parse(receipt.movedIdsJson) as TransferIds;
    }

    const sprints = yield* all<Pick<Sprint, "id" | "status" | "startsOn" | "endsOn">>(`SELECT id, status,
      starts_on AS startsOn, ends_on AS endsOn FROM sprints WHERE team_id=? ORDER BY id`, fromTeamId);
    const selection = original ? sprints.filter(sprint => original.sprintIds.includes(sprint.id)) : sprints;
    const ids = yield* planSprintTransfer(fromTeamId, toTeamId, selection);
    if (original && JSON.stringify(ids) !== JSON.stringify(original)) {
      throw new PlanningError("移管対象が記録から変わっています。現在の所属とグループを確認してください");
    }
    const result = { ...empty, ...ids };
    if (!apply || !ids.sprintIds.length) return result;

    const transferId = randomUUID();
    const timestamp = db.timestamp(now);
    for (const taskId of ids.taskIds) {
      yield* exec("UPDATE tasks SET team_id=?, updated_at=? WHERE id=?", toTeamId, timestamp, taskId);
    }
    for (const groupId of ids.groupIds) {
      yield* exec("UPDATE backlog_groups SET team_id=? WHERE id=?", toTeamId, groupId);
    }
    for (const sprintId of ids.sprintIds) {
      yield* exec("UPDATE sprints SET team_id=?, revision=revision+1, updated_at=? WHERE id=?", toTeamId, timestamp, sprintId);
      for (const table of ["sprint_gates", "sprint_gate_history", "sprint_scrum_master_events", "autonomous_sprint_events"]) {
        yield* exec(`UPDATE ${table} SET team_id=? WHERE team_id=? AND sprint_id=?`, toTeamId, fromTeamId, sprintId);
      }
    }
    yield* exec(`INSERT INTO sprint_transfers(id, from_team_id, to_team_id, actor_id,
      moved_ids_json, created_at, reverses_id) VALUES (?, ?, ?, ?, ?, ?, ?)`,
      transferId, fromTeamId, toTeamId, actor, JSON.stringify(ids), now.toISOString(), reverseTransferId ?? null);
    return { ...result, transferId };
  }, { lockTasks: true, additionalTeamIds: [toTeamId] });
}
// @ts-expect-error augur-inject
transferTeamSprints = contract(transferTeamSprints, { ...augurContract_051c5025, contractId: 'C-52', mode: 'observe', sample: 1, where: 'modules/task/planning/sprint-transfer.ts:25', rule: 'contract-wrap', id: '051c5025' }); /* augur-inject:contract-wrap:051c5025 */

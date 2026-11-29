import { Hono } from "hono";
import { z } from "zod";
import { allowLocalOwnerOr } from "../../../src/auth/local-owner.js";
import { requireRole } from "../../../src/middleware/auth.js";
import { getUserId } from "../../../src/middleware/getUserId.js";
import { notifyTaskWrite } from "../../../src/db/task-write-listeners.js";
import { dialect } from "../../../src/db/connection.js";
import { planningRepositories } from "../../../src/db/planning-repository.js";
import { PLANNING_UNSUPPORTED_MESSAGE, PlanningError } from "./contracts.js";
import { transferTeamSprints } from "./sprint-transfer.js";

const teamId = z.string().trim().min(1).max(200);
const inputSchema = z.strictObject({
  fromTeamId: teamId,
  toTeamId: teamId,
  apply: z.boolean().default(false),
  reverseTransferId: z.uuid().optional(),
});

export const sprintTransferRoutes = new Hono();
sprintTransferRoutes.post("/planning/sprint-transfers", allowLocalOwnerOr(requireRole("admin")), async c => {
  const actor = getUserId(c);
  if (!actor || actor === "anonymous") return c.json({ error: "Forbidden" }, 403);
  if (dialect === "mysql") return c.json({ error: PLANNING_UNSUPPORTED_MESSAGE }, 501);
  const input = inputSchema.safeParse(await c.req.json().catch(() => null));
  if (!input.success) return c.json({ error: "Invalid sprint transfer", issues: input.error.issues }, 400);
  try {
    const result = await transferTeamSprints(planningRepositories().gateDb, input.data, actor, new Date());
    if (result.transferId && result.taskIds.length) notifyTaskWrite();
    return c.json(result);
  } catch (error) {
    if (error instanceof PlanningError) return c.json({ error: error.message }, error.status);
    throw error;
  }
});

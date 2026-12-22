/** Pf revision tasks in the planning screen (design §9). Team leader or above, like the other planning/praeforma routes. */
import { Hono } from "hono";
import { z } from "zod";
import { planningRepositories } from "../../../src/db/planning-repository.js";
import { secretManager } from "../../../src/config/secrets.js";
import { requireTeamRole } from "../../../src/auth/team-role.js";
import { isLocalOwnerRequest } from "../../../src/auth/local-owner.js";
import { PraeformaClient } from "./praeforma-client.js";
import { REVISION_TASK_STATUSES } from "./revision-task-schema.js";
import { registerRevisionBacklog, revisionImagePath, RevisionRereadError } from "./revision-backlog.js";
import { revisionAnnotationLine, revisionSceneName } from "./revision-task-body.js";

export const revisionTaskRoutes = new Hono();
const base = "/:teamId/planning/praeforma/projects/:pid/revision-tasks";

function client(): PraeformaClient {
  const url = secretManager.get("PRAEFORMA_URL");
  if (!url) throw new Error("PRAEFORMA_URL をサービス所有カタログから設定してください");
  return new PraeformaClient(url, secretManager.get("PRAEFORMA_TOKEN") || undefined);
}

revisionTaskRoutes.use(base, requireTeamRole("leader"));
revisionTaskRoutes.use(`${base}/*`, requireTeamRole("leader"));

const listQuery = z.object({
  status: z.enum(REVISION_TASK_STATUSES).default("open"),
  offset: z.coerce.number().int().min(0).max(10000).default(0),
});

revisionTaskRoutes.get(base, async c => {
  const query = listQuery.parse(c.req.query());
  const teamId = c.req.param("teamId");
  const projectId = c.req.param("pid");
  let page;
  try { page = await client().revisionTasks(projectId, query.status, 50, query.offset); }
  catch { return c.json({ error: "Pf の仕様修正タスク一覧を取得できません" }, 502); }
  const registered = await planningRepositories().revisions.registered(teamId, projectId, page.items.map(item => item.id));
  return c.json({ ...page, registered });
});

revisionTaskRoutes.get(`${base}/:tid`, async c => {
  const target = { teamId: c.req.param("teamId"), projectId: c.req.param("pid"), taskId: c.req.param("tid") };
  let detail;
  try { detail = await client().revisionTask(target.projectId, target.taskId); }
  catch { return c.json({ error: "Pf の仕様修正タスクを取得できません" }, 502); }
  const [registered] = await planningRepositories().revisions.registered(target.teamId, target.projectId, [target.taskId]);
  return c.json({
    task: detail.task, scene: revisionSceneName(detail),
    // Every annotation, known kind or not, as the same line the backlog task will carry (§17.4).
    annotations: detail.payload.annotations.map((annotation, index) => ({
      id: annotation.id, shotId: annotation.shotId, kind: annotation.kind, line: revisionAnnotationLine(annotation, index),
    })),
    images: detail.images.filter(image => image.url !== null && image.deletedAt === null)
      .map(image => ({ shotId: image.shotId, path: revisionImagePath(target, image.shotId) })),
    existingTask: registered ?? null,
  });
});

revisionTaskRoutes.get(`${base}/:tid/images/:shotId`, async c => {
  let image;
  try { image = await client().revisionTaskImage(c.req.param("pid"), c.req.param("tid"), c.req.param("shotId")); }
  catch { return c.json({ error: "Pf の画像を取得できません" }, 502); }
  return new Response(image.bytes, { status: 200, headers: {
    "content-type": image.contentType,
    "content-length": String(image.bytes.byteLength),
    "x-content-type-options": "nosniff",
    "content-security-policy": "default-src 'none'; sandbox",
    "cache-control": "no-store",
  } });
});

const registerSchema = z.object({
  assigneeId: z.string().min(1),
  deadline: z.iso.datetime({ offset: true }),
  estimatedMinutes: z.number().int().positive(),
  note: z.string().trim().min(1).max(5000),
}).strict();

revisionTaskRoutes.post(`${base}/:tid/backlog`, async c => {
  const input = registerSchema.parse(await c.req.json().catch(() => null));
  const actor = c.get("actingUserId" as never) as string;
  const target = { teamId: c.req.param("teamId"), projectId: c.req.param("pid"), taskId: c.req.param("tid"), actor,
    membershipFreeAssignee: isLocalOwnerRequest(c) ? actor : undefined };
  try {
    const result = await registerRevisionBacklog(client(), planningRepositories().revisions, target, input, new Date());
    return c.json(result, result.created ? 201 : 200);
  } catch (error) {
    if (error instanceof RevisionRereadError) return c.json({ error: error.message }, 502);
    throw error;
  }
});

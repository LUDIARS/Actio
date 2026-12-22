/** Validation of Pf's `/api/projects/:pid/revision-tasks` responses (pf-live-review/1, design §7・§8.2). */
import { z } from "zod";
import { contract } from '../../../src/contract-runtime.js'; /* augur-inject:import:5f6ab0dd */
import augurContract_efb23366 from '../../../contracts/revision-task-detail.contract.js'; /* augur-inject:contract-predicate:c710018c */

export const REVISION_TASK_STATUSES = ["open", "in_progress", "resolved", "rejected"] as const;
export type RevisionTaskStatus = typeof REVISION_TASK_STATUSES[number];

const text = z.string().max(4000);
const revisionTaskSchema = z.object({
  id: z.string().min(1).max(128),
  projectId: z.string().min(1).max(128),
  title: text,
  status: z.enum(REVISION_TASK_STATUSES),
  layoutId: z.string().nullable(),
  sceneName: z.string().nullable(),
  app: z.object({ name: z.string().max(200), build: z.string().max(200).optional(), platform: z.string().max(64).optional(),
    engine: z.string().max(32).optional() }).passthrough(),
  annotationCount: z.number().int().min(0),
  assignee: z.string().nullable(),
  externalRef: z.string().nullable(),
  revision: z.number().int().positive(),
  createdAt: z.string(),
  updatedAt: z.string(),
  resolvedAt: z.string().nullable(),
}).passthrough();
export type PfRevisionTask = z.infer<typeof revisionTaskSchema>;

/**
 * Every annotation keeps its kind and note even when Actio does not know the kind (design §17: kinds can be added
 * without a version bump). Kind-specific fields are narrowed later, in revision-task-body.ts.
 */
const annotationSchema = z.object({
  id: z.string().min(1).max(64),
  shotId: z.string().min(1).max(64),
  kind: z.string().min(1).max(64),
  note: z.string().max(2000).default(""),
}).passthrough();
export type PfAnnotation = z.infer<typeof annotationSchema>;

const shotSchema = z.object({
  id: z.string().min(1).max(64),
  scene: z.object({ layoutId: z.string().optional(), frameId: z.string().optional(), name: z.string().max(200).optional() }).passthrough().optional(),
  image: z.object({ contentType: z.string() }).passthrough().optional(),
}).passthrough();

const imageRefSchema = z.object({
  shotId: z.string().min(1).max(64),
  contentType: z.string(),
  deletedAt: z.string().nullable(),
  url: z.string().nullable(),
}).passthrough();

const counts = z.object(Object.fromEntries(REVISION_TASK_STATUSES.map(status => [status, z.number().int().min(0)])) as
  Record<RevisionTaskStatus, z.ZodNumber>);

const listSchema = z.object({ items: z.array(revisionTaskSchema), hasMore: z.boolean(), counts }).passthrough();
const detailSchema = z.object({
  task: revisionTaskSchema,
  payload: z.object({ shots: z.array(shotSchema), annotations: z.array(annotationSchema) }).passthrough(),
  images: z.array(imageRefSchema),
}).passthrough();
const updateSchema = z.object({ task: revisionTaskSchema }).passthrough();

export interface PfRevisionTaskList { items: PfRevisionTask[]; hasMore: boolean; counts: Record<RevisionTaskStatus, number> }
export interface PfRevisionTaskDetail {
  task: PfRevisionTask;
  payload: { shots: z.infer<typeof shotSchema>[]; annotations: PfAnnotation[] };
  images: z.infer<typeof imageRefSchema>[];
}

function belongs(task: PfRevisionTask, projectId: string): void {
  if (task.projectId !== projectId) throw new Error("Pf 仕様修正タスクの所属が一致しません");
}

export function parseRevisionTaskList(raw: unknown, projectId: string): PfRevisionTaskList {
  const list = listSchema.parse(raw);
  list.items.forEach(task => belongs(task, projectId));
  return { items: list.items, hasMore: list.hasMore, counts: list.counts };
}

export function parseRevisionTaskDetail(raw: unknown, projectId: string, taskId: string): PfRevisionTaskDetail {
  const detail = detailSchema.parse(raw);
  belongs(detail.task, projectId);
  if (detail.task.id !== taskId) throw new Error("Pf 仕様修正タスクが一致しません");
  return { task: detail.task, payload: { shots: detail.payload.shots, annotations: detail.payload.annotations }, images: detail.images };
}
// @ts-expect-error augur-inject
parseRevisionTaskDetail = contract(parseRevisionTaskDetail, { ...augurContract_efb23366, contractId: 'C-57', mode: 'observe', sample: 1, where: 'modules/task/planning/revision-task-schema.ts:80', rule: 'contract-wrap', id: 'efb23366' }); /* augur-inject:contract-wrap:efb23366 */

export function parseRevisionTaskUpdate(raw: unknown, projectId: string, taskId: string): PfRevisionTask {
  const { task } = updateSchema.parse(raw);
  belongs(task, projectId);
  if (task.id !== taskId) throw new Error("Pf 仕様修正タスクが一致しません");
  return task;
}

/** The writable fields of PATCH `/revision-tasks/:tid` that Actio uses (design §9 AT-PFR-4). */
export interface RevisionTaskPatch { expectedRevision: number; status?: "in_progress"; externalRef: string }

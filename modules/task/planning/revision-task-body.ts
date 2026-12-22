/** Text of the Actio task created from a Pf revision task (design §9, §17.4). Images are referenced, never embedded. */
import { z } from "zod";
import type { PfAnnotation, PfRevisionTaskDetail } from "./revision-task-schema.js";
import { contract } from '../../../src/contract-runtime.js'; /* augur-inject:import:cdb206c2 */
import augurContract_bf741973 from '../../../contracts/revision-annotation-line.contract.js'; /* augur-inject:contract-predicate:13668a48 */

const LINE_NOTE_CHARS = 300;
const box = z.tuple([z.number(), z.number(), z.number(), z.number()]);
const finiteBox = z.tuple([z.number().finite(), z.number().finite(), z.number().finite(), z.number().finite()]);
const target = z.object({ id: z.string().optional(), path: z.string().optional(), label: z.string().optional() }).passthrough();
const select = z.object({ target: target.optional() }).passthrough();
const layout = z.object({ target, rect: box, toRect: box,
  host: z.object({ unit: z.string().max(32).optional(), from: finiteBox, to: finiteBox }).passthrough().optional() }).passthrough();

function clip(value: string, max: number): string {
  const chars = [...value];
  return chars.length > max ? `${chars.slice(0, max).join("")}…` : value;
}

/** Notes and labels come from the reviewed app: collapse whitespace so one annotation stays one line. */
const oneLine = (value: string | undefined): string => (value ?? "").replace(/\s+/g, " ").trim();
const tuple = (values: readonly number[]): string => `(${values.join(", ")})`;

function targetName(value: z.infer<typeof target> | undefined): string {
  const label = oneLine(value?.label);
  const where = oneLine(value?.path) || oneLine(value?.id);
  return label && where ? `${label} (${where})` : label || where;
}

function head(annotation: PfAnnotation): string {
  if (annotation.kind === "pen") return "[赤ペン]";
  if (annotation.kind === "select") {
    const parsed = select.safeParse(annotation);
    const name = parsed.success ? targetName(parsed.data.target) : "";
    return name ? `[選択: ${name}]` : "[選択]";
  }
  if (annotation.kind === "layout") {
    const parsed = layout.safeParse(annotation);
    if (parsed.success) {
      // Host coordinates (the app's own unit) are what the implementer edits; normalized values are the fallback.
      const from = parsed.data.host?.from ?? parsed.data.rect;
      const to = parsed.data.host?.to ?? parsed.data.toRect;
      return `[配置: ${targetName(parsed.data.target) || "対象不明"}] ${tuple(from)} → ${tuple(to)}`;
    }
  }
  // Unknown kinds (and malformed known ones) are kept: the kind name and the note only.
  return `[${oneLine(annotation.kind)}]`;
}

/** `N. [種類: 対象] 注釈` — one line per annotation (§17.4: `N. [配置: <label>] (x, y, w, h) → (x, y, w, h) <注釈>`). */
export function revisionAnnotationLine(annotation: PfAnnotation, index: number): string {
  const note = clip(oneLine(annotation.note), LINE_NOTE_CHARS);
  return `${index + 1}. ${`${head(annotation)} ${note}`.trimEnd()}`;
}
// @ts-expect-error augur-inject
revisionAnnotationLine = contract(revisionAnnotationLine, { ...augurContract_bf741973, contractId: 'C-58', mode: 'observe', sample: 1, where: 'modules/task/planning/revision-task-body.ts:49', rule: 'contract-wrap', id: 'bf741973' }); /* augur-inject:contract-wrap:bf741973 */

export function revisionSceneName(detail: PfRevisionTaskDetail): string {
  return oneLine(detail.payload.shots[0]?.scene?.name) || oneLine(detail.task.sceneName ?? undefined) || oneLine(detail.task.app.name);
}

/** Requirements of the backlog task: the Pf reference, the scene, the reviewer note and the numbered annotations. */
export function revisionTaskRequirements(detail: PfRevisionTaskDetail, note: string, imagePath: (shotId: string) => string): string {
  const build = detail.task.app.build ? ` ${detail.task.app.build}` : "";
  const images = detail.images.filter(image => image.url !== null && image.deletedAt === null);
  return [
    `Pf 仕様修正タスク ${detail.task.projectId}/${detail.task.id} (revision ${detail.task.revision})`,
    `シーン: ${revisionSceneName(detail)} (${oneLine(detail.task.app.name)}${build})`,
    `精査: ${note}`,
    "指摘:",
    ...detail.payload.annotations.map(revisionAnnotationLine),
    ...images.map(image => `画像 ${image.shotId}: ${imagePath(image.shotId)}`),
  ].join("\n");
}

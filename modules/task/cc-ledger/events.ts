/**
 * Cc の変更列 (`POST {CONCORDIA_URL}/v1/management/events`) に積む記録を作る (純粋関数)。
 * spec/feature/task-integration/spec.md §2.7。 Cc の指示書 D21 (Cc が各サービスの緩衝材で、自動化の主体) により、
 * Actio のタスクの状態変化と Terpsichore の委託は Cc の記録に残す。
 *
 * Cc の入力検査 (Concordia src/management/domain.ts) に合わせる:
 * event_key・target_key は `[A-Za-z0-9][A-Za-z0-9._:/#-]{0,199}`、 kind は `[a-z][a-z0-9_-]{1,40}`、
 * project_code は `[A-Za-z0-9][A-Za-z0-9._-]{0,63}`、 summary は 2,000 字まで。
 */

export type CcEventOrigin = "human" | "ai" | "system";

export interface CcLedgerEvent {
  event_key: string;
  source: string;
  kind: string;
  project_code: string;
  target_key: string | null;
  origin: CcEventOrigin;
  summary: string;
}

/** Actio のタスクの記録の source (プロジェクトコード `At` の小文字。 ほかのサービスの `ig`・`cf` と同じ形)。 */
export const ACTIO_SOURCE = "at";
export const TASK_STATUS_KIND = "task-status";
/** Cc の Gen5 ステップ 6 のシグナル `terpsichore:sprint-decision` (Concordia src/gen5-flow/domain/steps.ts)。 */
export const TERPSICHORE_SOURCE = "terpsichore";
export const SPRINT_DECISION_KIND = "sprint-decision";

const TITLE_LIMIT = 200;
const PROJECT_RE = /^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$/;

export interface TaskStatusView {
  id: string;
  title: string;
  status: string;
  projectId: string | null;
  source: string | null;
  sourceRef: string | null;
  updatedAt: Date;
}

function clip(text: string): string {
  return text.length > TITLE_LIMIT ? `${text.slice(0, TITLE_LIMIT)}…` : text;
}

/** Cc のプロジェクトに付いたタスクの状態が変わったときだけ記録を作る。 */
export function taskStatusLedgerEvent(before: TaskStatusView, after: TaskStatusView, origin: CcEventOrigin): CcLedgerEvent | null {
  if (before.status === after.status) return null;
  if (!after.projectId || !PROJECT_RE.test(after.projectId)) return null;
  const provenance = after.source ? ` (起点 ${after.source}${after.sourceRef ? ` ${after.sourceRef}` : ""})` : "";
  return {
    event_key: `at:task-status:${after.id}:${after.status}:${after.updatedAt.getTime()}`,
    source: ACTIO_SOURCE,
    kind: TASK_STATUS_KIND,
    project_code: after.projectId,
    target_key: `actio-task:${after.id}`,
    origin,
    summary: `Actio のタスクの状態 ${before.status} → ${after.status}: ${clip(after.title)}${provenance}`,
  };
}

export interface SprintDecisionView {
  executionId: string;
  projectId: string;
  callName: string;
  taskTitles: readonly string[];
  outcome: "accepted" | "unknown";
  runId: string | null;
}

/** Terpsichore がスプリントの実装を Cc に委託した (受付の確定・未確定のどちらも 1 回だけ)。 */
export function sprintDecisionLedgerEvent(view: SprintDecisionView): CcLedgerEvent | null {
  if (!PROJECT_RE.test(view.projectId)) return null;
  const shown = view.taskTitles.slice(0, 5).map(clip).join("、");
  const rest = view.taskTitles.length > 5 ? ` ほか ${view.taskTitles.length - 5} 件` : "";
  const result = view.outcome === "accepted" ? `Cc が受け付けた (run ${view.runId ?? "不明"})` : "Cc の受付結果は未確定";
  return {
    event_key: `terpsichore:sprint-decision:${view.executionId}`,
    source: TERPSICHORE_SOURCE,
    kind: SPRINT_DECISION_KIND,
    project_code: view.projectId,
    target_key: `terpsichore:${view.executionId}`,
    origin: "human",
    summary: `Terpsichore がスプリントの実装を ${view.callName} に委託した (${view.taskTitles.length} 件: ${shown}${rest})。${result}`,
  };
}

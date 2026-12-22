import { request } from "./api";
import { API_BASE } from "./constants";

export type PfRevisionStatus = "open" | "in_progress" | "resolved" | "rejected";
export const PF_REVISION_STATUS_LABELS: Record<PfRevisionStatus, string> = {
  open: "未対応", in_progress: "対応中", resolved: "対応済み", rejected: "却下",
};
export interface PfRevisionTask {
  id: string; title: string; status: PfRevisionStatus; sceneName: string | null; annotationCount: number;
  app: { name: string; build?: string }; externalRef: string | null; revision: number; createdAt: string;
}
export interface RegisteredRevision { pfTaskId: string; id: string; status: string }
export interface PfRevisionList {
  items: PfRevisionTask[]; hasMore: boolean; counts: Record<PfRevisionStatus, number>; registered: RegisteredRevision[];
}
export interface PfRevisionDetail {
  task: PfRevisionTask; scene: string;
  annotations: { id: string; shotId: string; kind: string; line: string }[];
  images: { shotId: string; path: string }[];
  existingTask: RegisteredRevision | null;
}
export interface RevisionRegistrationResult {
  id: string; created: boolean;
  writeback: { state: "applied" | "skipped" } | { state: "failed"; message: string };
}

const root = (team: string, project: string) =>
  `/api/teams/${encodeURIComponent(team)}/planning/praeforma/projects/${encodeURIComponent(project)}/revision-tasks`;

export const revisionTasksApi = {
  list: (team: string, project: string, status: PfRevisionStatus, offset = 0) =>
    request<PfRevisionList>(`${root(team, project)}?status=${status}&offset=${offset}`),
  detail: (team: string, project: string, id: string) => request<PfRevisionDetail>(`${root(team, project)}/${encodeURIComponent(id)}`),
  register: (team: string, project: string, id: string, input: { assigneeId: string; deadline: string; estimatedMinutes: number; note: string }) =>
    request<RevisionRegistrationResult>(`${root(team, project)}/${encodeURIComponent(id)}/backlog`, { method: "POST", body: JSON.stringify(input) }),
  /** The image is relayed by Actio with the session cookie, so an <img> can load it directly. */
  imageUrl: (path: string) => `${API_BASE}${path}`,
};

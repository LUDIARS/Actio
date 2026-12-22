import { manifestSchema } from "../implementation/contracts.js";
import { createHash } from "node:crypto";
import { z } from "zod";
import { praeformaRequestHeaders } from "./praeforma-request.js";
import {
  parseRevisionTaskDetail, parseRevisionTaskList, parseRevisionTaskUpdate,
  type PfRevisionTask, type PfRevisionTaskDetail, type PfRevisionTaskList, type RevisionTaskPatch, type RevisionTaskStatus,
} from "./revision-task-schema.js";

const specSchema = z.object({ id: z.string(), projectId: z.string(), code: z.string(), title: z.string(),
  description: z.string().nullable(), status: z.string(), version: z.number(), priority: z.string(),
  preconditions: z.array(z.string()).optional(), postconditions: z.array(z.string()).optional(),
});
const detailSchema = z.object({ spec: specSchema, targets: z.array(z.unknown()),
  acceptance: z.array(z.object({ text: z.string(), enabled: z.boolean(), kind: z.string().optional() }).passthrough()) });
export type ReviewedSpec = z.infer<typeof detailSchema> & { fingerprint: string };

export class PraeformaHttpError extends Error {
  constructor(readonly status: number) { super(`Pf との接続に失敗しました (HTTP ${status})`); this.name = "PraeformaHttpError"; }
}

/** Only the operator-configured service is contacted; request bodies cannot choose a host. */
export class PraeformaClient {
  constructor(private readonly baseUrl: string, private readonly token?: string) {
    const url = new URL(baseUrl);
    if (!["http:", "https:"].includes(url.protocol) || url.username || url.password || url.search || url.hash) throw new Error("PRAEFORMA_URL が不正です");
  }

  private async send(method: "GET" | "PATCH", path: string, body?: unknown): Promise<Response> {
    const response = await fetch(`${this.baseUrl.replace(/\/$/, "")}${path}`, {
      method, headers: praeformaRequestHeaders(this.baseUrl, this.token, method),
      body: body === undefined ? undefined : JSON.stringify(body),
      signal: AbortSignal.timeout(10000), redirect: "error",
    });
    if (!response.ok) throw new PraeformaHttpError(response.status);
    return response;
  }

  private async get(path: string): Promise<unknown> {
    return (await this.send("GET", path)).json();
  }

  async implementationManifest(projectId: string): Promise<z.infer<typeof manifestSchema>> {
    const result = manifestSchema.parse(await this.get(`/api/projects/${encodeURIComponent(projectId)}/review-overlay/manifest`));
    if (result.projectId !== projectId) throw new Error("Pf プロジェクトが一致しません");
    return result;
  }

  async projects(): Promise<{ id: string; name: string }[]> {
    const items: { id: string; name: string }[] = [];
    for (let offset = 0; ; offset += 50) {
      const page = z.object({ items: z.array(z.object({ id: z.string(), name: z.string() })) })
        .parse(await this.get(`/api/projects?limit=50&offset=${offset}`));
      items.push(...page.items);
      if (page.items.length < 50) return items;
      if (offset >= 9950) throw new Error("Pf プロジェクト件数が取得上限を超えました");
    }
  }

  async specs(projectId: string): Promise<z.infer<typeof specSchema>[]> {
    const items: z.infer<typeof specSchema>[] = [];
    for (let offset = 0; ; offset += 50) {
      const page = z.object({ items: z.array(specSchema) }).parse(await this.get(`/api/projects/${encodeURIComponent(projectId)}/specs?limit=50&offset=${offset}`));
      items.push(...page.items);
      if (page.items.length < 50) return items;
      if (offset >= 9950) throw new Error("Pf 仕様件数が取得上限を超えました");
    }
  }

  async detail(projectId: string, specId: string): Promise<ReviewedSpec> {
    const detail = detailSchema.parse(await this.get(`/api/projects/${encodeURIComponent(projectId)}/specs/${encodeURIComponent(specId)}`));
    if (detail.spec.projectId !== projectId || detail.spec.id !== specId) throw new Error("Pf 仕様の所属が一致しません");
    return { ...detail, fingerprint: createHash("sha256").update(JSON.stringify(detail)).digest("hex") };
  }

  private revisionPath(projectId: string, taskId?: string): string {
    const root = `/api/projects/${encodeURIComponent(projectId)}/revision-tasks`;
    return taskId === undefined ? root : `${root}/${encodeURIComponent(taskId)}`;
  }

  /** Newest first, one page (design §8.2). Images and payloads are not included. */
  async revisionTasks(projectId: string, status: RevisionTaskStatus | undefined, limit = 50, offset = 0): Promise<PfRevisionTaskList> {
    const query = new URLSearchParams({ limit: String(limit), offset: String(offset) });
    if (status) query.set("status", status);
    return parseRevisionTaskList(await this.get(`${this.revisionPath(projectId)}?${query}`), projectId);
  }

  async revisionTask(projectId: string, taskId: string): Promise<PfRevisionTaskDetail> {
    return parseRevisionTaskDetail(await this.get(this.revisionPath(projectId, taskId)), projectId, taskId);
  }

  /** Image bytes of one shot. Only the three image types of the contract are relayed. */
  async revisionTaskImage(projectId: string, taskId: string, shotId: string): Promise<{ contentType: string; bytes: ArrayBuffer }> {
    const response = await this.send("GET", `${this.revisionPath(projectId, taskId)}/images/${encodeURIComponent(shotId)}`);
    const contentType = (response.headers.get("content-type") ?? "").split(";")[0].trim().toLowerCase();
    if (!REVISION_IMAGE_TYPES.includes(contentType)) throw new Error("Pf の画像の種類が不正です");
    const bytes = await response.arrayBuffer();
    if (bytes.byteLength > REVISION_IMAGE_MAX_BYTES) throw new Error("Pf の画像が大きすぎます");
    return { contentType, bytes };
  }

  /** Revision-checked write of the external reference (and status). Sends Origin (AT-PFR-5). */
  async updateRevisionTask(projectId: string, taskId: string, patch: RevisionTaskPatch): Promise<PfRevisionTask> {
    const response = await this.send("PATCH", this.revisionPath(projectId, taskId), patch);
    return parseRevisionTaskUpdate(await response.json(), projectId, taskId);
  }
}

const REVISION_IMAGE_TYPES = ["image/jpeg", "image/png", "image/webp"];
/** Contract: 1 MiB per image after decoding (design §7). */
const REVISION_IMAGE_MAX_BYTES = 1024 * 1024;

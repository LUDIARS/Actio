import { useState, type FormEvent } from "react";
import type { TeamMember } from "../../lib/planning-api";
import {
  revisionTasksApi, PF_REVISION_STATUS_LABELS, type PfRevisionDetail, type PfRevisionList, type PfRevisionStatus,
} from "../../lib/revision-tasks-api";
import { AssigneeOptions } from "./AssigneeOptions";

const STATUSES = Object.keys(PF_REVISION_STATUS_LABELS) as PfRevisionStatus[];

/** Pf の仕様修正タスク (ライブレビューの指摘) を読み、バックログへ登録する。注釈・ラベルはテキストとして出す。 */
export function PraeformaRevisionTasks({ team, project, members, onSaved }: {
  team: string; project: string; members: TeamMember[]; onSaved: () => Promise<void>;
}) {
  const [status, setStatus] = useState<PfRevisionStatus>("open");
  const [list, setList] = useState<PfRevisionList | null>(null);
  const [detail, setDetail] = useState<PfRevisionDetail | null>(null);
  const [message, setMessage] = useState("");
  const [busy, setBusy] = useState(false);
  const run = async (fn: () => Promise<void>) => {
    setBusy(true); setMessage("");
    try { await fn(); } catch (e) { setMessage((e as Error).message); } finally { setBusy(false); }
  };
  const load = (next: PfRevisionStatus) => {
    setStatus(next); setDetail(null);
    void run(async () => setList(await revisionTasksApi.list(team, project, next)));
  };
  const open = (id: string) => void run(async () => setDetail(await revisionTasksApi.detail(team, project, id)));
  const registeredId = (pfTaskId: string) => list?.registered.find(r => r.pfTaskId === pfTaskId)?.id;
  const submit = (event: FormEvent<HTMLFormElement>) => {
    event.preventDefault(); if (!detail) return;
    const data = new FormData(event.currentTarget);
    void run(async () => {
      const result = await revisionTasksApi.register(team, project, detail.task.id, {
        assigneeId: String(data.get("assigneeId")), deadline: new Date(String(data.get("deadline"))).toISOString(),
        estimatedMinutes: Number(data.get("estimatedMinutes")), note: String(data.get("note")),
      });
      const registered = result.created ? "バックログへ登録しました。" : "この仕様修正タスクは登録済みです。";
      const writeback = result.writeback.state === "failed" ? ` ${result.writeback.message}` : result.writeback.state === "applied" ? " Pf を対応中にしました。" : "";
      setMessage(registered + writeback);
      setDetail(await revisionTasksApi.detail(team, project, detail.task.id));
      setList(await revisionTasksApi.list(team, project, status));
      await onSaved();
    });
  };
  return <details><summary>仕様修正 (ライブレビューの指摘)</summary>
    <div role="group" aria-label="状態">
      {STATUSES.map(s => <button key={s} type="button" className={s === status && list ? "btn btn-primary" : "btn"} disabled={busy} onClick={() => load(s)}>
        {PF_REVISION_STATUS_LABELS[s]}{list ? ` (${list.counts[s]})` : ""}
      </button>)}
    </div>
    {list && (list.items.length === 0 ? <p>該当する仕様修正タスクはありません。</p> : <ul>
      {list.items.map(item => <li key={item.id}>
        <button type="button" className="btn" disabled={busy} onClick={() => open(item.id)}>{item.title}</button>
        {" "}{PF_REVISION_STATUS_LABELS[item.status]} / {item.app.name}{registeredId(item.id) ? " / Actio 登録済み" : ""}
      </li>)}
    </ul>)}
    {list?.hasMore && <p>表示は新しい 50 件までです。</p>}
    {detail && <form onSubmit={submit} className="planning-form" key={`${detail.task.id}:${detail.task.revision}`}>
      <h3>{detail.task.title}</h3>
      <p>シーン: {detail.scene} / {PF_REVISION_STATUS_LABELS[detail.task.status]} / revision {detail.task.revision}</p>
      <ol>{detail.annotations.map(a => <li key={a.id}>{a.line.replace(/^\d+\. /, "")}</li>)}</ol>
      {detail.images.map(image => <figure key={image.shotId}>
        <img src={revisionTasksApi.imageUrl(image.path)} alt={`ショット ${image.shotId}`} loading="lazy" style={{ maxWidth: "100%" }} />
        <figcaption>ショット {image.shotId}</figcaption>
      </figure>)}
      {detail.existingTask ? <p>Actio のタスク {detail.existingTask.id} ({detail.existingTask.status}) として登録済みです。</p> : <>
        <label>精査結果・取り組む内容<textarea name="note" required placeholder="指摘の解釈、今回取り組む内容、確認事項" /></label>
        <label>担当者<select name="assigneeId" required><AssigneeOptions members={members} /></select></label>
        <label>タスク締め切り<input name="deadline" type="datetime-local" required /></label>
        <label>見積工数（分）<input name="estimatedMinutes" type="number" min="1" required /></label>
        <button className="btn btn-primary" disabled={busy || detail.task.status === "resolved" || detail.task.status === "rejected"}>バックログへ登録</button>
      </>}
    </form>}
    {message && <p role="status">{message}</p>}
  </details>;
}

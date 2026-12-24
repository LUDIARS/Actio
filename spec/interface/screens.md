---
title: 画面の口
type: interface
service: actio
domain: frontend
status: implemented
updated: 2026-12-25
---

# 画面の口

サーバーが HTML を作って返す、人が使う画面の口。ほかのサービスが呼ぶ契約ではないので、項目ごとの定義は作らない。
ここには、どの口があり、何を変えるかだけを書く。見た目と動きの正本は [C++ の画面](../ux/) と、画面のコード `cpp/areas/screens/` である。

- 画面は、同じプロセスの中で、各領域の API を呼ぶ。権限の確かめと値域は、その API の定義に従う。
- `POST` は、フォーム (`application/x-www-form-urlencoded`) を受け取り、終わると 303 で画面へ戻す。本文は 4 MiB まで。
- ログインが要る画面を匿名で開くと、303 で `/login` へ進む。
- 答え方はどれも `単発`、使う相手は `browser`。中で呼ぶ API が `チェーン` に変わるものは、[一覧](./README.md#一覧) の答え方に合わせて直す。
- `GET /{rest}` など、ほかに当てはまらないアドレスは 404 と文字だけの答えになる。

| 口 | 目的 | 副作用 |
|---|---|---|
| `GET /` | 入口。利用者に合う画面へ進む (`Accept: text/html` のとき。ほかは [`service.info`](./health.md#serviceinfo)) | - |
| `GET /login` | ログインの画面。進む先と戻りは [`login.start`](./access.md#loginstart)、[`login.callback`](./access.md#logincallback) | なし |
| `POST /logout` | cookie を消す | あり |
| `GET /help`、`POST /ui/menu` | 使い方の画面、メニューの開け閉め | `/ui/menu` は表示の設定だけ |
| `GET・POST /profile`、`POST /profile/roles/{group}` | 自分の情報と、グループの中の役割 | `POST` はあり |
| `GET・POST /api-keys`、`POST /api-keys/{id}/regenerate・active・delete` | API クライアントの鍵 | `POST` はあり |
| `GET・POST /tasks`、`GET /tasks/{id}/detail`、`POST /tasks/{id}`、`POST /tasks/{id}/status・delete` | タスクの一覧、作成、内容、変更、削除 | `POST` はあり |
| `GET /tasks/planning`、`GET /tasks/planning/history` | 計画の画面と、変えた記録 | なし |
| `POST /tasks/planning/tasks・groups・ungroup・order・assign・sprints・adjust・phase` | 計画の画面からの変更 | あり |
| `POST /tasks/planning/ai-members・ai-members/remove` | AI の担当者 | あり |
| `POST /tasks/planning/guidance`、`POST /tasks/planning/guidance/execution` | 支援計画と、Concordia への委託 | あり |
| `POST /tasks/planning/praeforma/spec・implementation・revision` | Praeforma の仕様の登録 | あり |
| `GET /tasks/chat`、`POST /tasks/chat/team`、`POST /tasks/chat/{team}/connection・commands・project` | チャットの受付の設定 | `POST` はあり |
| `POST /tasks/chat/{team}/discussion/{channel}・intakes/{id}・outbox/{id}` | 議論への参加、受付の確定、送り直し | あり |
| `GET・POST /pm`、`GET /pm/{id}`、`GET /pm/{id}/analytics` | 外部のプロジェクトとの連携 | `POST` はあり |
| `POST /pm/{id}/sync・delete・reminders・reminders/check`、`POST /pm/{id}/conflicts/{conflict}`、`POST /pm/{id}/tasks/{task}/validate` | 同期、削除、催促、食い違い、点検 | あり |
| `GET /groups`、`POST /groups/join`、`POST /groups/{id}/schedules・events・invite・leave`、`POST /groups/{id}/events/{eventId}/delete`、`POST /groups/{id}/members/{memberId}/role` | グループ | `POST` はあり |
| `GET /notifications`、`POST /notifications/{id}/read・delete` | 届いた通知 | `POST` はあり |
| `POST /notifications/webhooks`、`POST /notifications/webhooks/{id}/rotate・delete`、`POST /notifications/templates`、`POST /notifications/templates/{id}`、`POST /notifications/templates/{id}/delete` | 送り先と、文の雛形 | あり |
| `GET /public/issues` | 公開の課題。だれでも読める | なし |
| `GET /admin/users`、`POST /admin/users/{id}/teams` | 利用者とチーム (管理者) | `POST` はあり |
| `GET・POST /admin/modules`、`GET・POST /admin/settings`、`POST /admin/settings/groups・notify` | モジュールと設定 (管理者) | `POST` はあり |
| `GET /admin/activity-logs`、`GET /admin/db`、`GET /admin/secrets`、`POST /admin/secrets/refresh` | 活動の記録、表の中身、秘密の件数 (管理者) | `refresh` は控えを読み直す |

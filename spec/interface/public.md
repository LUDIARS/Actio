---
title: 公開の API
type: interface
service: actio
domain: public-issues
status: implemented
updated: 2026-12-25
---

# 公開の API

だれでも読める、公開を選んだプロジェクトの課題の口。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## public.issue.list

| 項目 | 内容 |
|---|---|
| 目的 | 公開の画面が、公開しているプロジェクトの課題と、Concordia に寄せられた報告を読む |
| 口 | `GET /api/public/issues`、`HEAD /api/public/issues` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 8000。Concordia を、プロジェクトの一覧と、プロジェクトごとの報告で読む (1 回 5 秒、合わせて 8 秒まで。60 秒は控えを使う) |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/public_issue_routes.cpp:26` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` (query) | 文字列 | 任意 | プロジェクトの符号。省くと全部 |

**応答とエラー**

`projects:{ project, issues:{ id, title, summary, status, priority, createdAt, completedAt }[], bounty:{ available, issues } }[]`。`issues` は新しい順に 500 件まで。`publicHidden` のタスクは出ない。Concordia に届かないときは `bounty.available:false`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `project must be a project code` | 0 | 符号の形でない |
| 405 | 共通 | 0 | GET と HEAD のほか |
| 503 | `Database unavailable` | 1 | データベースが使えないか、答えが大きすぎる |

公開するかどうかの正本は Concordia で、読めないときは公開しない側に倒す。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 公開しているプロジェクト | 200 |
| 公開していない符号 | 200 と空の一覧。有る無しを明かさない |
| Concordia が止まっている | 控えが 60 秒。それも切れると、空の一覧 |

# 仕様を直す指摘 (`remarks`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

動かしながらのレビューで付いた指摘です。

開く所: `#remarks`

受け取る値 (`#remarks?名前=値`): `team`、`project`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `spec-project-pick`: どのプロジェクトの仕様かを決めます。
- `remark-list`: まだ手を付けていない指摘を見つけます。

## 読む

### `teams.list`

自分が入っているチームと、そこでの役割。段は `read`。使うパーツ: `team-pick`

今の口: `GET /api/teams`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `teams` | 並び | 必ず |
| `teams[].id` | 文字 | 必ず |
| `teams[].name` | 文字 (空あり) | 無い時がある |
| `teams[].role` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `specs.projects`

仕様を持つプロジェクト。段は `read`。使うパーツ: `spec-project-pick`

今の口: `GET /api/teams/:teamId/planning/praeforma/projects`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `items` | 並び | 必ず |
| `items[].id` | 文字 | 必ず |
| `items[].name` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Pf に接続できません。PRAEFORMA_URL と Pf の認証設定を確認してください`: 仕様を持つ Pf につながりません。Actio を動かしている人に、つなぐ設定を見てもらってください。

### `remarks.list`

レビューで付いた、仕様を直す指摘。段は `read`。使うパーツ: `remark-list`

今の口: `GET /api/teams/:teamId/planning/praeforma/projects/:pid/revision-tasks`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |
| `status` | `open` `in_progress` `resolved` `rejected` | 任意 | `{$state.status}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `counts.in_progress` | 整数 | 必ず |
| `counts.open` | 整数 | 必ず |
| `counts.rejected` | 整数 | 必ず |
| `counts.resolved` | 整数 | 必ず |
| `hasMore` | 真偽 | 必ず |
| `items[].annotationCount` | 整数 | 必ず |
| `items[].app.build` | 文字 (空あり) | 無い時がある |
| `items[].app.name` | 文字 | 必ず |
| `items[].id` | 文字 | 必ず |
| `items[].sceneName` | 文字 (空あり) | 無い時がある |
| `items[].status` | `open` `in_progress` `resolved` `rejected` | 必ず |
| `items[].title` | 文字 | 必ず |
| `items[].updatedAt` | ISO 8601 の時刻 | 必ず |
| `registered[].pfTaskId` | 文字 | 必ず |

1 件も無い時: 「この状態の指摘はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Pf に接続できません。PRAEFORMA_URL と Pf の認証設定を確認してください`: 仕様を持つ Pf につながりません。Actio を動かしている人に、つなぐ設定を見てもらってください。
- `Pf の仕様修正タスク一覧を取得できません`: 指摘の一覧を Pf から読めません。

## 移る先

`#hub-plan`、`#remark`、`#remarks`

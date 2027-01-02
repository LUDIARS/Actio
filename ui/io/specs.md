# 仕様の一覧 (`specs`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

仕様は Pf にある物を読みます。

開く所: `#specs`

受け取る値 (`#specs?名前=値`): `team`、`project`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `spec-project-pick`: どのプロジェクトの仕様かを決めます。
- `spec-list`: まだタスクにしていない仕様を探します。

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

### `specs.list`

プロジェクトの仕様。段は `read`。使うパーツ: `spec-list`

今の口: `GET /api/teams/:teamId/planning/praeforma/projects/:pid/specs`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `items` | 並び | 必ず |
| `items[].code` | 文字 | 必ず |
| `items[].description` | 文字 (空あり) | 無い時がある |
| `items[].id` | 文字 | 必ず |
| `items[].priority` | 文字 | 必ず |
| `items[].status` | 文字 | 必ず |
| `items[].title` | 文字 | 必ず |
| `items[].version` | 整数 | 必ず |

1 件も無い時: 「この条件の仕様はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Pf に接続できません。PRAEFORMA_URL と Pf の認証設定を確認してください`: 仕様を持つ Pf につながりません。Actio を動かしている人に、つなぐ設定を見てもらってください。
- `Pf の仕様一覧を取得できません`: 仕様の一覧を Pf から読めません。

## 移る先

`#hub-plan`、`#implementations`、`#spec-review`、`#specs`

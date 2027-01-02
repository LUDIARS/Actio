# 指摘 1 件 (`remark`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#remark`

受け取る値 (`#remark?名前=値`): `team`、`project`、`remark`

必須パーツ:

- `remark-detail`: 指摘の文と絵を見て、何を直すかを読み取ります。
- `remark-register`: 担当と締め切りを決めて、タスクにします。

## 読む

### `remarks.show`

指摘 1 件の中身と、付いた絵。段は `read`。使うパーツ: `remark-detail`、`remark-register`

今の口: `GET /api/teams/:teamId/planning/praeforma/projects/:pid/revision-tasks/:tid`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |
| `remark` | 文字 | 必須 | `{$props.remark}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `annotations[].id` | 文字 | 必ず |
| `annotations[].line` | 文字 | 必ず |
| `existingTask` | 組 (空あり) | 必ず |
| `images[].path` | 文字 | 必ず |
| `images[].shotId` | 文字 | 必ず |
| `scene` | 文字 | 必ず |
| `task.revision` | 整数 | 必ず |
| `task.status` | `open` `in_progress` `resolved` `rejected` | 必ず |
| `task.title` | 文字 | 必ず |

1 件も無い時: 「書き込みはありません。」、「絵はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Pf に接続できません。PRAEFORMA_URL と Pf の認証設定を確認してください`: 仕様を持つ Pf につながりません。Actio を動かしている人に、つなぐ設定を見てもらってください。
- `Pf の仕様修正タスクを取得できません`: 指摘を Pf から読めません。

images の path は、同じオリジンの道。絵はログインの cookie で開く。

### `team-members.list`

チームのメンバー (人と AI)段は `read`。使うパーツ: `remark-register`

今の口: `GET /api/teams/:teamId/members`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `members` | 並び | 必ず |
| `members[].callName` | 文字 (空あり) | 無い時がある |
| `members[].kind` | `ai` `human` | 必ず |
| `members[].userId` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

人の名前は返らない。

## 行う

### `remarks.register`

指摘をバックログに登録する。段は `write`。行う前に確かめる。使うパーツ: `remark-register`

今の口: `POST /api/teams/:teamId/planning/praeforma/projects/:pid/revision-tasks/:tid/backlog`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `assigneeId` | 文字 | 必須 | 入力欄「担当」 |
| `deadline` | ISO 8601 の時刻 | 必須 | 入力欄「締め切り」 |
| `estimatedMinutes` | 整数 | 必須 | 入力欄「見積り (分)」 |
| `note` | 文字、5000 文字まで | 任意 | 入力欄「読み合わせた結果と、する事」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |
| `remark` | 文字 | 必須 | `{$props.remark}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `writeback.message` | 文字 (空あり) | 無い時がある |
| `writeback.state` | `skipped` `applied` `failed` | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `登録前の Pf 仕様修正タスクの再確認に失敗しました`: 登録の前に指摘を読み直せませんでした。もう一度試してください。
- `Pf で対応済みの仕様修正タスクは登録できません`: 対応が済んだ指摘は登録できません。
- `Pf で却下された仕様修正タスクは登録できません`: 却下された指摘は登録できません。
- `チームの担当者を指定してください`: 担当は、このチームのメンバーから選んでください。

新しい指摘は、Pf の側も「対応中」に変わる。

## 移る先

`#remarks`、`/api/teams/{$props.team}/planning/praeforma/projects/{$props.project}/revision-tasks/{$props.remark}/images/{shotId}`、`/tasks/{$reads.one.existingTask.id}/detail`

# 仕様を読み合わせる (`spec-review`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#spec-review`

受け取る値 (`#spec-review?名前=値`): `team`、`project`、`spec`

必須パーツ:

- `spec-detail`: 仕様の中身と、受け入れの条件を読みます。
- `spec-register`: 実装との違いを書いて、タスクにします。

## 読む

### `specs.show`

仕様 1 つと、もう登録してあるタスク。段は `read`。使うパーツ: `spec-detail`、`spec-register`

今の口: `GET /api/teams/:teamId/planning/praeforma/projects/:pid/specs/:sid`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |
| `spec` | 文字 | 必須 | `{$props.spec}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `acceptance[].enabled` | 真偽 | 必ず |
| `acceptance[].text` | 文字 | 必ず |
| `existingTask` | 組 (空あり) | 必ず |
| `existingTask.estimatedMinutes` | 整数 (空あり) | 無い時がある |
| `existingTask.fingerprint` | 文字 | 無い時がある |
| `existingTask.id` | 文字 | 無い時がある |
| `existingTask.requirements` | 文字 (空あり) | 無い時がある |
| `fingerprint` | 文字 | 必ず |
| `spec.code` | 文字 | 必ず |
| `spec.description` | 文字 (空あり) | 無い時がある |
| `spec.postconditions` | 文字の並び | 無い時がある |
| `spec.preconditions` | 文字の並び | 無い時がある |
| `spec.priority` | 文字 | 必ず |
| `spec.status` | 文字 | 必ず |
| `spec.title` | 文字 | 必ず |
| `spec.version` | 整数 | 必ず |

1 件も無い時: 「受け入れの条件は書いてありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Pf に接続できません。PRAEFORMA_URL と Pf の認証設定を確認してください`: 仕様を持つ Pf につながりません。Actio を動かしている人に、つなぐ設定を見てもらってください。
- `Pf の仕様を取得できません`: 仕様を Pf から読めません。

答えには、対象を並べた targets もある。中の形は決まっていないので、画面では使わない。

### `team-members.list`

チームのメンバー (人と AI)段は `read`。使うパーツ: `spec-register`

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

### `specs.register`

仕様を読み合わせた結果で、バックログに登録するか、登録してある物を直す。段は `write`。行う前に確かめる。使うパーツ: `spec-register`

今の口: `POST /api/teams/:teamId/planning/praeforma/projects/:pid/specs/:sid/backlog`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `assigneeId` | 文字 | 必須 | 入力欄「担当」 |
| `deadline` | ISO 8601 の時刻 | 必須 | 入力欄「締め切り」 |
| `estimatedMinutes` | 整数 | 必須 | 入力欄「見積り (分)」 |
| `reviewNote` | 文字、5000 文字まで | 必須 | 入力欄「読み合わせた結果と、残っている作業」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |
| `spec` | 文字 | 必須 | `{$props.spec}` |
| `fingerprint` | 文字 | 必須 | `{$reads.spec.fingerprint}` |
| `existingFingerprint` | 文字 (空あり) | 任意 | `{$reads.spec.existingTask.fingerprint}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `created` | 真偽 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `確認後に Pf 仕様が変更されています。再精査してください`: 読んだ後に仕様が変わりました。読み直してください。
- `廃止された仕様は登録できません`: 廃止された仕様は登録できません。
- `精査後に登録済みタスクが変更されています。再読み込みしてください`: 読んだ後に、登録してあるタスクが変わりました。読み直してください。
- `チームの担当者を指定してください`: 担当は、このチームのメンバーから選んでください。
- `完了済みタスクの仕様は上書きできません。追加分を別のバックログとして登録してください`: 終わったタスクは書き直せません。足りない分は、「作った物を確かめる」で足してください。
- `登録前の Pf 仕様再確認に失敗しました`: 登録の前に仕様を読み直せませんでした。もう一度試してください。

## 移る先

`#specs`、`/tasks/{$reads.spec.existingTask.id}/detail`

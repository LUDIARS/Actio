# 作った物を確かめる (`implementations`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

仕様とシナリオごとに、タスクの完了と、人の確かめを分けて見ます。

開く所: `#implementations`

受け取る値 (`#implementations?名前=値`): `team`、`project`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `spec-project-pick`: どのプロジェクトの仕様かを決めます。
- `implementation-list`: できた物が仕様に合うかを、人が確かめます。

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

### `implementations.list`

仕様とシナリオごとの、作る作業と人の確認の様子。段は `read`。使うパーツ: `implementation-list`

今の口: `GET /api/teams/:teamId/planning/praeforma/projects/:pid/implementation`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `canConfirm` | 真偽 | 必ず |
| `items[].confirmation` | 組 (空あり) | 必ず |
| `items[].confirmation.actorId` | 文字 | 無い時がある |
| `items[].confirmation.confirmedAt` | ISO 8601 の時刻 | 無い時がある |
| `items[].confirmation.note` | 文字 | 無い時がある |
| `items[].fingerprint` | 文字 | 必ず |
| `items[].id` | 文字 | 必ず |
| `items[].kind` | `spec` `scenario` | 必ず |
| `items[].specificationRevision` | 文字 | 必ず |
| `items[].state` | `unregistered` `in_progress` `returned` `specification_changed` `awaiting_confirmation` `completed` | 必ず |
| `items[].tasks[].id` | 文字 | 必ず |
| `items[].tasks[].isBacklog` | 真偽 | 必ず |
| `items[].tasks[].status` | `open` `in_progress` `blocked` `done` `cancelled` `missing` | 必ず |
| `items[].tasks[].title` | 文字 | 必ず |
| `items[].title` | 文字 | 必ず |

1 件も無い時: 「この条件の仕様とシナリオはありません。」、「結び付いたタスクはありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Pf に接続できません。PRAEFORMA_URL と Pf の認証設定を確認してください`: 仕様を持つ Pf につながりません。Actio を動かしている人に、つなぐ設定を見てもらってください。
- `Pf プロジェクトのチームが一致しません`: この仕様のプロジェクトは、別のチームの物です。
- `Pf の現行仕様を取得できません。接続設定を確認してください`: いまの仕様を Pf から読めません。Actio を動かしている人に、つなぐ設定を見てもらってください。

### `team-members.list`

チームのメンバー (人と AI)段は `read`。使うパーツ: `implementation-list`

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

### `planning.show`

チームのバックログ、まとまり、まとめる候補、スプリントと見込み。段は `read`。使うパーツ: `implementation-list`

今の口: `GET /api/teams/:teamId/planning`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `tasks` | 並び | 必ず |
| `tasks[].id` | 文字 | 必ず |
| `tasks[].status` | `open` `in_progress` `blocked` `done` `cancelled` | 必ず |
| `tasks[].title` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

タスクは、まとまり・スプリント・プロジェクトを ID だけで持つ。

## 行う

### `implementations.confirm`

人が確かめて、できあがりにする。段は `human`。行う前に確かめる。使うパーツ: `implementation-list`

今の口: `POST /api/teams/:teamId/planning/praeforma/projects/:pid/implementation/:kind/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `note` | 文字、5000 文字まで | 必須 | 入力欄「確かめた中身」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |
| `kind` | `spec` `scenario` | 必須 | `{kind}` |
| `id` | 文字 | 必須 | `{id}` |
| `fingerprint` | 文字 | 必須 | `{fingerprint}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `仕様・シナリオが見つかりません`: その仕様かシナリオは見つかりません。
- `Pf プロジェクトのチームが一致しません`: この仕様のプロジェクトは、別のチームの物です。
- `Pf の現行仕様を取得できません。接続設定を確認してください`: いまの仕様を Pf から読めません。Actio を動かしている人に、つなぐ設定を見てもらってください。
- `仕様またはタスクが変更されています。再読み込みしてください`: 仕様またはタスクが変わっています。読み直してください。
- `確認前の Pf 仕様再取得に失敗しました`: 記録の前に仕様を読み直せませんでした。もう一度試してください。
- `現行仕様のタスク完了後に人間が確認してください`: いまの仕様のタスクが、まだ終わっていません。
- `Actio にログインした人間の確認が必要です`: 完了にできるのは、Actio にログインした人だけです。

今の口は 1 つで、action に confirm を入れて分ける。画面の口が action を足す。

### `implementations.add-work`

足りない作業を、バックログに足す。段は `write`。使うパーツ: `implementation-list`

今の口: `POST /api/teams/:teamId/planning/praeforma/projects/:pid/implementation/:kind/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `title` | 文字、200 文字まで | 必須 | 入力欄「作業の題名」 |
| `assigneeId` | 文字 | 必須 | 入力欄「担当」 |
| `deadline` | ISO 8601 の時刻 | 必須 | 入力欄「締め切り」 |
| `estimatedMinutes` | 整数 | 必須 | 入力欄「見積り (分)」 |
| `note` | 文字、5000 文字まで | 必須 | 入力欄「作業の中身と、仕様との違い」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |
| `kind` | `spec` `scenario` | 必須 | `{kind}` |
| `id` | 文字 | 必須 | `{id}` |
| `fingerprint` | 文字 | 必須 | `{fingerprint}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `仕様・シナリオが見つかりません`: その仕様かシナリオは見つかりません。
- `Pf プロジェクトのチームが一致しません`: この仕様のプロジェクトは、別のチームの物です。
- `Pf の現行仕様を取得できません。接続設定を確認してください`: いまの仕様を Pf から読めません。Actio を動かしている人に、つなぐ設定を見てもらってください。
- `仕様またはタスクが変更されています。再読み込みしてください`: 仕様またはタスクが変わっています。読み直してください。
- `確認前の Pf 仕様再取得に失敗しました`: 記録の前に仕様を読み直せませんでした。もう一度試してください。
- `チームの担当者を指定してください`: 担当は、このチームのメンバーから選んでください。

今の口は 1 つで、action に backlog を入れて分ける。画面の口が action を足す。

### `implementations.link`

ある仕様に、もうあるタスクを結び付ける。段は `write`。使うパーツ: `implementation-list`

今の口: `POST /api/teams/:teamId/planning/praeforma/projects/:pid/implementation/:kind/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `taskId` | 文字 | 必須 | 入力欄「タスク」 |
| `note` | 文字、5000 文字まで | 必須 | 入力欄「結び付ける訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |
| `kind` | `spec` `scenario` | 必須 | `{kind}` |
| `id` | 文字 | 必須 | `{id}` |
| `fingerprint` | 文字 | 必須 | `{fingerprint}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `仕様・シナリオが見つかりません`: その仕様かシナリオは見つかりません。
- `Pf プロジェクトのチームが一致しません`: この仕様のプロジェクトは、別のチームの物です。
- `Pf の現行仕様を取得できません。接続設定を確認してください`: いまの仕様を Pf から読めません。Actio を動かしている人に、つなぐ設定を見てもらってください。
- `仕様またはタスクが変更されています。再読み込みしてください`: 仕様またはタスクが変わっています。読み直してください。
- `確認前の Pf 仕様再取得に失敗しました`: 記録の前に仕様を読み直せませんでした。もう一度試してください。
- `同じチームのタスクを指定してください`: 同じチームのタスクを選んでください。

今の口は 1 つで、action に link を入れて分ける。画面の口が action を足す。

## 移る先

`#hub-plan`、`#implementations`、`#specs`、`/tasks/{id}/detail`

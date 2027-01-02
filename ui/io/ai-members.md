# AI のメンバー (`ai-members`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#ai-members`

受け取る値 (`#ai-members?名前=値`): `team`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `ai-member-list`: 担当にできる AI を決めます。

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

### `team-members.list`

チームのメンバー (人と AI)段は `read`。使うパーツ: `ai-member-list`

今の口: `GET /api/teams/:teamId/members`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `members[].callName` | 文字 (空あり) | 無い時がある |
| `members[].kind` | `ai` `human` | 必ず |
| `members[].role` | `leader` `member` `admin` | 必ず |
| `members[].userId` | 文字 | 必ず |

1 件も無い時: 「AI のメンバーはいません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

人の名前は返らない。

## 行う

### `ai-members.remove`

AI をチームから外す。段は `human`。行う前に確かめる。使うパーツ: `ai-member-list`

今の口: `DELETE /api/teams/:teamId/ai-members/:callName`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `callName` | 文字、128 文字まで | 必須 | `{callName}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `callName must be a delegation template call_name`: AI の呼び名が正しくありません。
- `AI member not found`: その AI は、このチームのメンバーではありません。

### `ai-members.add`

AI をチームのメンバーにする。段は `human`。行う前に確かめる。使うパーツ: `ai-member-list`

今の口: `PUT /api/teams/:teamId/ai-members/:identifier`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `callName` | 文字、128 文字まで | 必須 | 入力欄「AI の呼び名」 |
| `team` | 文字 | 必須 | `{$props.team}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `identifier must be a delegation template call_name`: AI の呼び名が正しくありません。
- `delegation template not found in Concordia`: その呼び名の AI は、Cc に登録されていません。
- `Concordia で delegation template を確認できません。接続を確認して再度登録してください`: Cc につながらず、AI の呼び名を確かめられません。つながってから、もう一度足してください。
- `Team not found`: そのチームは見つかりません。

役割はいつも一般 (member)。

## 移る先

`#ai-members`、`#hub-plan`

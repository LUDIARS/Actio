# グループ 1 つ (`group`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#group`

受け取る値 (`#group?名前=値`): `group`

必須パーツ:

- `group-schedules`: 毎週いつ集まるかを見ます。
- `group-events`: 行事や休日を見ます。
- `group-members`: だれがいて、だれに頼めるかを見ます。

## 読む

### `groups.show`

グループ 1 つの説明、メンバー、毎週の予定、日を決めた予定。段は `read`。使うパーツ: `group-events`、`group-head`、`group-members`、`group-schedules`

今の口: `GET /api/groups/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.group}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `group.description` | 文字 (空あり) | 無い時がある |
| `group.events[].date` | 文字 | 必ず |
| `group.events[].description` | 文字 (空あり) | 無い時がある |
| `group.events[].endDate` | 文字 (空あり) | 無い時がある |
| `group.events[].eventType` | `event` `holiday` `examination_period` `custom` | 必ず |
| `group.events[].id` | 文字 | 必ず |
| `group.events[].title` | 文字 | 必ず |
| `group.id` | 文字 | 必ず |
| `group.members` | 並び | 必ず |
| `group.members[].email` | 文字 | 必ず |
| `group.members[].name` | 文字 | 必ず |
| `group.members[].role` | `owner` `leader` `member` | 必ず |
| `group.members[].userId` | 文字 | 必ず |
| `group.name` | 文字 | 必ず |
| `group.schedules[].date` | 文字 (空あり) | 無い時がある |
| `group.schedules[].day` | 整数 | 必ず |
| `group.schedules[].id` | 文字 | 必ず |
| `group.schedules[].period` | 整数 | 必ず |
| `group.schedules[].scheduleType` | `recurring` `oneshot` | 必ず |
| `group.schedules[].title` | 文字 | 必ず |

1 件も無い時: 「まだありません。」

断り:

- `Authentication required`: ログインしてください。
- `Group not found`: そのグループは見つかりません。ID を確かめてください。
- `Not a member of this group`: このグループに入っていません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

day は 0 が月曜で 6 が日曜。period は 0 が 1 限 (9:30) で、1 つ 1 時間。メンバーの名前は、C++ 版ではどの人も Unknown が返る。

### `account.me`

ログインしている人。段は `read`。使うパーツ: `group-members`

今の口: `GET /api/auth/me`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `id` | 文字 | 必ず |

断り:

- `No token provided`: ログインしてください。
- `User not found`: その人は見つかりません。

## 行う

### `groups.leave`

グループから抜ける。段は `human`。行う前に確かめる。使うパーツ: `group-head`

今の口: `POST /api/groups/:id/leave`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.group}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Not a member`: このグループに入っていません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

オーナーも抜けられる。次のオーナーは決まらない。

### `groups.add-schedule`

毎週の予定か、特定の日の予定を足す。段は `write`。使うパーツ: `group-schedules`

今の口: `POST /api/groups/:id/schedules`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `title` | 文字、200 文字まで | 必須 | 入力欄「題名」 |
| `scheduleType` | `recurring` `oneshot` | 必須 | 入力欄「種類」 |
| `day` | `0` `1` `2` `3` `4` `5` `6` | 必須 | 入力欄「曜日」 |
| `period` | `0` `1` `2` `3` `4` `5` `6` `7` `8` `9` `10` | 必須 | 入力欄「時限」 |
| `date` | 文字 | 任意 | 入力欄「日付」 |
| `id` | 文字 | 必須 | `{$props.group}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `title, day, period are required`: 題名、曜日、時限を入れてください。
- `Not a member`: このグループに入っていません。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

今の口の day と period は数。画面の選ぶ欄は文字を返すので、画面の口が数に直して渡す。

### `groups.remove-event`

日を決めた予定を消す。段は `human`。行う前に確かめる。使うパーツ: `group-events`

今の口: `DELETE /api/groups/:id/events/:eventId`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.group}` |
| `eventId` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Event not found`: その予定は見つかりません。もう消されています。
- `Not a member`: このグループに入っていません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `groups.add-event`

日を決めた予定を足す。段は `write`。使うパーツ: `group-events`

今の口: `POST /api/groups/:id/events`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `title` | 文字、200 文字まで | 必須 | 入力欄「題名」 |
| `eventType` | `event` `holiday` `examination_period` `custom` | 必須 | 入力欄「種類」 |
| `date` | 文字 | 必須 | 入力欄「始まる日」 |
| `endDate` | 文字 | 任意 | 入力欄「終わる日」 |
| `description` | 文字、2000 文字まで | 任意 | 入力欄「説明」 |
| `id` | 文字 | 必須 | `{$props.group}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `title and date are required`: 題名と日付を入れてください。
- `Not a member`: このグループに入っていません。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `groups.set-role`

メンバーの役割を変える。段は `human`。行う前に確かめる。使うパーツ: `group-members`

今の口: `PUT /api/groups/:id/members/:memberId/role`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.group}` |
| `memberId` | 文字 | 必須 | `{userId}` |
| `role` | `leader` `member` | 必須 | `leader`、`member` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `グループリーダーまたは管理者のみロールを変更できます`: 役割を変えられるのは、グループのオーナーかリーダーと、管理者だけです。
- `role は leader/member のいずれかを指定してください`: 役割は、リーダーか一般から選んでください。
- `対象メンバーが見つかりません`: その人が見つかりません。
- `オーナーのロールは変更できません`: オーナーの役割は変えられません。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 移る先

`#group-invite`、`#groups`

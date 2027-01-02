# 1 人が入るチーム (`user-teams`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#user-teams`

受け取る値 (`#user-teams?名前=値`): `user`

必須パーツ:

- `user-teams`: チームに入れるか外すかを決めます。

## 読む

### `users.list`

登録している人。管理者には全員、ほかの人には同じグループの人。段は `read`。使うパーツ: `user-teams`

今の口: `GET /api/auth/users/list`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `users[].email` | 文字 | 必ず |
| `users[].id` | 文字 | 必ず |
| `users[].name` | 文字 | 必ず |

断り:

- `No token provided`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `teams.list`

自分が入っているチームと、そこでの役割。段は `read`。使うパーツ: `user-teams`

今の口: `GET /api/teams`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `teams[].id` | 文字 | 必ず |
| `teams[].name` | 文字 (空あり) | 無い時がある |

1 件も無い時: 「登録したチームはありません。」

断り:

- `Authentication required`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `users.memberships`

1 人が入っているチームと役割。段は `read`。使うパーツ: `user-teams`

今の口: `GET /api/teams/memberships/:userId`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `user` | 文字 | 必須 | `{$props.user}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `memberships[].role` | `leader` `member` | 必ず |
| `memberships[].teamId` | 文字 | 必ず |

1 件も無い時: 「入っていません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid userId`: その人の ID が正しくありません。

## 行う

### `users.remove-from-team`

1 人をチームから外す。段は `human`。行う前に確かめる。使うパーツ: `user-teams`

今の口: `DELETE /api/teams/:teamId/members/:userId`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{teamId}` |
| `user` | 文字 | 必須 | `{$props.user}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Team not found`: そのチームは見つかりません。
- `Member not found`: その人は、このチームのメンバーではありません。
- `Invalid userId`: その人の ID が正しくありません。

### `users.set-team-role`

1 人をチームに入れるか、チームでの役割を変える。段は `human`。行う前に確かめる。使うパーツ: `user-teams`

今の口: `PUT /api/teams/:teamId/members/:userId`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{id}` |
| `user` | 文字 | 必須 | `{$props.user}` |
| `role` | `leader` `member` | 必須 | `member`、`leader` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `role is required`: 役割を選んでください。
- `role must be one of: leader, member`: 役割は、リーダーか一般から選んでください。
- `Team not found`: そのチームは見つかりません。
- `Member not found`: その人は、このチームのメンバーではありません。
- `Invalid userId`: その人の ID が正しくありません。

## 移る先

`#users`

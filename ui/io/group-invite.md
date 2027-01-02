# グループに人を入れる (`group-invite`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#group-invite`

受け取る値 (`#group-invite?名前=値`): `group`

必須パーツ:

- `group-invite`: 一緒に予定を見る人を足します。

## 読む

### `users.list`

登録している人。管理者には全員、ほかの人には同じグループの人。段は `read`。使うパーツ: `group-invite`

今の口: `GET /api/auth/users/list`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `users[].email` | 文字 | 必ず |
| `users[].groups[].id` | 文字 | 必ず |
| `users[].id` | 文字 | 必ず |
| `users[].name` | 文字 | 必ず |

1 件も無い時: 「入れられる人が見つかりません。」、「まだ入っていません。」

断り:

- `No token provided`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `groups.show`

グループ 1 つの説明、メンバー、毎週の予定、日を決めた予定。段は `read`。使うパーツ: `group-invite`

今の口: `GET /api/groups/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.group}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `group.name` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Group not found`: そのグループは見つかりません。ID を確かめてください。
- `Not a member of this group`: このグループに入っていません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

day は 0 が月曜で 6 が日曜。period は 0 が 1 限 (9:30) で、1 つ 1 時間。メンバーの名前は、C++ 版ではどの人も Unknown が返る。

## 行う

### `groups.invite`

人をグループに入れる。段は `human`。行う前に確かめる。使うパーツ: `group-invite`

今の口: `POST /api/groups/:id/invite`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.group}` |
| `userId` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `グループリーダーまたは管理者のみ招待できます`: 人を入れられるのは、グループのオーナーかリーダーと、管理者だけです。
- `userId is required`: 人を選んでください。
- `User not found`: その人は見つかりません。
- `既にグループのメンバーです`: もうこのグループに入っています。
- `Group not found`: そのグループは見つかりません。ID を確かめてください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

招待ではなく、相手の返事を待たずにメンバーになる。

## 移る先

`#group`

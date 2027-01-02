# 登録している人 (`users`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#users`

必須パーツ:

- `user-list`: その人の役割と、入っているグループを確かめます。

## 読む

### `users.list`

登録している人。管理者には全員、ほかの人には同じグループの人。段は `read`。使うパーツ: `user-list`

今の口: `GET /api/auth/users/list`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `users[].email` | 文字 | 必ず |
| `users[].groups[].id` | 文字 | 必ず |
| `users[].groups[].name` | 文字 | 必ず |
| `users[].id` | 文字 | 必ず |
| `users[].name` | 文字 | 必ず |
| `users[].role` | `admin` `group_leader` `general` | 必ず |

1 件も無い時: 「この条件の人はいません。」、「グループに入っていません。」

断り:

- `No token provided`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `account.me`

ログインしている人。段は `read`。使うパーツ: `user-list`

今の口: `GET /api/auth/me`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `id` | 文字 | 必ず |

断り:

- `No token provided`: ログインしてください。
- `User not found`: その人は見つかりません。

## 移る先

`#hub-admin`、`#user-teams`

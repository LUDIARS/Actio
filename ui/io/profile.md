# プロフィール (`profile`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#profile`、メニューにある

必須パーツ:

- `profile-base`: ほかの人に見える名前と紹介を直します。
- `profile-roles`: グループごとに、自分が何の係かを伝えます。

## 読む

### `profile.show`

自分のプロフィールと、グループごとの役割。段は `read`。使うパーツ: `profile-base`、`profile-roles`

今の口: `GET /api/profile/me`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `profile.bio` | 文字 (空あり) | 無い時がある |
| `profile.displayName` | 文字 (空あり) | 無い時がある |
| `profile.email` | 文字 (空あり) | 無い時がある |
| `profile.name` | 文字 (空あり) | 無い時がある |
| `projectRoles[].groupId` | 文字 | 必ず |
| `projectRoles[].id` | 文字 | 必ず |
| `projectRoles[].roleName` | 文字 | 必ず |

1 件も無い時: 「役割はまだ書いていません。」

断り:

- `Unauthorized`: ログインしてください。
- `Cernere is not available`: ログインの元の Cernere につながりません。少し待って、もう一度試してください。
- `Cernere did not answer`: ログインの元の Cernere が答えません。少し待って、もう一度試してください。

プロフィールの欄は Cernere の答えをそのまま返す。Cernere に無い欄は付かない。

### `groups.mine`

自分が入っているグループ。段は `read`。使うパーツ: `profile-roles`

今の口: `GET /api/groups/my`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `groups[].id` | 文字 | 必ず |
| `groups[].name` | 文字 | 必ず |

1 件も無い時: 「グループに入っていません。」

断り:

- `Authentication required`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `preferences.show`

自分の設定を 1 つ読む。段は `read`。使うパーツ: `profile-notices`

今の口: `GET /api/user-prefs/:key`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `key` | `notify.task.self_completion` | 必須 | `notify.task.self_completion` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `value` | 文字 (空あり) | 無い時がある |

断り:

- `Authentication required`: ログインしてください。
- `Invalid key`: その設定はありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

値が無い時は、受け取る。文字の false の時だけ、受け取らない。

## 行う

### `profile.save`

表示名と自己紹介を保存する。段は `write`。使うパーツ: `profile-base`

今の口: `PUT /api/profile/me`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `displayName` | 文字 (空あり) | 任意 | 入力欄「表示名」 |
| `bio` | 文字 | 任意 | 入力欄「紹介」 |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Unauthorized`: ログインしてください。
- `Cernere is not available`: ログインの元の Cernere につながりません。少し待って、もう一度試してください。
- `Cernere did not answer`: ログインの元の Cernere が答えません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。

### `profile.save-roles`

1 つのグループでの自分の役割を書き直す。段は `write`。行う前に確かめる。使うパーツ: `profile-roles`

今の口: `PUT /api/profile/me/roles/:groupId`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `roles` | 文字、1000 文字まで | 必須 | 入力欄「役割」 |
| `groupId` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Unauthorized`: ログインしてください。
- `このグループのメンバーではありません`: このグループのメンバーではありません。
- `roles must be an array of strings`: 役割の書き方が正しくありません。
- `roles must not repeat a name`: 同じ役割が 2 つあります。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。

今の口の roles は文字の並び。画面の口が、コンマか読点で区切った 1 つの文を並びに分けて渡す (今の画面も同じ分け方)。空の文は、役割を全部外す。

### `preferences.save`

自分の設定を 1 つ保存する。段は `write`。使うパーツ: `profile-notices`

今の口: `PUT /api/user-prefs`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `key` | `notify.task.self_completion` | 必須 | `notify.task.self_completion` |
| `value` | `true` `false` | 必須 | `false`、`true` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `preferences object is required`: 設定の中身が届きませんでした。もう一度試してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。

画面の口は、平らな入力を受けて、今の口の形に組み直す。 今の口は { preferences: { 名前: 値 } } を受ける。

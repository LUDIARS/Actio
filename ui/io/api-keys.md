# 外のアプリに出した鍵 (`api-keys`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#api-keys`

必須パーツ:

- `api-client-list`: 使っていない鍵を見つけて止めます。

## 読む

### `api-clients.list`

外のアプリに出した鍵。段は `read`。使うパーツ: `api-client-list`

今の口: `GET /api/external/clients`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `clients[].clientId` | 文字 | 必ず |
| `clients[].createdAt` | ISO 8601 の時刻 | 必ず |
| `clients[].id` | 文字 | 必ず |
| `clients[].isActive` | 真偽 | 必ず |
| `clients[].lastUsedAt` | ISO 8601 の時刻 (空あり) | 無い時がある |
| `clients[].name` | 文字 | 必ず |
| `clients[].scopes` | 文字の並び | 必ず |

1 件も無い時: 「出した鍵はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

鍵の値は返らない。

## 行う

### `api-clients.switch`

鍵を使えるようにするか、止める。段は `human`。行う前に確かめる。使うパーツ: `api-client-list`

今の口: `PUT /api/external/clients/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{id}` |
| `isActive` | 真偽 | 必須 | `false`、`true` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `API client not found`: その鍵は見つかりません。もう消されています。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `api-clients.remove`

鍵を消す。段は `human`。行う前に確かめる。使うパーツ: `api-client-list`

今の口: `DELETE /api/external/clients/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `API client not found`: その鍵は見つかりません。もう消されています。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 移る先

`#api-guide`、`#hub-admin`、`/api-keys`、`/api-keys?new=1`

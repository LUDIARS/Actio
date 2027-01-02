# 鍵の名前 (`secrets`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#secrets`

必須パーツ:

- `secret-list`: 要る鍵が届いているか、空でないかを見ます。

## 読む

### `secrets.status`

鍵の取得元につながっているか。段は `read`。使うパーツ: `secret-list`

今の口: `GET /api/secrets/status`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `cachedSecretCount` | 整数 | 必ず |
| `externalProviderEnabled` | 真偽 | 必ず |
| `providerType` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。

### `secrets.list`

受け取った鍵の名前。値は返らない。段は `read`。使うパーツ: `secret-list`

今の口: `GET /api/secrets/keys`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `keys[].hasValue` | 真偽 | 必ず |
| `keys[].key` | 文字 | 必ず |
| `keys[].scope` | 文字 | 必ず |

1 件も無い時: 「受け取った鍵はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。

## 行う

### `secrets.refresh`

取得元から鍵を受け取り直す。段は `human`。行う前に確かめる。使うパーツ: `secret-list`

今の口: `POST /api/secrets/refresh`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `cachedSecretCount` | 整数 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `外部シークレットプロバイダーが設定されていません`: 外から鍵を受け取る設定がありません。

## 移る先

`#hub-admin`

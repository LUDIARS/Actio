---
title: 設定と管理の API
type: interface
service: actio
domain: platform
status: implemented
updated: 2026-12-25
---

# 設定と管理の API

アプリの設定、管理者の画面、モジュール、利用者ごとの画面の設定の口。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## settings.read

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、アプリの設定を読む |
| 口 | `GET /api/settings` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/app_settings.cpp:125` |

**要求**

なし

**応答とエラー**

`settings` は名前と文字列の組。`session.refreshTokenDays`、`session.accessTokenMinutes`、`app.name` は保存が無くても既定の値が入る。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 500 | `設定の取得に失敗しました` | 1 | データベースの失敗 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 保存が無い | 既定の 3 項目 |
| 一般の利用者 | 403 |

## settings.update

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、アプリの設定を保存する |
| 口 | `PUT /api/settings` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | `app_settings` を足すか書き換える。活動の記録に名前だけを残す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/app_settings.cpp:130` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `settings` | オブジェクト | 必須 | 値は文字列。**文字列でない値は、断りなく捨てる** |

**応答とエラー**

`settings` (保存した後の全部)、`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `settings オブジェクトが必要です` | 0 | `settings` が無いか、オブジェクトでない |
| 500 | `設定の保存に失敗しました` | 1 | JSON が壊れている場合も含む |

壊れた JSON を 500 で返す。ほかの口は 400 である ([食い違い 6](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `app.name` を変える | 200。新しい値が入る |
| 値に数を渡す | 200。その項目は変わらない |

## settings.export

| 項目 | 内容 |
|---|---|
| 目的 | 管理者が、データベースの全部の表を一つのファイルで受け取る |
| 口 | `GET /api/settings/export` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 10000。全部の表を読む。今の期限は 60 秒。計った値が 10 秒を超えるなら `チェーン` へ変える |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/app_settings.cpp:131` |

**要求**

なし

**応答とエラー**

`exportedAt`、`dialect:"postgres"`、`tables:{ 表の名前: 行[] }`。`Content-Disposition` で `actio-export-<日付>.json`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 500 | `DBエクスポートに失敗しました` | 1 | 60 秒で終わらない場合も含む |

秘密を含む表も、そのまま出る。受け取ったファイルは秘密として扱う。全体を一度にメモリへ載せる。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 小さいデータベース | 200 とファイル |
| 60 秒を超える | 500。途中までの内容は渡さない |

## admin.activity.list

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、新しい活動の記録を見る |
| 口 | `GET /api/admin/activity-logs` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/app_settings.cpp:140` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `limit` (query) | 整数 | 任意 | 1〜200。既定は 50。読めない値も 50 |

**応答とエラー**

`logs` の配列。新しい順。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `limit=10` | 10 件まで |
| `limit=9999` | 200 件まで |

## admin.db.table.list

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、表の名前を並べる |
| 口 | `GET /api/admin/db/tables` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/database_viewer.cpp:59` |

**要求**

なし

**応答とエラー**

`tables:文字列[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 500 | `テーブル一覧の取得に失敗しました` | 1 | データベースの失敗。`detail` に内部の文が入る |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `admin` | 200 |
| 一般の利用者 | 403 |

## admin.db.table.read

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、一つの表の行を見る |
| 口 | `GET /api/admin/db/tables/{tableName}` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/database_viewer.cpp:70` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `tableName` (path) | 文字列 | 必須 | 英数字と `_` の表の名前 |
| `limit` (query) | 整数 | 任意 | 0〜500。既定は 50 |
| `offset` (query) | 整数 | 任意 | 0 以上。既定は 0 |

**応答とエラー**

`table`、`columns:文字列[]`、`rows`、`totalRows`、`limit`、`offset`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `無効なテーブル名です` | 0 | 名前の形が違う |
| 404 | `テーブルが見つかりません` | 0 | 表が無い |
| 500 | `テーブルデータの取得に失敗しました` | 0 | `limit` か `offset` が負、またはデータベースの失敗。`detail` に内部の文が入る |

行の順番は決めていない。書き込みがあると、同じ行が二度出たり抜けたりする。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ある表 | 200 と 50 行まで |
| `limit=-1` | 500 (今)。400 に直す |

## admin.module.list

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、モジュールと有効・無効を並べる |
| 口 | `GET /api/admin/modules` |
| 版 | 1 |
| 認証と認可 | ログイン済みで、Cernere が今 `admin` と答える利用者。本番では、Cernere が答えなければ拒否 |
| 副作用 | 初めてのとき、導入の記録を書く |
| 使う相手 | `browser` |
| `waitMs` | 10000。Cernere を 1 回読む。今の口の期限は 25 秒で、[README の食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/module_host.cpp:197` |

**要求**

なし

**応答とエラー**

`modules:{ moduleId, packageName, packageVersion, manifest, installedAt, globalEnabled, loaded, states:{ scopeType, scopeId, enabled, changedAt, changedBy }[] }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 403 | `Admin role required` | 0 | `admin` でない |
| 403 | `Admin verification unavailable` | 1 | Cernere が答えない (本番) |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `admin` | 200。`example` が 1 件 |
| Cernere が止まっている (本番) | 403 |

## admin.module.manifests

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、読み込むモジュールの画面の宣言を得る |
| 口 | `GET /api/admin/modules/manifests` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/module_host.cpp:199` |

**要求**

なし

**応答とエラー**

`manifests:[]`。今はいつも空。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ログイン中 | 200 と空の一覧 |
| 匿名 | 401 |

## admin.module.enable

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、モジュールを有効にする |
| 口 | `POST /api/admin/modules/{id}/enable` |
| 版 | 1 |
| 認証と認可 | `admin.module.list` と同じ |
| 副作用 | その範囲の状態を書く |
| 使う相手 | `browser` |
| `waitMs` | 10000。Cernere を 1 回読む。今の口の期限は 25 秒で、[README の食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/module_host.cpp:202` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 読み込み済みのモジュール |
| `scopeType` | 文字列 | 任意 | `global`、`group`、`user`。既定は `global` |
| `scopeId` | 文字列か null | 任意 | `group` と `user` で使う |

**応答とエラー**

`ok:true`、`moduleId`、`scopeType`、`scopeId`、`enabled`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Invalid JSON body`、`scopeType must be …`、`scopeId must be a string` | 0 | 値域に合わない |
| 403 | `admin.module.list` と同じ | 0 | 同じ |
| 404 | `Module "<id>" not installed` | 0 | 読み込んでいない |

`scopeType` が `group` か `user` で `scopeId` を省くと、その種類のどれか一つの行を変える。省いたら 400 に直す ([食い違い 7](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `scopeType` を省く | 全体を有効にする |
| 同じ要求を二度出す | 二度目も 200。状態は同じ |

## admin.module.disable

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、モジュールを無効にする |
| 口 | `POST /api/admin/modules/{id}/disable` |
| 版 | 1 |
| 認証と認可 | `admin.module.list` と同じ |
| 副作用 | その範囲の状態を書く |
| 使う相手 | `browser` |
| `waitMs` | 10000。Cernere を 1 回読む。今の口の期限は 25 秒で、[README の食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/module_host.cpp:203` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 読み込み済みのモジュール |
| `scopeType` | 文字列 | 任意 | `global`、`group`、`user`。既定は `global` |
| `scopeId` | 文字列か null | 任意 | `group` と `user` で使う |

**応答とエラー**

`ok:true`、`moduleId`、`scopeType`、`scopeId`、`enabled`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Invalid JSON body`、`scopeType must be …`、`scopeId must be a string` | 0 | 値域に合わない |
| 403 | `admin.module.list` と同じ | 0 | 同じ |
| 404 | `Module "<id>" not installed` | 0 | 読み込んでいない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `scopeType` を省く | 全体を無効にする |
| 同じ要求を二度出す | 二度目も 200。状態は同じ |

## admin.module.uninstall

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、モジュールを外す |
| 口 | `POST /api/admin/modules/{id}/uninstall` |
| 版 | 1 |
| 認証と認可 | `admin.module.list` と同じ |
| 副作用 | 動いているプロセスの中で外す。**再起動すると戻る**。記録は消さない |
| 使う相手 | `browser` |
| `waitMs` | 10000。Cernere を 1 回読む。今の口の期限は 25 秒で、[README の食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/module_host.cpp:204` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 読み込み済みのモジュール |

**応答とエラー**

`ok:true`、`moduleId`、`uninstalled:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 403 | `admin.module.list` と同じ | 0 | 同じ |
| 404 | `Module "<id>" not installed` | 0 | もう外した |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 外した後に `/api/example/hello` を読む | 503 |
| 再起動する | また使える |

## secret.status

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、秘密の置き場所と件数を見る |
| 口 | `GET /api/secrets/status` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/secret_routes.cpp:11` |

**要求**

なし

**応答とエラー**

`infisicalEnabled:false`、`externalProviderEnabled`、`ssmEnabled:false`、`providerType:"env"`、`cachedSecretCount`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `admin` | 200 |
| 一般の利用者 | 403 |

## secret.key.list

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、秘密の名前だけを並べる |
| 口 | `GET /api/secrets/keys` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/secret_routes.cpp:16` |

**要求**

なし

**応答とエラー**

`keys:{ key, scope:"shared", hasValue }[]`。値は返さない。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `admin` | 200。値は入らない |
| 匿名 | 401 |

## secret.value.masked

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、値が入っているかを、伏せた形で確かめる |
| 口 | `GET /api/secrets/value/{key}` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/secret_routes.cpp:23` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `key` (path) | 文字列 | 必須 | 秘密の名前 |

**応答とエラー**

`key`、`masked` (伏せた文字)、`length`。値そのものは返さない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `外部シークレットプロバイダーが設定されていません。…` | 0 | 外の置き場所を使わない配置 |
| 404 | `シークレット "<key>" が見つかりません` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ある名前 | 200 と伏せた値 |
| 無い名前 | 404 |

## secret.refresh

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、秘密の控えを読み直させる |
| 口 | `POST /api/secrets/refresh` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | 控えが新しくなる |
| 使う相手 | `browser` |
| `waitMs` | 10000。秘密の置き場所を 1 回読む。今の期限は 15 秒 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/secret_routes.cpp:31` |

**要求**

なし

**応答とエラー**

`message`、`cachedSecretCount`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `外部シークレットプロバイダーが設定されていません` | 0 | 外の置き場所を使わない配置 |
| 500 | 共通 | 1 | 置き場所が 10 秒で答えない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 置き場所が答える | 200 と件数 |
| 答えない | 500。前の控えを使い続ける |

## secret.write-gone

| 項目 | 内容 |
|---|---|
| 目的 | 廃止した秘密の書き込みに、廃止を知らせる |
| 口 | `PUT /api/secrets/{key}`、`DELETE /api/secrets/{key}` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/secret_routes.cpp:37` |

**要求**

読まない。

**応答とエラー**

成功は無い。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 410 | `secret_writes_removed` | 0 | いつも。Excubitor の Vault で変える |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `admin` が呼ぶ | 410 |
| 一般の利用者 | 403 |

## user-pref.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分の画面の設定を全部読む |
| 口 | `GET /api/user-prefs` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/user_preferences.cpp:56` |

**要求**

なし

**応答とエラー**

`preferences` は名前と文字列の組。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 保存が無い | 空のオブジェクト |
| 匿名 | 401 |

## user-pref.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、一つの設定を読む |
| 口 | `GET /api/user-prefs/{key}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/user_preferences.cpp:57` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `key` (path) | 文字列 | 必須 | 英数字と `_` `.` `-`、1〜128 字 |

**応答とエラー**

`key`、`value` (無ければ null)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Invalid key` | 0 | 名前の形が違う |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 無い名前 | 200、`value:null` |
| 空白を含む名前 | 400 |

## user-pref.save

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、設定をまとめて保存する |
| 口 | `PUT /api/user-prefs` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | 渡した名前だけを書き換える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/user_preferences.cpp:63` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `preferences` | オブジェクト | 必須 | 名前は `user-pref.read` と同じ。値は 1,024 字までの文字列 |

**応答とエラー**

`preferences` (保存した後の全部)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `preferences object is required`、`Invalid key: <名前>`、`Invalid value for <名前>` | 0 | 一つでも違えば、全部を保存しない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 二つ渡す | 200。二つとも変わる |
| 一つが 1,025 字 | 400。どちらも変わらない |

## user-pref.delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、一つの設定を消す |
| 口 | `DELETE /api/user-prefs/{key}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | その名前の行を消す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/user_preferences.cpp:64` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `key` (path) | 文字列 | 必須 | `user-pref.read` と同じ |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Invalid key` | 0 | 名前の形が違う |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ある名前 | 200 |
| 無い名前 | 200 |

## example.hello

| 項目 | 内容 |
|---|---|
| 目的 | 開発者が、モジュールの仕組みが動くかを確かめる |
| 口 | `GET /api/example/hello` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `cli` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/module_host.cpp:168` |

**要求**

なし

**応答とエラー**

`moduleId:"example"`、`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 503 | `Module example is not installed`、`Module example is disabled` | 0 | 外したか、無効。`admin.module.enable` |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 有効 | 200 |
| 無効 | 503 |

## example.hello-me

| 項目 | 内容 |
|---|---|
| 目的 | 開発者が、モジュールから利用者の名前を読めるかを確かめる |
| 口 | `GET /api/example/hello/me` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `cli` |
| `waitMs` | 10000。Cernere を 1 回読む。今の口の期限は 25 秒で、[README の食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/module_host.cpp:171` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `x-user-id` (header) | 文字列 | 必須 | 利用者の ID |

**応答とエラー**

`moduleId`、`greeting` (名前と役割の文)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `missing x-user-id (test header)` | 0 | 見出しが無い |
| 503 | `example.hello` と同じ | 0 | 同じ |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ある ID | 200 と名前 |
| 見出しが無い | 400 |

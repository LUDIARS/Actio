---
title: 死活と案内の API
type: interface
service: actio
domain: deployment
status: implemented
updated: 2026-12-25
---

# 死活と案内の API

プロセスの生存、依存先の状態、サービスの案内を返す口。誰でも読める。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## health.live

| 項目 | 内容 |
|---|---|
| 目的 | Excubitor と Concordia が、Actio のプロセスが生きているかを見る |
| 口 | `GET /api/health/live` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `Excubitor`、`Concordia` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/app/app.cpp:33` |

**要求**

なし

**応答とエラー**

`status:"ok"`、`service:"actio"`、版などを持つオブジェクト。データベースを見ない。Concordia は `service` が `actio` であることも確かめる。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| プロセスが動いている | 200。`service` は `actio` |
| データベースが止まっている | 200 のまま |

## health.ready

| 項目 | 内容 |
|---|---|
| 目的 | 運用者が、データベースまで含めて使えるかを見る。二つの口は同じ答えを返す |
| 口 | `GET /api/ready`、`GET /api/health` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `cli` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/info_routes.cpp:88` |

**要求**

なし

**応答とエラー**

`health.live` の項目に `db_dialect`、`db_status` (`connected`/`disconnected`)、`redis_status:"not_configured"` を足す。使えないときは 503 で、`status` は `degraded`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 503 | (`status:"degraded"`) | 1 | データベースにつながらない。復旧を待って読み直す |

今は失敗のとき `db_error` に内部の文をそのまま入れる。誰でも読める口なので契約に入れない ([食い違い 3](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| データベースにつながる | 200、`db_status:"connected"` |
| データベースが止まっている | 503、`db_status:"disconnected"` |

## service.info

| 項目 | 内容 |
|---|---|
| 目的 | 人が、動いているサービスの名前と主な口を確かめる |
| 口 | `GET /` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `cli` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/info_routes.cpp:93` |

**要求**

なし

**応答とエラー**

`name`、`description`、`version`、`core`、`modules`、`taskPlugins`。`version` は固定の `1.0.0` で、動いている版ではない。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読む | 200 と固定の内容 |
| `Accept: text/html` の画面の要求 | 画面の口が答える ([画面](./screens.md)) |

## service.corpus-manifest

| 項目 | 内容 |
|---|---|
| 目的 | Corpus が、Actio の画面と口の宣言を読む |
| 口 | `GET /.well-known/corpus-service.json` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `Corpus` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/info_routes.cpp:94` |

**要求**

なし

**応答とエラー**

Corpus のサービス定義。内容は組み込みの固定値。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読む | 200 と固定の JSON |
| データベースが止まっている | 200 のまま |

## setup.status

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、初期設定が要るかを確かめる |
| 口 | `GET /api/setup/status` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 送信元ごとに 15 分で 5 回。`setup.gone` と合わせて数える |
| コード | `cpp/areas/platform/info_routes.cpp:65` |

**要求**

なし

**応答とエラー**

`needsSetup:false`、`infisicalConfigured:false`、`ssmConfigured:false`、`providerType:"env"`、`setupSkipped:false`、`configurationMode:"excubitor"`。すべて固定。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 429 | `Too many requests. Please try again later.` | 1 | 15 分に 5 回を超えた。`Retry-After` の秒だけ待つ |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 初めて読む | 200。`X-RateLimit-Limit`、`X-RateLimit-Remaining` が付く |
| 15 分の間に 6 回読む | 429 と `Retry-After` |

## setup.gone

| 項目 | 内容 |
|---|---|
| 目的 | 廃止した初期設定の口に、廃止を知らせる |
| 口 | `(GET・POST・PUT・PATCH・DELETE) /api/setup/{rest}` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | なし (廃止) |
| `waitMs` | 1000 |
| 同時に進める数 | `setup.status` と合わせて 15 分で 5 回 |
| コード | `cpp/areas/platform/info_routes.cpp:73` |

**要求**

読まない。

**応答とエラー**

成功は無い。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 410 | `設定は暗号化configとExcubitorで管理してください。旧セットアップAPIは廃止しました。` | 0 | いつも。Excubitor で設定する |
| 429 | `Too many requests. Please try again later.` | 1 | 15 分に 5 回を超えた |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `POST /api/setup/local-config` | 410 |
| 15 分の間に 6 回呼ぶ | 429 |

## timetable.read

| 項目 | 内容 |
|---|---|
| 目的 | 利用者の画面が、コマと曜日の並びを読む |
| 口 | `GET /api/timetable` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/timetable.cpp:26` |

**要求**

なし

**応答とエラー**

`days` (月〜日)、`periods:{ period:1〜11, start:HH:MM, end:HH:MM }[]`、`description`。固定。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読む | 200。`periods` は 11 件、1 限は 09:30 |
| データベースが止まっている | 200 のまま |

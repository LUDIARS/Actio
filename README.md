# Actio

チームのタスク、計画、スプリントを管理するサービス。C++ で書き、LUDIARS の [Portus](https://github.com/LUDIARS/Portus) (HTTP・WebSocket・PostgreSQL) の上で動く。

- **コア概念は 2 つ。** 予定 (Event) は時間に縛られる未来の事象、タスク (Task) は解決すべき現在の事象。
- **計画とスプリント。** バックログ、まとまり、スプリントの割付、段階の承認、AI メンバー。
- **つなぐ相手。** Concordia、Cernere (認証)、GitHub と Notion (PM の同期)、Discord と Slack (受付)、Praeforma。
- **画面はサーバが HTML で返す。** ブラウザの側は CSS と、小さい `ui.js` 1 本だけ。

## プログラム

| 名前 | 役 |
|---|---|
| `actio_backend` | API、WebSocket、画面の HTML、定期処理 |
| `actio_web` | 画面の CSS・JavaScript・アイコンを返し、ほかを `actio_backend` へ中継する |
| `actio_admin` | 設定の暗号化と、DB の表の作成・更新 |

## 場所

```
cpp/
├── src/            起動、HTTP、WebSocket、DB の共通部分
├── areas/          機能ごとの実装。1 フォルダが 1 つの機能で、CMake が自動で拾う
│   ├── access/     認証、権限、Cloudflare Access
│   ├── chat/       Discord と Slack の受付
│   ├── collab/     グループ、通知、外部 API
│   ├── plansupport/  Praeforma と計画の補助
│   ├── platform/   設定、管理の API、共通の middleware
│   ├── pm/         GitHub と Notion の同期、分析
│   ├── screens/    画面
│   ├── sprint/     スプリントの段階と自律スプリント
│   └── team/       チーム、台帳、期限の通知
├── web/            actio_web と、画面のファイル (public/)
├── admin/          actio_admin
├── sql/            表の全体 (schema.sql) と、以後の変更 (migrations/)
├── replay/、golden/  応答の記録と、それと比べる道具
└── CMakeLists.txt
lib/terpsichore/    判定の部品 (非公開の submodule)。無くてもビルドできるが、それを使う経路は外れる
scripts/            検査 (check.cmake) と配置 (deploy.cmake)
spec/               仕様
```

## はじめかた

[SETUP.md](SETUP.md) を見る。

| すること | コマンド |
|---|---|
| ビルドと全部のテスト | `cmake -P scripts/check.cmake` |
| ビルドして `bin/` に置き、DB の表を最新にする | `cmake -P scripts/deploy.cmake` |
| DB に足りない表・列を見る (何も変えない) | `actio_admin db-check cpp/sql` |
| DB の表を最新にする | `actio_admin db-apply cpp/sql` |
| 設定を暗号化して保存する | `actio_admin seal < local-settings.json` |

## 設定

設定は平文のファイルに置かず、次の 2 つで渡す。`.env` は読まない。

- **注入:** Excubitor が、Vault の secret、ポート、サービス間の URL を環境変数で渡す。secret でないものは `excubitor.catalog.yaml` の `env:` に書く。
- **暗号化した config:** DB の接続文字列など、この PC だけの設定。鍵 `ACTIO_CONFIG_KEY` (32 バイト以上) は注入する。

同じ名前が両方にあるときは、注入した値が勝つ。Excubitor の中の順は、topology < catalog の env < 暗号化した config < Vault。

## 認証

[Cernere](https://github.com/LUDIARS/Cernere) に任せる。名前やメールなどの個人データは Cernere だけが持ち、Actio の DB には置かない。
`ACTIO_LOCAL_MODE=1` のときは、この PC からの接続を持ち主として扱う ([仕様](spec/feature/local-auth-mode.md)、[Cloudflare Access](spec/feature/local-mode-cf-access.md))。

## ライセンス

[MIT License](LICENSE) — Copyright (c) 2026 LUDIARS

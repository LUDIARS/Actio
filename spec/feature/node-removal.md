# Node.js の撤廃 — 洗い出しと設計

K.M. の 2026-12-23 の指示「Nodejsは撤廃するので全部消えてほしい」による。前提は [C++ 移行の設計](portus-migration-design.md)。

目的は、Node.js を入れていない環境で、Actio のビルド・テスト・本番の運用がすべてできること。React の画面はそのまま残し、ビルドの道具だけを替える。

書いていないことは決めていない。確かめていないことは「未確認」と書く。

## 1. 順番

1. **足す。** C++ 版に無いもの (画面の配信、設定の暗号化、DB のスキーマ、画面のビルド、記録との照合) を、Node 版を残したまま `main` に入れる。
2. **切り替える。** 本番の `actio` を C++ 版にし、続けて `actio-web` を `actio_web` にする。手順は切り替えのタスクで扱う。
3. **消す。** 本番が C++ 版で安定し、K.M. がよいと言ったら、Node 版を消す PR を `main` に入れる。

3 を先に入れない。Node 版を消すと、本番の作り直しと、Node 版への切り戻しができなくなる。

## 2. 洗い出し

「消す」は代わりを作らない。「移す」は C++ で作る。「替える」は Node の要らない道具にする。

### 2.1 本番で動くもの

| いまの場所 | 役 | 決めたこと |
|---|---|---|
| `src/`、`modules/` (328 ファイル) | API・WebSocket・定期処理 | 消す。C++ 版に移行済み |
| `src/web-server/` (`actio-web`) | `frontend/dist` の配信と、`/api`・`/ws`・`/.well-known` の中継 | 移す: `actio_web` (3.1) |
| `src/config/config-cli.ts` (`npm run config:seal`) | 暗号化 config の書き込み | 移す: `actio_admin seal` (3.2)。読む側は移行済み |
| `src/db/*-migration.ts`、`drizzle.config.ts`、`npm run db:*` | スキーマの作成と起動時の変更 | 移す: `actio_admin db-apply` と `cpp/sql/` (3.3) |
| `src/setup/` | 初回設定画面 | 消す。接続先が無ければ C++ 版は起動エラーで止まる。設定は Excubitor と `actio_admin seal` で行う |
| `src/plugins/schema-sync.ts`、`src/service-adapter.ts` | Cernere への項目の登録と、サービス間の接続 | 消す。C++ 版に無いまま切り替える前提 (移行設計 N6)。切り替えで要ると分かったら、消す前に移す |
| `src/config/ssm.ts` | AWS SSM からの secret | 消す。catalog の指定は `env` (移行設計 N11) |
| `modules-ext/example`、`packages/sdk` | npm パッケージとしてのモジュール | 消す。C++ 版は `/api/example/*` だけを固定で持つ (移行設計 N3) |
| `src/db/dialects/{sqlite,mysql}.ts` | PostgreSQL 以外の DB | 消す。C++ 版は PostgreSQL だけ |
| Redis (`src/db/redis*.ts`) | 任意のキャッシュ | 消す。C++ 版はプロセス内に持つ (移行設計 N10) |
| `lib/vestigium` (submodule) | Node のログ | 消す。C++ 版は使っていない |
| `lib/terpsichore` (非公開の submodule) | 判定の部品 | 残す。C++ と、画面が使う型だけを読む。そのリポジトリの TypeScript はここでは扱わない |

### 2.2 画面のビルド

| いまの場所 | 決めたこと |
|---|---|
| Vite (Rolldown、plugin-react) | 替える: esbuild の実行ファイルと CMake のスクリプト (3.4) |
| `tsc` (型検査) | 替える: TypeScript 7 の実行ファイル。**K.M. に確認中** (5 章) |
| ESLint | 替える: Biome の実行ファイル。**K.M. に確認中** (5 章) |
| Vitest で動く画面のテスト (4 ファイル) | 替える: esbuild でまとめ、Edge か Chromium の中で動かす (3.4) |
| 開発サーバー (HMR) | 消す。`cmake -P frontend/build.cmake` は 0.4 秒で終わる。`actio_web` で開いて読み直す |
| `@ludiars/cernere-composite` | 消す。画面はどこからも読み込んでいない |

### 2.3 スクリプト

| いまの場所 | 決めたこと |
|---|---|
| `scripts/ci-check.sh`、`scripts/test-cpp.mjs` | 替える: `cmake -P scripts/check.cmake` (3.6) |
| `scripts/cpp-parity/`、`cpp/parity/*.mjs` | 替える: Node 版の応答を記録し、C++ の道具で照合する (3.5) |
| `scripts/db-export.ts`、`db-import.ts` | 消す。`pg_dump`・`pg_restore` を使う。対象の表の一覧も 2026-03 のままで、いまの計画・チャット・PM の表を含まない |
| `scripts/redis-export.ts`、`redis-import.ts` | 消す。Redis を使わない |
| `scripts/migrate-memoria-tasks.mjs`、`cpp/migrate-issue-extensions.mjs`、`cpp/migration/` | 消す。1 度きりの移送。後者は SQLite の行を PostgreSQL へ写すもので、済んでいるかは 5 章 |
| `scripts/cc-project-backfill.ts` | 消す。Cc の改名とチームの割り当ては `team-sync` が反映する。これは、それより前のずれを直す 1 度きりのもの |
| `scripts/check-local-team-tasks.mjs` | 消す。Revisor の登録テストを Vitest で動かすための準備 |
| `services/id-service/`、`packages/{auth,id-cache,id-service}` | 消す。認証は Cernere に移っている。catalog に無く、`packages/id-cache` は「未使用」と [移行計画](../plan/cernere-migration.md) にある |

### 2.4 テストと審査

| いまの場所 | 決めたこと |
|---|---|
| `tests/` (109 ファイル) | 消す。C++ の CTest 58 件と、記録との照合 (3.5) が代わり。対応は 4 章 |
| `contracts/*.ts`、`augur.contracts.json`、`augur.inject.json` (リポジトリ直下) | 消す。C++ の契約は `cpp/augur.contracts.json` |
| `.augur/tests.jsonl`、`tests.config.json` | 替える: runner を CTest にする |
| `cc.acceptance.json`、`spec/domains/*.json` | 直す: 参照先を C++ のファイルにする |
| `.github/workflows/test.yml`、`harness.yml` | 消す。前者は Node の CI で、非公開の submodule を取れず前から失敗している。後者は AIFormat が 12/16 に廃止した検査 |
| `.github/workflows/cpp.yml` | 残す。呼び出しを `cmake -P scripts/check.cmake` にする |

### 2.5 配備と設定ファイル

| いまの場所 | 決めたこと |
|---|---|
| `excubitor.catalog.yaml`、`deploy/excubitor.catalog.example.yaml` | 直す: `runtime: native` と `exec` (3.7) |
| `Dockerfile`、`frontend/Dockerfile`、`docker-compose*.yaml`、`docker-entrypoint.sh`、`frontend/nginx.conf`、`Makefile` | 消す。通常の運用は Excubitor で、README にも「現行の secret の渡し方に対応していない」とある。C++ 版は 127.0.0.1 だけで待ち受けるので、コンテナの外から届かない |
| `package.json`、`package-lock.json`、`tsconfig.json`、`vitest.config.ts`、`.npmrc`、`.nvmrc`、`frontend/package*.json` | 消す。版は `cpp/CMakeLists.txt` の `project(VERSION)` に移す |
| `CLAUDE.md`、`README.md`、`SETUP.md`、`MODULES.md` ほか | 直す |
| `bash.exe.stackdump` | 消す。紛れ込んだファイル |

## 3. 作るもの

### 3.1 `actio_web`

[静的配信の仕様](local-mode-cf-access.md) の 5 章をそのまま C++ にする。ポート 17881、`ACTIO_FRONTEND_URL`、Cloudflare のルートを変えないため、`actio_backend` に統合しない。

- 設定のキーと既定値、Host の検査、ファイルの探し方、キャッシュの見出し、中継する 3 経路は Node 版と同じ。
- 中継は、要求の頭だけを読んでから、あとの中身を手を付けずに両方向へ流す。応答をためないので、大きい応答も WebSocket も同じ道を通る。中継した要求では接続を使い回さない (`Connection: close`)。
- 実行ファイルは DB・Terpsichore・`actio_backend` の部品を使わない。

### 3.2 `actio_admin seal`

標準入力の JSON から暗号化 config を書く。書式、許すキー、鍵の条件、書き先は Node 版と同じ。`actio_backend` と Node 版のどちらでも読める。値は引数・ログ・エラーに出さない。

### 3.3 DB のスキーマ

- `cpp/sql/schema.sql` に、C++ 版が使う表の全体を置く。空の DB に流すと、Node 版の起動時の変更と宣言から作った DB と同じになる。
- 以後の変更は `cpp/sql/migrations/NNNN_名前.sql` に足す。
- `actio_admin db-apply` が、空の DB には `schema.sql` を、続けてまだ流していない変更を、1 つのトランザクションで流す。流した番号は表 `actio_schema_migrations` に残す。すでに Actio の表がある DB には `schema.sql` を流さず、`check_schema.sql` で足りていることを確かめてから、いまの版として記録する。足りなければ何も変えずに止まる。
- `actio_admin db-check` は読むだけで、足りないものを出す。
- `actio_backend` は起動時に DB を変えない。Node 版は起動のたびに変えていた。配備では catalog の `build_command` の最後で `db-apply` を呼ぶ。

### 3.4 画面のビルド

試した結果 (Linux、同じソース)。

| 方法 | 結果 | npm から取るもの | 残るもの |
|---|---|---|---|
| いまの Vite 8 | JS 560 KB (gzip 151 KB) | 230 個。うち 1 つは GitHub の認証が要る | Node.js、npm |
| **esbuild の実行ファイル + CMake** | JS 625 KB (gzip 163 KB)。取得を含めて 1.5 秒、2 回目から 0.4 秒 | 8 個。認証は要らない | なし |
| Bun か Deno で Vite を動かす | 試していない | 230 個 | Node 互換の別の実行環境と npm の依存がそのまま残る |

esbuild を選ぶ。`frontend/package-lock.json` にある版 (0.27.7) をそのまま使い、新しい道具は増えない。npm の配布物の中の実行ファイルを直接呼ぶので、Node.js は要らない。

- `frontend/packages.lock` に、名前・版・SHA-512 を書く。`cmake -P frontend/build.cmake` が `registry.npmjs.org` から HTTPS で取得し、SHA-512 を確かめて `frontend/.deps` に展開する。npm の認証や設定は要らない。
- 取るのは、画面に入る 7 個 (`react`、`react-dom`、`react-router`、`react-router-dom`、`scheduler`、`cookie`、`set-cookie-parser`) と、その PC の esbuild 1 個。
- 出力の形 (`index.html`、`declarative.html`、`assets/<名前>-<ハッシュ>`) は同じ。配信中に作り直しても画面が途切れない順に入れ替える。
- 画面のテストは同じ esbuild でまとめ、ブラウザを画面なしで動かして結果を読む。Windows では Edge、Linux では Chromium を使う。

LUDIARS の共通の決まり (AIFormat の `RULE_TECH_STACK.md`) は、画面のビルドを Vite としている。Actio はこの指示で外れる。

### 3.5 Node 版がなくなったあとの照合

Node 版と C++ 版に同じ要求を送る照合 (43 組 1,493 要求) は、Node 版を消すと動かせない。消す前に、Node 版の応答を固定の期待値として記録する。

- `node scripts/cpp-parity/run.mjs --record` が、組ごとに、初期データ、要求、Node 版の応答、書いた行、外部への要求と代役の応答、WebSocket の通知を `cpp/golden/<組>.json` に書く。
- C++ の道具 `actio_golden` が、使い捨ての PostgreSQL と代役を立て、同じ要求を C++ 版に送って記録と比べる。UUID と実行中の時刻の扱い、決めた違いの扱いは、いまの照合と同じ。CTest からも呼べる。
- 以後、応答をわざと変えたときは `actio_golden --update` で記録を直し、差分を PR で見る。
- 判定の部品を使う組は中身が読み取れるので、記録も非公開の `lib/terpsichore` の側に置く。

### 3.6 確認の手順

`cmake -P scripts/check.cmake` に一本化する。Lorica と `cpp/` の構成・ビルド・CTest、画面のビルドとテストを順に流す。Windows と Linux で同じ。本社PC では `scripts/test-cpp.mjs` と同じ場所 (`LUDIARS_WORKSPACE`) から Portus と Lorica を読む。

### 3.7 Excubitor の catalog

Excubitor の `runtime: native` は、shell を通さずに `exec` の実行ファイルを直接起動する。

| 項目 | `actio` | `actio-web` |
|---|---|---|
| `runtime` / `exec` | `native` / `bin/actio_backend.exe` | `native` / `bin/actio_web.exe` |
| `build_command` | `cmake -P scripts/deploy.cmake` | なし (同じフォルダなので 1 回でよい) |
| `env` に足す | `ACTIO_BACKGROUND_JOBS: "1"` | |

`scripts/deploy.cmake` は、ビルド → 画面のビルド → `actio_admin db-apply` → `bin/` への入れ替え、の順に行う。動いている exe は Windows で上書きできないので、古い exe の名前を変えてから新しいものを置く。

## 4. 消すと使えなくなるもの

- Node 版への切り戻し。消したあとに戻すには、消す前のコミットから作り直す。
- SQLite と MySQL での起動、Docker Compose での起動。
- 初回設定画面。
- npm パッケージのモジュールを足す仕組み (`defineModule`)。いま登録されているのは example だけ。
- `id-service` の単体起動。
- 画面の開発サーバーの自動の差し替え (HMR)。
- Node 版との新しい照合。記録した要求の範囲だけが残る。

テストの対応。

| Node のテスト | 代わり |
|---|---|
| `tests/api`、計画・スプリント・チーム・チャット・PM・公開イシューの `tests/unit` | area ごとの CTest と、記録との照合 |
| `tests/auth`、ローカルモード、Cloudflare Access | `cpp/areas/access/tests` と照合の `access*` |
| 設定・secret・暗号化 config | `cpp/areas/platform/tests` と、`actio_admin` のテスト |
| `web-server.test.ts` | `actio_web` のテスト |
| `browser-resume`、`frontend/src/**/*.test.ts` | 残す。ブラウザの中で動かす |
| `*-lock-resolution`、`vitest-config`、`dialect-schema-parity`、`redis-policy`、`initial-setup`、SDK・プラグインの読み込み | なし。対象そのものが消える |

## 5. K.M. が決めること

1. **型検査と lint の道具。** TypeScript 7.1.2 と Biome 2.6.12 の実行ファイルを、画面のビルドと同じ方法で取得して使う。どちらも Node.js なしで動く。入れない場合、型の間違いは画面を開くまで分からない。
2. **消す PR を入れる時期。** 本番の切り替えが済み、切り戻しが要らないと決めたあと。
3. **SQLite の `issue_links`・`comments`・`custom_field_values`。** 移送が済んでいるか、もう要らないなら、移送の道具も消す。

## 6. PR

| 順 | 中身 | 状態 |
|---|---|---|
| 1 | この設計書 | |
| 2 | 画面のビルドとテスト | |
| 3 | `actio_web` | |
| 4 | `actio_admin` (`seal`、`db-apply`、`db-check`) と `schema.sql` | |
| 5 | 記録と `actio_golden` | |
| 6 | 消す PR。2〜5 の上に重ね、Node の無い環境で全部を確かめる | 本番の切り替えのあと |

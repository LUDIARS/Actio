# Node.js・React・TypeScript の撤廃 — 洗い出しと設計

K.M. の 2026-12-23 の指示「Nodejsは撤廃するので全部消えてほしい」「Reactも要らないよ」「TS全部撤廃だよ」「Portus使って」による。前提は [C++ 移行の設計](portus-migration-design.md)。

目的は、Node.js を入れていない環境で、Actio のビルド・テスト・本番の運用がすべてできること。画面は C++ のサーバが HTML を組み立て、Portus の HTTP で返す。更新の通知は Portus の WebSocket を使う。React、TypeScript、npm、画面のビルドは残さない。

書いていないことは決めていない。確かめていないことは「未確認」と書く。

## 1. 順番

1. **足す。** C++ 版に無いもの (画面、画面の配信、設定の暗号化、DB のスキーマ、記録との照合) を、Node 版を残したまま `main` に入れる。
2. **切り替える。** 本番の `actio` を C++ 版にし、続けて `actio-web` を `actio_web` にする。手順は切り替えのタスクで扱う。
3. **消す。** 本番が C++ 版で安定し、K.M. がよいと言ったら、Node 版を消す PR を `main` に入れる。

3 を先に入れない。Node 版を消すと、本番の作り直しと、Node 版への切り戻しができなくなる。

## 2. 洗い出し

「消す」は代わりを作らない。「移す」は C++ で作る。「替える」は Node の要らない道具にする。

### 2.1 本番で動くもの

| いまの場所 | 役 | 決めたこと |
|---|---|---|
| `src/`、`modules/` (328 ファイル) | API・WebSocket・定期処理 | 消す。C++ 版に移行済み |
| `src/web-server/` (`actio-web`) | 画面のファイルの配信と、API の中継 | 移す: `actio_web` (3.1) |
| `src/config/config-cli.ts` (`npm run config:seal`) | 暗号化 config の書き込み | 移す: `actio_admin seal` (3.2)。読む側は移行済み |
| `src/db/*-migration.ts`、`drizzle.config.ts`、`npm run db:*` | スキーマの作成と起動時の変更 | 移す: `actio_admin db-apply` と `cpp/sql/` (3.3) |
| `src/setup/` | 初回設定画面 | 消す。接続先が無ければ C++ 版は起動エラーで止まる。設定は Excubitor と `actio_admin seal` で行う |
| `src/plugins/schema-sync.ts`、`src/service-adapter.ts` | Cernere への項目の登録と、サービス間の接続 | 消す。C++ 版に無いまま切り替える前提 (移行設計 N6)。切り替えで要ると分かったら、消す前に移す |
| `src/config/ssm.ts` | AWS SSM からの secret | 消す。catalog の指定は `env` (移行設計 N11) |
| `modules-ext/example`、`packages/sdk` | npm パッケージとしてのモジュール | 消す。C++ 版は `/api/example/*` だけを固定で持つ (移行設計 N3) |
| `src/db/dialects/{sqlite,mysql}.ts` | PostgreSQL 以外の DB | 消す。C++ 版は PostgreSQL だけ |
| `ACTIO_PM_NODE_PORT` と、C++ 版の中の Node への中継 | 移行の途中で、PM の同期・同期の状態・案件の削除を Node 版に任せる設定 | 消す。本番の設定からも切り替えの前に外す。残っていると、Node 版が止まった時点で手動と定期の同期が止まる。中継のコード (`cpp/src/http/pm_operations.cpp`、`cpp/areas/pm/operations.cpp`) は消す PR で除く |
| Redis (`src/db/redis*.ts`) | 任意のキャッシュ | 消す。C++ 版はプロセス内に持つ (移行設計 N10) |
| `lib/vestigium` (submodule) | Node のログ | 消す。C++ 版は、同じ場所に同じ形のファイルを自分で書く (`cpp/include/actio/log.hpp`) |
| `lib/terpsichore` (非公開の submodule) | 判定の部品 | C++ の部品は残す。そのリポジトリの TypeScript も消す対象だが、変更は非公開のリポジトリの PR で行い、ここには書かない |

### 2.2 画面

| いまの場所 | 決めたこと |
|---|---|
| `frontend/src/` の画面 (`.tsx` 60 ファイル、約 11,400 行) | 移す: `cpp/areas/screens/` (3.4)。順番と分け方は 3.4.6 |
| `frontend/src/lib/`、`hooks/`、`contexts/` | 消す。画面が使う判定は、画面と一緒に C++ へ移す |
| Vite、`tsc`、ESLint、Vitest、npm の依存 230 個 | 消す。代わりは要らない |
| `@ludiars/cernere-composite` | 消す。画面はどこからも読み込んでいない |
| `frontend/public/` のアイコンと `manifest.webmanifest` | `cpp/web/public/` に移す |
| `sw.js`、`icons.svg`、`declarative.html` | 消す。`sw.js` は何もしていない。`/.well-known/corpus-service.json` は残す |

次は、いま動いていないか、どこからも開けないので移さない。

- M3 MACHINA の画面 (749 行)。呼び出す API が無い。
- 初回設定画面、Dashboard のカレンダー・マイプラン・Google 連携、`TimetableGrid`、`UIBlockRenderer`、使われていない API の呼び出し。
- 必ず失敗するボタン: グループのモジュール設定 (500)、ユーザー権限の変更 (410)、Webhook のテスト送信 (501)。画面を移すときに、直すか外すかを K.M. に聞く。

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

[静的配信の仕様](local-mode-cf-access.md) の 5 章を C++ にする。ポート 17881、`ACTIO_FRONTEND_URL`、Cloudflare のルートを変えないため、`actio_backend` に統合しない。

- `cpp/web/public/` にあるファイル (CSS、`ui.js`、アイコン) を返し、ほかはすべて `actio_backend` へ中継する。画面の HTML も中継で返る。
- 置き場所に `index.html` があるときは、Node 版と同じく、`/api`・`/ws`・`/.well-known` だけを中継し、残りを `index.html` に回す。いまの画面を C++ の配信で動かせるので、画面を移す前に Node の配信だけを先に止めることもできる。
- 設定のキーと既定値、Host の検査、キャッシュの見出しは Node 版と同じ。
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

### 3.4 画面

場所は `cpp/areas/screens/`。ほかの area と同じ作りで、`main.cpp` も `CMakeLists.txt` も変えない。

#### 3.4.1 画面は API の利用者

画面の経路 (`GET /tasks` など) は、DB を直接読まない。同じプロセスの中で、いまの API の経路を呼ぶ (`Dispatch`)。

- 呼び出しは、ブラウザから来たときと同じ middleware、guard、入力の検査を通る。画面だけの抜け道はできない。
- API の応答は変わらない。Node 版との照合 (3.5) は、そのまま画面の土台の確認になる。
- ほかのサービス (Cc など) が使う API は残る。

#### 3.4.2 フォームと、ページの一部の差し替え

- 一覧の絞り込みはリンクと GET のフォーム、変更は POST のフォームで送る。変更が済むと 303 で一覧に戻るので、読み直しても二重に送らない。
- 断られたときは、入力した値を入れたままの画面を返す。
- `data-swap="部品の id"` を付けたリンクとフォームは、`ui.js` が応答の HTML から、その id の部分だけを差し替える。書きかけのフォームや、読み込んだ続きの行は残る。どの部分が要るかを `X-Actio-Parts` で伝え、サーバは要る部分の分だけ読む。
- JavaScript を止めても、画面は開け、絞り込みとフォームの保存ができる。状態の選択と詳細の表示だけは JavaScript が要る。

#### 3.4.3 残る JavaScript

`cpp/web/public/ui.js` の 1 ファイル、約 190 行、11 KB。ビルドしない。いまの画面の JavaScript は 560 KB。

中身は、部分の差し替え、削除の確認、選んだら送る、日付の入力補助、詳細を開いたときの読み込み、配色とメニューの記憶、WebSocket の通知、長く離れたあとの読み直しと書きかけの保護。画面ごとの JavaScript は作らない。足りない動きは、`data-` の印を 1 つ足して `ui.js` に入れる。ログインの別窓を残す場合だけ、約 50 行を足す見込み。

入力によって欄を出し入れする動きは、CSS (`:has`) で行う。

#### 3.4.4 更新の通知

いまの画面は WebSocket をほとんど使っていない。REST の変更では通知が出ないためである。

`/api/tasks` への変更が成功すると、サーバがその人の WebSocket に `tasks.changed` を送る。`data-live="tasks.changed"` を付けた部分だけが読み直される。入力中の部分と、続きを読み込んだ一覧は差し替えない。ほかの画面も、同じ形で通知の名前を足す。定期処理とほかのサービスからの変更は、まだ通知しない。

#### 3.4.5 安全

- **HTML の組み立て。** Portus に HTML を組み立てる部品は無い (3.8)。`html.hpp` は、ひな形をコンパイル時に読み、値の入る場所に合わせてエスケープする。閉じ忘れ、引用符の無い属性、`onclick`、`<script>` の中の値は、コンパイルが通らない。
- **ほかのサイトからのフォーム。** 画面の POST は、`Sec-Fetch-Site: same-origin` か、`Origin` が `Host` と同じときだけ受ける。
- **ほかのサイトからのリンク。** ローカルモードの境界は、よそから来た要求をすべて 403 にする。いまの画面は `actio-web` がファイルとして返すので、Discord などのリンクから開ける。同じ動きにするため、GET で、画面全体を開く移動 (`navigate` と `document`) だけを、アドレスを手で打ったときと同じに扱う。画面の GET は何も変えず、枠の中では開けない。API は対象にしない。
- **`/`。** いまはサービスの情報の JSON を返す。ダッシュボードを移すとき、`Accept` に `text/html` があれば画面を返す。
- **時刻。** 期限の表示と入力は日本時間に固定する。いまはブラウザの時間帯による。

#### 3.4.6 順番と分け方

土台とタスク一覧を先に `main` に入れ、あとは 6 つに分けて同時に進める。行数は、いまの画面の行数。

| 組 | 画面 | 行数 | 難しい所 |
|---|---|---:|---|
| 0 | 土台、メニュー、`/tasks` | 1,500 | 見本としてできている |
| 1 | `/tasks/planning` の計画の表、スプリント、Praeforma、チームの担当 | 850 | スプリントの段階の操作。応答が失われたとき、同じ番号で同じ内容を送り直す |
| 2 | `/tasks/planning` の Terpsichore の部分、`/tasks/chat` | 450 | 計画の編集。項目の増減のたびにフォーム全体を送り、サーバが組み直す |
| 3 | `/` (ダッシュボード)、`/profile`、`/help`、ヘルプの窓、`/api-keys` | 2,250 | 発行したキーを 1 度だけ見せる |
| 4 | `/groups`、`/notifications` | 2,150 | 画面が大きい。招待の検索 |
| 5 | `/pm`、`/pm/{id}`、`/pm/{id}/analytics` | 1,250 | 食い違いの解決、同期の進み具合 |
| 6 | `/login`、`/public/issues`、`/admin/*` の 6 画面 | 1,850 | ログイン。Cernere の別窓を、サーバの 303 に替えられるかを確かめる |

- 1 と 2 は同じ画面に入る。1 が枠を先に作り、2 は `/tasks/chat` から始める。
- 各組は `cpp/areas/screens/<画面>.cpp`、`cpp/web/public/<画面>.css`、`tests/<画面>.cpp` を足す。共通のファイル (`register.cpp`、`menu.cpp`、`ui.js`、`ui.css`) に足すのは数行にとどめる。
- 済みの条件: 同じ DB で、いまの画面と新しい画面に同じ操作をして、一覧の中身、DB、画像を見比べる。違いは PR に書く。
- 管理の画面のうち、設定・操作ログ・DB・シークレットの 4 つは、本社PC の持ち主が「一般」の権限なので、いまも開けない。

#### 3.4.7 見本の結果 (`/tasks`)

使い捨ての PostgreSQL に 136 件を入れ、同じ `actio_backend` に、いまの画面と新しい画面から 21 段階の操作 (詳細、作成、絞り込み、検索、編集、状態の変更、削除、続きの読み込み、断られた作成、配色、携帯の幅) を Chromium で通した。どの段階でも、件数と先頭の行の中身が一致し、終わったあとの DB の行も一致した。別の窓で足したタスクは、約 0.1 秒で一覧に出た。

変えた所。

- 検索の欄が 1 行に並ぶ。いまは 4 段に崩れている。
- 絞り込みがアドレスに入るので、読み直しても残る。
- メニューに MACHINA を出さない。
- 配色と、隠したメニューの記憶は、ブラウザの localStorage から Cookie に移る。最初に開いたとき 1 度だけ既定に戻る。

### 3.5 Node 版がなくなったあとの照合

Node 版と C++ 版に同じ要求を送る照合 (43 組 1,493 要求) は、Node 版を消すと動かせない。消す前に、Node 版の応答を固定の期待値として記録する。

- Node 版があったときの照合の道具が、組ごとに、初期データ、要求、Node 版の応答、書いた行、外部への要求と代役の応答、WebSocket の通知を `cpp/golden/<組>.json` に書く。
- C++ の道具 `actio_golden` (`cpp/replay`) が、代役を立て、同じ要求を C++ 版に送って記録と比べる。UUID と実行中の時刻の扱い、決めた違いの扱いは、いまの照合と同じ。流すのは `scripts/cpp-cloud.sh golden` (Linux)。使い捨ての PostgreSQL を立て、使うプログラム全部の時計を記録した日に合わせる。応答には、期限切れや日ごとの要約のように、日が変わると変わるものがあるため。CTest の中では skip になる。
- 以後、応答をわざと変えたときは `actio_golden --update` で記録を直し、差分を PR で見る。
- Discord の署名は送った時刻から 5 分しか通らないので、流すときに作り直す。
- 途中で版を入れ替える照合 (`--handover`) は記録しない。切り替えと切り戻しのためのもので、Node 版を消したあとは要らない。
- 判定の部品を使う組は中身が読み取れるので、記録も非公開の `lib/terpsichore` の側に置く。

### 3.6 確認の手順

`cmake -P scripts/check.cmake` に一本化する。Lorica と `cpp/` の構成・ビルド・CTest を流す。画面も CTest で確かめる。Windows と Linux で同じ。本社PC では、場所 `LUDIARS_WORKSPACE` から Portus と Lorica を読む。

### 3.7 Excubitor の catalog

Excubitor の `runtime: native` は、shell を通さずに `exec` の実行ファイルを直接起動する。

| 項目 | `actio` | `actio-web` |
|---|---|---|
| `runtime` / `exec` | `native` / `bin/actio_backend.exe` | `native` / `bin/actio_web.exe` |
| `build_command` | `cmake -P scripts/deploy.cmake` | なし (同じフォルダなので 1 回でよい) |
| `env` に足す | `ACTIO_BACKGROUND_JOBS: "1"` | |

`scripts/deploy.cmake` は、ビルド → `actio_admin db-apply` → `bin/` と画面のファイルの入れ替え、の順に行う。動いている exe は Windows で上書きできないので、古い exe の名前を変えてから新しいものを置く。

### 3.8 Portus への追加

Portus には、HTTP、WebSocket、Cookie、静的ファイルの部品はあるが、HTML を組み立てる部品は無い。画面を持つほかの LUDIARS のサービスでも使えるので、`portus/markup.hpp` (名前空間 `portus::markup`) として足す。`portus::html` は応答を作る関数として既にあるため、名前を分けた。Portus の `main` に入り、Actio が使う Portus の版を上げるまでは、同じものを Actio の `cpp/areas/screens/html.hpp` に置く。Actio に固有の中身は無い。

```cpp
html(R"(<a href="/tasks/{}" class="{}">{}</a>)", task.id, css, task.title)
```

| 部品 | 役 |
|---|---|
| `Html` | でき上がった HTML。`html()` だけが作れる。文字列からは作れない |
| `html(ひな形, 値...)` | 値を、本文・属性・アドレスのどこに入るかに合わせてエスケープする。ひな形はコンパイル時に検査する |
| `Link` | アドレス全体。このサイトの中か `http(s)` だけを通し、`javascript:` などは `#` にする |
| `Flag` (`selected`、`checked` ほか) | 値の無い属性 |

ほかに Actio の側で作ったもののうち、`Dispatch` (同じプロセスの中で経路を呼ぶ) も候補になる。middleware の並びは Actio の `Area` に合わせてあるので、いまは提案しない。

## 4. 消すと使えなくなるもの

- Node 版への切り戻し。消したあとに戻すには、消す前のコミットから作り直す。
- SQLite と MySQL での起動、Docker Compose での起動。
- 初回設定画面と、MACHINA の画面。
- npm パッケージのモジュールを足す仕組み (`defineModule`)。いま登録されているのは example だけ。
- `id-service` の単体起動。
- 画面の開発サーバーの自動の差し替え (HMR)。画面の文言を変えるにも C++ のビルドが要る。CSS と `ui.js` は読み直すだけでよい。
- Node 版との新しい照合。記録した要求の範囲だけが残る。

LUDIARS の共通の決まり (AIFormat の `RULE_TECH_STACK.md`) は、画面を Vite で作るとしている。Actio はこの指示で外れる。

テストの対応。

| Node のテスト | 代わり |
|---|---|
| `tests/api`、計画・スプリント・チーム・チャット・PM・公開イシューの `tests/unit` | area ごとの CTest と、記録との照合 |
| `tests/auth`、ローカルモード、Cloudflare Access | `cpp/areas/access/tests` と照合の `access*` |
| 設定・secret・暗号化 config | `cpp/areas/platform/tests` と、`actio_admin` のテスト |
| `web-server.test.ts` | `actio_web` のテスト |
| `frontend/src/**/*.test.ts`、`browser-resume` | 画面ごとの C++ のテストと、画面を移すときの見比べ。`ui.js` は `actio_ui` (CTest) が Chromium、Chrome、Edge のどれかで動かして確かめる。`ACTIO_BROWSER` でブラウザを選べる。無ければ skip になる |
| `*-lock-resolution`、`vitest-config`、`dialect-schema-parity`、`redis-policy`、`initial-setup`、SDK・プラグインの読み込み | なし。対象そのものが消える |

## 5. K.M. が決めること

1. 見本の作り方で、残りの画面を進めてよいか。→ 2026-12-23「マージして進める」
2. Portus に HTML の部品を足してよいか (3.8)。→ 2026-12-23「1で進めて」。`portus/markup.hpp` として足す
3. **消す PR を入れる時期。** 本番の切り替えが済み、切り戻しが要らないと決めたあと。
4. **SQLite の `issue_links`・`comments`・`custom_field_values`。** 移送が済んでいるか、もう要らないなら、移送の道具も消す。

## 6. PR

| 順 | 中身 | 状態 |
|---|---|---|
| 1 | この設計書、`actio_web`、画面の土台、`/tasks` | `main` に入った (#182) |
| 2 | 残りの画面。3.4.6 の 6 組 | `main` に入った (#184〜#187、#189〜#192、#195、#196) |
| 3 | `actio_admin` (`seal`、`db-apply`、`db-check`) と `schema.sql` | `main` に入った (#183) |
| 4 | 記録と `actio_golden` | `main` に入った (#193)。時計と順番の直しは #200、#201 |
| 5 | `ui.js` をブラウザの中で動かすテスト | `main` に入った (#194) |
| 6 | `check.cmake`、`deploy.cmake` | `main` に入った (#197) |
| 7 | 消す PR。2〜6 の上に重ね、Node の無い環境で全部を確かめる | 本番の切り替えのあと |

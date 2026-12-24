# plansupport — 決めた違いと気付いたこと

Praeforma (Pf) の取り込み、仕様修正タスク、実装確認、スプリント支援 (計画・評価・助言)、Concordia (Cc) への委託。

判定ロジックと、Genius・Cc のクライアントは非公開の Terpsichore 側にある。

## 構成

- `input/`: zod 4.3.6 (Node 版の `package-lock.json` の版) と同じ文言・キーの順・受け入れる値で検査する `shape`、
  JavaScript の空白・数値・日時・`localeCompare`。400 の文言も Node と同じなので、照合に `differs` は使っていない。
- `store/`: 計画ロック付きのトランザクションと、`SELECT *` を postgres.js と同じ形 (日時は PostgreSQL の文字列のまま) で読む `Sql::record`。
  登録済みタスクの指紋はこの形の `JSON.stringify` から作る。
- `praeforma/`: Pf のクライアント、登録、実装確認、経路。
- `terpsichore/`: 計画と委託の保存、依頼文、変更列の文、経路。`lib/terpsichore` の C++ が取れない環境では、ここと `tests/terpsichore/` がビルドから外れ、9 経路は登録されない。

## 写した Node の動作 (直すなら 1 か所ずつ)

- `PRAEFORMA_URL` が無い・不正なとき、ほかの経路は 502、`POST .../revision-tasks/:tid/backlog` だけ 500 (`revision_routes.cpp` の `registerTask`)。
- `GET .../specs/:sid` は、登録済みタスクの読み取りに失敗しても「Pf の仕様を取得できません」の 502 (`spec_routes.cpp` の `showSpec`)。
  ほかの経路は DB の時間切れ・切断に土台の 503 を返す (Z4)。
- 仕様修正タスクの書き戻しは、登録済みでも Pf 側が open なら毎回送る。

- 委託の経路は、保存済みの計画・manifest や Cc の応答が契約に合わないときも、要求の誤りと同じ 400 を返す。
- `GET .../execution` が Cc に届かないと、DB は変えずに 502。
- Cc の応答が失われた委託は `unknown` のまま残り、次の委託は 409 になる。

## Node と違う所

- 登録の本文に U+0000 が入っていると 400 `Invalid input` (Z2)。Node は PostgreSQL のエラーで 500。
- Pf を待つのは、1 つの要求の中で合わせて 8 秒まで (仕様修正タスクの登録だけ、読み直しと書き戻しで 16 秒)。Node は 1 回 10 秒で、回数の上限が無い。Praeforma は Actio を 15 秒で諦めるので、それより先に答える。
- Pf が 404 を返した仕様、タスク、画像は、502 でなく 404 `Pf に見つかりません`。
- `.` と `..` だけの ID は、Pf に送らず 502。
- Pf の応答は 16 MiB、入れ子 512 段まで。超えると 502。Node に上限は無い。

## 未決・未確認

- `GET .../implementation/service` は API キーで入るので、経路は `Guard::open()` にして処理の先頭で確かめる。`canConfirm` は常に false。
- 画像の応答ヘッダーは単体テストで確かめた。全体の middleware (担当 02) との重ね方は、入ったあとに照合する。
- トークンの利用者による確認 (`confirm`) は、偽の `Identity` の単体テストだけ。parity は担当 01 の `Identity` が入ってから。
- Pf は代役だけで照合した。実物の応答、Windows/MSVC でのビルドは未確認。
- Genius と Cc も代役だけ。実物には何も送っていない。
- 1 MiB を超える本文の応答は担当 02 (PR #153) の既定 (500) に任せる。照合の道具は接続が切れるため比べられない。

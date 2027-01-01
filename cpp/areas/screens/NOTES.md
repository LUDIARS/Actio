# screens

画面の HTML を組み立てて返す area。方針と分け方は [撤廃の設計](../../../spec/feature/node-removal.md) 3.4。

- `html.hpp`: HTML のひな形。Portus の `portus/markup.hpp` に置き換える予定 (同 3.8)。Actio の名前を持ち込まない。
- `dispatch`: 同じプロセスの中で API の経路を呼ぶ。登録がすべて済んだあとの表を写すので、`configure` で経路を変える area は、名前の順でこの area より前に置く。
- `screen`: 画面の共通部分。フォームの値は `field()`、API は `get()`・`send()` で読む。
- `parts`: 選択肢、名前付きの欄、結果の知らせ。同じ見た目のものはここから使う。
- `menu`: メニュー、配色、利用者の表示。
- `help`: `/help` と、ほかの画面が題名の横に置く「?」(`helpButton`)。使う画面の CSS の先頭に `@import "/help.css";` を書く。文は `help_data.cpp`。
- `dashboard`: `/`。`Accept` に `text/html` があるか、`ui.js` が部分を読むときだけ画面を返す。それ以外は platform の経路が今までの JSON を返す。
- `api_keys`: 新しいシークレットは、発行のフォームの応答にだけ出す。303 で移すと、どこかに置くことになるため移さない。
- CSS と JavaScript は `cpp/web/public/`。画面ごとの JavaScript は作らない。
- CSS と JavaScript は `cpp/web/public/`。画面ごとの JavaScript は作らない。`ui.js` に動きを足したら、`cpp/web/tests/ui_test.js` にも 1 つ足す。
- `planning`: `/tasks/planning`。1 つの画面を、id を持つ部分に分けてある。共有するものは `planning.hpp`、部分の順番は `planning.cpp`、部分ごとの中身は `planning_*.cpp`。`planning_guidance.cpp` は「計画の編集」が入る場所。

宣言で書く画面 (`/ui/*`) の作りと直し方は [宣言的UI](../../../spec/feature/declarative-ui.md)。`front*` がその口と操作の表、`declared` が外枠。

画面を足すとき:

1. `<画面>.cpp` に経路を書き、`screen.hpp` に関数を 1 つ、`register.cpp` に呼び出しを 1 行足す。
2. いまの画面の inline style は `cpp/web/public/<画面>.css` に移す。
3. `tests/<画面>.cpp` で、API に何を頼むか、断られたときに入力が残るか、値がエスケープされるかを確かめる。
4. `praesidium.json` に新しい `.cpp` を登録する。

気を付けること:

- `field()` は新しい `std::string` を返す。`portus::trim(screen.field(...))` のように、その場で `string_view` にして持ち続けない。いったん変数に入れる。
- ひな形の中に `)"` があるときは、`R"html(...)html"` と書く。`<textarea>` の直後には改行を 1 つ入れる (最初の改行はブラウザが捨てるため)。
- 部分の差し替えの対象には `id` を付け、値が空でも同じ `id` の要素を返す。
- 断られた POST は、フォームと知らせだけを返す。一覧を作り直すと、読み込んだ続きの行が消える。
- 確かめる窓は `<dialog>` を使う。`prompt()` は使わず、`<dialog>` の中のフォームで聞く。

## ログイン無しの画面

- `plain`: メニュー、名前、JavaScript の無い枠。だれが開いても同じ HTML になる。`Screens` はログインを求めるので、`Area` に直に登録する。
- `/public/issues` は、`isPublicRead` (契約 C-103) に足して、ローカルモードの境界の外に置く。いまの画面は `actio-web` がファイルとして返すので境界を通らないが、新しい画面は `actio_backend` が返すため。境界の外では持ち主とみなさない。
- 境界の外に出すのは `/public/issues` ちょうどだけ。末尾に `/` が付くと断る。
- `/login` は `ui.js` だけを読む (配色のため)。失敗の理由は決まった語だけを文にし、アドレスの値は画面に出さない。

## 管理の画面 (`/admin/*`)

- 設定・操作ログ・DB・シークレットは `forAdmins` で包む。管理者でない人には、API を呼ばずに 403 の画面を返す。本社PC の持ち主は「一般」なので、いまの画面と同じく開けない。
- `/admin/users` のロールの変更は作らない。`PUT /api/auth/users/{id}/role` は常に 410 で、ロールは Cernere が持つ。最終ログインの列も作らない。API が値を返さないので、いまの画面では全員「未ログイン」と出る。
- 所属組織の編集は、`/api/teams*` がまだトークンの利用者を受けないので、C++ 版では管理者にも断りが出る。API が受けるようになれば、画面はそのまま使える。
- `/admin/db` の 1 マスは 200 バイト、吹き出しは 1,000 バイトで切る。DB の中身をそのまま見せるので、表にある値はすべて管理者に見える。
- `/admin/secrets` は値の経路 (`/api/secrets/value/{key}`) を呼ばない。

## 画面ごとの覚え書き

- `/pm`: 変更が断られたとき、部分の差し替えには理由だけを返す。入力はブラウザに残るので、API トークンを HTML に書き戻さない。JavaScript が無いときは画面全体を返し、トークンだけ空になる。
- `/pm/{id}`: 同期は経路の 120 秒まで待つ。`ACTIO_PM_NODE_PORT` があるあいだは、同期・状態・削除だけが Node 版へ回り、中継先が止まっていれば 503 の理由を画面に出す。
- `data-swap` に、ある部分とその中の部分を両方書くときは、外側を先に書く。`ui.js` は順に移すので、中を先に書くと外側から抜ける。

## グループと通知 (`/groups`、`/notifications`)

いまの画面と違う所。

- 選んだグループと通知のタブがアドレスに入る。読み直しても残る。
- 作っていないもの。どれもいまの画面で押しても何も残らない: グループのモジュール設定 (API が 500)、Webhook のテスト送信 (API が 501)、
  通知設定のタブ (「保存」が API を呼ばない)、Webhook のプラットフォーム・送信方法・Bot のトークンと宛先 (PostgreSQL の表に列が無く、保存されない)。
- テンプレートの言語を空にして更新すると消える。いまの画面では前の値が残る。
- 招待の検索は「検索」ボタンか Enter でもできる。Enter はだれも招待しない。
- 終わった Webhook の Secret は、POST の応答の画面にだけ出る。アドレスにも Cookie にも入れない。
- グループの変更の知らせは、`groups.changed` (同じ人の別の窓) と、WebSocket のコマンドが送る `group.*` を聞く。
- フォームの項目に `action`、`method`、`elements` という名前を付けない。`ui.js` が読む `form.action` などが、その項目に置き換わる。
- 答えが来なかったときに同じ内容を同じ番号で送り直すフォームは、`data-resend` に保存の鍵、送信のボタンに `data-keep` を付ける。サーバーは、結果が分からない応答だけに `data-held` を付けて返す。例は `planning_phase.cpp`。

# access — 決めた違いと気付いたこと

## ほかの担当へ

- `actio/access/guards.hpp`: 宣言は設計書 4.1 のとおり。`requireApiClient` は要求の利用者 (`call.principal`) を変えない。
  Node は API キーが通ると `userId` をクライアントの利用者に置き換えるので、以後は戻り値の `userId` を使う。
- `requireDecidedBy` は通ると `call.teamRole` に判断者の役割 (`leader`・`member`) を入れる。
- `humanLogin` は API キーの要求かどうかを見ない。Node の `human()`・`operator()` は `apiClientId` があれば偽なので、
  API キーで受けた要求では呼ばない。チャットの `chatHuman` は持ち主も人間に数えるので `localOwner() || humanLogin(call)`。
- `authenticateApiClient` (C-55) は利用者 ID だけを返すまま残した。`external_routes.cpp` (03) が使っているため。
  行 ID が要るときは、同じ判定の `authenticateApiClientRow` か `requireApiClient` を使う。
- `actio/access/cernere.hpp`: `resolveDiscordUser` は「知らない」と「答えられない」を分ける。前者は `nullopt`、後者は
  `CernereError`。後者を「利用者がいない」と読まない。
- 名前をまとめて引くときは `findUsers(services, ids)`。`users->find` を並べると 1 人ずつ待つ。DB の接続は先に返す。
- `area.services().setting` は登録中には読まない。差し替えの前だと環境変数しか見えない。`Area::configure` の中か要求のときに読む。

## Node と違うところ

| 所 | Node | C++ | 理由 |
|---|---|---|---|
| 知らない Host (ローカルモード) | 403 `local_access_required` | 421 `misdirected request.` | Portus の `allowed_hosts` が経路より先に断る。土台の既存の動作 |
| `PUT /api/profile/me/roles/:groupId` で同じ名前が 2 つ、文字列でない要素、`roles` が文字列 | 500、または 1 文字ずつの役割 | 400、行は変えない | 設計書の Z2 |
| 同 書き込みの途中の失敗 | 消した行が戻らない | 全体を戻す | 書き込みはトランザクションで行う共通の決まり |
| 交換の応答に利用者が無い | 401 と JavaScript の例外の文 | 401 `Exchange failed` | 文だけの違い |
| Cernere への接続に失敗した直後 | 要求ごとにやり直す | 5 秒は同じ失敗を返す | 1 本ずつ待つ `find` が人数分の時間切れを待たないように |
| Cernere との切断 | 5 秒後に自分から繋ぎ直す | 次の要求で繋ぎ直す | 使わない接続を持たない |
| 利用者情報のキャッシュ | Redis、1 時間 | プロセス内、1 時間、1 万人まで | 設計書 N10 |
| 鍵をまだ持たない Access の WebSocket | 検証してから 403 | 切り替えたあとで検証し、だめなら 1008 で閉じる | 切り替えの判定はイベントループで動き、通信を待てない |
| PASETO の鍵が無いとき | 6 時間ごとの取得を待つ | 最初の PASETO で取りに行く (30 秒に 1 回まで) | `ACTIO_BACKGROUND_JOBS` が切れていても受け取れるように |

- WebSocket のコマンドは、短いもの (期限 8 秒まで) を 4 本、長いものを 2 本のスレッドで並べて動かす。同じ接続の同じコマンドだけは
  受けた順に 1 つずつ動く。Node は全部を並べて動かすが、画面は応答を「同じコマンドの古い順」に対応づけるので、入れ替わらない方を取った。
  期限は動き始めてから数える。画面は、エラーの応答をコマンドの名前に関係なくいちばん古い待ちに対応づける。これは Node でも同じ。
- グループ予定の追加の活動ログ: HTTP の 2 経路は `Services` を知らないので、`group_activity.cpp` が経路の外側から書く。`Identity` に
  載せ替えたら経路の中へ移す。利用者名は、HTTP では Node と同じ `Unknown`。WebSocket では Node は Cernere に聞いて仮の名前
  `user-actio-lo` になるが、C++ は聞かずに、配信の `createdBy` と同じ `Local user` を書く。
- ローカルモードの境界は、Node と同じく全経路の外側 (order 250) に置く。Access の証明を確かめた要求には `request.state` の
  `localAccess` に印を付け、`Services` を知らない移行済みの経路は `isLocalOwnerRequest` でそれを見る。
- 公開モード (`ACTIO_LOCAL_MODE=0`) では `allowed_hosts` を空にした。だれも「この PC だから」で信用しないので、Node と同じく
  どの Host も受ける。
- トンネル越しの email は、Node と同じくプロセスごとに 1 回だけ標準出力に出す。DB、応答、ほかのログには出さない。
- `JWT_SECRET`・`CERNERE_URL` の必須の検査は、`Services::openPool` があるとき (`main` からの起動) だけ行う。経路の一覧を作る
  道具とテストは設定なしで同じ表を組み立てるため。Node が必須とする `FRONTEND_URL` は検査していない (02 の設定)。

## 同じ窓でのログイン

設計と Cernere への登録は [cernere-redirect-login](../../../spec/feature/cernere-redirect-login.md)。

- `/login/start` と `/login/callback` は HTML を返さず、いつも 303 で終わる。失敗は `/login?failed=<理由>` の 5 語だけで伝え、Cernere の答えの文は画面にもログにも出さない。
- 戻り先は設定だけから作る。`Host`、`X-Forwarded-*`、アドレスの値は使わない。
- `verifier` と `state` はプロセスの中だけに持つ。Cookie にあるのは、始めたブラウザを見分ける値だけ。再起動をまたいだログインは「受け付けが切れました」になる。
- `/api/auth/login-url` と `/api/auth/exchange` は、いまの画面 (React) が使うあいだ残す。応答は変えていない。

## 残っていること

- **Cernere が `https://` のとき**: `wss://` でつなぎ、証明書と接続先の名前を検証する。検証に通らなければ、名前とプロフィールは代役・502 に、
  `resolveDiscordUser` は `CernereError` になる。テスト用の証明書と代役で確かめた。
- **Cernere のログインでの利用** (`ACTIO_TUNNEL_AUTH=cernere` と公開モード): `concordia_routes.cpp` の 59 経路と WebSocket の `group.*`
  (予定の 4 コマンド) は、トークンの利用者を通さない。本番に該当する利用者がいないので、対応は切り替えのあとに回すと決まった
  (設計書 N2、12/22)。入れるときは、Node の閲覧範囲を SQL に足してから `Identity` に載せ替える。
- `ACTIO_PM_NODE_PORT` で PM の 3 経路 (同期、状態、削除) を Node に中継しているあいだは、中継 (`pm_operations.cpp`) が直接の接続だけを
  通す。中継しなければ、Cloudflare Access の持ち主も使える。
- Cernere の実物とは繋いでいない。ログインと `/ws/project` の形は、Node のクライアントの送り方に合わせた代役で確かめた。

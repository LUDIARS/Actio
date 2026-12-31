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
| Cernere を待つ長さ | ログイン、接続、要求にそれぞれ 10 秒 | ログイン 2 秒、接続 2 秒、要求 4 秒。口の期限は 10 秒 | 続けて待っても 8 秒で終わり、残りで DB を使う |
| Cernere との切断 | 5 秒後に自分から繋ぎ直す | 次の要求で繋ぎ直す | 使わない接続を持たない |
| 利用者情報のキャッシュ | Redis、1 時間 | プロセス内、1 時間、1 万人まで | 設計書 N10 |
| 鍵をまだ持たない Access の WebSocket | 検証してから 403 | 切り替えたあとで検証し、だめなら 1008 で閉じる | 切り替えの判定はイベントループで動き、通信を待てない |
| PASETO の `iat` と `nbf` が少し先のとき | 1 ミリ秒でも先なら断る | 10 秒先まで通す。`exp` には効かない | Cernere の時計が少し進んでいるだけで、ログイン直後の要求が 401 になるのを防ぐ。幅は Portus と同じ |
| PASETO の鍵が無いとき | 6 時間ごとの取得を待つ | 最初の PASETO で取りに行く (30 秒に 1 回まで) | `ACTIO_BACKGROUND_JOBS` が切れていても受け取れるように |

- WebSocket のコマンドは、短いもの (期限 8 秒まで) を 4 本、長いものを 2 本のスレッドで並べて動かす。同じ接続の同じコマンドだけは
  受けた順に 1 つずつ動く。Node は全部を並べて動かすが、画面は応答を「同じコマンドの古い順」に対応づけるので、入れ替わらない方を取った。
  期限は動き始めてから数える。画面は、エラーの応答をコマンドの名前に関係なくいちばん古い待ちに対応づける。これは Node でも同じ。
- グループ予定の追加の活動ログの利用者名は、HTTP では Node と同じ `Unknown`。WebSocket では Node は Cernere に聞いて仮の名前
  `user-actio-lo` になるが、C++ は聞かずに、配信の `createdBy` と同じ `Local user` を書く。
- ローカルモードの境界は、Node と同じく全経路の外側 (order 250) に置く。
- 公開モード (`ACTIO_LOCAL_MODE=0`) では `allowed_hosts` を空にした。だれも「この PC だから」で信用しないので、Node と同じく
  どの Host も受ける。
- トンネル越しの email は、Node と同じくプロセスごとに 1 回だけ標準出力に出す。DB、応答、ほかのログには出さない。
- 役割の一覧は、読む人が入っているグループの分だけを返す。本人、`admin`、この PC の持ち主には全部を返す。
- `JWT_SECRET`・`CERNERE_URL` の必須の検査は、`Services::openPool` があるとき (`main` からの起動) だけ行う。経路の一覧を作る
  道具とテストは設定なしで同じ表を組み立てるため。`FRONTEND_URL` は `main.cpp` が確かめる。

## 同じ窓でのログイン

設計と Cernere への登録は [cernere-redirect-login](../../../spec/feature/cernere-redirect-login.md)。

- `/login/start` と `/login/callback` は HTML を返さず、いつも 303 で終わる。失敗は `/login?failed=<理由>` の 5 語だけで伝え、Cernere の答えの文は画面にもログにも出さない。
- 戻り先は設定だけから作る。`Host`、`X-Forwarded-*`、アドレスの値は使わない。
- `verifier` と `state` はプロセスの中だけに持つ。Cookie にあるのは、始めたブラウザを見分ける値だけ。再起動をまたいだログインは「受け付けが切れました」になる。
- `/api/auth/login-url` と `/api/auth/exchange` は、C++ の画面は使わない。前の画面 (popup) のためのもので、ほかに使う相手がいなければ消せる。

## 誰として動くか

- 経路は `Identity` が決めた利用者 (`call.principal`) として動く。タスクを読み書きする関数には `actio/caller.hpp` の `Caller` を渡す。
  利用者、管理者かどうか、所属チームを持ち、関数の側で持ち主に読み替えることはない。
- 公開モードでは、サービス間の接続が確かめた相手を `request.state` で受け取り、`service:<名前>` (`Access::Service`) として動かす。
  外からの要求では、ここに値を入れられない。渡すのは `actio-task:read` の操作だけで、ほかの操作は匿名のまま断る。
- 立場ごとの答え (匿名・一員・リーダー・部外者・管理者) は、Node 版の応答の記録 `cpp/golden/access_users.json` と比べる。
- コメント・つながり・カスタム項目は、Node が PostgreSQL で 500 になるので比べられない。答えは `spec/feature/task-visibility.md` の 4 章のとおりで、
  同じファイルに C++ 版の答えを記録した。

## 残っていること

- **Cernere が `https://` のとき**: `wss://` でつなぎ、証明書と接続先の名前を検証する。検証に通らなければ、名前とプロフィールは代役・502 に、
  `resolveDiscordUser` は `CernereError` になる。テスト用の証明書と代役で確かめた。
- Cernere の実物とは繋いでいない。ログインと `/ws/project` の形は、Node のクライアントの送り方に合わせた代役で確かめた。

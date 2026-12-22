# access — 決めた違いと気付いたこと

## ほかの担当へ

- `actio/access/guards.hpp`: 宣言は設計書 4.1 のとおり。`requireApiClient` は要求の利用者 (`call.principal`) を変えない。
  Node は API キーが通ると `userId` をクライアントの利用者に置き換えるので、以後は戻り値の `userId` を使う。
- `requireDecidedBy` は通ると `call.teamRole` に判断者の役割 (`leader`・`member`) を入れる。
- `humanLogin` は API キーの要求かどうかを見ない。Node の `human()`・`operator()` は `apiClientId` があれば偽なので、
  API キーで受けた要求では呼ばない。チャットの `chatHuman` は持ち主も人間に数えるので `localOwner() || humanLogin(call)`。
- `authenticateApiClient` (C-55) は利用者 ID だけを返すまま残した。`external_routes.cpp` (03) が使っているため。
  行 ID が要るときは、同じ判定の `authenticateApiClientRow` か `requireApiClient` を使う。

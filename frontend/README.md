# Actio の画面

React 19 と React Router 7。ビルドにもテストにも Node.js は使わない。要るのは CMake 3.24 以上と、テストのときのブラウザ (Edge、Chrome、Chromium のどれか) だけ。

```sh
cmake -P frontend/build.cmake   # frontend/dist に、配信するファイル一式を作る
cmake -P frontend/test.cmake    # src/**/*.test.ts をブラウザの中で動かす
```

- パッケージは `packages.lock` にある版だけを `registry.npmjs.org` から取り、SHA-512 を確かめて `.deps/` に置く。2 回目からは取らない。
- 版を上げるときは `packages.lock` の版と SHA-512 を一緒に変える。SHA-512 は npm の `integrity` (base64) を 16 進にした値。依存の増減もここで手で合わせる。
- `VITE_API_BASE` と `VITE_CERNERE_URL` は、ビルドのときの環境変数から画面に埋め込む。
- `ACTIO_WEB_ENV=development` を付けると、縮めずにソースマップを付ける。
- テストで使える関数は `test/harness.ts` にある分だけ。足りなければそこに足す。

Node 版を消すまでは、Vite でのビルド (`npm run build`) も残る。設計は [Node.js の撤廃](../spec/feature/node-removal.md)。

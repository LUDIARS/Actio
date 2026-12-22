// parity の Node 版だけに読み込ませる。Node 版は GitHub と Notion の URL を固定しているので、代役へ向け直す。
// C++ 版は同じ環境変数を設定として読み、http://127.0.0.1 の代役だけを受け付ける (external.cpp の apiOrigin)。
const origins = { "https://api.github.com": process.env.ACTIO_PM_GITHUB_API_URL, "https://api.notion.com": process.env.ACTIO_PM_NOTION_API_URL };
const original = globalThis.fetch;
globalThis.fetch = (input, init) => {
  if (typeof input === "string") {
    const origin = Object.keys(origins).find(value => input.startsWith(`${value}/`));
    if (origin) {
      // 本物へ出ないように、代役が無ければ失敗させる。
      if (!origins[origin]) throw new TypeError("fetch failed");
      input = origins[origin] + input.slice(origin.length);
    }
  }
  return original(input, init);
};

// 記事をZennの変換ツールでHTMLにし、書式の崩れを調べる。使い方は .claude/skills/zenn-article/SKILL.md
const fs = require("fs");
const path = require("path");
const mod = require("zenn-markdown-html");
const toHtml = [mod, mod.default, mod.default && mod.default.default].find((f) => typeof f === "function");

(async () => {
  const file = process.argv[2];
  const text = fs.readFileSync(file, "utf8");
  const m = text.match(/^---\n([\s\S]*?)\n---\n/);
  const bad = [];
  if (!m) return console.log("先頭の設定がありません"), process.exit(1);
  if (!/^published: false$/m.test(m[1])) bad.push("published: false ではない");
  const body = text.slice(m[0].length);
  const html = await toHtml(body, { embedOrigin: "https://embed.zenn.studio" });  // カードと図を、Zennと同じ埋め込みにする
  const plain = body.replace(/^(`{3,})[\s\S]*?^\1$/gm, "");  // コードの中は見ない

  if (/^# /m.test(plain)) bad.push("見出しが # から始まっている");
  let level = 2;
  for (const h of plain.matchAll(/^(#+) (.*)$/gm)) {
    if (h[1].length > level + 1) bad.push("見出しの段が飛んでいる: " + h[2]);
    level = h[1].length;
  }
  for (const c of plain.matchAll(/<!--[\s\S]*?-->/g)) if (c[0].includes("\n")) bad.push("複数行のコメント: " + c[0].slice(0, 30));
  const open = [...body.matchAll(/^(`{3,})(.*)$/gm)].filter((_, i) => i % 2 === 0);
  for (const c of open) if (!c[2]) bad.push("言語の無いコード");
  for (const i of plain.matchAll(/!\[(.*?)\]\(([^\s)]+)/g)) {
    if (!i[1]) bad.push("説明の無い画像: " + i[2]);
    if (i[2].startsWith("/") && !fs.existsSync(path.join(path.dirname(file), "..", i[2]))) bad.push("画像が無い: " + i[2]);
  }
  const seen = html.replace(/<pre[\s\S]*?<\/pre>/g, "").replace(/<code[\s\S]*?<\/code>/g, "").replace(/<[^>]+>/g, "");
  for (const mark of ["**", ":::", "```", "](", "<!--"]) if (seen.includes(mark)) bad.push("変換されずに残った記号: " + mark);

  const n = (re) => (html.match(re) || []).length;
  console.log(`見出し${n(/<h[1-6]/g)} 画像${n(/<img /g)} 画像の説明${n(/<em>/g)} 表${n(/<table/g)} コード${n(/<pre/g)} ` +
    `ファイル名${n(/code-block-filename"/g)} 埋め込み${n(/<iframe/g)} メッセージ${n(/<aside/g)}`);
  console.log(bad.length ? bad.join("\n") : "崩れはありません");
  if (process.argv[3]) fs.writeFileSync(process.argv[3], html);
  process.exit(bad.length ? 1 : 0);
})();

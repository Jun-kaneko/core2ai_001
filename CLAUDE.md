# 選んで進む冒険

Core2とMacのOllamaで遊ぶ冒険ゲーム。会話、コメント、記事は日本語。作業前に `notes.md` を読み、わかったことを条件付きで書き足す。

- Core2のコードは `.claude/skills/m5stack-core2/SKILL.md` に従う。実機はv1.1。必ずM5Unified経由。
- 指示文、返事の検査、作り直しは `relay/adventure.py`。進行とサイコロは `lib/Adventure`(画面と通信に触れない)。
- カードゲームのルールと相手は `lib/Cards`(画面に触れない)、画面は `src/Card*.cpp`。足すときは `src/CardGame.h` の形にそろえ、`src/CardRoom.cpp` の `games` に加える。
- 冒険の記事(Gitの目印 `article-1` の時点の内容)には、コインとカードゲームを入れない。それは2回目の記事 `articles/core2-card-games.md` に書く。
- AIはこのMacのOllamaだけ。名前に cloud が付くモデルは使わない。Ollama自体をネットワークに公開しない。
- `include/secrets.h` と `relay/config.json` の中身を、画面、ログ、記事、Gitに出さない。
- 書き込みとシリアル接続は本体が再起動するので、先にユーザーに知らせる。`erase-flash` は必ず先に確認する。
- 前作 `core2game_001` は参照だけで、変更しない。
- 中継プログラムの起動は `tools/relay.sh`、停止は `tools/relay.sh stop`、確認は `tools/relay.sh status`。中断した話は `relay/save.json`(Git対象外)。画面の撮影は `tools/shots.py`。
- **記事は必ずZenn公式の書式に合わせる**(Junさんの大切な決まり)。記事に触れる前に `.claude/skills/zenn-article/SKILL.md` を読み、`tools/check_article.js` で確かめる。
- 記事の正は、このリポジトリの `articles/`(2027-01-01、ユーザーが決定)。直しはここで行い、Zennの編集画面では直さない。公開はユーザーが行う。

# 選んで進む冒険(M5Stack Core2 + Ollama)

Core2で遊ぶ、全8場面の冒険ゲーム。物語と選択肢は、家のPCのOllamaが毎回その場で作る。

3か所で振るサイコロには、コインを0〜2枚使える。1枚ごとに、成功に必要な目が1つ下がる(1の目は必ず失敗)。コインは最初に10枚あり、Core2の中だけで動くツーテンジャックと大富豪で増やせる。カードゲームにWi-FiとOllamaは要らない。

Core2 →(Wi-Fi)→ PCの中継プログラム `relay/` → Ollama(127.0.0.1:11434)

## 動かし方

1. `ollama pull gemma2:9b`
2. `python3 tools/setup.py` で `relay/config.json` と `include/secrets.h` を作る(合言葉は乱数で入る)
3. `include/secrets.h` に、2.4GHzのWi-Fiの名前とパスワードを書く
4. `tools/relay.sh` で中継プログラムを動かす。`tools/relay.sh status` で確認、`tools/relay.sh stop` で停止(Python 3.9以上、追加のライブラリは不要)
5. Core2をUSBでつなぎ、`pio run -t upload`

Wi-Fiなしで画面だけ試すときは `pio run -e demo -t upload`。

中断した話は `relay/save.json`(PC)、舞台ごとの最高得点とコインの枚数はCore2の中に残る。

## 注意

- 合言葉も話も、暗号化されずに家のネットワークを流れる。**中継プログラムをインターネットに公開しない**(ルーターのポート開放をしない)。
- `include/secrets.h` と `relay/config.json` はGitに入れない。書き込んだCore2の中にはWi-Fiのパスワードが残る。

## テスト

- 中継プログラム: `python3 -m unittest discover relay`
- Core2の進行、サイコロ、折り返し、カードゲームのルールと相手: `pio test -e native`
- カードゲームの相手の強さを測る: `tools/match.cpp`(使い方は先頭のコメント)
- 中継プログラムを動かして1回遊ぶ: `python3 tools/play.py yokai`

## 記事とコード

- 1回目の記事(冒険)の時点: 目印 `article-1`
- 2回目の記事(コインとカードゲーム)の時点: 目印 `article-2`

## ライセンス

[MIT](LICENSE)

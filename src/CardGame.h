#pragma once
#include <M5Unified.h>

// カードゲームはこの形にそろえる。足すときは CardRoom.cpp の games に1行加える。
class CardGame {
 public:
  virtual ~CardGame() = default;
  virtual const char* title() const = 0;
  virtual const char* prize() const = 0;     // 一覧に出す、もらえるコイン
  virtual void start(bool again) = 0;        // again は、結果の画面から続けて遊ぶとき
  virtual void update(int x, int y) = 0;     // 触れ始めた場所。なければ -1
  virtual void draw(M5Canvas& c) = 0;
  virtual void demo() = 0;
  virtual bool finished() const = 0;
  virtual int coins() const = 0;             // 終わったあとの、もらえるコイン
  virtual const char* result() const = 0;
  virtual const char* detail() const = 0;
};

CardGame& twoTenJackGame(int players);  // 2 か 4
CardGame& daifugoGame();

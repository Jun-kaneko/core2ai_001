#pragma once
#include <string>
#include <vector>

// 冒険の進行と、中継プログラムの返事の読み取り。画面、通信、時刻に触れない。

enum class Fault {
  None, NoSettings, Wifi, NoRelay, Timeout, BadKey, OllamaDown, OllamaSlow, NoModel, BadReply, Busy, Gone, Broken, HasSave, Other
};
struct FaultText {
  const char* title;
  const char* detail;
};
FaultText describe(Fault f);

struct World {
  const char* id;
  const char* name;
};
constexpr int kWorldCount = 6;
extern const World kWorlds[kWorldCount];

struct Page {
  int world = 0;
  int scene = 0, total = 0;
  int need = 0;  // 0でなければ、選ぶとサイコロを振る。成功に必要な目
  std::string sid, goal, story, title;
  std::vector<std::string> choices;
  std::vector<int> rolls;            // 振った目。負の数は失敗
  int pendingChoice = -1, pendingRoll = 0, pendingCoins = 0;  // 振ったあと、次の場面ができる前に中断した操作
  bool ending() const { return scene > 0 && choices.empty(); }
};
struct Score {
  int total = 0, dice = 0, choice = 0;
  std::string comment;
};

// 中継プログラムへの依頼
struct Order {
  enum class Kind { Start, Next, Score, Saved, Drop };
  Kind kind = Kind::Start;
  int id = 0;
  int world = 0;
  bool replace = false;  // 中断した話を消して始める
  std::string sid;
  int scene = 0, choice = 0, roll = 0, coins = 0;
  const char* path() const;
  std::string body() const;
};
struct Reply {
  Page page;
  Score score;
  bool hasSave = false;  // Saved の返事。true なら page に中断した話が入る
};
// 中継プログラムの返事を読む。足りない項目や形の崩れがあれば Broken、中継プログラムが伝えた理由があればそれを返す
Fault parseReply(Order::Kind kind, const std::string& json, Reply& reply);

class Quest {
 public:
  enum class At { Title, Waiting, Reading, Rolling, Failed, Ending, Score };
  enum class Save { Checking, None, Found, Unknown };  // Unknown は、つながらなくてわからない

  At at() const { return _at; }
  const Page& page() const { return _page; }
  int world() const { return _order.world; }
  Fault fault() const { return _fault; }
  const Order& order() const { return _order; }
  std::string chosen() const;      // 今選んだ行動。まだなければ空
  bool canRetry() const { return _fault != Fault::Gone; }
  bool canSuspend() const { return _page.scene > 0; }  // 1場面目ができるまでは、残すものがない
  const std::vector<int>& rolls() const { return _rolls; }

  Save save() const { return _save; }
  const Page& savedPage() const { return _saved; }
  int askReplace() const { return _askReplace; }  // 「消して始めますか」を出す舞台。なければ -1
  void cancelReplace() { _askReplace = -1; }

  void checkSave();     // 中断した話があるかをたずねる。最初の画面に来たら呼ぶ
  void begin(int world, bool replace = false);
  void resume();
  void choose(int i);   // サイコロが要る場面なら Rolling へ、要らなければ依頼を出す
  // サイコロに使うコイン。1枚ごとに、必要な目が1つ下がる。1の目はいつも失敗
  int maxCoins() const;
  void setCoins(int n);
  int coins() const { return _order.coins; }
  int need() const { return _page.need - _order.coins; }
  void settle(int roll);
  void retry();         // 同じ依頼をもう一度出す。出た目は変わらない
  void suspend();       // 話を残して最初の画面へ
  void discard();       // 話を消して最初の画面へ

  void showScore();     // 結末から点数へ
  bool scored() const { return _scored; }
  const Score& score() const { return _score; }
  Fault scoreFault() const { return _scoreFault; }
  void retryScore();

  bool takeOrder(Order& out);  // 出すべき依頼があれば、順に1回ずつ渡す
  void receive(const Order& order, Fault f, const Reply& r);

 private:
  void send();
  int push(Order o);
  void askScore();
  void drop(const std::string& sid);

  At _at = At::Title;
  Page _page, _saved;
  Order _order;
  std::vector<Order> _queue;
  int _lastId = 0, _savedId = 0, _scoreId = 0, _dropStartId = 0;
  int _askReplace = -1;
  Save _save = Save::None;
  Fault _fault = Fault::None, _scoreFault = Fault::None;
  bool _scored = false;
  Score _score;
  std::vector<int> _rolls;
};

#pragma once
#include <string>
#include <vector>

// 冒険の進行と、中継プログラムの返事の読み取り。画面、通信、時刻に触れない。

enum class Fault {
  None, NoSettings, Wifi, NoRelay, Timeout, BadKey, OllamaDown, OllamaSlow, NoModel, BadReply, Busy, Gone, Broken, Other
};
struct FaultText {
  const char* title;
  const char* detail;
};
FaultText describe(Fault f);

struct Page {
  int scene = 0, total = 0;
  int need = 0;  // 0でなければ、選ぶとサイコロを振る。成功に必要な目
  int wins = 0;
  std::string sid, goal, story, title;
  std::vector<std::string> choices;
  bool ending() const { return scene > 0 && choices.empty(); }
};
// 中継プログラムの返事を読む。足りない項目や形の崩れがあれば Broken、中継プログラムが伝えた理由があればそれを返す
Fault parseReply(const std::string& json, Page& page);

struct World {
  const char* id;
  const char* name;
};
constexpr int kWorldCount = 6;
extern const World kWorlds[kWorldCount];

// 中継プログラムへの依頼
struct Order {
  int id = 0;
  bool start = true;
  int world = 0;
  std::string sid;
  int scene = 0, choice = 0, roll = 0;
  std::string path() const { return start ? "/start" : "/next"; }
  std::string body() const;
};

class Quest {
 public:
  enum class At { Title, Waiting, Reading, Rolling, Failed, Ending };

  At at() const { return _at; }
  const Page& page() const { return _page; }
  int world() const { return _order.world; }
  Fault fault() const { return _fault; }
  const Order& order() const { return _order; }
  std::string chosen() const;      // 今選んだ行動。まだなければ空
  bool canRetry() const { return _fault != Fault::Gone; }
  const std::vector<int>& rolls() const { return _rolls; }  // 振った目。負の数は失敗

  void begin(int world);
  void choose(int i);   // サイコロが要る場面なら Rolling へ、要らなければ依頼を出す
  void settle(int roll);
  void retry();         // 同じ依頼をもう一度出す。出た目は変わらない
  void quit();

  bool takeOrder(Order& out);  // 出すべき依頼があれば1回だけ渡す
  void receive(int orderId, Fault f, const Page& p);

 private:
  void send();

  At _at = At::Title;
  Page _page;
  Order _order;
  bool _pending = false;
  Fault _fault = Fault::None;
  std::vector<int> _rolls;
};

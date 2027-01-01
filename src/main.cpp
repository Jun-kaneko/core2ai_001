// 画面と操作。物語は中継プログラム(relay/)が作り、進行は lib/Adventure が持つ。
#include <M5Unified.h>

#include <algorithm>

#include "Art.h"
#include "CardRoom.h"
#include "Dice.h"
#include "Feedback.h"
#include "Layout.h"
#include "Link.h"
#include "Purse.h"
#include "Quest.h"
#include "Record.h"
#include "Ui.h"

#ifdef DEMO
namespace link_ {
void failOnce(Fault f);
}
#endif

namespace {

using feedback::Effect;
using ui::Rect;
using At = Quest::At;

M5Canvas canvas(&M5.Display);
Quest quest;
Dice dice(esp_random);

At shown = At::Title;       // 直前の画面。変わったら、音や文字送りを始める
uint32_t shownAt = 0;       // 今の画面になった時刻
uint32_t doneAt = 0;        // サイコロの目が決まった時刻。0ならまだ
bool asking = false;        // 「続ける、中断する、やめる」を出している
bool simulated = false;     // 起動してからシリアルの操作が混ざったら、最高得点とコインを保存しない
bool inCards = false;       // カードゲームの部屋にいる
bool newRecord = false, judged = false;
int bests[kWorldCount];
int sound = 1;
uint32_t slowestFrame = 0;  // 測る用
uint32_t orderedAt = 0, lastWait = 0;

std::vector<std::string> lines;  // 今の場面の文を折り返したもの
int lineSize = 20, storyLength = 0;

constexpr uint32_t kCharMs = 35;     // 文字送り
constexpr uint32_t kGuardMs = 350;   // 画面が変わった直後の、うっかり押しを防ぐ
constexpr uint32_t kShowRollMs = 1700;
constexpr const char* kSoundNames[] = {"音なし", "音 小", "音 中", "音 大"};
constexpr Rect kSoundButton = {232, 4, 82, 30};
constexpr Rect kLeft = {12, 186, 144, 46};
constexpr Rect kRight = {164, 186, 144, 46};
constexpr Rect kWide = {60, 186, 200, 46};
constexpr Rect kDieArea = {90, 64, 140, 100};
constexpr Rect kCoinButtons[] = {{6, 203, 100, 33}, {110, 203, 100, 33}, {214, 203, 100, 33}};
constexpr Rect kAskLeft = {24, 140, 132, 46};
constexpr Rect kAskRight = {164, 140, 132, 46};
constexpr Rect kAskRows[] = {{40, 52, 240, 46}, {40, 106, 240, 46}, {40, 160, 240, 46}};
constexpr Rect kResume = {6, 205, 184, 32};
constexpr Rect kCards = {194, 205, 120, 32};

Rect worldRect(int i) { return {6 + i % 3 * 104, 37 + i / 3 * 84, 100, 81}; }
Rect choiceRect(int i) { return {6, 139 + i * 34, 308, 31}; }

struct Input {
  int x = -1, y = -1;  // 触れ始めた場所
  bool home = false;   // 画面の下の中央の丸印
  float g = 1;         // 加速度の大きさ
  bool tapped(const Rect& r) const { return x >= 0 && r.has(x, y); }
};

bool dumpRequested = false, fakeShake = false;

// 開発用。「t160,120」で触れる、「r」で振る、「h」で丸印、「s」で画面の画素、「i」で状態、「R」で再起動、「d」でカードゲームを自動で1手進める、「c20」でコインを20枚にする(-1で最初に戻す)、「b0,71」で舞台0の最高得点を71にする(-1で消す)、「f9」で次の返事を失敗にする(仮の物語だけ)
void handleSerial(Input& in) {
  static char buf[16];
  static size_t n = 0;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c != '\n') {
      if (n < sizeof(buf) - 1) buf[n++] = c;
      continue;
    }
    buf[n] = 0;
    n = 0;
    if (buf[0] == 't' || buf[0] == 'r') simulated = true;
    int x, y;
    if (sscanf(buf, "t%d,%d", &x, &y) == 2) in.x = x, in.y = y;
    if (buf[0] == 'h') in.home = true;
    if (buf[0] == 'r') fakeShake = true;
    if (buf[0] == 's') dumpRequested = true;
    if (sscanf(buf, "b%d,%d", &x, &y) == 2 && x >= 0 && x < kWorldCount) record::set(kWorlds[x].id, y);
#ifdef DEMO
    if (sscanf(buf, "f%d", &x) == 1) link_::failOnce((Fault)x);
#endif
    if (buf[0] == 'R') ESP.restart();
    if (buf[0] == 'd') cardroom::demo();
    if (buf[0] == 'c') purse::set(atoi(buf + 1));
    if (buf[0] == 'i') {
      Serial.printf("INFO:at=%d scene=%d need=%d fault=%d wait=%lu heap=%u min=%u block=%u slowest=%lu g=%.2f\n",
                    (int)quest.at(), quest.page().scene, quest.page().need, (int)quest.fault(), (unsigned long)lastWait,
                    ESP.getFreeHeap(), ESP.getMinFreeHeap(), ESP.getMaxAllocHeap(), (unsigned long)slowestFrame, in.g);
      slowestFrame = 0;
    }
  }
}

// 8ビット色(RGB332)のまま、「続いた数, 色」の組を16進数で出す。PC側で画像に直す。
void dump() {
  const auto* p = (const uint8_t*)canvas.getBuffer();
  const size_t len = canvas.bufferLength();
  Serial.printf("IMG:begin %d %d\n", (int)canvas.width(), (int)canvas.height());
  char line[129];
  size_t n = 0;
  for (size_t i = 0; p && i < len;) {
    size_t run = 1;
    while (i + run < len && run < 255 && p[i + run] == p[i]) ++run;
    n += snprintf(line + n, sizeof(line) - n, "%02x%02x", (unsigned)run, p[i]);
    i += run;
    if (n >= 128 || i >= len) {
      Serial.printf("IMG:%s\n", line);
      n = 0;
    }
  }
  Serial.println("IMG:end");
}

Input readInput() {
  Input in;
  if (M5.Touch.getCount()) {
    const auto& t = M5.Touch.getDetail(0);
    if (t.y < 240 && t.wasPressed()) in.x = t.x, in.y = t.y;
  }
  in.home = M5.BtnB.wasPressed();
  if (M5.Imu.isEnabled()) {
    M5.Imu.update();
    const auto a = M5.Imu.getImuData().accel;
    in.g = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);
  }
  return in;
}

// 20ドットで入らなければ16ドットにする
void layoutStory(int width, int bigLines) {
  const auto& s = quest.page().story;
  lineSize = 20;
  lines = layout::wrap(s, width / 20);
  if ((int)lines.size() > bigLines) {
    lineSize = 16;
    lines = layout::wrap(s, width / 16);
  }
  storyLength = layout::length(s);
}

bool storyDone() { return millis() - shownAt >= (uint32_t)storyLength * kCharMs; }

void onEnter(At at) {
  shownAt = millis();
  switch (at) {
    case At::Waiting: break;
    case At::Reading:
      layoutStory(308, 5);
      feedback::play(Effect::Page);
      break;
    case At::Rolling:
      dice.reset();
      doneAt = 0;
      break;
    case At::Failed: feedback::play(Effect::Error); break;
    case At::Ending:
      layoutStory(300, 7);
      judged = newRecord = false;
      feedback::play(Effect::End);
      break;
    case At::Title:
      quest.checkSave();
      purse::reload();
      for (int i = 0; i < kWorldCount; ++i) bests[i] = record::best(kWorlds[i].id);
      break;
    case At::Score: break;
  }
}

void updateRolling(const Input& in) {
  const uint32_t now = millis();
  if (doneAt) {
    if (now - doneAt >= kShowRollMs) quest.settle(dice.face());
    return;
  }
  const bool before = dice.phase() == Dice::Phase::Ready;
  if (before)
    for (int i = 0; i <= quest.maxCoins(); ++i)
      if (in.tapped(kCoinButtons[i]) && purse::coins() >= i) {
        quest.setCoins(i);
        feedback::play(Effect::Tap);
      }
  if (fakeShake || in.tapped(kDieArea)) dice.poke(now);
  const bool changed = dice.update(in.g, now);
  // 転がり始めたら、コインは戻らない
  if (before && dice.phase() != Dice::Phase::Ready && quest.coins()) purse::add(-quest.coins(), !simulated);
  if (!changed) return;
  if (dice.phase() == Dice::Phase::Done) {
    doneAt = now;
    feedback::play(dice.face() >= quest.need() ? Effect::Good : Effect::Bad);
  } else {
    feedback::play(Effect::Rattle);
  }
}

void start(int world, bool replace) {
  feedback::play(Effect::Start);
  quest.begin(world, replace);
}

void update(const Input& in) {
  const At at = quest.at();
  const bool ready = millis() - shownAt >= kGuardMs;
  if (asking) {
    const bool keep = quest.canSuspend();  // 1場面目ができる前は「続ける」と「やめる」だけ
    if (in.home || in.tapped(kAskRows[0])) asking = false;
    else if (keep && in.tapped(kAskRows[1])) asking = false, quest.suspend();
    else if (in.tapped(kAskRows[2])) asking = false, quest.discard();
    else return;
    feedback::play(Effect::Tap);
    return;
  }
  if (quest.askReplace() >= 0) {
    const int world = quest.askReplace();
    if (in.home || in.tapped(kAskLeft)) quest.cancelReplace(), feedback::play(Effect::Tap);
    else if (in.tapped(kAskRight)) start(world, true);
    return;
  }
  // 転がり始めたら、目が伝わるまで離れられない。振り直しを防ぐため
  const bool rolling = at == At::Rolling && (doneAt || dice.phase() != Dice::Phase::Ready);
  if (in.home && at != At::Title && !rolling) {
    feedback::play(Effect::Tap);
    if (at == At::Ending || at == At::Score) quest.suspend();
    else asking = true;
    return;
  }
  switch (at) {
    case At::Title:
      if (in.tapped(kSoundButton)) {
        sound = (sound + 1) % feedback::kSoundLevels;
        feedback::setLevels(sound, 1);
        feedback::play(Effect::Tap);
      }
      for (int i = 0; ready && i < kWorldCount; ++i)
        if (in.tapped(worldRect(i))) start(i, false);
      if (ready && quest.save() == Quest::Save::Found && in.tapped(kResume)) {
        feedback::play(Effect::Start);
        quest.resume();
      }
      if (ready && in.tapped(kCards)) {
        feedback::play(Effect::Tap);
        inCards = true;
        cardroom::enter();
      }
      break;
    case At::Reading:
      if (!storyDone()) {
        if (ready && in.x >= 0) shownAt = millis() - storyLength * kCharMs - kGuardMs;  // 触れたら全部出す
        break;
      }
      for (int i = 0; i < 3; ++i)
        if (in.tapped(choiceRect(i))) {
          feedback::play(Effect::Tap);
          quest.choose(i);
        }
      break;
    case At::Rolling: updateRolling(in); break;
    case At::Failed:
      if (!ready) break;
      if (quest.canRetry() && in.tapped(kLeft)) {
        feedback::play(Effect::Tap);
        quest.retry();
      } else if (in.tapped(quest.canRetry() ? kRight : kWide)) {
        feedback::play(Effect::Tap);
        quest.suspend();
      }
      break;
    case At::Ending:
      if (!storyDone()) {
        if (ready && in.x >= 0) shownAt = millis() - storyLength * kCharMs - kGuardMs;
      } else if (in.tapped(kWide)) {
        feedback::play(Effect::Tap);
        quest.showScore();
      }
      break;
    case At::Score:
      if (quest.scored() && !judged) {
        judged = true;
        newRecord = !simulated && record::submit(kWorlds[quest.world()].id, quest.score().total);
        feedback::play(newRecord ? Effect::End : Effect::Good);
      }
      if (!ready) break;
      if (!quest.scored() && quest.scoreFault() != Fault::None && quest.scoreFault() != Fault::Gone && in.tapped(kLeft)) {
        feedback::play(Effect::Tap);
        quest.retryScore();
      } else if (in.tapped(quest.scoreFault() == Fault::None ? kWide : kRight)) {
        feedback::play(Effect::Tap);
        quest.suspend();
      }
      break;
    case At::Waiting: break;
  }
}

void drawTitle() {
  static uint32_t lastPower = 0;
  static int battery = -1;
  if (battery < 0 || millis() - lastPower >= 10000) {
    lastPower = millis();
    battery = M5.Power.getBatteryLevel();
  }
  canvas.fillScreen(ui::kBg);
  ui::text(canvas, "どこへ行く?", 10, 20, 24, ui::kWhite, middle_left);
  char buf[48];
  art::coin(canvas, 168, 19, 9);
  snprintf(buf, sizeof(buf), "%d枚", purse::coins());
  ui::text(canvas, buf, 182, 20, 16, ui::kAccent, middle_left);
  ui::button(canvas, kSoundButton, kSoundNames[sound], 16);
  for (int i = 0; i < kWorldCount; ++i) {
    const Rect r = worldRect(i);
    canvas.fillRoundRect(r.x, r.y, r.w, r.h, 8, art::sky(i));
    canvas.drawRoundRect(r.x, r.y, r.w, r.h, 8, art::tint(i));
    art::icon(canvas, i, r.x + r.w / 2, r.y + 22);
    ui::text(canvas, kWorlds[i].name, r.x + r.w / 2, r.y + 51, 16, ui::kWhite);
    if (bests[i] >= 0) snprintf(buf, sizeof(buf), "最高%d点", bests[i]);
    ui::text(canvas, bests[i] >= 0 ? buf : "-", r.x + r.w / 2, r.y + 70, 16, bests[i] >= 0 ? ui::kAccent : ui::kSub);
  }
  ui::button(canvas, kCards, "カードで増やす", 16, 0x6D4900u);
  switch (quest.save()) {
    case Quest::Save::Found: {
      const Page& p = quest.savedPage();
      char label[64];
      snprintf(label, sizeof(label), "続き: %s %d/%d", kWorlds[p.world].name, p.scene, p.total);
      ui::button(canvas, kResume, label, 16, 0x246D49u);
      break;
    }
    case Quest::Save::Checking: ui::text(canvas, "続きを調べています", 98, 221, 16, ui::kSub); break;
    case Quest::Save::Unknown: ui::text(canvas, "中継プログラムに未接続", 98, 221, 16, ui::kSub); break;
    case Quest::Save::None:
      snprintf(buf, sizeof(buf), "下の丸印で中断 電池%d%%", battery);
      ui::text(canvas, buf, 98, 221, 16, ui::kSub);
      break;
  }
}

// 上の帯: 何場面目かと、目的
void drawHeader() {
  const Page& p = quest.page();
  for (int i = 0; i < p.total; ++i) {
    const int x = 12 + i * 11;
    if (i < p.scene) canvas.fillCircle(x, 11, 4, art::tint(quest.world()));
    else canvas.drawCircle(x, 11, 4, ui::kSub);
  }
  // 長い目的は、入るところまでにする
  std::string goal = p.goal;
  while (layout::width(goal) > 26) goal = layout::head(goal, layout::length(goal) - 1);
  ui::text(canvas, goal, 312, 11, 16, ui::kSub, middle_right);
}

void drawStory(int x, int y, int lineHeight) {
  int left = (millis() - shownAt) / kCharMs;
  for (const auto& l : lines) {
    if (left <= 0) break;
    ui::text(canvas, layout::head(l, left), x, y, lineSize, ui::kWhite, top_left);
    left -= layout::length(l);
    y += lineHeight;
  }
}

void drawReading() {
  const Page& p = quest.page();
  canvas.fillScreen(art::sky(quest.world()));
  drawHeader();
  drawStory(6, 25, lineSize == 20 ? 22 : 18);
  if (!storyDone()) return;
  for (int i = 0; i < (int)p.choices.size(); ++i) {
    const Rect r = choiceRect(i);
    const int room = p.need ? 260 : 290;
    const int size = layout::width(p.choices[i]) * 10 <= room ? 20 : 16;
    canvas.fillRoundRect(r.x, r.y, r.w, r.h, 7, ui::kPanel);
    canvas.drawRoundRect(r.x, r.y, r.w, r.h, 7, art::tint(quest.world()));
    ui::text(canvas, p.choices[i], r.x + 10, r.y + r.h / 2 + 1, size, ui::kWhite, middle_left);
    if (p.need) art::die(canvas, r.x + r.w - 20, r.y + r.h / 2, 21, 5, ui::kWhite);
  }
}

void drawRolling() {
  const int need = quest.need();
  const uint32_t now = millis();
  char buf[64];
  canvas.fillScreen(art::sky(quest.world()));
  const std::string chosen = quest.chosen();
  ui::text(canvas, chosen, 160, 20, layout::width(chosen) <= 30 ? 20 : 16, ui::kWhite);
  snprintf(buf, sizeof(buf), "%d以上の目で成功", need);
  ui::text(canvas, buf, 160, 47, 20, ui::kAccent);
  if (doneAt) {
    const bool ok = dice.face() >= need;
    const float pop = now - doneAt < 200 ? 1.25f - (now - doneAt) / 800.0f : 1.0f;
    art::die(canvas, 160, 130, (int)(84 * pop), dice.face(), ui::kWhite);
    ui::text(canvas, ok ? "成功!" : "失敗…", 160, 214, 24, ok ? ui::kGood : ui::kBad);
  } else if (dice.phase() == Dice::Phase::Tumbling) {
    const float a = now * 0.013f;
    art::die(canvas, 160 + (int)(30 * sinf(a * 0.7f)), 134 - (int)(18 * fabsf(sinf(a))), 72, dice.face(), ui::kWhite, a);
  } else {
    const int sway = (int)(6 * sinf(now * 0.012f));
    art::die(canvas, 160 + sway, 103, 62, 6, ui::kWhite, sway * 0.03f + 0.001f);
    ui::text(canvas, "本体を振るか、サイコロに触れて!", 160, 158, 20, ui::kWhite);
    art::coin(canvas, 14, 188, 8);
    snprintf(buf, sizeof(buf), "%d枚ある。使うと成功しやすい", purse::coins());
    ui::text(canvas, buf, 28, 188, 16, ui::kAccent, middle_left);
    for (int i = 0; i <= quest.maxCoins(); ++i) {
      const bool on = quest.coins() == i, can = purse::coins() >= i;
      if (i) snprintf(buf, sizeof(buf), "%d枚: %d以上", i, quest.page().need - i);
      else snprintf(buf, sizeof(buf), "使わない");
      ui::button(canvas, kCoinButtons[i], buf, 16, on ? 0x6D4900u : ui::kPanel, can ? ui::kWhite : 0x6D6D55u);
      if (on) canvas.drawRoundRect(kCoinButtons[i].x, kCoinButtons[i].y, kCoinButtons[i].w, kCoinButtons[i].h, 8, ui::kAccent);
    }
  }
}

void drawWaiting() {
  const uint32_t t = millis() - shownAt;
  const int world = quest.world();
  canvas.fillScreen(art::sky(world));
  // ゆっくり流れる光の粒
  for (int i = 0; i < 14; ++i) {
    const int x = (i * 73 + (int)(t / (30 + i * 3))) % 330 - 5, y = (i * 47) % 236;
    canvas.fillCircle(x, y, 1 + i % 2, i % 3 ? ui::kDim : art::tint(world));
  }
  const std::string chosen = quest.chosen();
  const int roll = quest.order().roll;
  if (chosen.empty()) {
    ui::text(canvas, kWorlds[world].name, 160, 24, 24, ui::kWhite);
  } else {
    ui::text(canvas, chosen, 160, 20, layout::width(chosen) <= 30 ? 20 : 16, ui::kWhite);
    if (roll) {
      const bool ok = roll >= quest.need();
      art::die(canvas, 120, 48, 24, roll, ui::kWhite);
      ui::text(canvas, ok ? "成功" : "失敗", 144, 48, 20, ok ? ui::kGood : ui::kBad, middle_left);
    }
  }
  art::book(canvas, 160, 118, t, art::tint(world));
  const char* status = link_::status();
  const char* message = *status ? status
                        : t < 7000 ? (chosen.empty() ? "物語の始まりを書いています" : "物語の続きを書いています")
                        : t < 15000 ? "もう少し考えています"
                                    : "書き直しているようです";
  ui::text(canvas, message, 160, 190, 20, ui::kWhite);
  for (int i = 0; i < 3; ++i)
    canvas.fillCircle(144 + i * 16, 218, (int)(t / 300) % 4 > i ? 4 : 2, art::tint(world));
}

void drawCentered(const std::string& s, int y, int size, int columns, uint32_t color) {
  for (const auto& l : layout::wrap(s, columns)) {
    ui::text(canvas, l, 160, y, size, color);
    y += size + 4;
  }
}

void drawFailed() {
  const FaultText t = describe(quest.fault());
  canvas.fillScreen(ui::kBg);
  canvas.fillTriangle(160, 14, 134, 58, 186, 58, ui::kAccent);
  canvas.fillRect(158, 28, 5, 15, ui::kBg);
  canvas.fillRect(158, 47, 5, 5, ui::kBg);
  const bool big = layout::width(t.title) <= 26;
  drawCentered(t.title, 88, big ? 24 : 20, big ? 13 : 16, ui::kWhite);
  drawCentered(t.detail, 134, 16, 19, ui::kSub);
  if (quest.canRetry()) {
    ui::button(canvas, kLeft, "もう一度", 24, 0x246D49u);
    ui::button(canvas, kRight, quest.canSuspend() ? "中断する" : "やめる", 24);
  } else {
    ui::button(canvas, kWide, "最初の画面へ", 24, 0x246D49u);
  }
}

void drawEnding() {
  canvas.fillScreen(art::sky(quest.world()));
  ui::text(canvas, quest.page().title, 160, 18, 20, ui::kAccent);
  drawStory(10, 36, lineSize == 20 ? 21 : 18);
  if (!storyDone()) return;
  ui::button(canvas, kWide, "点数を見る", 24);
  // 左右の空きに、振った目を並べる。失敗は暗くする
  const auto& rolls = quest.rolls();
  for (int i = 0; i < (int)rolls.size() && i < 3; ++i)
    art::die(canvas, i == 2 ? 290 : 18 + i * 24, 209, 20, abs(rolls[i]), rolls[i] > 0 ? ui::kWhite : 0x6D6D55u);
}

void drawScore() {
  canvas.fillScreen(art::sky(quest.world()));
  const Score& s = quest.score();
  char buf[40];
  if (!quest.scored()) {
    if (quest.scoreFault() == Fault::None) {
      art::book(canvas, 160, 96, millis() - shownAt, art::tint(quest.world()));
      ui::text(canvas, "採点しています", 160, 160, 20, ui::kWhite);
    } else {
      const FaultText t = describe(quest.scoreFault());
      ui::text(canvas, "採点できませんでした", 160, 60, 24, ui::kWhite);
      drawCentered(t.title, 104, 16, 19, ui::kSub);
      if (quest.scoreFault() != Fault::Gone) ui::button(canvas, kLeft, "もう一度", 24, 0x246D49u);
      ui::button(canvas, kRight, "最初の画面", 24);
      return;
    }
  } else {
    snprintf(buf, sizeof(buf), "%d点", s.total);
    canvas.setFont(&fonts::lgfxJapanGothic_40);
    canvas.setTextColor(ui::kAccent);
    canvas.setTextDatum(middle_center);
    canvas.drawString(buf, 160, 32);
    if (newRecord) ui::text(canvas, "最高得点!", 312, 32, 16, ui::kGood, middle_right);
    ui::text(canvas, "サイコロ", 20, 72, 16, ui::kWhite, middle_left);
    const auto& rolls = quest.rolls();
    for (int i = 0; i < (int)rolls.size() && i < 3; ++i)
      art::die(canvas, 118 + i * 28, 72, 22, abs(rolls[i]), rolls[i] > 0 ? ui::kWhite : 0x6D6D55u);
    snprintf(buf, sizeof(buf), "%d/60", s.dice);
    ui::text(canvas, buf, 300, 72, 20, ui::kWhite, middle_right);
    ui::text(canvas, "選び方", 20, 100, 16, ui::kWhite, middle_left);
    canvas.fillRect(108, 95, 120, 10, ui::kDim);
    canvas.fillRect(108, 95, s.choice * 3, 10, art::tint(quest.world()));
    snprintf(buf, sizeof(buf), "%d/40", s.choice);
    ui::text(canvas, buf, 300, 100, 20, ui::kWhite, middle_right);
    drawCentered(s.comment, 132, 16, 18, ui::kWhite);
  }
  ui::button(canvas, kWide, "最初の画面へ", 24);
}

void draw() {
  switch (quest.at()) {
    case At::Title: drawTitle(); break;
    case At::Waiting: drawWaiting(); break;
    case At::Reading: drawReading(); break;
    case At::Rolling: drawRolling(); break;
    case At::Failed: drawFailed(); break;
    case At::Ending: drawEnding(); break;
    case At::Score: drawScore(); break;
  }
  if (asking) {
    canvas.fillRoundRect(20, 34, 280, 190, 10, ui::kBg);
    canvas.drawRoundRect(20, 34, 280, 190, 10, ui::kSub);
    ui::button(canvas, kAskRows[0], "続ける", 24, 0x246D49u);
    if (quest.canSuspend()) ui::button(canvas, kAskRows[1], "中断する(残す)", 24);
    ui::button(canvas, kAskRows[2], "やめる(消す)", 24, 0x6D2424u);
  } else if (quest.askReplace() >= 0) {
    canvas.fillRoundRect(12, 50, 296, 150, 10, ui::kBg);
    canvas.drawRoundRect(12, 50, 296, 150, 10, ui::kSub);
    ui::text(canvas, "中断した話を消して", 160, 78, 24, ui::kWhite);
    ui::text(canvas, "新しく始めますか?", 160, 108, 24, ui::kWhite);
    ui::button(canvas, kAskLeft, "戻る", 24, 0x246D49u);
    ui::button(canvas, kAskRight, "始める", 24, 0x6D2424u);
  }
}

}  // namespace

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
  M5.Display.setBrightness(128);
  feedback::setLevels(sound, 1);
  canvas.setColorDepth(8);
  const bool ok = canvas.createSprite(320, 240) != nullptr;
  record::begin();
  purse::begin();
  link_::begin();
  onEnter(At::Title);
  Serial.printf("[%lu] ready heap=%u canvas=%d imu=%d\n", millis(), ESP.getFreeHeap(), ok, (int)M5.Imu.getType());
}

void loop() {
  static uint32_t last = millis();
  const uint32_t t = millis();
  slowestFrame = std::max(slowestFrame, t - last);
  last = t;

  M5.update();
  Input in = readInput();
  handleSerial(in);
  if (inCards) {
    if (!cardroom::update(in.x, in.y, in.home, !simulated)) {
      inCards = false;
      onEnter(At::Title);
    }
  } else {
    update(in);
  }
  fakeShake = false;

  Order order;
  while (quest.takeOrder(order)) {
    if (order.id == quest.order().id) orderedAt = millis();
    link_::send(order);
  }
  Fault fault;
  Reply reply;
  if (link_::receive(order, fault, reply)) {
    lastWait = millis() - orderedAt;
    // 話の中身と通信の設定は出さない
    Serial.printf("%s%lu] reply %s scene=%d fault=%d wait=%lu score=%d heap=%u\n",
                  order.kind == Order::Kind::Start || order.kind == Order::Kind::Next ? "[" : "(", millis(), order.path(),
                  reply.page.scene, (int)fault, (unsigned long)lastWait, reply.score.total, ESP.getFreeHeap());
    quest.receive(order, fault, reply);
  }
  if (quest.at() != shown) {
    shown = quest.at();
    asking = asking && shown != At::Title;
    onEnter(shown);
  }
  feedback::update();
  if (inCards) cardroom::draw(canvas);
  else draw();
  canvas.pushSprite(0, 0);
  if (dumpRequested) {
    dumpRequested = false;
    dump();
  }
  M5.delay(1);
}

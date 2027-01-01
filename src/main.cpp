// 画面と操作。物語は中継プログラム(relay/)が作り、進行は lib/Adventure が持つ。
#include <M5Unified.h>

#include <algorithm>

#include "Art.h"
#include "Dice.h"
#include "Feedback.h"
#include "Layout.h"
#include "Link.h"
#include "Quest.h"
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
bool asking = false;        // 「やめますか」を出している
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
constexpr Rect kDieArea = {90, 84, 140, 130};
constexpr Rect kAskLeft = {24, 140, 132, 46};
constexpr Rect kAskRight = {164, 140, 132, 46};

Rect worldRect(int i) { return {6 + i % 3 * 104, 40 + i / 3 * 98, 100, 94}; }
Rect choiceRect(int i) { return {6, 139 + i * 34, 308, 31}; }

struct Input {
  int x = -1, y = -1;  // 触れ始めた場所
  bool home = false;   // 画面の下の中央の丸印
  float g = 1;         // 加速度の大きさ
  bool tapped(const Rect& r) const { return x >= 0 && r.has(x, y); }
};

bool dumpRequested = false, fakeShake = false;

// 開発用。「t160,120」で触れる、「r」で振る、「h」で丸印、「s」で画面の画素、「i」で状態、「f9」で次の返事を失敗にする(仮の物語だけ)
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
    int x, y;
    if (sscanf(buf, "t%d,%d", &x, &y) == 2) in.x = x, in.y = y;
    if (buf[0] == 'h') in.home = true;
    if (buf[0] == 'r') fakeShake = true;
    if (buf[0] == 's') dumpRequested = true;
#ifdef DEMO
    if (sscanf(buf, "f%d", &x) == 1) link_::failOnce((Fault)x);
#endif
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
      feedback::play(Effect::End);
      break;
    case At::Title: link_::hello(); break;
  }
}

void updateRolling(const Input& in) {
  const uint32_t now = millis();
  if (doneAt) {
    if (now - doneAt >= kShowRollMs) quest.settle(dice.face());
    return;
  }
  if (fakeShake || in.tapped(kDieArea)) dice.poke(now);
  if (!dice.update(in.g, now)) return;
  if (dice.phase() == Dice::Phase::Done) {
    doneAt = now;
    feedback::play(dice.face() >= quest.page().need ? Effect::Good : Effect::Bad);
  } else {
    feedback::play(Effect::Rattle);
  }
}

void update(const Input& in) {
  const At at = quest.at();
  const bool ready = millis() - shownAt >= kGuardMs;
  if (asking) {
    if (in.home || in.tapped(kAskLeft)) asking = false;
    else if (in.tapped(kAskRight)) asking = false, quest.quit();
    else return;
    feedback::play(Effect::Tap);
    return;
  }
  if (in.home && at != At::Title) {
    feedback::play(Effect::Tap);
    if (at == At::Failed || at == At::Ending) quest.quit();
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
        if (in.tapped(worldRect(i))) {
          feedback::play(Effect::Start);
          quest.begin(i);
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
        quest.quit();
      }
      break;
    case At::Ending:
      if (!storyDone()) {
        if (ready && in.x >= 0) shownAt = millis() - storyLength * kCharMs - kGuardMs;
      } else if (in.tapped(kWide)) {
        feedback::play(Effect::Tap);
        quest.quit();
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
  char buf[12];
  snprintf(buf, sizeof(buf), "電池%d%%", battery);
  ui::text(canvas, buf, 224, 20, 16, ui::kSub, middle_right);
  ui::button(canvas, kSoundButton, kSoundNames[sound], 16);
  for (int i = 0; i < kWorldCount; ++i) {
    const Rect r = worldRect(i);
    canvas.fillRoundRect(r.x, r.y, r.w, r.h, 8, art::sky(i));
    canvas.drawRoundRect(r.x, r.y, r.w, r.h, 8, art::tint(i));
    art::icon(canvas, i, r.x + r.w / 2, r.y + 34);
    ui::text(canvas, kWorlds[i].name, r.x + r.w / 2, r.y + 76, 16, ui::kWhite);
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
  const int need = quest.page().need;
  const uint32_t now = millis();
  char buf[40];
  canvas.fillScreen(art::sky(quest.world()));
  const std::string chosen = quest.chosen();
  ui::text(canvas, chosen, 160, 20, layout::width(chosen) <= 30 ? 20 : 16, ui::kWhite);
  snprintf(buf, sizeof(buf), "%d以上の目で成功", need);
  ui::text(canvas, buf, 160, 50, 20, ui::kAccent);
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
    art::die(canvas, 160 + sway, 128, 72, 6, ui::kWhite, sway * 0.03f + 0.001f);
    ui::text(canvas, "本体を振って!", 160, 192, 24, ui::kWhite);
    ui::text(canvas, "サイコロに触れてもOK", 160, 222, 16, ui::kSub);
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
      const bool ok = roll >= quest.page().need;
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
    ui::button(canvas, kRight, "やめる", 24);
  } else {
    ui::button(canvas, kWide, "最初から", 24, 0x246D49u);
  }
}

void drawEnding() {
  canvas.fillScreen(art::sky(quest.world()));
  ui::text(canvas, quest.page().title, 160, 18, 20, ui::kAccent);
  drawStory(10, 36, lineSize == 20 ? 21 : 18);
  if (!storyDone()) return;
  ui::button(canvas, kWide, "ほかの冒険へ", 24);
  // 左右の空きに、振った目を並べる。失敗は暗くする
  const auto& rolls = quest.rolls();
  for (int i = 0; i < (int)rolls.size() && i < 3; ++i)
    art::die(canvas, i == 2 ? 290 : 18 + i * 24, 209, 20, abs(rolls[i]), rolls[i] > 0 ? ui::kWhite : 0x6D6D55u);
}

void draw() {
  switch (quest.at()) {
    case At::Title: drawTitle(); break;
    case At::Waiting: drawWaiting(); break;
    case At::Reading: drawReading(); break;
    case At::Rolling: drawRolling(); break;
    case At::Failed: drawFailed(); break;
    case At::Ending: drawEnding(); break;
  }
  if (asking) {
    canvas.fillRoundRect(12, 70, 296, 130, 10, ui::kBg);
    canvas.drawRoundRect(12, 70, 296, 130, 10, ui::kSub);
    ui::text(canvas, "冒険をやめますか?", 160, 106, 24, ui::kWhite);
    ui::button(canvas, kAskLeft, "続ける", 24, 0x246D49u);
    ui::button(canvas, kAskRight, "やめる", 24);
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
  link_::begin();
  link_::hello();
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
  update(in);
  fakeShake = false;

  Order order;
  if (quest.takeOrder(order)) {
    orderedAt = millis();
    link_::send(order);
  }
  int id;
  Fault fault;
  Page page;
  if (link_::receive(id, fault, page)) {
    lastWait = millis() - orderedAt;
    // 話の中身と通信の設定は出さない
    Serial.printf("[%lu] reply scene=%d fault=%d wait=%lu heap=%u\n", millis(), page.scene, (int)fault,
                  (unsigned long)lastWait, ESP.getFreeHeap());
    quest.receive(id, fault, page);
  }
  if (quest.at() != shown) {
    shown = quest.at();
    asking = asking && shown != At::Title;
    onEnter(shown);
  }
  feedback::update();
  draw();
  canvas.pushSprite(0, 0);
  if (dumpRequested) {
    dumpRequested = false;
    dump();
  }
  M5.delay(1);
}

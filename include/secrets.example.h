// 見本。secrets.h という名前で写し、自分の値に直す(tools/setup.py が写しと合言葉を作る)。
// secrets.h はGitに入れない。書き込んだCore2の中には残るので、人に渡す前に消すこと。
#pragma once

#define WIFI_SSID "ここにWi-Fiの名前"      // 2.4GHzのもの
#define WIFI_PASS "ここにWi-Fiのパスワード"
#define RELAY_HOST "ここに中継プログラムのPCの名前.local"  // またはIPアドレス
#define RELAY_IP ""  // 先に試すIPアドレス。空なら名前で探す
#define RELAY_PORT 8765
#define RELAY_KEY "relay/config.json の key と同じ合言葉"

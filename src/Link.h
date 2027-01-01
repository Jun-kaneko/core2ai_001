#pragma once
#include "Quest.h"

// 中継プログラムとのやりとり。別のタスクで動くので、呼んでも画面は止まらない。
namespace link_ {

void begin();
void hello();                   // つながるかを試し、モデルを先に読み込ませる
void send(const Order& order);
bool receive(int& orderId, Fault& fault, Page& page);  // 返事が届いていれば true
const char* status();           // 今していること(画面の下に出す)

}  // namespace link_

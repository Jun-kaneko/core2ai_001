#pragma once
#include <string>
#include <vector>

// 日本語の折り返し。画面に触れないのでPCでテストできる。
namespace layout {

// UTF-8の1文字の長さ(バイト)
size_t charBytes(const std::string& s, size_t i);
// 幅。全角を2、半角を1と数える
int width(const std::string& s);
// 1行に全角 columns 文字で折り返す。「。」などが行の頭に来ないようにする
std::vector<std::string> wrap(const std::string& s, int columns);
// 先頭から n 文字
std::string head(const std::string& s, int n);
int length(const std::string& s);

}  // namespace layout

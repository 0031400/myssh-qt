#pragma once

namespace UnicodeWidth {

// 终端显示宽度：0（组合/控制）、1 或 2（东亚宽字符）。
int runeWidth(int rune);

} // namespace UnicodeWidth

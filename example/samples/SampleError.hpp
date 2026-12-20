#pragma once

#include <cstdlib>

namespace samples
{
/// @brief ホストでは診断を渡し、例外を使わない環境では不正な描画を停止する。
template <class Error>
[[noreturn]] inline void Fail(const char* message)
{
#if defined(__cpp_exceptions)
  throw Error(message);
#else
  (void)message;
  std::abort();
#endif
}
}  // namespace samples

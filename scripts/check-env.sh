#!/usr/bin/env bash
set -euo pipefail

readonly COMPILER="${CXX:-c++}"
readonly REQUIRED_COMMANDS=(
  "${COMPILER}"
  cmake
  ninja
  clangd-22
  clang-format-22
  clang-tidy-22
)

for command_name in "${REQUIRED_COMMANDS[@]}"; do
  if ! command -v "${command_name}" >/dev/null 2>&1; then
    echo "エラー: ${command_name}が見つかりません。" >&2
    exit 1
  fi
done

echo "C++ compiler:"
"${COMPILER}" --version | head -n 1

echo "CMake:"
cmake --version | head -n 1

echo "Ninja:"
ninja --version

echo "clangd:"
clangd-22 --version | head -n 1

echo "clang-format:"
clang-format-22 --version

echo "clang-tidy:"
clang-tidy-22 --version

if [[ "${1:-}" != "--tools-only" ]]; then
  # 静的リフレクションとstd::expectedが利用できることを確認する。
  printf '%s\n' \
    '#include <meta>' \
    '#include <expected>' \
    'static_assert(std::meta::is_type(^^int));' \
    'int main() { std::expected<void, int> result; return result ? 0 : 1; }' \
    | "${COMPILER}" -std=c++26 -freflection -x c++ -fsyntax-only -
fi

echo "開発環境の確認に成功しました。"

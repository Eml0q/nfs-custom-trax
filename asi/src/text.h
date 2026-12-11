#pragma once
#include <string>

namespace nmp::text {
std::string toUtf8(const std::wstring& w);
// Para los textos que dibuja el juego (fuentes de 2004): Windows-1252, '?' si no se puede.
std::string toGameText(const std::wstring& w);
}  // namespace nmp::text

#pragma once
#include <cstdint>
#include <string>
#include <windows.h>

inline std::string utf8(const std::wstring &w)
{
    std::string s(size_t(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr)), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr);
    return s;
}
// Höchstens so viele Byte, ohne einen Buchstaben zu zerteilen
inline std::string gekappt(std::string s, size_t n)
{
    if (s.size() <= n) return s;
    while (n && (uint8_t(s[n]) & 0xC0) == 0x80) n--;
    return s.substr(0, n);
}

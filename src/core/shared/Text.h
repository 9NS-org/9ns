#pragma once
#include <string>
#ifdef _WIN32
std::wstring widen(const std::string& text);
std::string narrow(const std::wstring& text);
#else
inline std::wstring widen(const std::string& text) {
    return std::wstring(text.begin(), text.end());
}
inline std::string narrow(const std::wstring& text) {
    return std::string(text.begin(), text.end());
}
#endif
inline std::string narrow(const std::string& text) {
    return text;
}

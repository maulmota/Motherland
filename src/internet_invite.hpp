#pragma once
#include <string>
#include <string_view>

namespace ml {
inline constexpr std::string_view InternetPrefix = "Motherland ML1-";
inline constexpr std::size_t InternetTokenLength = 76;

inline constexpr bool internetAvailable() {
#ifdef ML_INTERNET
    return true;
#else
    return false;
#endif
}

inline constexpr std::string_view trimInternetInvite(std::string_view s) {
    constexpr std::string_view space = " \r\n\t";
    const auto start = s.find_first_not_of(space);
    if (start == s.npos) return {};
    return s.substr(start, s.find_last_not_of(space) - start + 1);
}

// Syntax only. The bridge checks the relay index, endpoint identity and
// invitation secret. Never treat the clipboard as a URL or destination host.
inline constexpr bool validInternetInvite(std::string_view s) {
    s = trimInternetInvite(s);
    if (!s.starts_with(InternetPrefix) || s.size() != InternetPrefix.size() + InternetTokenLength)
        return false;
    for (char ch : s.substr(InternetPrefix.size())) {
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9') || ch == '-' || ch == '_') continue;
        return false;
    }
    return true;
}
inline std::string cleanInternetInvite(std::string_view s) {
    return validInternetInvite(s) ? std::string(trimInternetInvite(s)) : std::string{};
}
} // namespace ml

#pragma once

#include <string>

namespace segah {

// Folds a string for case/spacing/Arabic-vs-Persian-insensitive search.
inline std::wstring NormalizeSearchText(const std::wstring& text) {
    std::wstring out;
    for (wchar_t c : text) {
        if (c == L' ' || c == L'\u200C') continue;
        if (c == L'ي') c = L'ی';
        if (c == L'ك') c = L'ک';
        if (c == L'آ') c = L'ا';
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
        out.push_back(c);
    }
    return out;
}

}

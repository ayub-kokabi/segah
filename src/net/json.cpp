#include "json.hpp"

#include <algorithm>

namespace segah {
namespace {

bool DecodeUtf8(std::string_view text, size_t& index, uint32_t& codePoint) {
    if (index >= text.size()) {
        return false;
    }
    const uint32_t first = static_cast<uint32_t>(static_cast<unsigned char>(text[index]));
    if (first < 0x80U) {
        codePoint = first;
        ++index;
        return true;
    }

    int extra = 0;
    uint32_t value = 0;
    if ((first & 0xE0U) == 0xC0U) {
        extra = 1;
        value = first & 0x1FU;
    } else if ((first & 0xF0U) == 0xE0U) {
        extra = 2;
        value = first & 0x0FU;
    } else if ((first & 0xF8U) == 0xF0U) {
        extra = 3;
        value = first & 0x07U;
    } else {
        return false;
    }
    if (index + static_cast<size_t>(extra) >= text.size()) {
        return false;
    }
    for (int i = 1; i <= extra; ++i) {
        const uint32_t next =
            static_cast<uint32_t>(static_cast<unsigned char>(text[index + static_cast<size_t>(i)]));
        if ((next & 0xC0U) != 0x80U) {
            return false;
        }
        value = (value << 6U) | (next & 0x3FU);
    }
    index += static_cast<size_t>(extra) + 1;
    codePoint = value;
    return true;
}

void AppendCodePoint(std::wstring& out, uint32_t codePoint) {
    if (codePoint <= 0xFFFF) {
        out.push_back(static_cast<wchar_t>(codePoint));
        return;
    }
    codePoint -= 0x10000U;
    out.push_back(static_cast<wchar_t>(0xD800U + (codePoint >> 10U)));
    out.push_back(static_cast<wchar_t>(0xDC00U + (codePoint & 0x3FFU)));
}

}

const JsonValue* JsonValue::Find(const wchar_t* key) const {
    const std::wstring_view wanted(key);
    for (const auto& entry : object) {
        if (entry.first.size() == wanted.size() &&
            std::equal(wanted.begin(), wanted.end(), entry.first.begin())) {
            return &entry.second;
        }
    }
    return nullptr;
}

bool JsonReader::Read(JsonValue& value) {
    SkipSpace();
    if (!ReadValue(value, 0)) {
        return false;
    }
    SkipSpace();
    return index_ >= text_.size();
}

void JsonReader::SkipSpace() {
    while (index_ < text_.size()) {
        const char character = text_[index_];
        if (character != ' ' && character != '\t' && character != '\r' && character != '\n') {
            break;
        }
        ++index_;
    }
}

bool JsonReader::ReadValue(JsonValue& value, int depth) {
    if (depth > 8 || index_ >= text_.size()) {
        return false;
    }
    switch (text_[index_]) {
        case '{':
            return ReadObject(value, depth);
        case '[':
            return ReadArray(value, depth);
        case '"':
            value.kind = JsonValue::Kind::String;
            return ReadString(value.string);
        case 't':
            return ReadKeyword("true", JsonValue::Kind::Boolean, true, value);
        case 'f':
            return ReadKeyword("false", JsonValue::Kind::Boolean, false, value);
        case 'n':
            return ReadKeyword("null", JsonValue::Kind::Null, false, value);
        default:
            return ReadNumber(value);
    }
}

bool JsonReader::ReadKeyword(const char* keyword, JsonValue::Kind kind, bool boolean,
                             JsonValue& value) {
    const std::string_view text(keyword);
    if (text_.size() - index_ < text.size() ||
        text_.compare(index_, text.size(), text) != 0) {
        return false;
    }
    index_ += text.size();
    value.kind = kind;
    value.boolean = boolean;
    return true;
}

bool JsonReader::ReadNumber(JsonValue& value) {
    const bool negative = text_[index_] == '-';
    if (negative) {
        ++index_;
    }
    const size_t digitStart = index_;
    long long number = 0;
    while (index_ < text_.size() && text_[index_] >= '0' && text_[index_] <= '9') {
        number = (number * 10) + (text_[index_] - '0');
        if (number > 1000000000000000LL) {
            return false;
        }
        ++index_;
    }
    if (index_ == digitStart) {
        return false;
    }

    if (index_ < text_.size() && text_[index_] == '.') {
        ++index_;
        const size_t fractionStart = index_;
        while (index_ < text_.size() && text_[index_] >= '0' && text_[index_] <= '9') {
            ++index_;
        }
        if (index_ == fractionStart) {
            return false;
        }
    }
    if (index_ < text_.size() && (text_[index_] == 'e' || text_[index_] == 'E')) {
        ++index_;
        if (index_ < text_.size() && (text_[index_] == '+' || text_[index_] == '-')) {
            ++index_;
        }
        const size_t exponentStart = index_;
        while (index_ < text_.size() && text_[index_] >= '0' && text_[index_] <= '9') {
            ++index_;
        }
        if (index_ == exponentStart) {
            return false;
        }
    }
    value.kind = JsonValue::Kind::Number;
    value.number = negative ? -number : number;
    return true;
}

bool JsonReader::ReadHex4(uint32_t& value) {
    if (text_.size() - index_ < 4) {
        return false;
    }
    uint32_t result = 0;
    for (int i = 0; i < 4; ++i) {
        const char digit = text_[index_++];
        int nibble = 0;
        if (digit >= '0' && digit <= '9') {
            nibble = digit - '0';
        } else if (digit >= 'a' && digit <= 'f') {
            nibble = digit - 'a' + 10;
        } else if (digit >= 'A' && digit <= 'F') {
            nibble = digit - 'A' + 10;
        } else {
            return false;
        }
        result = (result * 16) + static_cast<uint32_t>(nibble);
    }
    value = result;
    return true;
}

bool JsonReader::ReadString(std::wstring& out) {
    if (index_ >= text_.size() || text_[index_] != '"') {
        return false;
    }
    ++index_;
    out.clear();
    while (index_ < text_.size()) {
        const unsigned char byte = static_cast<unsigned char>(text_[index_]);
        if (byte == '"') {
            ++index_;
            return true;
        }
        if (byte == '\\') {
            ++index_;
            if (index_ >= text_.size()) {
                return false;
            }
            const char escape = text_[index_++];
            switch (escape) {
                case '"':
                    out.push_back(L'"');
                    break;
                case '\\':
                    out.push_back(L'\\');
                    break;
                case '/':
                    out.push_back(L'/');
                    break;
                case 'b':
                    out.push_back(L'\b');
                    break;
                case 'f':
                    out.push_back(L'\f');
                    break;
                case 'n':
                    out.push_back(L'\n');
                    break;
                case 'r':
                    out.push_back(L'\r');
                    break;
                case 't':
                    out.push_back(L'\t');
                    break;
                case 'u': {
                    uint32_t codePoint = 0;
                    if (!ReadHex4(codePoint)) {
                        return false;
                    }
                    if (codePoint >= 0xD800 && codePoint <= 0xDBFF &&
                        text_.size() - index_ >= 2 && text_[index_] == '\\' &&
                        text_[index_ + 1] == 'u') {
                        index_ += 2;
                        uint32_t low = 0;
                        if (!ReadHex4(low)) {
                            return false;
                        }
                        if (low >= 0xDC00 && low <= 0xDFFF) {
                            codePoint =
                                0x10000U + ((codePoint - 0xD800U) << 10U) + (low - 0xDC00U);
                        }
                    }
                    AppendCodePoint(out, codePoint);
                    break;
                }
                default:
                    return false;
            }
            continue;
        }
        if (byte < 0x20) {
            return false;
        }
        uint32_t codePoint = 0;
        if (!DecodeUtf8(text_, index_, codePoint)) {
            return false;
        }
        AppendCodePoint(out, codePoint);
    }
    return false;
}

bool JsonReader::ReadArray(JsonValue& value, int depth) {
    ++index_;
    value.kind = JsonValue::Kind::Array;
    value.array.clear();
    SkipSpace();
    if (index_ < text_.size() && text_[index_] == ']') {
        ++index_;
        return true;
    }
    for (;;) {
        SkipSpace();
        JsonValue child;
        if (!ReadValue(child, depth + 1)) {
            return false;
        }
        value.array.push_back(std::move(child));
        SkipSpace();
        if (index_ >= text_.size()) {
            return false;
        }
        if (text_[index_] == ',') {
            ++index_;
            continue;
        }
        if (text_[index_] == ']') {
            ++index_;
            return true;
        }
        return false;
    }
}

bool JsonReader::ReadObject(JsonValue& value, int depth) {
    ++index_;
    value.kind = JsonValue::Kind::Object;
    value.object.clear();
    SkipSpace();
    if (index_ < text_.size() && text_[index_] == '}') {
        ++index_;
        return true;
    }
    for (;;) {
        SkipSpace();
        std::wstring key;
        if (!ReadString(key)) {
            return false;
        }
        SkipSpace();
        if (index_ >= text_.size() || text_[index_] != ':') {
            return false;
        }
        ++index_;
        SkipSpace();
        JsonValue child;
        if (!ReadValue(child, depth + 1)) {
            return false;
        }
        value.object.emplace_back(std::move(key), std::move(child));
        SkipSpace();
        if (index_ >= text_.size()) {
            return false;
        }
        if (text_[index_] == ',') {
            ++index_;
            continue;
        }
        if (text_[index_] == '}') {
            ++index_;
            return true;
        }
        return false;
    }
}

}

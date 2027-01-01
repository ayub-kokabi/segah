#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace segah {

struct JsonValue {
    enum class Kind : std::uint8_t { Null, Boolean, Number, String, Array, Object };

    Kind kind = Kind::Null;
    bool boolean = false;
    long long number = 0;
    std::wstring string;
    std::vector<JsonValue> array;
    std::vector<std::pair<std::wstring, JsonValue>> object;

    const JsonValue* Find(const wchar_t* key) const;
};

class JsonReader {
public:
    explicit JsonReader(std::string_view text) : text_(text) {}

    bool Read(JsonValue& value);

private:
    void SkipSpace();
    bool ReadValue(JsonValue& value, int depth);
    bool ReadKeyword(const char* keyword, JsonValue::Kind kind, bool boolean, JsonValue& value);
    bool ReadNumber(JsonValue& value);
    bool ReadHex4(uint32_t& value);
    bool ReadString(std::wstring& out);
    bool ReadArray(JsonValue& value, int depth);
    bool ReadObject(JsonValue& value, int depth);

    std::string_view text_;
    size_t index_ = 0;
};

}

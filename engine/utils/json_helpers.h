#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <nlohmann/json.hpp>

namespace spark::utils {

using Json = nlohmann::json;

class JsonReader
{
public:
    // Parses a JSON document with // and /* */ comments enabled.
    static bool Parse(std::string_view text, Json& outDocument, std::string& outError);

    // Strict readers: strings, floats, booleans and negative integers are rejected.
    static bool ReadUint32(const Json& value, uint32_t& out);
    static bool ReadUint64(const Json& value, uint64_t& out);
    static bool ReadNonEmptyString(const Json& value, std::string& out);
};

}  // namespace spark::utils

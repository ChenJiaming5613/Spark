#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <nlohmann/json.hpp>

namespace spark::utils {

using Json = nlohmann::json;

// Parses a JSON document with // and /* */ comments enabled.
bool Parse(std::string_view text, Json& outDocument, std::string& outError);

// Strict readers: strings, floats, booleans and negative integers are rejected.
bool ReadUint32(const Json& value, uint32_t& out);
bool ReadUint64(const Json& value, uint64_t& out);
bool ReadNonEmptyString(const Json& value, std::string& out);

}  // namespace spark::utils

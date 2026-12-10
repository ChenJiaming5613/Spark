#include "json_helpers.h"
#include <limits>
#include <utility>

namespace spark::utils {

bool JsonReader::Parse(std::string_view text, Json& outDocument, std::string& outError)
{
    try
    {
        // The last argument enables // and /* */ comments.
        outDocument = Json::parse(text.begin(), text.end(), nullptr, true, true);
    }
    catch(const Json::exception& error)
    {
        outError = std::string("invalid JSON: ") + error.what();
        return false;
    }
    return true;
}

bool JsonReader::ReadUint32(const Json& value, uint32_t& out)
{
    if(value.is_number_unsigned())
    {
        const auto number = value.get<uint64_t>();
        if(number > std::numeric_limits<uint32_t>::max())
            return false;
        out = static_cast<uint32_t>(number);
        return true;
    }
    if(value.is_number_integer())
    {
        const auto number = value.get<int64_t>();
        if(number < 0)
            return false;
        out = static_cast<uint32_t>(number);
        return true;
    }
    return false;
}

bool JsonReader::ReadUint64(const Json& value, uint64_t& out)
{
    if(value.is_number_unsigned())
    {
        out = value.get<uint64_t>();
        return true;
    }
    if(value.is_number_integer())
    {
        const auto number = value.get<int64_t>();
        if(number < 0)
            return false;
        out = static_cast<uint64_t>(number);
        return true;
    }
    return false;
}

bool JsonReader::ReadNonEmptyString(const Json& value, std::string& out)
{
    if(!value.is_string())
        return false;
    std::string text = value.get<std::string>();
    if(text.empty())
        return false;
    out = std::move(text);
    return true;
}

}  // namespace spark::utils

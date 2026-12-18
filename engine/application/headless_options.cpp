#include "headless_options.h"

#include <charconv>
#include <string_view>
#include <utility>

namespace spark::application {

bool ParseHeadlessOptions(int argc, char** argv, HeadlessOptions& out, std::string& error)
{
    HeadlessOptions options;
    const auto      fail = [&](std::string message) {
        error = std::move(message);
        return false;
    };
    for(int i = 1; i < argc; ++i)
    {
        const std::string_view key(argv[i]);
        if(key == "--ui")
        {
            if(options.enableUi)
                return fail("Duplicate --ui");
            options.enableUi = true;
            continue;
        }
        if(key != "--capture-frame" && key != "--width" && key != "--height" && key != "--output")
            return fail("Unknown argument: " + std::string(key));
        if(++i == argc || !*argv[i] || std::string_view(argv[i]).starts_with("--"))
            return fail("Missing value for " + std::string(key));

        const std::string_view value(argv[i]);
        if(key == "--output")
        {
            if(!options.output.empty())
                return fail("Duplicate --output");
            options.output = argv[i];
            continue;
        }

        const auto parse = [&](auto& number) {
            if(number != 0)
                return fail("Duplicate " + std::string(key));
            const auto end       = value.data() + value.size();
            const auto [ptr, ec] = std::from_chars(value.data(), end, number);
            if(ec != std::errc{} || ptr != end || number == 0)
                return fail("Expected a positive integer for " + std::string(key));
            return true;
        };
        if((key == "--width" && !parse(options.width)) || (key == "--height" && !parse(options.height))
           || (key == "--capture-frame" && !parse(options.captureFrame)))
            return false;
    }
    if(!options.captureFrame || options.output.empty())
        return fail("Both --capture-frame and --output are required");
    out = std::move(options);
    error.clear();
    return true;
}

}  // namespace spark::application

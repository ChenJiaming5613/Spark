#pragma once

#include <cstddef>
#include <cstdint>
#include <imgui.h>
#include <memory>
#include <string>
#include <vector>

#include "base/log.h"
#include "editor/widgets/widget.h"

namespace spark::editor {

// Captures SPARK_LOG_* messages via a thread-safe ring buffer sink and displays them in ImGui.
// Automatically attaches to the default Spark logger on construction and detaches on destruction.
class ConsoleWidget final : public Widget
{
public:
    struct Entry
    {
        spdlog::level::level_enum level = spdlog::level::info;
        std::string               text;
    };

    explicit ConsoleWidget(std::string title = "Console", size_t maxEntries = 1024);
    ~ConsoleWidget() override;

    void Clear();
    void SetAutoScroll(bool enabled) { m_autoScroll = enabled; }
    void SetMinLevel(spdlog::level::level_enum level) { m_minLevel = level; }

    [[nodiscard]] size_t GetEntryCount() const;

    void DrawContent() override;

private:
    class Sink;

    std::shared_ptr<Sink>     m_sink;
    std::vector<Entry>        m_cachedEntries;
    uint64_t                  m_cachedVersion = 0;
    spdlog::level::level_enum m_minLevel      = spdlog::level::trace;
    bool                      m_autoScroll    = true;
    bool                      m_scrollToEnd   = false;
    ImGuiTextFilter           m_filter;
};

}  // namespace spark::editor

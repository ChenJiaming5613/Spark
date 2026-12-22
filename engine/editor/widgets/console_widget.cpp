#include "editor/widgets/console_widget.h"

#include <algorithm>
#include <array>
#include <deque>
#include <mutex>
#include <spdlog/sinks/base_sink.h>
#include <utility>

namespace spark::editor {
namespace {

constexpr std::array<const char*, 6> kLevelNames{"Trace", "Debug", "Info", "Warn", "Error", "Critical"};

ImVec4 ColorForLevel(spdlog::level::level_enum level)
{
    switch(level)
    {
        case spdlog::level::trace:
            return ImVec4(0.60F, 0.60F, 0.60F, 1.0F);
        case spdlog::level::debug:
            return ImVec4(0.45F, 0.80F, 1.00F, 1.0F);
        case spdlog::level::info:
            return ImVec4(0.92F, 0.92F, 0.92F, 1.0F);
        case spdlog::level::warn:
            return ImVec4(1.00F, 0.84F, 0.30F, 1.0F);
        case spdlog::level::err:
            return ImVec4(1.00F, 0.42F, 0.42F, 1.0F);
        case spdlog::level::critical:
            return ImVec4(1.00F, 0.25F, 0.60F, 1.0F);
        default:
            return ImVec4(0.92F, 0.92F, 0.92F, 1.0F);
    }
}

int LevelToIndex(spdlog::level::level_enum level)
{
    const int idx = static_cast<int>(level);
    return std::clamp(idx, 0, static_cast<int>(kLevelNames.size()) - 1);
}

}  // namespace

class ConsoleWidget::Sink final : public spdlog::sinks::base_sink<std::mutex>
{
public:
    explicit Sink(size_t maxEntries)
        : m_maxEntries(maxEntries > 0 ? maxEntries : 1)
    {
        set_pattern("[%H:%M:%S.%e] [%l] %v");
    }

    void Clear()
    {
        std::scoped_lock lock(mutex_);
        m_entries.clear();
        ++m_version;
    }

    [[nodiscard]] size_t GetEntryCount()
    {
        std::scoped_lock lock(mutex_);
        return m_entries.size();
    }

    bool SyncEntries(std::vector<Entry>& out, uint64_t& inOutVersion)
    {
        std::scoped_lock lock(mutex_);
        if(inOutVersion == m_version)
            return false;
        out.assign(m_entries.begin(), m_entries.end());
        inOutVersion = m_version;
        return true;
    }

protected:
    void sink_it_(const spdlog::details::log_msg& msg) override
    {
        spdlog::memory_buf_t formatted;
        formatter_->format(msg, formatted);
        std::string text(formatted.data(), formatted.size());
        while(!text.empty() && (text.back() == '\n' || text.back() == '\r'))
            text.pop_back();

        if(m_entries.size() >= m_maxEntries)
            m_entries.pop_front();
        m_entries.push_back(Entry{.level = msg.level, .text = std::move(text)});
        ++m_version;
    }

    void flush_() override {}

private:
    size_t            m_maxEntries;
    std::deque<Entry> m_entries;
    uint64_t          m_version = 0;
};

ConsoleWidget::ConsoleWidget(std::string title, size_t maxEntries)
    : Widget(std::move(title))
    , m_sink(std::make_shared<Sink>(maxEntries))
{
    SetWindowConfig({.defaultSize = {520.F, 240.F}});
    AddLogSink(m_sink);
}

ConsoleWidget::~ConsoleWidget()
{
    RemoveLogSink(m_sink);
}

void ConsoleWidget::Clear()
{
    m_sink->Clear();
    m_cachedEntries.clear();
    m_cachedVersion = 0;
}

size_t ConsoleWidget::GetEntryCount() const
{
    return m_sink->GetEntryCount();
}

void ConsoleWidget::DrawContent()
{
    if(m_sink->SyncEntries(m_cachedEntries, m_cachedVersion) && m_autoScroll)
        m_scrollToEnd = true;

    if(ImGui::Button("Clear"))
        Clear();
    ImGui::SameLine();
    ImGui::Checkbox("Auto-scroll", &m_autoScroll);
    ImGui::SameLine();

    ImGui::SetNextItemWidth(95.F);
    int levelIdx = LevelToIndex(m_minLevel);
    if(ImGui::Combo("##MinLevel", &levelIdx, kLevelNames.data(), static_cast<int>(kLevelNames.size())))
        m_minLevel = static_cast<spdlog::level::level_enum>(levelIdx);

    ImGui::SameLine();
    m_filter.Draw("Filter", -1.0F);
    ImGui::Separator();

    std::vector<size_t> visibleIndices;
    visibleIndices.reserve(m_cachedEntries.size());
    for(size_t i = 0; i < m_cachedEntries.size(); ++i)
    {
        const auto& entry = m_cachedEntries[i];
        if(entry.level < m_minLevel)
            continue;
        if(m_filter.IsActive() && !m_filter.PassFilter(entry.text.c_str()))
            continue;
        visibleIndices.push_back(i);
    }

    if(ImGui::BeginChild("##ConsoleScroll", ImVec2(0.F, 0.F), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
    {
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(visibleIndices.size()));
        while(clipper.Step())
        {
            for(int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
            {
                const auto& entry = m_cachedEntries[visibleIndices[static_cast<size_t>(row)]];
                ImGui::PushStyleColor(ImGuiCol_Text, ColorForLevel(entry.level));
                ImGui::TextUnformatted(entry.text.c_str());
                ImGui::PopStyleColor();
            }
        }
        if(m_scrollToEnd || (m_autoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY()))
        {
            ImGui::SetScrollHereY(1.0F);
            m_scrollToEnd = false;
        }
    }
    ImGui::EndChild();
}

}  // namespace spark::editor

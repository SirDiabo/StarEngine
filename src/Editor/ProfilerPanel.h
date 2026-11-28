#pragma once
#include "UITheme.h"
#include "Core/Panel.h"
#include "Core/Profiler.h"
#include "Core/ProfilerCapture.h"
#include "ProfilerModel.h"
#include <string>
#include <unordered_set>
#include <vector>

class Widget;
class TextElement;

class ProfilerPanel : public Panel {
public:
    void Initialize() override;
    void Render() override;
    float CacheRefreshInterval() const override { return 0.05f; }
    ~ProfilerPanel() override;

private:
    struct TooltipLine {
        Color color;
        std::string name;
        std::string value;
    };

    struct Tooltip {
        bool active = false;
        uint64_t frameIndex = 0;
        std::vector<TooltipLine> lines;
    };

    void EnsureWidgets();
    void DrawToolbar(Rectangle area);
    void DrawStats(Rectangle area, const Profiler::Frame* frame);
    void DrawSourceBar(Rectangle area);
    void OpenCapture(const std::string& path);
    void CloseCapture();
    void PollCapture();
    std::string CaptureDirectory() const;
    void DrawGraph(Rectangle area, const std::vector<ProfilerModel::Row>& rows, Tooltip& tooltip);
    void DrawTable(Rectangle area, const std::vector<ProfilerModel::Row>& rows);
    void DrawTooltip(const Tooltip& tooltip);
    const Profiler::Frame* DisplayFrame() const;
    void FreezeFrameAtAge(size_t age);
    void ReturnToLive();
    Color LineColor(uint64_t key);
    std::string LineName(uint64_t key);

    bool recording = true;
    bool autoPie = false;
    bool captureMode = false;
    bool captureGpuApplied = false;
    double nextCapturePoll = 0.0;
    std::string sourceMessage;
    ProfilerCapture::Reader captureReader;
    bool wasPlayRecording = false;
    bool frozen = false;
    Profiler::Frame frozenFrame;
    int detailLevel = Profiler::DetailStandard;
    int lineCount = 5;
    ProfilerModel::LaneFilter laneFilter = ProfilerModel::LaneFilter::All;

    std::unordered_set<uint64_t> expanded;
    std::unordered_set<uint64_t> pinned;
    std::unordered_set<uint64_t> hidden;
    std::unordered_set<uint64_t> drawnLines;
    uint64_t selectedKey = 0;
    float tableScroll = 0.0f;
    bool initializedExpansion = false;
    ProfilerModel::ColorAllocator colors{ 12 };

    std::vector<Vector2> linePoints;
    std::vector<std::vector<float>> seriesBuffers;

    Widget* chrome = nullptr;
    UITheme::Stamp themeStamp;
    TextElement* lineCountField = nullptr;
};

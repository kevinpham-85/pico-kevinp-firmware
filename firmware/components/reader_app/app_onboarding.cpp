#include "app_impl.h"
#include "onboarding_font.h"

namespace pico_page {

namespace {
constexpr const char* kPracticePages[] = {
    "清晨，窗外下起了小雨。她把椅子挪到窗边，翻开那本读了一半的书。雨声很轻，纸上的字也显得安静。",
    "读到一半，她停下来，想起前面某一章的情节。往回翻几页，答案就在那里，和记忆里的稍有不同。",
    "雨停的时候，书也读到了最后一页。她合上书，想了想明天要读什么。",
};
constexpr int kPracticePageCount = sizeof(kPracticePages) / sizeof(kPracticePages[0]);
constexpr const char* kToolPurposes[] = {
    "跳到任意章节。", "调整字号、行距、边距和字体。", "与 KOReader 同步阅读位置。", "设置多久全刷一次屏幕。", "立即全刷，清除残影。",
};
}

void ReaderApp::Impl::start_onboarding(bool from_help) {
    onboarding_from_help = from_help;
    message.clear();
    onboarding_step = OnboardingStep::Language;
    ui.open_fallback();
    draw_onboarding();
}

void ReaderApp::Impl::start_practice() {
    onboarding_step = OnboardingStep::Practice;
    onboarding_task = OnboardingTask::Next;
    onboarding_page = 0;
    onboarding_tool = 0;
    onboarding_tools_open = false;
}

void ReaderApp::Impl::finish_onboarding() {
    if (onboarding_from_help) {
        help_page = 0;
        help_part = 0;
        draw_help();
    } else {
        if (card_available) {
            const auto snapshot = store.settings_snapshot();
            auto values = snapshot.config.settings;
            values.onboarding_done = true;
            values.onboarding_in_progress = false;
            std::string detail;
            if (store.apply_settings(snapshot, values, false, detail) == StoreStatus::Ok) {
                settings.onboarding_done = true;
                settings.onboarding_in_progress = false;
            }
        }
        draw_library();
    }
    overlay();
}

void ReaderApp::Impl::draw_turn_regions(int x, int y, int width, int height, int selected, std::uint8_t divider) {
    const int edges[] = {0, width * 205 / 684, width * 479 / 684, width};
    for (int i = 0; i < 3; ++i) {
        const int left = x + edges[i], w = edges[i + 1] - edges[i];
        canvas.fill_rect(left, y, w, height, selected == HelpPrevious + i ? 1 : 15);
        if (i) canvas.line(left, y, left, y + height - 1, divider, 2);
    }
}

void ReaderApp::Impl::draw_onboarding() {
    view = View::Onboarding;
    hits.clear(); canvas.clear();
    const bool welcome = onboarding_step == OnboardingStep::Welcome;
    const bool practice = onboarding_step == OnboardingStep::Practice;
    const std::string finish = onboarding_from_help ? tr("返回使用说明") : tr("进入书库");
    const auto primary = [&](int id, const std::string& label, int y) {
        button(id, label, 36, y, 612, 96, true, kRowSize, true);
    };
    const auto link = [&](const std::string& label, int x, int y, int w) {
        center(label, x, y, w, kRowSize);
        const int width = std::min(text_width(label, kRowSize), w), left = x + (w - width) / 2;
        canvas.line(left, y + 50, left + width, y + 50, 1);
    };
    if (onboarding_step == OnboardingStep::Language) {
        header(tr("选择语言 / Language"), onboarding_from_help ? Back : 0, tr("使用说明"));
        const int description_bottom = draw_language_choices();
        if (!message.empty()) title_lines(message, 36, description_bottom + 16, 612, kRowSize, false, 3, 3);
        primary(OnboardingNext, tr("继续"), 1080);
        return;
    }
    if (welcome) {
        text("‹ " + std::string(tr("语言")), 28, top_for_middle(ui, kRowSize, 52), kRowSize, 260);
        hits.push_back({0, 0, 300, 104, Back});
        text(tr("欢迎使用"), 36, 240, kRowSize, 612, 3);
        text("Pico Page", 36, 300, 72, 612, 1, true);
        // Phong viet tay nay net nho hon phong giao dien cung co, nen dung 46 cho de doc.
        graphics::Font subtitle;
        if (subtitle.open_memory(kOnboardingFont, sizeof(kOnboardingFont)))
            title_lines(subtitle, tr("花一分钟，学会翻页和打开工具。"), 36, 404, 612, 46, false, 2);
        else title_lines(tr("花一分钟，学会翻页和打开工具。"), 36, 404, 612, kRowSize, false, 2);
        canvas.fill_rect(36, 640, 612, 3, 1);
        for (int i = 0; i < 2; ++i) {
            text(std::to_string(i + 1), 36, top_for_middle(ui, kRowSize, 688 + i * 96), kRowSize, 64, 1, true);
            text(i == 0 ? tr("翻页") : tr("打开工具"), 100, top_for_middle(ui, kRowSize, 688 + i * 96), kRowSize, 548);
            canvas.fill_rect(36, 736 + i * 96, 612, 2, 1);
        }
        primary(OnboardingStart, tr("开始"), 968);
        link(onboarding_from_help ? finish : tr("跳过，直接进入书库"), 36, 1098, 612);
        hits.push_back({36, 1080, 612, 88, OnboardingFinish});
        return;
    }
    text(practice ? "1 / 2" : "2 / 2", 36, top_for_middle(ui, kRowSize, 52), kRowSize);
    canvas.line(0, 103, 683, 103, 1, 3);
    if (practice) {
        draw_practice(finish);
        return;
    }
    const int last_width = text_width(tr("最后一步"), kRowSize);
    text(tr("最后一步"), 648 - last_width, top_for_middle(ui, kRowSize, 52), kRowSize, last_width, 5);
    text(tr("工具栏里有什么"), 36, 120, kHeaderSize, 612, 1, true);
    const int intro = title_lines(tr("阅读时点屏幕中间打开工具栏，点工具栏以外的地方收起。"), 36, 184, 612, kRowSize, false, 3, 3);
    // Mo phong thanh cong cu that: 2 hang x 3 o.
    const int ids[] = {Contents, Typography, Sync, Refresh, FullRefresh};
    const char* names[] = {tr("目录"), tr("排版"), tr("同步"), tr("刷新模式"), tr("全刷")};
    const int bar_top = 184 + intro + 20;
    constexpr int cell = 204, cell_h = 104;
    outline(36, bar_top, 612, 2 * cell_h, 3);
    canvas.line(36, bar_top + cell_h, 647, bar_top + cell_h, 1, 2);
    for (int x : {36 + cell, 36 + 2 * cell}) canvas.line(x, bar_top, x, bar_top + 2 * cell_h - 1, 1, 2);
    for (int i = 0; i < 5; ++i) {
        const int x = 36 + (i % 3) * cell, y = bar_top + (i / 3) * cell_h;
        tool_icon(ids[i], x + cell / 2, y + 32);
        const auto label = ids[i] == Refresh && text_width(names[i], kRowSize) > cell - 16 ? tr("模式") : names[i];
        center(label, x, y + 50, cell, kRowSize);
    }
    const char* labels[] = {tr("目录"), tr("排版"), tr("同步"), tr("全刷")};
    const char* descriptions[] = {tr("跳到任意章节"), tr("字号、行距、边距、字体"), tr("在其他设备上接着读"), tr("屏幕有残影时用")};
    int label_width = 96;
    for (const auto* label : labels) label_width = std::max(label_width, text_width(label, kRowSize) + 20);
    const int list_top = bar_top + 2 * cell_h + 12;
    const int row_h = std::min(108, (1030 - list_top) / 4);
    for (int i = 0; i < 4; ++i) {
        const int y = list_top + i * row_h;
        text(labels[i], 36, top_for_middle(ui, kRowSize, y + row_h / 2, true), kRowSize, label_width - 12, 1, true);
        const int text_height = title_lines(descriptions[i], 36 + label_width, y, 612 - label_width, kRowSize, false, 2, 1, false);
        title_lines(descriptions[i], 36 + label_width, y + (row_h - text_height) / 2, 612 - label_width, kRowSize, false, 2);
        canvas.line(36, y + row_h - 1, 648, y + row_h - 1, 12);
    }
    title_lines(tr("更多操作见 设置 → 使用说明"), 36, list_top + 4 * row_h + 4, 612, kRowSize, false, 1, 3, true, true);
    primary(OnboardingFinish, finish, 1104);
}

void ReaderApp::Impl::draw_practice(const std::string& finish) {
    const auto label = onboarding_from_help ? finish : tr("跳过");
    const int label_width = text_width(label, kRowSize);
    text(label, 648 - label_width, top_for_middle(ui, kRowSize, 52), kRowSize);
    canvas.line(648 - label_width, 76, 648, 76, 1);
    hits.push_back({342, 0, 342, 104, OnboardingFinish});
    std::string title, hint;
    if (onboarding_tools_open && onboarding_tool) {
        const auto index = std::find(std::begin(kToolbarIds), std::end(kToolbarIds), onboarding_tool) - std::begin(kToolbarIds);
        title = tr(kToolbarLabels[index]);
        hint = trf("{purpose}练习中不会打开。", {{"purpose", tr(kToolPurposes[index])}});
    } else if (onboarding_tools_open) {
        title = tr("收起工具栏"); hint = tr("点工具栏以外的任意位置。");
    } else switch (onboarding_task) {
    case OnboardingTask::Next: title = tr("翻到下一页"); hint = tr("点屏幕右侧、向左滑，或按 K3。"); break;
    case OnboardingTask::Previous: title = tr("翻回上一页"); hint = tr("点屏幕左侧、向右滑，或按 K1。"); break;
    case OnboardingTask::OpenTools: title = tr("打开工具栏"); hint = tr("点屏幕中间。目录、排版和同步都在工具栏里。"); break;
    default: title = tr("练习完成"); hint = tr("可以继续练习，或点「下一步」。"); break;
    }
    text(title, 36, 116, kHeaderSize, 612, 1, true);
    title_lines(hint, 36, 178, 612, kRowSize, false, 2, 3);
    canvas.line(0, 290, 683, 290, 1, 2);
    wrapped("\u3000\u3000" + std::string(tr(kPracticePages[onboarding_page])), 36, 310, 612, kRowSize);
    if (onboarding_task <= OnboardingTask::OpenTools && !onboarding_tools_open) {
        const int edges[] = {0, 205, 479, 684};
        const char* names[] = {tr("‹ 上一页"), tr("工具栏"), tr("下一页 ›")};
        const int active = onboarding_task == OnboardingTask::Next ? 2 : onboarding_task == OnboardingTask::Previous ? 0 : 1;
        for (int i = 0; i < 3; ++i) {
            if (i) canvas.line(edges[i], 760, edges[i], 1063, 12, 2);
            const int w = edges[i + 1] - edges[i];
            const int h = title_lines(names[i], edges[i] + 6, 0, w - 12, kRowSize, i == active, 2, 1, false);
            title_lines(names[i], edges[i] + 6, 1000 - h / 2, w - 12, kRowSize, i == active, 2, i == active ? 1 : 5, true, true);
        }
    }
    canvas.line(0, 1064, 683, 1064, 1, 3);
    const bool last = onboarding_page + 1 == kPracticePageCount;
    if (onboarding_tools_open) draw_toolbar();
    else if (onboarding_task == OnboardingTask::Done) button(OnboardingNext, tr("下一步"), 36, 1088, 612, 96, true, kRowSize, true);
    else {
        center(last ? tr("最后一页，再往后翻进入下一步") : trf("第 {page} / {total} 页", {{"page", std::to_string(onboarding_page + 1)}, {"total", std::to_string(kPracticePageCount)}}), 0, 1080, 684, kRowSize, 3);
        center(tr("K1 上一页　K2 全刷　K3 下一页"), 0, 1140, 684, kRowSize, 3);
    }
}

void ReaderApp::Impl::onboarding_input(const AppInput& input) {
    if (input.queued) return;
    if (!input.touch && input.event.input == Input::K2) { force_refresh(); return; }
    int hit_id = 0;
    if (input.touch)
        for (const auto& hit : hits) if (hit.contains(input.x, input.y)) { hit_id = hit.id; break; }
    if (onboarding_step == OnboardingStep::Language) {
        if (const auto language = language_for_action(hit_id)) {
            const auto snapshot = store.settings_snapshot();
            if (*language == settings.language && *language == snapshot.config.settings.language) return;
            save_language(snapshot, *language, !onboarding_from_help);
            draw_onboarding(); overlay(); return;
        }
    }
    if (hit_id == OnboardingFinish) { finish_onboarding(); return; }
    const auto action = input.touch ? Action::None : map_input(Context::Reading, input.event.input);
    if (onboarding_step == OnboardingStep::Language) {
        if (onboarding_from_help && hit_id == Back) { finish_onboarding(); return; }
        if (hit_id != OnboardingNext && action != Action::NextPage) return;
        message.clear();
        onboarding_step = OnboardingStep::Welcome;
    } else if (onboarding_step == OnboardingStep::Welcome) {
        if (hit_id == Back || action == Action::PreviousPage) onboarding_step = OnboardingStep::Language;
        else if (hit_id == OnboardingStart || action == Action::NextPage) start_practice();
        else return;
    } else if (onboarding_step == OnboardingStep::Tools) {
        if (action == Action::NextPage) finish_onboarding();
        return;
    } else if (hit_id == OnboardingNext) {
        onboarding_step = OnboardingStep::Tools;
    } else if (onboarding_tools_open) {
        if (!input.touch || (!hit_id && input.y < 104) || (hit_id && hit_id == onboarding_tool)) return;
        onboarding_tool = hit_id;
        if (!hit_id) {
            onboarding_tools_open = false;
            if (onboarding_task == OnboardingTask::CloseTools) onboarding_task = OnboardingTask::Done;
        }
    } else {
        auto turn = action;
        if (input.touch && input.y >= 104)
            turn = input.x < 205 ? Action::PreviousPage : input.x >= 479 ? Action::NextPage : Action::OpenTools;
        if (turn == Action::OpenTools) {
            onboarding_tools_open = true;
            if (onboarding_task == OnboardingTask::OpenTools) onboarding_task = OnboardingTask::CloseTools;
        } else if (turn == Action::NextPage) {
            if (onboarding_page + 1 == kPracticePageCount) onboarding_step = OnboardingStep::Tools;
            else ++onboarding_page;
            if (onboarding_task == OnboardingTask::Next) onboarding_task = OnboardingTask::Previous;
        } else if (turn == Action::PreviousPage && onboarding_page > 0) {
            --onboarding_page;
            if (onboarding_task == OnboardingTask::Previous) onboarding_task = OnboardingTask::OpenTools;
        } else return;
    }
    draw_onboarding(); overlay();
}
}

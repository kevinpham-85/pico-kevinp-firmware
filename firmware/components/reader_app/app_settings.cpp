#include "app_impl.h"
#include "clock_panel.h"

#include <tuple>

namespace pico_page {

void ReaderApp::Impl::load_library_font(const std::string& path) {
    if (controlled_storage && body.valid() && !font_fallback && effective_font == path && effective_weight == "regular") {
        library_font.close();
        library_font_path = path; library_uses_body = true; library_font_reload = false;
        return;
    }
    if (library_font_path == path && controlled_storage && !library_font_reload && !library_uses_body &&
        !library_font.has_io_error()) return;
    library_uses_body = false; library_font_reload = false;
    library_font_path = path;
    if (!library_font.open(root + "/" + path)) library_font.close();
}

void ReaderApp::Impl::load_fonts(const ReaderSettings *preview) {
    const auto &selected = preview ? *preview : settings;
    const bool author_weight = selected.original_epub && !txt_name(book_path);
    const std::string weight = author_weight ? "regular" : selected.font_weight;
    const auto resolved = author_weight ? selected.font : weight_font(selected);
    weight_unavailable = weight == "light" && !light_available(selected);
    const auto tag = weight == "bold" ? "-Bold." : weight == "medium" ? "-Medium." : weight == "light" ? "-Light." : "-Regular.";
    const bool native_weight = resolved.find(tag) != std::string::npos;
    const bool weighted_base = resolved.find("-Bold.") != std::string::npos || resolved.find("-Medium.") != std::string::npos || resolved.find("-Light.") != std::string::npos;
    weight_unavailable = weight_unavailable || (weight != "regular" && !native_weight && weighted_base);
    body.set_synthetic_weight(native_weight || weight_unavailable ? 0 : weight == "bold" ? 2 : weight == "medium" ? 1 : 0);
    if (effective_font == resolved && body.valid() && controlled_storage) {
        if (effective_weight != weight) { clear_body_cache(); clear_prefetch(); }
        effective_weight = weight;
        if (!library_font_path.empty()) load_library_font(library_font_path);
        return;
    }
    const bool replacing_failed_font = !preview && has_book() && !effective_font.empty() && !body.valid();
    clear_body_cache();
    clear_prefetch();
    font_identity.clear();
    font_scan.reset();
    font_fallback = false;
    builtin_body = false;
    const std::string path = root + "/" + resolved;
    if (!body.open(path)) {
        if (!body.open(root + "/Fonts/LXGWWenKai-Regular.ttf")) {
            body.open_fallback();
            builtin_body = true;
        }
        font_fallback = true;
    }
    if (!builtin_body) {
        body.cache_reading_tables([](std::size_t bytes) {
#ifdef ESP_PLATFORM
            return heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >= bytes + 1536U * 1024 &&
                   heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) >= bytes;
#else
            static_cast<void>(bytes);
            return true;
#endif
        });
    }
    effective_font = resolved;
    effective_weight = weight;
    if (replacing_failed_font) {
        clear_page_history();
        reset_pages();
    }
    if (!library_font_path.empty()) load_library_font(library_font_path);
}

void ReaderApp::Impl::draw_font_picker() {
    const bool unavailable = font_fallback || weight_unavailable;
    canvas.fill_rect(0, 500, 684, 716, 15);
    canvas.line(0, 500, 683, 500, 1, 2);
    text(tr("预览 · 尚未应用"), 36, 514, 24, 350, 3);
    const auto label = font_name(draft.font);
    const auto width = std::min(220, text_width(label, 24));
    text(label, 648 - width, 514, 24, width, 3);
    canvas.line(0, 550, 683, 550, 1, 2);
    text(tr("选择字体"), 36, 576, 32, 350, 1, true);
    const auto count = trf("共 {count} 款", {{"count", std::to_string(fonts.size())}});
    text(count, 648 - text_width(count, 24), 582, 24, 220);
    const auto pages = std::max<std::size_t>(1, (fonts.size() + fonts_per_screen - 1) / fonts_per_screen);
    font_picker_page = std::min(font_picker_page, pages - 1);
    for (std::size_t row = 0; row < fonts_per_screen; ++row) {
        const auto index = font_picker_page * fonts_per_screen + row;
        if (index >= fonts.size()) break;
        const int y = 624 + static_cast<int>(row) * 90;
        const auto& path = fonts[index];
        const bool current = path == edit_snapshot.config.settings.font;
        auto name = font_name(path);
        if (name != basename(path)) {
            if (path.find("-Light.") != std::string::npos) name += tr(" · 细");
            else if (path.find("-Medium.") != std::string::npos) name += tr(" · 中粗");
            else if (path.find("-Bold.") != std::string::npos) name += tr(" · 粗");
        }
        file_choice(FontEntryBase + static_cast<int>(index), name, "", y, path == draft.font, current ? tr("当前使用") : nullptr);
    }
    constexpr int pagination_top = 1008, pagination_height = 88, page_number_size = 24;
    const int page_number_top = top_for_middle(ui, page_number_size, pagination_top + pagination_height / 2);
    if (font_picker_page) button(Prev, tr("上一页"), 36, pagination_top, 216, pagination_height);
    else disabled_button(tr("上一页"), 36, pagination_top, 216, pagination_height);
    center(std::to_string(font_picker_page + 1) + " / " + std::to_string(pages), 252, page_number_top, 180, page_number_size);
    if (font_picker_page + 1 < pages) button(Next, tr("下一页"), 432, pagination_top, 216, pagination_height);
    else disabled_button(tr("下一页"), 432, pagination_top, 216, pagination_height);
    button(FontCancel, tr("取消"), 24, 1104, 312, 96);
    if (!unavailable) button(FontAccept, tr("选用此字体"), 348, 1104, 312, 96, true);
    else disabled_button(tr("选用此字体"), 348, 1104, 312, 96);
}

void ReaderApp::Impl::font_picker_control(int id) {
    if (id == FontCancel || id == Back) cancel_font_picker();
    else if (id == FontAccept) {
        if (font_fallback || weight_unavailable) return;
        font_picker_open = false;
        draw_typography();
    } else if (id == Prev || id == Next) {
        const auto pages = (fonts.size() + fonts_per_screen - 1) / fonts_per_screen;
        if (id == Prev && font_picker_page) --font_picker_page;
        else if (id == Next && font_picker_page + 1 < pages) ++font_picker_page;
        else return;
        hits.clear();
        draw_font_picker();
    } else if (id >= FontEntryBase && id < FontAccept) {
        const auto index = static_cast<std::size_t>(id - FontEntryBase);
        if (index >= fonts.size() || draft.font == fonts[index]) return;
        draft.font = fonts[index];
        draft.font_weight = "regular";
        reset_overrides = false;
        draw_typography();
    } else return;
    overlay();
}


void ReaderApp::Impl::change_epub_layout() {
    if (txt_name(book_path)) return;
    draft.original_epub = !draft.original_epub;
    reset_overrides = false;
    typography_preview.reset();
    typography_preview_failed = false;
    if (draft.original_epub == settings.original_epub) { draw_typography(); return; }

    Anchor anchor;
    if (!chapter.anchor_at(static_cast<std::uint32_t>(offset), anchor)) {
        typography_preview_failed = true;
        draw_typography(false);
        return;
    }
    if (!async_content) {
        Chapter preview;
        std::uint32_t position = 0;
        std::string detail;
        TypographyPreview prepared;
        const auto holds = [&](const Chapter& candidate) { return candidate.offset_for(anchor, position); };
        if (find_content(store, document, chapter_index, preview, detail,
                         draft.original_epub ? ChapterLoad::Original : ChapterLoad::Reading, holds, {}, &prepared.cache)) {
            prepared.fonts = prepare_embedded_fonts(store, document, preview, prepared.fonts_stable);
            prepared.chapter = std::move(preview);
            typography_preview = std::move(prepared);
            typography_preview_offset = position;
        } else typography_preview_failed = true;
        draw_typography();
        return;
    }
    auto reader = std::move(chapter_session);
    const auto reader_bytes = chapter_stream_bytes;
    abandon_content();
    yield_counting_session();
    release_counting();
    chapter_session = reader ? std::move(reader) : std::make_shared<ChapterSession>();
    chapter_stream_bytes = reader_bytes;
    ContentJob::Request request;
    request.kind = ContentJob::Kind::Chapter; request.target = ContentJob::Target::Anchor;
    request.root = root; request.path = root + "/" + book_path; request.identity = document.metadata();
    request.book_index = verified_reader_index();
    request.chapter = chapter_index; request.anchor = std::move(anchor);
    request.chapter_session = chapter_session;
    request.layout.original_epub = draft.original_epub; request.preview = true;
    request.generation = foreground_generation;
    pending_content = std::move(request);
    loading(tr("正在准备排版预览…"));
    clear_body_cache();
    covers.clear();
    trim_glyph_caches_for_free_memory(2U * 1024 * 1024);
}

void ReaderApp::Impl::draw_typography(bool prepare_images) {
    view = View::Typography;
    hits.clear();
    canvas.clear();
    load_fonts(&draft);
    const auto spec = reading_layout(draft, false);
    const bool mode_changed = draft.original_epub != settings.original_epub;
    const bool preview_ready = !mode_changed || typography_preview.has_value();
    const Chapter& source = typography_preview && mode_changed ? typography_preview->chapter : chapter;
    auto start = mode_changed ? typography_preview_offset : offset;
    if (preview_ready && spec.original_epub) start = restore_readable_offset(source, start);
    const bool reuse_body = !mode_changed && body_reusable(start, spec);
    const auto preview = reuse_body ? page : !preview_ready ? graphics::Page{} : plan_page(source, start, spec);
    if (reuse_body) {
        canvas = *body_canvas;
    } else if (!preview_ready) {
        text(typography_preview_failed ? tr("排版预览无法准备") : tr("排版预览尚未就绪"), 36, 96, 28);
    } else if (!prepare_images && !preview.images.empty()) {
        text(tr("预览暂不可用"), 36, 96, 28);
    } else if (async_content && !image_prepared && preview.error.empty() && !preview.images.empty()) {
        begin_image(start, preview, true);
        text(tr("正在准备图片…"), 36, 300, 26, 400, 3);
        button(Dismiss, tr("取消"), 262, 368, 160, 64, false, 24);
        loading_cancel = hits.back();
    } else {
        if (!preview.error.empty() || !draw_page_content(preview, spec, false, &fonts_for(source)))
            text(tr("预览暂不可用"), 36, 96, 28);
    }
    const int panel_top = font_picker_open ? 500 : typography_strip_top();
    for (const auto& line : preview.lines)
        if (line.top < panel_top && line.bottom > panel_top) canvas.fill_rect(0, line.top, 684, panel_top - line.top, 15);
    if (font_picker_open) {
        if (font_fallback || weight_unavailable) {
            int clear_top = 430;
            for (const auto& line : preview.lines)
                if (line.top < clear_top && line.bottom > 430) clear_top = line.top;
            canvas.fill_rect(0, clear_top, 684, 500 - clear_top, 15);
            note(font_fallback ? tr("所选字体不可用，预览使用替代字体。") : tr(kWeightUnavailableNotice), 446);
        }
        draw_font_picker();
        return;
    }
    const bool changed = typography_changed();
    const bool txt = txt_name(book_path);
    canvas.fill_rect(0, panel_top, 684, 1216 - panel_top, 15);
    tabs(typography_tabs_top(), Typography);
    canvas.fill_rect(24, panel_top + 5, 636, 44, 15);
    // Dai tren: [Khoi phuc mac dinh] ben trai, [Thu gon / Bo sua] ben phai (trang thai xem truoc bo bot cho vua co 36).
    const int strip_text_top = top_for_middle(ui, kRowSize, panel_top + panel_strip / 2);
    const std::string defaults = tr("恢复默认"), close = changed ? tr("放弃修改") : tr("收起");
    const int defaults_width = text_width(defaults, kRowSize), close_width = text_width(close, kRowSize);
    text(defaults, 36, strip_text_top, kRowSize, defaults_width, 1);
    hits.insert(hits.begin(), {16, panel_top, defaults_width + 40, panel_strip, Defaults});
    text(close, 648 - close_width, strip_text_top, kRowSize, close_width, 3);

    const int style_top = typography_style_top();
    if (txt) {
        panel_choice_card(TxtKeepLineBreaks, tr("保留换行"), panel_card_left, style_top, !draft.txt_reflow);
        panel_choice_card(TxtReflowParagraphs, tr("重排段落"), panel_card_right, style_top, draft.txt_reflow);
    } else {
        panel_choice_card(EpubLayoutOriginal, tr("原书排版"), panel_card_left, style_top, draft.original_epub);
        panel_choice_card(EpubLayoutUnified, tr("统一排版"), panel_card_right, style_top, !draft.original_epub);
    }

    constexpr int card_width = panel_card_width, zone_width = 56;
    const int card_height = typography_card_height;
    // O 2 dong: nhan xam (dong tren, rong ca o), gia tri dam (dong duoi). Nut −/+ o goc duoi phai.
    const auto card_text = [&](int x, int y, const std::string& label, const std::string& value, int value_width) {
        const int top = y + (card_height - 2 * kRowLine) / 2;
        text(label, x + 16, top, kRowSize, card_width - 32, 3);
        text(value, x + 16, top + kRowLine, kRowSize, value_width, 1, true);
    };
    const auto stepper_card = [&](int x, int y, const std::string& label, const std::string& value,
                                  int less_id, int more_id, bool can_less, bool can_more) {
        outline(x, y, card_width, card_height, 2);
        card_text(x, y, label, value, card_width - 2 * zone_width - 24);
        const int less_x = x + card_width - 2 * zone_width, more_x = x + card_width - zone_width;
        const int zone_top = y + card_height - 64;
        canvas.fill_rect(less_x, zone_top, 2 * zone_width, 2, 12);
        canvas.fill_rect(less_x, zone_top, 2, 64, 12);
        canvas.fill_rect(more_x, zone_top, 2, 64, 12);
        const int glyph_top = top_for_middle(ui, kHeaderSize, zone_top + 32);
        center("−", less_x, glyph_top, zone_width, kHeaderSize, can_less ? 1 : 5);
        center("+", more_x, glyph_top, zone_width, kHeaderSize, can_more ? 1 : 5);
        if (can_less) hits.push_back({less_x, y + 40, zone_width, card_height - 40, less_id});
        if (can_more) hits.push_back({more_x, y + 40, zone_width, card_height - 40, more_id});
    };
    const auto toggle_card = [&](int x, int y, int id, const char* label, const char* value) {
        outline(x, y, card_width, card_height, 2);
        card_text(x, y, label, value, card_width - 72);
        // Hai mui ten nho bao "cham de doi".
        center("⇅", x + card_width - 64, top_for_middle(ui, kRowSize, y + card_height - 32), 52, kRowSize, 3);
        hits.push_back({x, y, card_width, card_height, id});
    };
    const auto page_card = [&](int x, int y) {
        panel_navigation_card(TypographyPage, typography_more ? tr("‹ 上一屏") : tr("下一屏 ›"),
                              typography_more ? tr("字体") : tr("行距"), x, y, card_width);
    };
    const bool lightest_weight = draft.font_weight == (light_available(draft) ? "light" : "regular");
    const auto size_card = [&](int x, int y) {
        stepper_card(x, y, tr("字号"), std::to_string(draft.font_size_px) + " px", FontSizeLess, FontSizeMore,
                     draft.font_size_px > 28, draft.font_size_px < 56);
    };
    const auto margin_card = [&](int x, int y) {
        stepper_card(x, y, tr("页边距"), std::to_string(draft.margin_x_px) + " px", MarginLess, MarginMore,
                     draft.margin_x_px > 24, draft.margin_x_px < 52);
    };
    constexpr int left = panel_card_left, right = panel_card_right;
    const int pitch = typography_card_pitch;
    const int row = typography_cards_top();
    const auto fullscreen = draft.fullscreen_reading ? tr("开") : tr("关");
    if (spec.original_epub) {
        panel_navigation_card(FontChoice, tr("字体"), font_name(draft.font), left, row, card_width);
        size_card(right, row);
        margin_card(left, row + pitch);
        toggle_card(right, row + pitch, FullscreenToggle, tr("全屏阅读"), fullscreen);
        const int adjustment = draft.original_weight_adjustment;
        stepper_card(left, row + 2 * pitch, tr("字重"),
                     adjustment < 0 ? tr("稍细") : adjustment > 0 ? tr("稍粗") : tr("按原书"),
                     OriginalWeightLess, OriginalWeightMore, adjustment > -1, adjustment < 1);
        title_lines(tr("行距、段距和首行缩进按原书"), right + 8, row + 2 * pitch + 4, card_width - 8, kRowSize, false, 2, 3);
    } else if (!typography_more) {
        panel_navigation_card(FontChoice, tr("字体"), font_name(draft.font), left, row, card_width);
        size_card(right, row);
        stepper_card(left, row + pitch, tr("字重"), weight_name(draft.font_weight), FontWeightLess, FontWeightMore,
                     !lightest_weight, draft.font_weight != "bold");
        toggle_card(right, row + pitch, FullscreenToggle, tr("全屏阅读"), fullscreen);
        toggle_card(left, row + 2 * pitch, AlignmentToggle, tr("对齐"), draft.justify ? tr("两端对齐") : tr("左对齐"));
        page_card(right, row + 2 * pitch);
    } else {
        stepper_card(left, row, tr("行距"), decimal(draft.line_height), LineHeightLess, LineHeightMore,
                     draft.line_height > 1.35001, draft.line_height < 1.64999);
        margin_card(right, row);
        stepper_card(left, row + pitch, tr("段距"), decimal(draft.paragraph_gap_lines) + tr(" 行"), GapLess, GapMore,
                     draft.paragraph_gap_lines > 0.00001, draft.paragraph_gap_lines < 0.99999);
        stepper_card(right, row + pitch, tr("首行缩进"), std::to_string(draft.indent_chars) + tr(" 字"), IndentLess, IndentMore,
                     draft.indent_chars > 0, draft.indent_chars < 2);
        page_card(left, row + 2 * pitch);
    }

    const int actions_top = typography_actions_top, action_height = typography_action_height;
    if (!font_fallback && !weight_unavailable && !mode_changed && draft.txt_reflow == settings.txt_reflow)
        button(Scope, tr("设为阅读默认"), left, actions_top, card_width, action_height);
    else disabled_button(tr("设为阅读默认"), left, actions_top, card_width, action_height);
    const bool layout_mode_changed = mode_changed || draft.txt_reflow != settings.txt_reflow;
    const bool mode_preview_valid = !layout_mode_changed || (preview_ready && preview.error.empty() && preview.end > preview.start);
    if (font_fallback || weight_unavailable || !mode_preview_valid) disabled_button(tr("无法应用"), right, actions_top, card_width, action_height);
    else if (changed) button(Apply, tr("应用到此书"), right, actions_top, card_width, action_height, true);
    else button(Back, tr("完成"), right, actions_top, card_width, action_height);
    if (preview_ready && spec.original_epub && source.author_style_fallback)
        note(tr("原书样式不可用，本段使用基本排版"), panel_top - 40);
    if (font_fallback || weight_unavailable) {
        canvas.fill_rect(24, panel_top - 70, 636, 58, 15);
        note(weight_unavailable && !font_fallback ? tr(kWeightUnavailableNotice) : tr("所选字体不可用，预览使用替代字体。"), panel_top - 60);
    }
}

void ReaderApp::Impl::draw_reading_settings() {
    view = View::Refresh;
    hits.clear(); canvas.clear(); header(tr("阅读"), Back, tr("设置"));
    const auto &values = edit_snapshot.config.settings;
    int y = 112;
    y += title_lines(tr("阅读默认值 · 单本书的调整不受影响"), 36, y, 612, kRowSize, false, 2, 5) + 8;
    text(tr("排版"), 36, y, kRowSize, 612, 5);
    y += kRowLine + 2;
    canvas.line(36, y, 647, y, 12, 2);
    {
        // Dan trang mac dinh: 2 dong (ten + tom tat); chua mo sach thi ghi chu ben phai neu vua.
        constexpr int h = 116;
        const int top = y + (h - 2 * kRowLine) / 2;
        const std::string hint = has_book() ? "›" : tr("打开书后可调整");
        const int hint_width = text_width(hint, kRowSize);
        const bool hint_fits = text_width(tr("默认排版"), kRowSize) + 16 + hint_width <= 612;
        text(tr("默认排版"), 36, top, kRowSize, hint_fits ? 612 - hint_width - 16 : 612);
        if (hint_fits) text(hint, 648 - hint_width, top, kRowSize, hint_width, has_book() ? 1 : 3);
        text(typography_summary(values), 36, top + kRowLine, kRowSize, 612, 3);
        if (has_book()) hits.push_back({24, y, 636, h, Typography});
        y += h;
        canvas.line(36, y, 647, y, 12, 2);
    }
    y += 8;
    text(tr("刷新"), 36, y, kRowSize, 612, 5);
    y += kRowLine;
    const std::array<std::pair<const char*, const char*>, 3> modes{{
        {tr("清晰"), tr("每页执行全刷，减少残影")}, {tr("均衡"), tr("灰阶更新，定期全刷")}, {tr("快速"), tr("优先响应速度，可能更易留痕")}}};
    const std::array<const char*, 3> presets{{"clear", "balanced", "fast"}};
    constexpr int mode_height = 116;
    for (int i = 0; i < 3; ++i) {
        const bool selected = values.refresh_preset == presets[i];
        const int middle = y + mode_height / 2;
        for (int row = -15; row <= 15; ++row)
            for (int col = -15; col <= 15; ++col) {
                const int radius = row * row + col * col;
                if ((radius <= 225 && radius >= 144) || (selected && radius <= 49)) canvas.pixel(51 + col, middle + row, 1);
            }
        const int top = y + (mode_height - 2 * kRowLine) / 2;
        text(modes[i].first, 88, top, kRowSize, 560, 1, selected);
        text(modes[i].second, 88, top + kRowLine, kRowSize, 560, 3);
        canvas.line(36, y + mode_height - 1, 647, y + mode_height - 1, 12, 2);
        hits.push_back({24, y, 636, mode_height, RefreshClear + i});
        y += mode_height;
    }
    const auto value_line = [&](int id, const std::string& title, const std::string& value) {
        value_row(id, title, "", value, y, 76, false, false);
        y += 76;
    };
    if (values.refresh_preset == "clear") value_line(0, tr("自动全刷间隔"), tr("每页"));
    else value_line(RefreshInterval, tr("自动全刷间隔"), refresh_interval_label(values) + " ›");
    for (const auto& option : page_effect_choices) {
        if (option.effect == page_effect)
            value_line(PageEffects, tr("翻页效果"), std::string(tr(option.title)) + " ›");
    }
    value_line(DictionaryOpen, tr("离线词典"), trf("已启用 {count} 套 ›", {{"count", std::to_string(settings.dictionary_enabled.size())}}));
    button(FullRefresh, tr("立即全刷"), 24, 1080, 636, 96);
}

void ReaderApp::Impl::draw_settings() {
    if (!bookmark_io_ready()) return;
    view = View::Settings;
    hits.clear(); canvas.clear(); header(tr("设置"), Back, tr("菜单"));  // tu 1.7.1 Cai dat mo tu Menu
    const auto cfg = store.load_settings();
    const auto &values = cfg.settings;
    sync::Config account;
    std::string detail;
    const bool configured = sync::load_config(root, account, detail);
    std::uint64_t card_total = 0, card_free = 0;
    const bool measured = store.card_space(card_total, card_free);
    int y = 112;
    // 9 dong tu 1.7.6 (them Trang chu): moi dong 112 (2 dong chu 110), het o y = 1120
    // dung cho chan trang; Huong dan va Gioi thieu len thanh hai nut tron tren thanh tieu de.
    constexpr int pitch = 112;
    const auto row = [&](int id, const std::string& title, const std::string& value) {
        settings_row(id, title, value, y, 12, pitch);
        y += pitch;
    };
    const auto wifi = wifi_summary();
    row(Import, tr("网络与传输"),
        wifi.rfind("Wi-Fi", 0) == 0 || wifi.rfind(tr("设备热点"), 0) == 0 ? wifi : "Wi-Fi " + wifi);
    row(SyncSettings, tr("KOReader 同步"), configured ? server_name(account) + " · " + account.username : tr("未配置"));
    const auto timezone = clock_time::timezone(settings.timezone_offset_minutes);
    row(LanguageTimezoneSettings, tr("语言与时区"), std::string(i18n::language_name(settings.language)) + " · " +
        std::string(timezone->label));
    row(Refresh, tr("阅读"), trf("{font} {size} · 行距 {spacing} · {refresh}刷新",
        {{"font", font_name(values.font)}, {"size", std::to_string(values.font_size_px)},
         {"spacing", compact(values.line_height)}, {"refresh", refresh_name(values)}}));
    row(InputSettings, tr("书库"), trf("{view}视图 · 文件夹{order}",
        {{"view", values.library_view == "grid" ? tr("卡片") : tr("列表")},
         {"order", values.library_folders == "first" ? tr("置顶") : tr("跟随最近")}}));
    const auto sleep = values.sleep_screen == "reading" ? std::string(tr("休眠保留正文")) : values.sleep_screen == "cover"
        ? std::string(tr("休眠显示封面")) : trf("休眠显示{screen}", {{"screen", sleep_name(values)}});
    row(PowerSettings, tr("电源与休眠"), sleep + " · " +
        (values.auto_sleep_minutes ? trf("{minutes} 分钟后休眠", {{"minutes", std::to_string(values.auto_sleep_minutes)}}) : tr("不自动休眠")));
    row(HomeSettingsOpen, tr("主页"), home_zones_summary());
    row(StorageSettings, tr("存储"), measured ? trf("可用 {size}", {{"size", file_size(card_free)}}) : tr("可用空间未知"));
    const auto offer = update_offer();
    const auto status = !update_layout_supported ? std::string(tr("需要重装"))
        : update_check.stage != CheckStage::None ? std::string(tr("检查失败"))
        : !update_state.manifest ? std::string(tr("检查更新"))
        : offer == update::Offer::Current || offer == update::Offer::Skipped ? std::string(tr("已是最新"))
        : offer == update::Offer::Development ? std::string(tr("开发构建")) : tr("新版本 ") + update_state.manifest->version;
    // Tu 1.7.5 dong Cap nhat cao bang cac dong hai tang khac (tac gia: dong mot tang
    // sat nut Huong dan nen kho bam), trang thai o dong duoi.
    row(UpdateOpen, tr("固件更新"), status);
    const bool save_pending = session.needs_save();
    const std::string hint = save_pending ? std::string(tr("进度尚未保存 · 点此重试"))
        : cfg.diagnostics.empty() ? notice() : settings_file_problem(cfg.diagnostics) + tr("，请检查后重新打开。");
    if (!hint.empty()) {
        footer_bar(hint);
        if (save_pending) hits.push_back({0, footer_zone, 684, 96, SaveRetry});
    }
    // Hai nut tron "?" (Huong dan) va "i" (Gioi thieu) goc phai thanh tieu de.
    for (const auto& [id, glyph, cx] : {std::tuple<int, const char*, int>{Help, "?", 536}, {About, "i", 620}}) {
        filled_circle(cx, 52, 30, 1);
        filled_circle(cx, 52, 27, 15);
        center(glyph, cx - 30, top_for_middle(ui, kHeaderSize, 52, true), 60, kHeaderSize, 1, true);
        hits.push_back({cx - 40, 8, 80, 88, id});
    }
}

bool ReaderApp::Impl::save_language(const SettingsSnapshot& snapshot, i18n::Language language, bool onboarding_pending) {
    auto values = snapshot.config.settings;
    values.language = language;
    const bool first_onboarding = onboarding_pending && !values.onboarding_done;
    if (first_onboarding) {
        values.onboarding_in_progress = true;
        switch (language) {
        case i18n::Language::SimplifiedChinese:
        case i18n::Language::TraditionalChinese: values.timezone_offset_minutes = clock_time::default_offset_minutes; break;
        case i18n::Language::English: values.timezone_offset_minutes = 0; break;
        case i18n::Language::Vietnamese: values.timezone_offset_minutes = 7 * 60; break;
        }
    }
    std::string detail;
    if (store.apply_settings(snapshot, values, false, detail) != StoreStatus::Ok) {
        message = view == View::Onboarding ? tr("语言设置未保存，请检查 TF 卡后重试。") :
            tr("语言设置未保存，请检查 TF 卡后重新打开设置。");
        return false;
    }
    if (first_onboarding) adopt_timezone_offset(values.timezone_offset_minutes);
    settings.language = values.language;
    settings.onboarding_in_progress = values.onboarding_in_progress;
    clear_library_labels();
    message.clear(); cover_notice.clear();
    return true;
}

void ReaderApp::Impl::draw_language_timezone_settings() {
    view = View::LanguageTimezoneSettings;
    hits.clear(); canvas.clear(); header(tr("语言与时区"), Back, tr("设置"));
    value_row(LanguageSettings, tr("界面语言"), "", i18n::language_name(settings.language), 104);

    const auto timezone = clock_time::timezone(settings.timezone_offset_minutes);
    const auto now = statistics_now().unix_seconds.value_or(0);
    const auto city = tr(timezone->city_key.data());
    const auto description = clock_time::valid(now)
        ? trf("{city} · 现在 {time}", {{"city", city}, {"time", clock_panel::local_date(now, timezone->offset_minutes) + " " +
            reading_footer::clock(now, timezone->offset_minutes)}})
        : trf("{city} · 时间尚未校准", {{"city", city}});
    value_row(TimezoneSettings, tr("时区"), description, std::string(timezone->label), 104 + settings_pitch);
    footer_bar(notice());
}

void ReaderApp::Impl::draw_language_settings() {
    view = View::LanguageSettings;
    hits.clear(); canvas.clear();
    header(tr("语言"), Back, tr("语言与时区"), 660, nullptr, nullptr, true);
    draw_language_choices();
    footer_bar(notice());
}

void ReaderApp::Impl::open_timezone_settings() {
    if (!begin_settings_edit(true)) return;
    const auto timezone = clock_time::timezone(settings.timezone_offset_minutes);
    timezone_screen = static_cast<std::size_t>(timezone - clock_time::timezones.data()) / timezones_per_screen;
    draw_timezone_settings();
    overlay();
}

void ReaderApp::Impl::draw_timezone_settings() {
    view = View::TimezoneSettings;
    hits.clear(); canvas.clear();
    const auto current = clock_time::timezone(settings.timezone_offset_minutes);
    header(tr("时区"), Back, tr("语言与时区"));

    const auto now = statistics_now().unix_seconds.value_or(0);
    const bool calibrated = clock_time::valid(now);
    const auto start = timezone_screen * timezones_per_screen;
    int y = 104;
    for (std::size_t index = start; index < std::min(start + timezones_per_screen, clock_time::timezones.size()); ++index) {
        const auto& timezone = clock_time::timezones[index];
        const bool selected = &timezone == current;
        // Dong 1: mui gio (dam) + "Hien tai" ben phai; dong 2: thanh pho + gio dia phuong ben phai.
        const auto clock = calibrated ? reading_footer::clock(now, timezone.offset_minutes) : std::string();
        constexpr int row_height = 116, status_right = 648, title_left = 102;
        const int top = y + (row_height - 2 * kRowLine) / 2;
        choice_mark(62, y + row_height / 2, selected);
        const auto state = selected ? std::string(tr("当前")) : std::string();
        const int state_width = text_width(state, kRowSize), clock_width = text_width(clock, kRowSize);
        text(std::string(timezone.label), title_left, top, kRowSize, status_right - title_left - state_width - 16, 1, true);
        if (!state.empty()) text(state, status_right - state_width, top, kRowSize, state_width, 1);
        text(tr(timezone.city_key.data()), title_left, top + kRowLine, kRowSize, status_right - title_left - clock_width - 16, 3);
        if (clock_width) text(clock, status_right - clock_width, top + kRowLine, kRowSize, clock_width, 3);
        canvas.line(36, y + row_height - 1, 647, y + row_height - 1, 12, 2);
        hits.push_back({24, y, 636, row_height, TimezoneChoiceBase + static_cast<int>(index)});
        y += row_height;
    }
    footer_bar(notice(), timezone_screen, timezone_screens);
}

void ReaderApp::Impl::save_timezone(int offset_minutes) {
    if (offset_minutes == settings.timezone_offset_minutes || !bookmark_io_ready()) return;
    auto values = edit_snapshot.config.settings;
    values.timezone_offset_minutes = offset_minutes;
    std::string detail;
    if (store.apply_settings(edit_snapshot, values, false, detail) != StoreStatus::Ok) {
        message = tr("时区未保存，请检查 TF 卡后重试。");
    } else {
        adopt_timezone_offset(offset_minutes);
        message.clear();
        if (!begin_settings_edit(true)) return;
    }
    draw_timezone_settings();
    overlay();
}

void ReaderApp::Impl::draw_help_demo() {
    const bool full = help_page == 3;
    if (full) {
        hits.clear();
        hits.push_back({0, 1016, 205, 112, Prev});
        hits.push_back({205, 1016, 274, 112, FullRefresh});
        hits.push_back({479, 1016, 205, 112, Next});
        help_regions(0, 0, 684, 1216);
        const std::array<const char*, 3> names{{tr("上一页"), tr("打开工具"), tr("下一页")}};
        for (int i = 0; i < 3; ++i) {
            const int x = i == 0 ? 0 : i == 1 ? 205 : 479, w = i == 1 ? 274 : 205;
            const auto ink = help_zone == HelpPrevious + i ? 15 : 1;
            center(names[i], x, 370, w, kRowSize, ink, true);
            const auto key_label = i == 1 ? tr("K2 全刷") : i == 0 ? tr("K1 上一屏") : tr("K3 下一屏");
            const int key_height = title_lines(key_label, x + 4, 0, w - 8, kRowSize, false, 2, ink, false);
            title_lines(key_label, x + 4, 1016 + (112 - key_height) / 2, w - 8, kRowSize, false, 2, ink, true, true);
        }
        canvas.fill_rect(24, 560, 636, 300, 15); outline(24, 560, 636, 300);
        int card_y = 576;
        card_y += title_lines(tr("点按示例 · 不改变阅读位置"), 36, card_y, 612, kRowSize, true, 2, 1, true, true) + 12;
        card_y += title_lines(tr("点任一区域，查看对应操作"), 36, card_y, 612, kRowSize, false, 2, 1, true, true) + 12;
        title_lines(tr("按 K1 / K3 或左右轻扫离开"), 36, card_y, 612, kRowSize, false, 2, 1, true, true);
        const char* positions[] = {tr("第 12 / 340 页"), "3.53%", tr("第 2 / 10 章"), tr("第一章 从一页开始"), ""};
        text(positions[help_position], 36, top_for_middle(ui, kRowSize, 1172), kRowSize, 476, help_zone == HelpPosition ? 15 : 1);
        const char* devices[] = {"84%", "12:00", ""};
        center(devices[help_device], 540, top_for_middle(ui, kRowSize, 1172), 144, kRowSize, help_zone == HelpDevice ? 15 : 1);
        return;
    }
    help_regions(36, 276, 190, 486);
    const char* labels[] = {tr("左侧：上一页"), tr("中部：打开工具"), tr("右侧：下一页"), tr("页脚左：切换位置"), tr("页脚右：切换状态")};
    for (int i = 0; i < 5; ++i) {
        const int id = HelpPrevious + i, y = 290 + i * 88;
        if (help_zone == id) canvas.fill_rect(244, y, 416, 72, 1);
        text(labels[i], 256, top_for_middle(ui, kRowSize, y + 36), kRowSize, 396, help_zone == id ? 15 : 1);
        hits.push_back({244, y, 416, 88, id});
    }
    text(tr("点示意图或说明，查看对应区域"), 36, 774, kRowSize, 612, 3);
    for (int i = 0; i < 3; ++i) {
        const int x = 24 + i * 212;
        const bool selected = help_key == HelpKey1 + i;
        if (selected) canvas.fill_rect(x, 842, 212, 88, 1);
        center("K" + std::to_string(i + 1), x, top_for_middle(ui, kRowSize, 886, selected), 212, kRowSize, selected ? 15 : 1, selected);
        hits.push_back({x, 842, 212, 88, HelpKey1 + i});
    }
    outline(24, 842, 636, 88);
    canvas.fill_rect(236, 842, 2, 88, 1);
    canvas.fill_rect(448, 842, 2, 88, 1);
    const char* description = help_key == HelpKey2 ? tr("所有可交互页面：立即全刷。") :
        help_key == HelpKey1 ? tr("正文：上一页。书库、目录、书签、说明：上一屏。") : tr("正文：下一页。书库、目录、书签、说明：下一屏。");
    const int described = wrapped(description, 36, 940, 612, kRowSize);
    title_lines(help_key == HelpKey2 ? tr("休眠准备时忽略 K2，不全刷。") : tr("工具、排版和键盘中不翻动正文。"), 36, 944 + described,
                612, kRowSize, false, std::max(1, (footer_zone - 952 - described) / kRowLine), 3);
    footer_bar("", help_page, kHelpPages.size());
}

void ReaderApp::Impl::begin_storage(bool clear_cache) {
    abandon_content();
    if (counting_job) counting_job->cancel();
    counting_session.reset(); font_scan.reset();
    clear_prefetch();
    if (clear_cache) {
        release_author_fonts();
        invalidate_library_metadata(); clear_library_labels(); dictionary_session.reset();
        custom_prepare_finished = false; custom_prepare_attempts = 0; custom_sleep_image.reset();
    }
    storage_usage = {};
    storage_usage.roots = settings.library_roots;
    message.clear();
    ContentJob::Request request;
    request.kind = clear_cache ? ContentJob::Kind::ClearCache : ContentJob::Kind::StorageScan;
    request.root = root; request.generation = foreground_generation;
    pending_content = std::move(request);
    draw_storage();
    loading(clear_cache ? tr("正在清理缓存…") : tr("正在统计存储空间…"));
}

void ReaderApp::Impl::draw_storage() {
    view = View::StorageSettings;
    hits.clear(); canvas.clear(); header(tr("存储"), Back, tr("设置"));
    const auto& roots = storage_usage.roots;
    const auto size = [this](const std::optional<std::uint64_t> &bytes) { return bytes ? file_size(*bytes) : std::string(tr("未知")); };
    // Hang cao 70 neu vua mot dong, 112 neu gia tri phai xuong dong (o co 36).
    int y = 116;
    const auto row = [&](const std::string& title, const std::string& value, bool bold = false) {
        const int height = text_width(title, kRowSize) + 16 + text_width(value, kRowSize) > 612 ? 112 : 70;
        value_row(0, title, "", value, y, height, bold);
        y += height;
    };
    text(tr("TF 卡"), 36, y, kRowSize, 612, 3); y += kRowLine;
    row(tr("书籍原文件"), size(storage_usage.books));
    row(tr("缓存（可重建）"), size(storage_usage.cache));
    row(tr("可用空间"), size(storage_usage.available), true);
    y += 16;
    text(tr("文件位置"), 36, y, kRowSize, 612, 3); y += kRowLine;
    row(tr("书籍与文章"), roots.size() == 1 ? roots.front() + "/" : tr("多个目录（见设置文件）"));
    row(tr("自行添加的字体"), "Fonts/");
    row(tr("设备设置"), "PicoPage/settings.toml");
    row(tr("阅读进度"), tr("原书旁的 .picopage/"));
    // Ghi chu: ghi chu ve Articles/ chi hien khi con cho (da co trong Huong dan).
    std::vector<std::string> notes{tr("保留书籍、设置和阅读进度。"), tr("清理后首次开书或查词可能较慢。")};
    const std::string first = notice().empty() ? tr("文章可放扫描目录下的 Articles/；保留 PicoPage/。") : message;
    int notes_height = 0;
    for (const auto& value : notes) notes_height += wrapped(value, 36, 0, 612, kRowSize, false) + 6;
    if (y + 16 + notes_height + wrapped(first, 36, 0, 612, kRowSize, false) + 6 <= 1064 || !notice().empty()) {
        notes.insert(notes.begin(), first);
        notes_height += wrapped(first, 36, 0, 612, kRowSize, false) + 6;
    }
    int note_top = std::max(y + 16, 1064 - notes_height);
    for (const auto& value : notes) note_top += wrapped(value, 36, note_top, 612, kRowSize, true, 3) + 6;
    button(ClearCache, tr("清理全部缓存"), 24, 1080, 636, 96);
}

}

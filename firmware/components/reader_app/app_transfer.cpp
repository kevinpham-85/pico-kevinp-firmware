#include "app_impl.h"

namespace pico_page {

void ReaderApp::Impl::draw_import() {
    if (!bookmark_io_ready()) return;
    view = View::Import;
    hits.clear();
    canvas.clear();
    header(tr("网络与传输"), Back, import_from_settings ? tr("设置") : tr("菜单"));
    int y = 118;
    text(tr("USB 文件传输"), 36, y, kRowSize, 612, 3);
    y += kRowLine + 2;
    y += wrapped(tr("电脑可直接管理 TF 卡。传输期间暂停阅读和同步，退出时会重启。"), 36, y, 612, kRowSize) + 16;
    button(UsbStart, tr("开启 USB 传输"), 24, y, 636, 96, false, kRowSize);
    y += 96 + 20;
    canvas.line(36, y, 647, y, 12, 2);
    y += 8;
    text("Wi-Fi", 36, y, kRowSize, 612, 3);
    y += kRowLine + 4;
    std::vector<provision::SavedWifi> networks;
    std::string detail;
    const bool readable = provision::load_networks(root, networks, detail);
    if (!wifi_enabled()) {
        const int off = wrapped(tr("Wi-Fi 已关闭。打开后可以传书和同步。"), 36, y + 8, 612, kRowSize);
        button(WifiSettings, tr("Wi-Fi 设置"), 24, y + off + 28, 636, 96);
    } else if (readable && !networks.empty()) {
        entry_row(WifiSettings, tr("Wi-Fi 设置"), trf("已保存 {count} 个网络", {{"count", std::to_string(networks.size())}}), network_label(), y, 120);
        text(tr("Wi-Fi 传书"), 36, y + 132, kRowSize, 612, 3);
        entry_row(WifiUploadStation, tr("经已保存的 Wi-Fi 传书"), tr("手机连同一网络，传书时仍能上网"), "", y + 190, 120);
        entry_row(WifiUpload, tr("经设备热点传书"), tr("不需要路由器，手机暂时无法访问互联网"), "", y + 310, 120);
    } else {
        const int height = readable ? 88 : 120;
        entry_row(WifiSettings, tr("Wi-Fi 设置"), readable ? "" : tr("PicoPage/network.toml 无效"),
                  readable ? tr("未添加网络") : "", y, height);
        entry_row(WifiUpload, tr("Wi-Fi 传书"), tr("经设备热点，不需要路由器"), "", y + height, 120);
        title_lines(tr("添加 Wi-Fi 后，也可以经已保存的网络传书，手机传书时仍能上网。"), 36, y + height + 136, 612, kRowSize, false,
                    std::max(1, (1000 - (y + height + 136)) / 45), 3);
    }
    if (!notice().empty()) {
        canvas.line(0, 1012, 683, 1012, 1, 3);
        title_lines(message, 36, 1030, 612, kRowSize, false, 3, 1);
    }
}

void ReaderApp::Impl::draw_portal() {
    view = View::Portal;
    hits.clear();
    canvas.clear();
    header(tr("Wi-Fi 传书"), 0, "", portal_closing ? 660 : wifi_link_left() - 16);
    if (!portal_closing) wifi_link(44);
    const auto scheme = portal.url.find("://");
    const auto address = scheme == std::string::npos ? portal.url : portal.url.substr(scheme + 3);
    if (portal.url.empty()) {
        note(portal_closing ? tr("正在结束…") : portal_station ? tr("正在连接已保存的 Wi-Fi…") : tr("正在开启设备热点…"), 200);
    } else if (!portal.network.empty()) {
        text(tr("用手机扫码打开传书页"), 36, 120, kRowSize, 612, 1, true);
        const int description_height = title_lines(trf("手机或电脑需连着「{network}」。", {{"network", portal.network}}), 36, 178, 612, kRowSize, false, 2, 3);
        const int qr_top = 178 + description_height + 16;
        constexpr int qr_size = 340;
        graphics::draw_qr(canvas, portal.url, (684 - qr_size) / 2, qr_top, qr_size);
        center(tr("或在浏览器输入"), 0, qr_top + qr_size + 12, 684, kRowSize, 3);
        center(address, 0, qr_top + qr_size + 12 + kRowLine, 684, kHeaderSize);
        const int line_y = qr_top + qr_size + 24 + kRowLine + 61;
        canvas.line(0, portal_summary_line = line_y, 683, line_y, 1, 3);
        upload_summary(line_y + 16, kRowSize);
    } else {
        // Diem phat song: 2 buoc, moi buoc 1 ma QR 220 + cot chu ben phai rong 324.
        constexpr int qr_size = 220, right = 276, right_width = 372;
        text(tr("1  用手机连接设备热点"), 36, 116, kRowSize, 612, 1, true);
        graphics::draw_qr(canvas, provision::wifi_qr({portal.access_ssid, portal.access_password}), 36, 178, qr_size);
        text(tr("热点名称"), right, 178, kRowSize, right_width, 3);
        text(portal.access_ssid, right, 178 + kRowLine, kRowSize, right_width, 1, true);
        text(tr("密码"), right, 178 + 2 * kRowLine + 8, kRowSize, right_width, 3);
        text(portal.access_password, right, 178 + 3 * kRowLine + 8, kRowSize, right_width, 1, true);
        text(tr("2  连接后扫码打开传书页"), 36, 416, kRowSize, 612, 1, true);
        graphics::draw_qr(canvas, portal.url, 36, 478, qr_size);
        title_lines(tr("或在浏览器输入"), right, 478, right_width, kRowSize, false, 2, 3);
        text(address, right, 478 + 2 * kRowLine, kRowSize, right_width, 1, true);
        title_lines(tr("书籍、字体、锁屏图片"), right, 478 + 3 * kRowLine + 8, right_width, kRowSize, false, 1, 3);
        canvas.line(0, portal_summary_line = 716, 683, 716, 1, 3);
        const int summary_bottom = upload_summary(732, kRowSize);
        title_lines(tr("iPhone 提示无互联网时，选择「不连接互联网使用」，再用浏览器打开上述地址。"), 36, summary_bottom + 8, 612,
                    kRowSize, false, std::max(1, (1064 - summary_bottom - 8) / 45), 3);
    }
    if (!portal_closing) button(PortalStop, tr("结束传书"), 24, 1080, 636, 96);
}

}

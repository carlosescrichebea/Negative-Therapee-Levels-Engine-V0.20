/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "hotfolderpanel.h"
#include <glibmm/keyfile.h>
#include <glibmm/fileutils.h>
#include <glib/gstdio.h>
#include "options.h"
#include "rtscalable.h"
#include "multilangmgr.h"
#include "rtimage.h"
#include "rtengine/negativescannerlook.h"

using namespace rtengine::procparams;
HotfolderPanel::HotfolderPanel(const std::string &state) :
    controller(state), stateDirectory(state), folder(M("HOTFOLDER_FOLDER"), Gtk::FILE_CHOOSER_ACTION_SELECT_FOLDER),
    follow(M("HOTFOLDER_FOLLOW")), startButton(M("HOTFOLDER_START")), pauseButton(M("HOTFOLDER_PAUSE")),
    stopButton(M("HOTFOLDER_STOP")), resumeButton(M("HOTFOLDER_RESUME")), retryButton(M("HOTFOLDER_RETRY")),
    copyButton(M("HOTFOLDER_COPY")), browseButton(M("HOTFOLDER_SHOW_FOLDER"))
{
    set_policy(Gtk::POLICY_NEVER, Gtk::POLICY_AUTOMATIC);
    const int gap = RTScalable::scalePixelSize(16);
    box.set_border_width(RTScalable::scalePixelSize(24));
    box.set_spacing(gap);
    box.set_halign(Gtk::ALIGN_FILL);
    box.set_valign(Gtk::ALIGN_START);
    box.set_hexpand(true);
    auto title = Gtk::manage(new Gtk::Label());
    title->set_markup("<span size='xx-large'><b>" + Glib::Markup::escape_text(M("HOTFOLDER_TITLE")) + "</b></span>");
    title->set_xalign(0.);
    auto titleRow = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(10)));
    titleRow->pack_start(*Gtk::manage(new RTImage("hotfolder-capture", Gtk::ICON_SIZE_DND)), Gtk::PACK_SHRINK);
    titleRow->pack_start(*title, Gtk::PACK_SHRINK);
    box.pack_start(*titleRow, Gtk::PACK_SHRINK);
    const auto buttonIcon = [](Gtk::Button& button, const char* name) {
        auto icon = Gtk::manage(new RTImage(name, Gtk::ICON_SIZE_BUTTON));
        button.set_image(*icon);
        button.set_always_show_image(true);
        return icon;
    };
    const auto checkIcon = [&buttonIcon](Gtk::CheckButton& check, const char* name) {
        check.get_style_context()->add_class("hotfolder-icon-check");
        auto icon = buttonIcon(check, name);
        icon->set_margin_start(RTScalable::scalePixelSize(6));
    };
    buttonIcon(browseButton, "folder-open-small");
    buttonIcon(copyButton, "copy");
    buttonIcon(startButton, "hotfolder-play-small");
    pauseIcon = buttonIcon(pauseButton, "hotfolder-pause-small");
    buttonIcon(stopButton, "hotfolder-stop-small");
    buttonIcon(resumeButton, "gears-play");
    buttonIcon(retryButton, "refresh-small");
    checkIcon(follow, "preview-eye-small");
    sections.set_selection_mode(Gtk::SELECTION_NONE);
    sections.set_min_children_per_line(1);
    sections.set_max_children_per_line(2);
    sections.set_column_spacing(gap);
    sections.set_row_spacing(gap);
    sections.set_hexpand(true);
    sections.set_valign(Gtk::ALIGN_START);
    box.pack_start(sections, Gtk::PACK_SHRINK);
    const auto section = [&](const char *key, const char* icon) {
        auto frame = Gtk::manage(new Gtk::Frame());
        frame->get_style_context()->add_class("hotfolder-section");
        auto heading = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, RTScalable::scalePixelSize(6)));
        heading->get_style_context()->add_class("hotfolder-section-title");
        heading->pack_start(*Gtk::manage(new RTImage(icon, Gtk::ICON_SIZE_BUTTON)), Gtk::PACK_SHRINK);
        auto label = Gtk::manage(new Gtk::Label());
        label->set_markup("<b>" + Glib::Markup::escape_text(M(key)) + "</b>");
        heading->pack_start(*label, Gtk::PACK_SHRINK);
        frame->set_label_widget(*heading);
        frame->set_hexpand(true);
        frame->set_vexpand(true);
        auto content = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_VERTICAL, RTScalable::scalePixelSize(10)));
        content->set_border_width(gap);
        frame->add(*content);
        sections.add(*frame);
        frame->get_parent()->set_can_focus(false);
        return content;
    };
    auto capture = section("HOTFOLDER_SECTION_CAPTURE", "wb-camera-small");
    auto conversion = section("HOTFOLDER_SECTION_CONVERSION", "negative-convert-small");
    auto session = section("HOTFOLDER_SECTION_SESSION", "gears-small");
    auto status = section("HOTFOLDER_SECTION_STATUS", "info");
    folder.set_local_only(true);
    folder.set_tooltip_text(M("HOTFOLDER_FOLDER_TIP"));
    capture->pack_start(folder, Gtk::PACK_SHRINK);
    capture->pack_start(browseButton, Gtk::PACK_SHRINK);
    mode.append(M("HOTFOLDER_COLOR"));
    mode.append(M("HOTFOLDER_BW"));
    mode.append(M("HOTFOLDER_IMPORT_ONLY"));
    mode.set_active(0);
    capture->pack_start(mode, Gtk::PACK_SHRINK);
    capture->pack_start(follow, Gtk::PACK_SHRINK);
    follow.set_active(true);
    auto config = &conversionControls;
    config->set_row_spacing(6);
    config->set_column_spacing(8);
    const char *keys[] = {"TP_RGBLEVELS_AUTO_BRIGHTNESS", "TP_RGBLEVELS_AUTO_WB", "TP_RGBLEVELS_AUTO_FRONTIER",
        "TP_RGBLEVELS_AUTO_MICROCONTRAST", "TP_RGBLEVELS_AUTO_IMPULSE_DENOISE", "TP_RGBLEVELS_AUTO_DENOISE", "TP_SHARPENING_LABEL", "TP_RGBLEVELS_AUTO_POSITIVE_COLOR", "TP_RGBLEVELS_PROTECT_HIGHLIGHTS", "TP_RGBLEVELS_PROTECT_SHADOWS"};
    const char* icons[] = {"wb-sun-small", "negative-rgb-balance-small", "negative-scanner-small",
        "contrastmask-on", "negative-impulse-small", "negative-denoise-small", "detail", "negative-positive-color-small", "warning-highlights", "warning-shadows"};
    int position = 0;
    for (int i : {0, 1, 8, 9, 7, 2, 6, 3, 4, 5}) {
        checks[i] = Gtk::manage(new Gtk::CheckButton(M(keys[i])));
        checkIcon(*checks[i], icons[i]);
        config->attach(*checks[i], position % 2, position / 2, 1, 1);
        ++position;
        checks[i]->signal_toggled().connect(sigc::mem_fun(*this, &HotfolderPanel::changed));
    }
    auto label = Gtk::manage(new Gtk::Label(M("HOTFOLDER_BORDER")));
    label->set_halign(Gtk::ALIGN_START);
    config->attach(*label, 0, 5, 1, 1);
    border.set_range(0., 49.);
    border.set_increments(.1, 1.);
    border.set_digits(1);
    config->attach(border, 1, 5, 1, 1);
    label = Gtk::manage(new Gtk::Label(M("TP_RGBLEVELS_SCANNER_LOOK")));
    label->set_halign(Gtk::ALIGN_START);
    config->attach(*label, 0, 6, 1, 1);
    for (const auto &look : rtengine::negativeScannerLooks())
        scanner.append(look.id, M(look.labelKey));
    scanner.set_active_id("frontier");
    config->attach(scanner, 1, 6, 1, 1);
    conversion->pack_start(*config, Gtk::PACK_SHRINK);
    conversion->pack_start(copyButton, Gtk::PACK_SHRINK);
    auto stabilityRow = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, 8));
    label = Gtk::manage(new Gtk::Label(M("HOTFOLDER_STABILITY")));
    label->set_halign(Gtk::ALIGN_START);
    stabilityRow->pack_start(*label, Gtk::PACK_EXPAND_WIDGET);
    stability.set_range(.5, 30.);
    stability.set_increments(.5, 1.);
    stability.set_digits(1);
    stability.set_value(2.);
    stabilityRow->pack_start(stability, Gtk::PACK_SHRINK);
    capture->pack_start(*stabilityRow, Gtk::PACK_SHRINK);
    auto controls = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, 6));
    for (auto b : {&startButton, &pauseButton, &stopButton})
        controls->pack_start(*b, Gtk::PACK_EXPAND_WIDGET);
    session->pack_start(*controls, Gtk::PACK_SHRINK);
    session->pack_start(resumeButton, Gtk::PACK_SHRINK);
    session->pack_start(retryButton, Gtk::PACK_SHRINK);
    summary.set_line_wrap(true);
    detail.set_line_wrap(true);
    summary.set_max_width_chars(60);
    detail.set_max_width_chars(60);
    summary.set_xalign(0.);
    detail.set_xalign(0.);
    detail.set_selectable(true);
    status->pack_start(summary, Gtk::PACK_SHRINK);
    status->pack_start(detail, Gtk::PACK_SHRINK);
    auto note = Gtk::manage(new Gtk::Label(M("HOTFOLDER_NOTE")));
    note->set_line_wrap(true);
    note->set_max_width_chars(110);
    note->set_xalign(0.);
    box.pack_start(*note, Gtk::PACK_SHRINK);
    for (auto widget : std::array<Gtk::Widget *, 5>{{&folder, &mode, &startButton, &pauseButton, &stopButton}})
        widget->set_size_request(-1, RTScalable::scalePixelSize(34));
    add(box);
    loadSettings();
    conversionControls.set_sensitive(mode.get_active_row_number() != 2);
    copyButton.set_sensitive(mode.get_active_row_number() != 2);
    loading = false;
    startButton.signal_clicked().connect([this] { start(false); });
    resumeButton.signal_clicked().connect([this] { start(true); });
    pauseButton.signal_clicked().connect([this] {controller.pause(!controller.status().paused);update(); });
    stopButton.signal_clicked().connect([this] {controller.stop();update(); });
    retryButton.signal_clicked().connect([this] { controller.retryErrors(); });
    copyButton.signal_clicked().connect(sigc::mem_fun(*this, &HotfolderPanel::useCurrent));
    browseButton.signal_clicked().connect([this] {if(showFolder&&!folder.get_filename().empty())showFolder(folder.get_filename()); });
    folder.signal_file_set().connect(sigc::mem_fun(*this, &HotfolderPanel::changed));
    mode.signal_changed().connect(sigc::mem_fun(*this, &HotfolderPanel::changed));
    scanner.signal_changed().connect(sigc::mem_fun(*this, &HotfolderPanel::changed));
    border.signal_value_changed().connect(sigc::mem_fun(*this, &HotfolderPanel::changed));
    stability.signal_value_changed().connect(sigc::mem_fun(*this, &HotfolderPanel::changed));
    follow.signal_toggled().connect(sigc::mem_fun(*this, &HotfolderPanel::changed));
    updateConnection = controller.updated.connect(sigc::mem_fun(*this, &HotfolderPanel::update));
    show_all_children();
    update();
}
HotfolderPanel::~HotfolderPanel()
{
    controller.shutdown();
    updateConnection.disconnect();
}
HotfolderSettings HotfolderPanel::settings() const
{
    HotfolderSettings s;
    s.params = base;
    auto &n = s.params.negativeLevels;
    n.autoBrightness = checks[0]->get_active();
    n.autoRGBBalance = checks[1]->get_active();
    n.autoFrontier = checks[2]->get_active();
    n.autoMicrocontrast = checks[3]->get_active();
    n.autoImpulseDenoise = checks[4]->get_active();
    n.autoDenoise = checks[5]->get_active();
    n.autoSharpening = checks[6]->get_active();
    n.autoPositiveColor = checks[7]->get_active();
    n.protectHighlights = checks[8]->get_active();
    n.protectShadows = checks[9]->get_active();
    n.border = border.get_value();
    n.scannerLook = scanner.get_active_id().raw();
    n.frontierEnabled = false;
    s.monochrome = mode.get_active_row_number() == 1;
    s.autoConvert = mode.get_active_row_number() != 2;
    s.settleSeconds = stability.get_value();
    return s;
}
void HotfolderPanel::changed()
{
    const bool convert = mode.get_active_row_number() != 2;
    conversionControls.set_sensitive(convert);
    copyButton.set_sensitive(convert);
    if (loading) return;
    controller.configure(settings());
    saveSettings();
}
void HotfolderPanel::saveSettings()
{
    try {
        g_mkdir_with_parents(stateDirectory.c_str(), 0700);
        settings().params.save(Glib::build_filename(stateDirectory, "settings.pp3"));
        Glib::KeyFile data;
        data.set_string("Hotfolder", "Folder", folder.get_filename());
        data.set_boolean("Hotfolder", "Monochrome", mode.get_active_row_number() == 1);
        data.set_boolean("Hotfolder", "AutoConvert", mode.get_active_row_number() != 2);
        data.set_boolean("Hotfolder", "Follow", follow.get_active());
        data.set_double("Hotfolder", "Settle", stability.get_value());
        Glib::file_set_contents(Glib::build_filename(stateDirectory, "settings.ini"), data.to_data());
    } catch (const Glib::Error &e) {
        detail.set_text(e.what());
    }
}
void HotfolderPanel::loadSettings()
{
    auto &n = base.negativeLevels;
    const auto &options = App::get().options();
    if (options.negativeLevelsKeepAutoSettings) {
        n.protectHighlights = options.negativeLevelsRememberedProtectHighlights;
        n.protectShadows = options.negativeLevelsRememberedProtectShadows;
        n.autoBrightness = options.negativeLevelsRememberedBrightness;
        n.autoRGBBalance = options.negativeLevelsRememberedRGBBalance;
        n.autoPositiveColor = options.negativeLevelsRememberedPositiveColor;
        n.autoFrontier = options.negativeLevelsRememberedFrontier;
        n.autoMicrocontrast = options.negativeLevelsRememberedMicrocontrast;
        n.autoImpulseDenoise = options.negativeLevelsRememberedImpulseDenoise;
        n.autoDenoise = options.negativeLevelsRememberedDenoise;
        n.autoSharpening = options.negativeLevelsRememberedSharpening;
    }
    if (options.negativeLevelsBorderLocked) n.border = options.negativeLevelsLockedBorder;
    const auto profile = Glib::build_filename(stateDirectory, "settings.pp3");
    if (Glib::file_test(profile, Glib::FILE_TEST_EXISTS)) base.load(profile);
    checks[0]->set_active(n.autoBrightness);
    checks[1]->set_active(n.autoRGBBalance);
    checks[2]->set_active(n.autoFrontier);
    checks[3]->set_active(n.autoMicrocontrast);
    checks[4]->set_active(n.autoImpulseDenoise);
    checks[5]->set_active(n.autoDenoise);
    checks[6]->set_active(n.autoSharpening);
    checks[7]->set_active(n.autoPositiveColor);
    checks[8]->set_active(n.protectHighlights);
    checks[9]->set_active(n.protectShadows);
    border.set_value(n.border);
    scanner.set_active_id(n.scannerLook);
    try {
        Glib::KeyFile data;
        data.load_from_file(Glib::build_filename(stateDirectory, "settings.ini"));
        folder.set_filename(data.get_string("Hotfolder", "Folder"));
        const bool convert = !data.has_key("Hotfolder", "AutoConvert") || data.get_boolean("Hotfolder", "AutoConvert");
        mode.set_active(convert ? (data.get_boolean("Hotfolder", "Monochrome") ? 1 : 0) : 2);
        follow.set_active(data.get_boolean("Hotfolder", "Follow"));
        stability.set_value(data.get_double("Hotfolder", "Settle"));
    } catch (const Glib::Error &) {
    }
}
void HotfolderPanel::useCurrent()
{
    ProcParams current;
    if (!getCurrent || !getCurrent(current)) {
        detail.set_text(M("HOTFOLDER_NO_PHOTO"));
        return;
    }
    loading = true;
    base = current;
    const auto &n = current.negativeLevels;
    checks[0]->set_active(n.autoBrightness);
    checks[1]->set_active(n.autoRGBBalance);
    checks[2]->set_active(n.autoFrontier);
    checks[3]->set_active(n.autoMicrocontrast);
    checks[4]->set_active(n.autoImpulseDenoise);
    checks[5]->set_active(n.autoDenoise);
    checks[6]->set_active(n.autoSharpening);
    checks[7]->set_active(n.autoPositiveColor);
    checks[8]->set_active(n.protectHighlights);
    checks[9]->set_active(n.protectShadows);
    border.set_value(n.border);
    scanner.set_active_id(n.scannerLook);
    loading = false;
    changed();
    detail.set_text(M("HOTFOLDER_COPIED"));
}
void HotfolderPanel::start(bool resume)
{
    if (folder.get_filename().empty()) {
        detail.set_text(M("HOTFOLDER_SELECT_FOLDER"));
        return;
    }
    saveSettings();
    lastShown = 0;
    shownSession = 0;
    if (controller.start(folder.get_filename(), settings(), resume) && showFolder) showFolder(folder.get_filename());
    update();
}
void HotfolderPanel::update()
{
    for (const auto &result : controller.takeResults()) {
        if (!controller.current(result)) continue;
        std::string reason;
        bool ok = false;
        bool skip = isOpen && isOpen(result.path);
        if (skip) reason = M("HOTFOLDER_OPEN_SKIPPED").raw();
        else
            ok = HotfolderController::publish(result, reason);
        skip = skip || reason == "RAW changed during conversion" || reason == "profile changed during conversion";
        controller.complete(result, ok, reason, skip);
        if (published) {
            bool show = ok && follow.get_active() && (shownSession != result.session || result.sequence > lastShown);
            if (show) {
                shownSession = result.session;
                lastShown = result.sequence;
            }
            published(result, show);
        }
    }
    for (const auto &path : controller.takeReleased())
        if (published) {
            HotfolderResult r;
            r.path = path;
            published(r, false);
        }
    auto s = controller.status();
    folder.set_sensitive(!s.active);
    startButton.set_sensitive(!s.active);
    resumeButton.set_sensitive(!s.active);
    pauseButton.set_sensitive(s.active);
    stopButton.set_sensitive(s.active);
    retryButton.set_sensitive(s.active && s.errors > 0);
    const auto pauseLabel = M(s.paused ? "HOTFOLDER_CONTINUE" : "HOTFOLDER_PAUSE");
    if (pauseButton.get_label() != pauseLabel) {
        pauseButton.set_label(pauseLabel);
        pauseIcon->set_from_icon_name(s.paused ? "hotfolder-play-small" : "hotfolder-pause-small", Gtk::ICON_SIZE_BUTTON);
    }
    std::string state = M(!s.active ? "HOTFOLDER_STOPPED" : s.folderState != HotfolderStatus::FolderState::Available ? "HOTFOLDER_UNAVAILABLE"
                                                        : s.paused                                                   ? "HOTFOLDER_PAUSED"
                                                        : s.busy                                                     ? "HOTFOLDER_PROCESSING"
                                                                                                                     : "HOTFOLDER_WATCHING")
                            .raw();
    summary.set_text(Glib::ustring::compose(M("HOTFOLDER_COUNTS"), state, s.waiting, s.pending, s.completed, s.skipped, s.errors));
    detail.set_text(s.active && s.folderState == HotfolderStatus::FolderState::Replaced      ? M("HOTFOLDER_FOLDER_REPLACED")
                    : s.active && s.folderState == HotfolderStatus::FolderState::Unavailable ? M("HOTFOLDER_FOLDER_UNAVAILABLE")
                    : !s.message.empty()                                                     ? Glib::ustring(s.message)
                    : !s.current.empty()                                                     ? Glib::ustring(Glib::path_get_basename(s.current))
                                                                                             : Glib::ustring());
}

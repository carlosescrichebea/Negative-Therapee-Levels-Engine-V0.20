/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <gtkmm.h>
#include <functional>
#include "hotfolder.h"

class RTImage;

class HotfolderPanel final : public Gtk::ScrolledWindow
{
    HotfolderController controller;
    std::string stateDirectory;
    rtengine::procparams::ProcParams base;
    Gtk::Box box{Gtk::ORIENTATION_VERTICAL, 8};
    Gtk::FlowBox sections;
    Gtk::FileChooserButton folder;
    Gtk::ComboBoxText mode, scanner;
    Gtk::Grid conversionControls;
    Gtk::SpinButton border, stability;
    Gtk::CheckButton follow;
    std::array<Gtk::CheckButton *, 10> checks;
    Gtk::Button startButton, pauseButton, stopButton, resumeButton, retryButton, copyButton, browseButton;
    RTImage* pauseIcon;
    Gtk::Label summary, detail;
    sigc::connection updateConnection;
    unsigned long long lastShown = 0, shownSession = 0;
    bool loading = true;
    HotfolderSettings settings() const;
    void changed();
    void update();
    void loadSettings();
    void saveSettings();
    void useCurrent();
    void start(bool resume);

public:
    std::function<bool(rtengine::procparams::ProcParams &)> getCurrent;
    std::function<bool(const std::string &)> isOpen;
    std::function<void(const std::string &)> showFolder;
    std::function<void(const HotfolderResult &, bool)> published;
    explicit HotfolderPanel(const std::string &stateDirectory);
    ~HotfolderPanel() override;
    bool allows(const std::string &path) const { return !controller.holds(path); }
    bool follows(const HotfolderResult &result) const { return follow.get_active() && controller.current(result); }
    void shutdown() { controller.shutdown(); }
};

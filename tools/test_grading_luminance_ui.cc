// Link with GUI objects except main.cc.o. Arguments: resource directory, temporary PP3.
#include <iostream>
#include <stdexcept>
#include <vector>
#include <gtkmm.h>
#include "rtgui/options.h"
#include "rtgui/multilangmgr.h"
#include "rtgui/paramsedited.h"
#include "rtgui/tools/colortoning.h"

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

struct Listener : ToolPanelListener {
    int edits = 0;
    void refreshPreview(const rtengine::ProcEvent&) override {}
    void panelChanged(const rtengine::ProcEvent&, const Glib::ustring&) override { ++edits; }
    void setTweakOperator(rtengine::TweakOperator*) override {}
    void unsetTweakOperator(rtengine::TweakOperator*) override {}
};

void findControls(Gtk::Container& container, std::vector<Adjuster*>& controls)
{
    for (auto child : container.get_children()) {
        if (auto adjuster = dynamic_cast<Adjuster*>(child)) {
            if (adjuster->get_tooltip_text() == M("TP_COLORTONING_LUMINANCE_TOOLTIP")) controls.push_back(adjuster);
        } else if (auto group = dynamic_cast<Gtk::Container*>(child)) {
            findControls(*group, controls);
        }
    }
}

MyComboBoxText* findMethod(Gtk::Container& container)
{
    for (auto child : container.get_children()) {
        if (auto combo = dynamic_cast<MyComboBoxText*>(child)) {
            if (combo->get_tooltip_text() == M("TP_COLORTONING_METHOD_TOOLTIP")) return combo;
        }
        if (auto group = dynamic_cast<Gtk::Container*>(child)) {
            if (auto combo = findMethod(*group)) return combo;
        }
    }
    return nullptr;
}

int main(int argc, char** argv)
{
    CHECK(argc == 3);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]);
    Options::load();
    Listener listener;
    ColorToning panel;
    panel.setListener(&listener);
    std::vector<Adjuster*> controls;
    findControls(panel, controls);
    CHECK(controls.size() == 3);
    rtengine::procparams::ProcParams original, result, loaded;
    CHECK(original.colorToning.method == "Splitco");
    auto method = findMethod(panel);
    CHECK(method);
    method->set_active(0);
    CHECK(method->get_active_text() == M("TP_COLORTONING_SPLITCOCO"));
    const char* methods[] = {"Splitco", "Lab", "RGBSliders", "RGBCurves", "Splitlr", "LabGrid", "LabRegions"};
    for (int i = 0; i < 7; ++i) {
        auto profile = original;
        profile.colorToning.enabled = true;
        profile.colorToning.method = methods[i];
        panel.read(&profile);
        CHECK(method->get_active_row_number() == i);
        panel.write(&result);
        CHECK(result.colorToning.method == methods[i]);
    }
    auto unused = original;
    unused.colorToning.method = "LabRegions";
    unused.colorToning.enabled = false;
    panel.read(&unused);
    CHECK(method->get_active_row_number() == 0);
    panel.write(&result);
    CHECK(result.colorToning.method == "Splitco" && !result.colorToning.enabled);
    original.colorToning.enabled = true;
    original.colorToning.method = "Splitco";
    panel.read(&original);
    const double values[] = {25., -30., 45.};
    for (int i = 0; i < 3; ++i) {
        controls[i]->setValue(values[i]);
        controls[i]->setEditedState(Edited);
        const int before = listener.edits;
        panel.adjusterChanged(controls[i], values[i]);
        CHECK(listener.edits == before + 1);
    }
    ParamsEdited edited(false);
    panel.write(&result, &edited);
    for (int i = 0; i < 3; ++i) {
        CHECK(result.colorToning.gradingLuminance[i] == values[i]);
        CHECK(edited.colorToning.gradingLuminance[i]);
    }
    CHECK(result.colorToning.redlow == original.colorToning.redlow);
    CHECK(result.colorToning.greenmed == original.colorToning.greenmed);
    CHECK(result.save(argv[2]) == 0 && loaded.load(argv[2]) == 0);
    CHECK(loaded.colorToning.gradingLuminance == result.colorToning.gradingLuminance);
    panel.read(&original);
    for (auto control : controls) CHECK(control->getValue() == 0.);
    panel.read(&loaded);
    for (int i = 0; i < 3; ++i) CHECK(controls[i]->getValue() == values[i]);
    // A partial profile copies only the selected tonal range.
    ParamsEdited partial(false);
    partial.colorToning.gradingLuminance[1] = true;
    auto combined = original;
    partial.combine(combined, loaded, true);
    CHECK(combined.colorToning.gradingLuminance[0] == 0.);
    CHECK(combined.colorToning.gradingLuminance[1] == -30.);
    CHECK(combined.colorToning.gradingLuminance[2] == 0.);
    CHECK(combined.colorToning != original.colorToning);
    ParamsEdited common(true);
    common.initFrom({original, combined});
    CHECK(common.colorToning.gradingLuminance[0]);
    CHECK(!common.colorToning.gradingLuminance[1]);
    CHECK(common.colorToning.gradingLuminance[2]);
    panel.setDefaults(&original);
    panel.neutral_pressed();
    panel.write(&result);
    for (auto value : result.colorToning.gradingLuminance) CHECK(value == 0.);
    panel.setBatchMode(true);
    for (auto control : controls) CHECK(!control->get_sensitive());
    std::cout << "UI luminance: independent controls, history, PP3, partial profiles, undo, reset and batch checks passed\n";
}

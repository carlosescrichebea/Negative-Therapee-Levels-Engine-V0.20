/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <iostream>
#include "rtgui/options.h"
#include "rtgui/tools/negativelevels.h"
#include "rtgui/rtimage.h"
#include "rtengine/negativelevels.h"
#define CHECK(x)                                             \
    do {                                                     \
        if (!(x)) {                                          \
            std::cerr << #x << " line " << __LINE__ << '\n'; \
            std::abort();                                    \
        }                                                    \
    } while (false)
struct Provider : EditDataProvider {
    void getImageSize(int &w, int &h) override
    {
        w = 400;
        h = 200;
    }
    void getPreviewSize(int &w, int &h) override
    {
        w = 200;
        h = 100;
    }
    void getPreviewCenterPos(int &x, int &y) override
    {
        x = 200;
        y = 100;
    }
};
struct Listener : ToolPanelListener {
    int edits = 0;
    void refreshPreview(const rtengine::ProcEvent &) override {}
    void panelChanged(const rtengine::ProcEvent &, const Glib::ustring &) override { ++edits; }
    void setTweakOperator(rtengine::TweakOperator *) override {}
    void unsetTweakOperator(rtengine::TweakOperator *) override {}
};
struct PreviewCoordinates : EditCoordSystem {
    void screenCoordToCropBuffer(double x, double y, int &a, int &b) override
    {
        a = (x - 20) * 2;
        b = (y - 20) * 2;
    }
    void screenCoordToImage(double x, double y, int &a, int &b) override { screenCoordToCropBuffer(x, y, a, b); }
    void imageCoordToScreen(int x, int y, int &a, int &b) override
    {
        a = 20 + x / 2;
        b = 20 + y / 2;
    }
    void imageCoordToCropCanvas(int x, int y, int &a, int &b) override { imageCoordToScreen(x, y, a, b); }
    void imageCoordToCropBuffer(int x, int y, int &a, int &b) override { imageCoordToScreen(x, y, a, b); }
    void imageCoordToCropImage(int x, int y, int &a, int &b) override { imageCoordToScreen(x, y, a, b); }
    int scaleValueToImage(int v) override { return v * 2; }
    float scaleValueToImage(float v) override { return v * 2; }
    double scaleValueToImage(double v) override { return v * 2; }
    int scaleValueToCanvas(int v) override { return v / 2; }
    float scaleValueToCanvas(float v) override { return v / 2; }
    double scaleValueToCanvas(double v) override { return v / 2; }
};
template <class T>
T *find(Gtk::Container &box, const Glib::ustring &name)
{
    for (auto child : box.get_children()) {
        if (auto w = dynamic_cast<T *>(child))
            if (w->get_label() == name) return w;
        if (auto sub = dynamic_cast<Gtk::Container *>(child))
            if (auto w = find<T>(*sub, name)) return w;
    }
    return nullptr;
}
Gtk::ToggleButton *eye(Gtk::Container &box)
{
    for (auto child : box.get_children()) {
        if (auto w = dynamic_cast<Gtk::ToggleButton *>(child))
            if (w->get_accessible()->get_name() == M("TP_RGBLEVELS_PREVIEW_AREA")) return w;
        if (auto sub = dynamic_cast<Gtk::Container *>(child))
            if (auto w = eye(*sub)) return w;
    }
    return nullptr;
}
Adjuster *borderControl(Gtk::Container &box)
{
    for (auto child : box.get_children()) {
        if (auto w = dynamic_cast<Adjuster *>(child))
            if (find<Gtk::Label>(*w, M("TP_RGBLEVELS_BORDER"))) return w;
        if (auto sub = dynamic_cast<Gtk::Container *>(child))
            if (auto w = borderControl(*sub)) return w;
    }
    return nullptr;
}
int main(int argc, char **argv)
{
    CHECK(argc == 3);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]);
    Options::load();
    auto theme = Gtk::IconTheme::get_default();
    theme->append_search_path(Glib::build_filename(argv[1], "icons"));
    Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
    CHECK(theme->has_icon("preview-eye-small"));
    auto &options = App::get().mut_options();
    options.negativeLevelsBorderLocked = false;
    Provider provider;
    Listener listener;
    NegativeLevels panel;
    panel.setEditProvider(&provider);
    panel.setListener(&listener);
    int redraws = 0;
    panel.overlayRedraw = [&]() { ++redraws; };
    auto edit = find<Gtk::ToggleButton>(panel, M("TP_RGBLEVELS_AREA"));
    auto preview = eye(panel);
    auto border = borderControl(panel);
    auto keep = find<Gtk::CheckButton>(panel, M("TP_RGBLEVELS_LOCK_BORDER"));
    CHECK(edit && preview && border && keep);
    CHECK(!dynamic_cast<Gtk::CheckButton *>(preview) && preview->get_label().empty());
    auto icon = dynamic_cast<RTImage *>(preview->get_image());
    CHECK(icon && icon->getIconName() == "preview-eye-small");
    CHECK(icon->get_width() > 0);
    rtengine::procparams::ProcParams pp, result;
    pp.negativeLevels.enabled = true;
    pp.negativeLevels.border = 10.;
    panel.read(&pp);
    edit->set_active(true);
    auto outline = dynamic_cast<EditRectangle *>(panel.getVisibleGeometry()[0]);
    CHECK(outline);
    auto checkShade = [&](bool shaded) {
        auto surface = Cairo::ImageSurface::create(Cairo::FORMAT_ARGB32, 240, 140);
        auto context = Cairo::Context::create(surface);
        context->set_source_rgb(1., 1., 1.);
        context->paint();
        PreviewCoordinates coords;
        outline->drawOuterGeometry(context, nullptr, coords);
        outline->drawInnerGeometry(context, nullptr, coords);
        surface->flush();
        auto pixel = [&](int x, int y) {
            return reinterpret_cast<const uint32_t *>(surface->get_data() + y * surface->get_stride())[x] & 0x00ffffff;
        };
        CHECK(pixel(5, 5) == 0x00ffffff); // The canvas outside the image stays untouched.
        if (shaded) {
            CHECK(pixel(120, 70) == 0x00ffffff); // The metered interior stays untouched.
            const auto value = pixel(25, 25);
            CHECK(value > 0x00606060 && value < 0x00b0b0b0);
        } else
            CHECK(pixel(25, 25) == 0x00ffffff);
    };
    CHECK(panel.isCurrentSubscriber() && !outline->isVisible() && listener.edits == 0);
    checkShade(false);
    CHECK(panel.getCursor(1, 0, 0) == CSCrosshair);
    for (int i = 1; i < 10; ++i)
        CHECK(!panel.getMouseOverGeometry()[i]->isHoverable());
    panel.write(&result);
    CHECK(result.negativeLevels == pp.negativeLevels);
    preview->set_active(true);
    CHECK(!edit->get_active());
    CHECK(panel.isCurrentSubscriber() && listener.edits == 0 && redraws > 0);
    CHECK(outline->isVisible() && outline->topLeft.x == 40 && outline->topLeft.y == 20);
    CHECK(outline->bottomRight.x == 360 && outline->bottomRight.y == 180);
    checkShade(true);
    for (auto geometry : panel.getMouseOverGeometry())
        CHECK(geometry->isHoverable());
    CHECK(panel.getCursor(1, 0, 0) == CSHandOpen && panel.getCursor(2, 0, 0) == CSResizeTopLeft);
    panel.write(&result);
    CHECK(result.negativeLevels == pp.negativeLevels);
    provider.setObject(1);
    provider.posImage = rtengine::Coord(200, 100);
    CHECK(panel.button1Pressed(0));
    CHECK(panel.button1Released());
    panel.write(&result);
    CHECK(listener.edits == 0 && result.negativeLevels == pp.negativeLevels); // A click alone does not create an override.
    preview->set_active(false);
    CHECK(!panel.isCurrentSubscriber());
    pp.negativeLevels.area = {{0.2, 0.2, 0.8, 0.8}};
    panel.read(&pp);
    preview->set_active(true);
    CHECK(outline->topLeft.x == 80 && outline->topLeft.y == 40);
    edit->set_active(true);
    CHECK(!preview->get_active() && !border->get_sensitive());
    checkShade(true);
    CHECK(panel.getMouseOverGeometry().size() == 10);
    for (int i = 2; i <= 9; ++i) {
        auto handle = dynamic_cast<Circle *>(panel.getMouseOverGeometry()[i]);
        CHECK(handle && handle->isHoverable() && !handle->radiusInImageSpace);
    }
    auto drag = [&](int object, int dx, int dy, int modifiers) {
        provider.setObject(object);
        provider.posImage = rtengine::Coord(200, 100);
        provider.deltaImage = rtengine::Coord(dx, dy);
        const int before = listener.edits;
        CHECK(panel.button1Pressed(0));
        if (object == 1) CHECK(panel.getCursor(1, 0, 0) == CSHandClosed);
        CHECK(panel.drag1(modifiers));
        CHECK(listener.edits == before);
        CHECK(panel.button1Released());
        CHECK(listener.edits == before + 1);
        panel.write(&result);
    };
    drag(1, 20, 10, 0);
    CHECK(std::abs(result.negativeLevels.area[0] - 0.25) < 1e-12 && std::abs(result.negativeLevels.area[2] - 0.85) < 1e-12);
    CHECK(std::abs(result.negativeLevels.area[1] - 0.25) < 1e-12 && std::abs(result.negativeLevels.area[3] - 0.85) < 1e-12);
    CHECK(!result.negativeLevels.areaFollowsBorder);
    panel.read(&pp);
    edit->set_active(true);
    drag(5, 40, 0, 0); // Right edge.
    CHECK(std::abs(result.negativeLevels.area[2] - 0.9) < 1e-10 && result.negativeLevels.area[0] == 0.2);
    CHECK(result.negativeLevels.area[1] == 0.2 && result.negativeLevels.area[3] == 0.8);
    panel.read(&pp);
    edit->set_active(true);
    drag(2, 20, 10, GDK_MOD1_MASK);
    CHECK(std::abs(result.negativeLevels.area[0] - 0.25) < 1e-10);
    CHECK(std::abs(result.negativeLevels.area[2] - 0.75) < 1e-10);
    CHECK(std::abs(result.negativeLevels.area[1] - 0.25) < 1e-10);
    CHECK(std::abs(result.negativeLevels.area[3] - 0.75) < 1e-10);
    CHECK(result.save(argv[2]) == 0);
    rtengine::procparams::ProcParams reopened;
    CHECK(reopened.load(argv[2]) == 0);
    CHECK(reopened.negativeLevels.area == result.negativeLevels.area);
    // Cancel restores the prior area, without committing a drag.
    provider.setObject(1);
    provider.deltaImage = rtengine::Coord(20, 0);
    CHECK(panel.button1Pressed(0));
    CHECK(panel.drag1(0));
    const int beforeCancel = listener.edits;
    panel.button3Pressed(0);
    panel.write(&reopened);
    CHECK(reopened.negativeLevels.area == result.negativeLevels.area && listener.edits == beforeCancel);
    CHECK(!preview->get_active() && !edit->get_active() && !panel.isCurrentSubscriber());
    // Redraw a fresh area in reverse, with a single commit on release.
    edit->set_active(true);
    provider.setObject(0);
    provider.posImage = rtengine::Coord(320, 160);
    provider.deltaImage = rtengine::Coord(-240, -120);
    CHECK(panel.button1Pressed(0));
    CHECK(panel.drag1(0));
    CHECK(panel.button1Released());
    panel.write(&result);
    CHECK(result.negativeLevels.area == pp.negativeLevels.area);
    // The preview follows border changes and clears on switching photos.
    auto clear = find<Gtk::Button>(panel, M("TP_RGBLEVELS_AREA_CLEAR"));
    CHECK(clear);
    preview->set_active(true);
    clear->clicked();
    CHECK(preview->get_active());
    CHECK(outline->topLeft.x == 40 && outline->topLeft.y == 20);
    keep->set_active(true);
    CHECK(options.negativeLevelsBorderLocked && options.negativeLevelsLockedBorder == 10.);
    drag(1, 20, 10, 0);
    CHECK(result.negativeLevels.areaFollowsBorder && result.negativeLevels.border == 10. && border->get_sensitive());
    CHECK(std::abs(result.negativeLevels.area[0] - 0.15) < 1e-12 && std::abs(result.negativeLevels.area[2] - 0.95) < 1e-12);
    CHECK(options.negativeLevelsBorderLocked && options.negativeLevelsLockedBorder == 10.);
    const auto moved = result;
    border->setValue(30.);
    panel.adjusterChanged(border, 30.);
    panel.write(&result);
    CHECK(std::abs(result.negativeLevels.area[0] - 0.35) < 1e-12 && std::abs(result.negativeLevels.area[2] - 0.75) < 1e-12);
    CHECK(std::abs(result.negativeLevels.area[1] - 0.35) < 1e-12 && std::abs(result.negativeLevels.area[3] - 0.75) < 1e-12);
    CHECK(options.negativeLevelsLockedBorder == 30.);
    border->setValue(10.);
    panel.adjusterChanged(border, 10.);
    panel.write(&result);
    for (int i = 0; i < 4; ++i)
        CHECK(std::abs(result.negativeLevels.area[i] - moved.negativeLevels.area[i]) < 1e-12);
    CHECK(result.save(argv[2]) == 0);
    CHECK(reopened.load(argv[2]) == 0);
    CHECK(reopened.negativeLevels.area == result.negativeLevels.area && reopened.negativeLevels.areaFollowsBorder);
    options.negativeLevelsLockedBorder = 25.;
    panel.applyLockedBorder(reopened);
    CHECK(reopened.negativeLevels.border == 10.); // Saved local edits survive reopening.
    rtengine::procparams::ProcParams fresh;
    panel.applyLockedBorder(fresh);
    CHECK(fresh.negativeLevels.border == 25. && !fresh.negativeLevels.areaFollowsBorder);
    CHECK((fresh.negativeLevels.area == std::array<double, 4>{{0., 0., 1., 1.}}));
    panel.read(&reopened);
    edit->set_active(true);
    CHECK(!outline->isVisible());
    preview->set_active(true);
    CHECK(!edit->get_active() && outline->isVisible());
    // Direct resize from the eye, Alt symmetry and bounded hand movement.
    pp.negativeLevels.area = {{0., 0., 1., 1.}};
    panel.read(&pp);
    preview->set_active(true);
    drag(2, 20, 10, GDK_MOD1_MASK);
    CHECK(result.negativeLevels.areaFollowsBorder && std::abs(result.negativeLevels.area[0] - 0.15) < 1e-12);
    drag(1, 10000, -10000, 0);
    CHECK(std::abs(result.negativeLevels.area[2] - 1.) < 1e-12 && result.negativeLevels.area[1] == 0.);
    clear->clicked();
    panel.write(&result);
    CHECK(preview->get_active() && !result.negativeLevels.areaFollowsBorder);
    panel.read(&pp);
    CHECK(!preview->get_active() && !panel.isCurrentSubscriber());
    auto pipette = find<Gtk::ToggleButton>(panel, M("TP_RGBLEVELS_PICK_MID"));
    CHECK(pipette);
    pipette->set_active(true);
    CHECK(panel.getMouseOverGeometry()[0]->isHoverable() && outline->isVisible());
    checkShade(false);
    CHECK(!panel.getMouseOverGeometry()[1]->isHoverable());
    preview->set_active(true);
    CHECK(!pipette->get_active());
    CHECK(panel.getMouseOverGeometry()[1]->isHoverable());
    panel.setBatchMode(true);
    CHECK(!panel.isCurrentSubscriber());
    std::cout << "PASS: manual/percentage outside shading, untouched interior/canvas, pipettes, hand move, eight handles/Alt, bounds, cancellation, percentage resize, PP3 and kept percentage\n";
}

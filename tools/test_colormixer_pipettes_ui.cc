// Link with GUI objects except main.cc.o. Arguments: resource directory, temporary PP3.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <gtkmm.h>
#include "rtgui/options.h"
#include "rtgui/cropguilistener.h"
#include "rtgui/cropwindow.h"
#include "rtgui/imageareapanel.h"
#include "rtgui/previewhandler.h"
#include "rtgui/tools/hsvequalizer.h"
#include "rtengine/color.h"
#include "rtengine/colormixerspace.h"
#include "rtengine/iccstore.h"
#include "rtengine/curves.h"
#include "rtengine/dcrop.h"
#include "rtengine/image8.h"
#include "rtengine/imagefloat.h"
#include "rtengine/procparams.h"

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string(#expr) + " line " + std::to_string(__LINE__)); } while (false)
using namespace rtengine;
using namespace rtengine::procparams;

struct Provider : EditDataProvider {
    Crop* crop = nullptr;
    void getImageSize(int& w, int& h) override { w = 192; h = 96; }
    void getPreviewSize(int& w, int& h) override { getImageSize(w, h); }
    void getPreviewCenterPos(int& x, int& y) override { x = 96; y = 48; }
    void subscribe(EditSubscriber* subscriber) override {
        EditDataProvider::subscribe(subscriber);
        if (crop) crop->setEditSubscriber(subscriber);
    }
    void unsubscribe() override {
        EditDataProvider::unsubscribe();
        if (crop) crop->setEditSubscriber(nullptr);
    }
};
struct Listener : ToolPanelListener {
    int edits = 0, refreshes = 0;
    void refreshPreview(const ProcEvent&) override { ++refreshes; }
    void panelChanged(const ProcEvent&, const Glib::ustring&) override { ++edits; }
    void setTweakOperator(TweakOperator*) override {}
    void unsetTweakOperator(TweakOperator*) override {}
};
struct Progress : ProgressListener {
    std::atomic<bool> done{false}, failed{false};
    void setProgress(double) override {}
    void setProgressStr(const Glib::ustring&) override {}
    void setProgressState(bool running) override { if (!running) done = true; }
    void error(const Glib::ustring&) override { failed = true; done = true; }
};
struct CropListener : DetailedCropListener {
    std::vector<unsigned char> pixels;
    void getWindow(int& x, int& y, int& w, int& h, int& skip) override { x = y = 0; w = 192; h = 96; skip = 1; }
    void setDetailedCrop(IImage8* image, IImage8*, const ColorManagementParams&, const CropParams&, const CropGuideParams&,
                         int, int, int, int, int) override {
        pixels.assign(image->data, image->data + image->getWidth() * image->getHeight() * 3);
    }
};
struct CropGUI : CropGUIListener {
    void cropMoved(int&, int&, int&, int&) override {}
    void cropInit(int&, int&, int&, int&) override {}
    void cropResized(int&, int&, int&, int&) override {}
    void cropManipReady() override {}
    bool inImageArea(int x, int y) override { return x >= 0 && y >= 0 && x < 192 && y < 96; }
    double getRatio() const override { return 2.; }
#define RESIZE(name) void name(int&, int&, int&, int&, float) override {}
    RESIZE(cropWidth1Resized) RESIZE(cropWidth2Resized)
    RESIZE(cropHeight1Resized) RESIZE(cropHeight2Resized)
    RESIZE(cropTopLeftResized) RESIZE(cropTopRightResized)
    RESIZE(cropBottomLeftResized) RESIZE(cropBottomRightResized)
#undef RESIZE
};
struct LegacyPipette : EditSubscriber {
    int presses = 0;
    LegacyPipette() : EditSubscriber(ET_PIPETTE) { setEditID(EUID_HSV_H, BT_SINGLEPLANE_FLOAT); }
    bool button1Pressed(int) override { ++presses; action = Action::DRAGGING; return true; }
    bool button1Released() override { action = Action::NONE; return true; }
};
struct SampleBuffer : PipetteBuffer {
    explicit SampleBuffer(EditDataProvider* provider) : PipetteBuffer(provider) {}
    using PipetteBuffer::resize;
};
Gtk::ToggleButton* findButton(Gtk::Container& parent, const Glib::ustring& tooltip)
{
    for (auto child : parent.get_children()) {
        if (auto button = dynamic_cast<Gtk::ToggleButton*>(child)) if (button->get_tooltip_text() == tooltip) return button;
        if (auto container = dynamic_cast<Gtk::Container*>(child)) if (auto button = findButton(*container, tooltip)) return button;
    }
    return nullptr;
}
void sample(Provider& provider, float hue, float saturation = 0.8f)
{
    float r, g, b;
    Color::hsv2rgb(hue, saturation, 0.6f, r, g, b);
    ColorMixerSpace(xyz_sRGB, sRGB_xyz).toWorking(r, g, b);
    provider.setObject(1);
    provider.setPipetteVal1(r); provider.setPipetteVal2(g); provider.setPipetteVal3(b);
    provider.deltaScreen.set(0, 0);
}
double value(const std::vector<double>& curve, int family, int channel)
{
    if (curve.size() == 1 && curve[0] == FCT_Linear) return 0.;
    CHECK(curve.size() == 33);
    return (curve[2 + family * 4] - 0.5) / (channel == 0 ? 1./2400. : 1./200.);
}
void tick()
{
    for (int i = 0; i < 12; ++i) {
        while (Gtk::Main::events_pending()) Gtk::Main::iteration();
        g_usleep(10000);
    }
}
int main(int argc, char** argv)
{
    CHECK(argc == 3);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]); Options::load();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
    Provider provider;
    Listener listener;
    HSVEqualizer panel;
    panel.setEditProvider(&provider); panel.setListener(&listener);
    const char* keys[] = {"TP_COLORMIXER_PICK_HUE", "TP_COLORMIXER_PICK_SAT", "TP_COLORMIXER_PICK_VALUE"};
    Gtk::ToggleButton* buttons[3];
    for (int c = 0; c < 3; ++c) {
        buttons[c] = findButton(panel, M(keys[c])); CHECK(buttons[c]);
        CHECK(buttons[c]->get_image_position() == Gtk::POS_LEFT);
    }
    ProcParams neutral, result;
    neutral.hsvequalizer.enabled = true;
    neutral.icm.workingProfile = "sRGB";
    MyComboBoxText* colorSelector = nullptr;
    for (auto child : panel.get_children()) if (auto combo = dynamic_cast<MyComboBoxText*>(child)) colorSelector = combo;
    CHECK(colorSelector);
    const auto curves = [](const ProcParams& p) {
        return std::array<std::vector<double>, 3>{{p.hsvequalizer.hcurve, p.hsvequalizer.scurve, p.hsvequalizer.vcurve}};
    };
    // Green foliage has a gradual overlap with Yellow, while true yellow stays Yellow.
    for (auto entry : {std::pair<float, int>{60.f, 2}, {84.f, 3}, {90.f, 3}, {120.f, 3}}) {
        panel.read(&neutral); buttons[0]->set_active(true); sample(provider, entry.first / 360.f);
        panel.button1Pressed(0); CHECK(colorSelector->get_active_row_number() == entry.second);
        panel.button1Released();
    }
    // Targeted picking averages only 3x3 pixels, avoiding a yellow background
    // contaminating the green patch under the actual pointer.
    panel.read(&neutral); buttons[0]->set_active(true);
    CHECK(provider.getPipetteRectSize() == 3);
    {
        SampleBuffer buffer(&provider); buffer.resize(9, 9);
        auto pixels = buffer.getImgFloatBuffer(); CHECK(pixels);
        for (int y = 0; y < 9; ++y) for (int x = 0; x < 9; ++x) {
            pixels->r(y, x) = (x >= 3 && x <= 5 && y >= 3 && y <= 5) ? 0.f : 65535.f;
            pixels->g(y, x) = 65535.f; pixels->b(y, x) = 0.f;
        }
        buffer.setReady(); provider.setObject(1);
        buffer.getPipetteData(4, 4, 8); panel.button1Pressed(0);
        CHECK(colorSelector->get_active_row_number() == 2); panel.button1Released();
        buffer.getPipetteData(4, 4, provider.getPipetteRectSize()); panel.button1Pressed(0);
        CHECK(colorSelector->get_active_row_number() == 3); panel.button1Released();
    }
    // A visible foliage green must select Green in every working profile,
    // including legacy profiles upgraded only when the user actually edits.
    for (const char* profile : {"sRGB", "ProPhoto", "Adobe RGB", "Rec2020"}) {
        for (int c = 0; c < 3; ++c) {
            auto leaf = neutral;
            leaf.icm.workingProfile = profile;
            leaf.hsvequalizer.colorManaged = false;
            panel.read(&leaf); buttons[c]->set_active(true);
            panel.write(&result); CHECK(!result.hsvequalizer.colorManaged);
            float r = 100.f * 257.f, g = 125.f * 257.f, b = 80.f * 257.f;
            auto store = ICCStore::getInstance();
            ColorMixerSpace space(store->workingSpaceMatrix(profile), store->workingSpaceInverseMatrix(profile));
            space.toWorking(r, g, b);
            provider.setPipetteVal1(r); provider.setPipetteVal2(g); provider.setPipetteVal3(b);
            provider.setObject(1); provider.deltaScreen.set(0, 0);
            panel.mouseOver(0); CHECK(panel.button1Pressed(0));
            CHECK(colorSelector->get_active_row_number() == 3);
            provider.deltaScreen.y = -40; panel.drag1(0); panel.button1Released(); panel.write(&result);
            CHECK(result.hsvequalizer.colorManaged);
            CHECK(value(curves(result)[c], 3, c) > value(curves(result)[c], 2, c));
        }
    }
    for (int c = 0; c < 3; ++c) {
        panel.read(&neutral);
        const int oldEdits = listener.edits;
        buttons[c]->set_active(true);
        CHECK(provider.getCurrSubscriber() == &panel && panel.getEditID() == EUID_ColorMixer);
        CHECK(panel.getPipetteBufferType() == BT_IMAGEFLOAT && panel.wantsPlainPipetteDrag());
        sample(provider, 0.f); panel.mouseOver(0);
        CHECK(panel.button1Pressed(0) && panel.isDragging());
        // No Ctrl key; hovering a different color while dragging cannot retarget.
        sample(provider, 2.f / 3.f);
        for (int y = -1; y >= -80; --y) { provider.deltaScreen.y = y; panel.drag1(0); }
        CHECK(listener.edits == oldEdits);
        panel.write(&result);
        auto edited = curves(result);
        CHECK(std::abs(value(edited[c], 0, c) - 40.) < 1.e-8);
        for (int i = 1; i < 8; ++i) CHECK(std::abs(value(edited[c], i, c)) < 1.e-8);
        for (int other = 0; other < 3; ++other) if (other != c) CHECK(edited[other] == curves(neutral)[other]);
        panel.button1Released(); CHECK(listener.edits == oldEdits + 1);
        tick(); CHECK(listener.edits == oldEdits + 1); // Final flush has no late duplicate.
        CHECK(provider.getCurrSubscriber() == &panel && buttons[c]->get_active());
        sample(provider, 0.f); panel.button1Pressed(0);
        provider.deltaScreen.y = 80; panel.drag1(0); panel.button1Released();
        panel.write(&result); CHECK(std::abs(value(curves(result)[c], 0, c)) < 1.e-8);
        panel.read(&neutral); buttons[c]->set_active(true); sample(provider, 0.f);
        panel.button1Pressed(GDK_SHIFT_MASK); provider.deltaScreen.y = -40;
        panel.drag1(GDK_SHIFT_MASK); panel.button1Released(); panel.write(&result);
        CHECK(std::abs(value(curves(result)[c], 0, c) - 2.) < 1.e-8);
    }
    // Between families, and around the red/magenta boundary, both neighbors move.
    for (const auto hue : {0.125f, 23.f/24.f}) {
        panel.read(&neutral); buttons[1]->set_active(true); sample(provider, hue);
        panel.button1Pressed(0); provider.deltaScreen.y = -40; panel.drag1(0); panel.button1Released();
        panel.write(&result);
        const int left = hue < 0.5 ? 1 : 7, right = hue < 0.5 ? 2 : 0;
        for (int i = 0; i < 8; ++i) CHECK(std::abs(value(result.hsvequalizer.scurve, i, 1) - ((i == left || i == right) ? 10. : 0.)) < 1.e-8);
    }
    panel.read(&neutral); buttons[0]->set_active(true); sample(provider, 0.f);
    panel.button1Pressed(0); provider.deltaScreen.y = -10000; panel.drag1(0);
    panel.write(&result); CHECK(std::abs(value(result.hsvequalizer.hcurve, 0, 0) - 100.) < 1.e-8);
    provider.deltaScreen.y = -9998; panel.drag1(0); panel.button1Released();
    panel.write(&result); CHECK(std::abs(value(result.hsvequalizer.hcurve, 0, 0) - 99.) < 1.e-8);
    CHECK(result.save(argv[2]) == 0);
    ProcParams loaded; CHECK(loaded.load(argv[2]) == 0 && loaded.hsvequalizer == result.hsvequalizer);
    // Invalid samples, including grayscale and unavailable buffers, never edit.
    for (int invalid = 0; invalid < 4; ++invalid) {
        panel.read(&neutral); buttons[0]->set_active(true); sample(provider, 0.f, invalid == 0 ? 0.f : 0.8f);
        if (invalid == 1) provider.setPipetteVal1(std::numeric_limits<float>::quiet_NaN());
        if (invalid == 2) { provider.setPipetteVal1(-1.f); provider.setPipetteVal2(-1.f); provider.setPipetteVal3(-1.f); }
        if (invalid == 3) provider.setObject(0);
        const int before = listener.edits;
        panel.button1Pressed(0); provider.deltaScreen.y = -40; panel.drag1(0); panel.button1Released();
        panel.write(&result); CHECK(result.hsvequalizer == neutral.hsvequalizer && listener.edits == before);
    }
    // A custom hue curve is preserved and its shift is used when targeting S/V.
    auto custom = neutral;
    custom.hsvequalizer.hcurve = {FCT_MinMaxCPoints, 0., 0.625, 0.35, 0.35, 0.5, 0.625, 0.35, 0.35};
    panel.read(&custom); CHECK(!buttons[0]->get_sensitive() && buttons[1]->get_sensitive());
    buttons[0]->set_active(true); CHECK(!provider.getCurrSubscriber());
    buttons[1]->set_active(true); sample(provider, 2.f/3.f);
    panel.button1Pressed(0); provider.deltaScreen.y = -40; panel.drag1(0); panel.button1Released();
    panel.write(&result); CHECK(result.hsvequalizer.hcurve == custom.hsvequalizer.hcurve);
    CHECK(std::abs(value(result.hsvequalizer.scurve, 7, 1) - 20.) < 1.e-8);
    CHECK(std::abs(value(result.hsvequalizer.scurve, 5, 1)) < 1.e-8);
    // Switching tools flushes a pending final change; reading a different image cancels it.
    panel.read(&neutral); buttons[0]->set_active(true); sample(provider, 0.f);
    panel.button1Pressed(0); provider.deltaScreen.y = -20; panel.drag1(0);
    const int beforeSwitch = listener.edits;
    EditSubscriber other(ET_OBJECTS);
    other.setEditProvider(&provider);
    provider.subscribe(&other); CHECK(!buttons[0]->get_active() && listener.edits == beforeSwitch + 1);
    CHECK(!other.wantsPlainPipetteDrag()); provider.switchOffEditMode();
    buttons[0]->set_active(true); sample(provider, 0.f); panel.button1Pressed(0);
    provider.deltaScreen.y = -40; panel.drag1(0);
    const int beforeRead = listener.edits;
    panel.read(&neutral); tick(); CHECK(!provider.getCurrSubscriber() && listener.edits == beforeRead);
    panel.write(&result); CHECK(result.hsvequalizer == neutral.hsvequalizer);
    auto disabled = neutral; disabled.hsvequalizer.enabled = false;
    panel.read(&disabled); for (auto button : buttons) CHECK(!button->get_sensitive());
    panel.read(&neutral); buttons[0]->set_active(true);
    panel.setBatchMode(true); CHECK(!provider.getCurrSubscriber());
    for (auto button : buttons) CHECK(!button->get_sensitive());
    panel.setBatchMode(false); panel.read(&neutral);

    // Run the actual preview/detail pipeline to verify the RGB buffer is populated
    // before all three HSV corrections, and the rendered image really changes.
    const auto path = std::string(argv[2]) + ".png";
    auto png = Gdk::Pixbuf::create(Gdk::COLORSPACE_RGB, false, 8, 192, 96);
    auto store = ICCStore::getInstance();
    ColorMixerSpace proPhoto(store->workingSpaceMatrix("ProPhoto"), store->workingSpaceInverseMatrix("ProPhoto"));
    float negativeR = 100.f * 257.f, negativeG = 125.f * 257.f, negativeB = 80.f * 257.f;
    proPhoto.toWorking(negativeR, negativeG, negativeB);
    for (auto channel : {&negativeR, &negativeG, &negativeB}) {
        *channel = Color::igammatab_srgb[65535.f - Color::gamma2curve[*channel]];
    }
    proPhoto.toPerceptual(negativeR, negativeG, negativeB);
    const auto byte = [](float v) { CHECK(v >= 0.f && v <= 65535.f); return static_cast<unsigned>(std::round(v / 257.f)); };
    png->fill((byte(negativeR) << 24) | (byte(negativeG) << 16) | (byte(negativeB) << 8) | 255u);
    png->save(path, "png");
    int error = 0;
    auto initial = InitialImage::load(path, false, &error); CHECK(initial && error == 0);
    auto processor = StagedImageProcessor::create(initial);
    Progress progress;
    CropListener cropListener;
    processor->setProgressListener(&progress); processor->setPreviewScale(2);
    provider.crop = static_cast<Crop*>(processor->createCrop(&provider, false));
    provider.crop->setListener(&cropListener); provider.crop->setWindow(0, 0, 192, 96, 1);
    auto params = neutral;
    params.icm.workingProfile = "ProPhoto";
    params.negativeLevels.enabled = true;
    params.wb.enabled = false;
    const auto render = [&](const ProcEvent& event) {
        progress.done = false; progress.failed = false;
        *processor->beginUpdateParams() = params; processor->endUpdateParams(event);
        for (int i = 0; i < 30000 && !progress.done; ++i) g_usleep(1000);
        CHECK(progress.done && !progress.failed); processor->stopProcessing();
        CHECK(provider.crop->isReady() && provider.crop->getImgFloatBuffer());
        CHECK(!cropListener.pixels.empty());
    };
    panel.read(&params); buttons[0]->set_active(true); render(EvPhotoLoaded);
    const auto readSample = [&]() {
        const auto buffer = provider.crop->getImgFloatBuffer();
        const int x = buffer->getWidth()/2, y = buffer->getHeight()/2;
        provider.crop->getPipetteData(x, y, 3); provider.setObject(1); provider.deltaScreen.set(0, 0);
        return std::array<float, 3>{{provider.getPipetteVal1(), provider.getPipetteVal2(), provider.getPipetteVal3()}};
    };
    const auto originalSample = readSample();
    CHECK(std::isfinite(originalSample[0]) && originalSample[0] > originalSample[2] && originalSample[2] > 0.f);
    float nr = originalSample[0], ng = originalSample[1], nb = originalSample[2], hue, saturation, brightness;
    Color::rgb2hsvtc(nr, ng, nb, hue, saturation, brightness);
    CHECK(hue * 60.f < 90.f); // Reproduce the old yellow classification after inversion.
    proPhoto.toPerceptual(nr, ng, nb);
    Color::rgb2hsvtc(nr, ng, nb, hue, saturation, brightness);
    CHECK(hue * 60.f > 90.f && hue * 60.f < 120.f);
    for (int c = 0; c < 3; ++c) {
        buttons[c]->set_active(true); readSample();
        const auto oldPixels = cropListener.pixels;
        CHECK(panel.button1Pressed(0));
        CHECK(colorSelector->get_active_row_number() == 3);
        provider.deltaScreen.y = c == 1 ? 60 : -60;
        panel.drag1(0); panel.button1Released(); panel.write(&params);
        render(c == 0 ? EvHSVEqualizerH : c == 1 ? EvHSVEqualizerS : EvHSVEqualizerV);
        CHECK(originalSample == readSample());
        CHECK(oldPixels != cropListener.pixels);
    }
    // Capture the actual tool, including its three buttons, for visual review.
    auto theme = Gtk::CssProvider::create();
    theme->load_from_path(Glib::build_filename(argv[1], "themes", "TooWaGrey - Dark.css"));
    Gtk::StyleContext::add_provider_for_screen(Gdk::Screen::get_default(), theme, GTK_STYLE_PROVIDER_PRIORITY_USER);
    Gtk::OffscreenWindow window; window.set_default_size(340, -1);
    window.add(*panel.getExpander()); panel.setExpanded(true); window.show_all(); tick();
    CHECK(window.get_pixbuf()); window.get_pixbuf()->save(std::string(argv[2]) + "-tool.png", "png");
    window.remove();
    panel.setEditProvider(nullptr); provider.crop->setListener(nullptr);
    auto crop = provider.crop; provider.crop = nullptr; delete crop;
    {
        // Exercise CropWindow's actual click routing, including clicks without
        // hover events, while retaining Ctrl+drag for the older curve pipettes.
        CropGUI cropGUI;
        PreviewHandler roughPreview;
        ImageAreaPanel viewer;
        auto area = viewer.imageArea;
        area->setPreviewHandler(&roughPreview);
        area->setImProcCoordinator(processor);
        area->setCropGUIListener(&cropGUI);
        Gtk::OffscreenWindow canvas;
        canvas.set_default_size(640, 480); canvas.add(viewer); canvas.show_all(); tick();
        CHECK(area->mainCropWindow);
        panel.read(&neutral); panel.setEditProvider(area); buttons[0]->set_active(true);
        progress.done = false;
        *processor->beginUpdateParams() = neutral; processor->endUpdateParams(EvPhotoLoaded);
        for (int i = 0; i < 30000 && !progress.done; ++i) g_usleep(1000);
        CHECK(progress.done && !progress.failed); processor->stopProcessing(); tick();
        auto window = area->mainCropWindow;
        int x, y, anchorX, anchorY, finalX, finalY;
        window->imageCoordToScreen(96, 48, x, y);
        window->getCropAnchorPosition(anchorX, anchorY);
        area->setObject(0);
        area->setPipetteVal1(-1.f); area->setPipetteVal2(-1.f); area->setPipetteVal3(-1.f);
        window->buttonPress(1, GDK_BUTTON_PRESS, 0, x, y);
        CHECK(panel.isDragging());
        window->pointerMoved(GDK_BUTTON1_MASK, x, y - 30);
        window->buttonRelease(1, GDK_BUTTON_RELEASE, 0, x, y - 30);
        CHECK(!panel.isDragging()); panel.write(&result);
        CHECK(result.hsvequalizer.hcurve != neutral.hsvequalizer.hcurve);
        window->getCropAnchorPosition(finalX, finalY);
        CHECK(anchorX == finalX && anchorY == finalY);
        buttons[1]->set_active(true);
        window->buttonPress(1, GDK_BUTTON_PRESS, 0, x, y);
        window->buttonRelease(1, GDK_BUTTON_RELEASE, 0, x, y + 20);
        panel.write(&result);
        CHECK(result.hsvequalizer.scurve != neutral.hsvequalizer.scurve);
        LegacyPipette legacy;
        legacy.setEditProvider(area); legacy.subscribe();
        CHECK(area->getPipetteRectSize() == 8);
        window->buttonPress(1, GDK_BUTTON_PRESS, 0, x, y);
        window->buttonRelease(1, GDK_BUTTON_RELEASE, 0, x, y);
        CHECK(legacy.presses == 0);
        window->buttonPress(1, GDK_BUTTON_PRESS, GDK_CONTROL_MASK, x, y);
        CHECK(legacy.presses == 1);
        window->buttonRelease(1, GDK_BUTTON_RELEASE, GDK_CONTROL_MASK, x, y);
        area->switchOffEditMode(); panel.setEditProvider(nullptr);
        processor->stopProcessing(); tick(); canvas.remove();
    }
    StagedImageProcessor::destroy(processor);
    std::cout << "PASS: targeted H/S/V, plain drag, locked hue, neighboring families, red wrap, fine adjustment, limits, profiles, custom curves, cancellation, batch and real pre-HSV sampling/rendering\n";
}

/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <giomm.h>
#include <glib/gstdio.h>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>
#include "rtgui/options.h"
#include "rtgui/cachemanager.h"
#include "rtgui/virtualcopy.h"
#include "rtgui/thumbnail.h"
#include "rtgui/thumbnailpreview.h"
#include "rtgui/filebrowserentry.h"
#include "rtgui/filecatalog.h"
#include "rtgui/filepanel.h"
#include "rtgui/editorpanel.h"
#include "rtgui/batchqueue.h"
#include "rtgui/batchqueueentry.h"
#include "rtgui/windows/rtwindow.h"
#include "rtgui/tools/tonecurve.h"
#include "rtgui/rtsurface.h"
#include "rtengine/processingjob.h"
#include "rtengine/image8.h"

#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x) + " line " + std::to_string(__LINE__)); } while (false)
using rtengine::procparams::ProcParams;
using Thumb = std::shared_ptr<Thumbnail>;
Thumb get(const Glib::ustring& identity) { return Thumb(cacheMgr->getEntry(identity), [](Thumbnail* t) { if (t) t->decreaseRef(); }); }
void drain() { while (Gtk::Main::events_pending()) Gtk::Main::iteration(false); }
template<class F> void waitFor(F ready)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(55);
    while (!ready() && std::chrono::steady_clock::now() < end) {
        drain(); std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    drain(); CHECK(ready());
}
template<class T> T* find(Gtk::Container& root, const Glib::ustring& name = "")
{
    for (auto child : root.get_children()) {
        if (auto result = dynamic_cast<T*>(child)) if (name.empty() || child->get_name() == name) return result;
        if (auto box = dynamic_cast<Gtk::Container*>(child)) if (auto result = find<T>(*box, name)) return result;
    }
    return nullptr;
}
EditorPanel* editor(Gtk::Container& root, const Glib::ustring& identity)
{
    GThreadLock lock;
    for (auto child : root.get_children()) {
        if (auto panel = dynamic_cast<EditorPanel*>(child)) if (panel->getIdentity() == identity) return panel;
        if (auto box = dynamic_cast<Gtk::Container*>(child)) if (auto panel = editor(*box, identity)) return panel;
    }
    return nullptr;
}
FileBrowserEntry* tile(FileCatalog& catalog, const Glib::ustring& identity)
{
    for (auto entry : catalog.fileBrowser->getEntries())
        if (entry->filename == identity) return dynamic_cast<FileBrowserEntry*>(entry);
    return nullptr;
}
void confirmNextDialog(int response=Gtk::RESPONSE_YES)
{
    g_timeout_add(20, [](gpointer data) -> gboolean {
        for (auto window : Gtk::Window::list_toplevels()) if (auto dialog = dynamic_cast<Gtk::MessageDialog*>(window)) {
            dialog->response(GPOINTER_TO_INT(data)); return false;
        }
        return true;
    }, GINT_TO_POINTER(response));
}

void selectTile(FileCatalog& catalog, const Glib::ustring& identity)
{
    auto browser = catalog.fileBrowser;
    browser->selectFirst(false);
    for (size_t i = 0; i < browser->getEntries().size() && !tile(catalog, identity)->selected; ++i) {
        browser->selectNext(1, false);
    }
    CHECK(tile(catalog, identity)->selected);
}

Gtk::Menu* contextMenu(FileBrowser& browser)
{
    auto attached=gtk_menu_get_for_attach_widget(GTK_WIDGET(browser.gobj()));CHECK(attached);
    return Glib::wrap(GTK_MENU(attached->data));
}
Gtk::MenuItem* menuLabel(Gtk::Menu& menu,const Glib::ustring& label)
{
    for(auto child:menu.get_children())if(auto item=dynamic_cast<Gtk::MenuItem*>(child)) {
        if(item->get_label()==label)return item;
        if(auto sub=item->get_submenu())if(auto found=menuLabel(*sub,label))return found;
    }
    return nullptr;
}

int main(int argc, char** argv)
{
    CHECK(argc == 5);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]); Options::load(); cacheMgr->init();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    auto& options = App::get().mut_options();
    const Glib::ustring work = argv[3], directory = Glib::build_filename(work, "Galería con acentos");
    g_mkdir_with_parents(directory.c_str(), 0700);
    options.startupDir = STARTUPDIR_CUSTOM; options.startupPath = work;
    options.tabbedUI = std::string(argv[4]) == "tabs"; options.multiDisplayMode = 0;
    options.browseRecursive = false; options.saveParamsFile = true; options.saveParamsCache = true;
    options.favorites.clear(); options.cloneFavoriteTools = false;
    RTWindow window; window.show(); drain();
    const Glib::ustring raw = Glib::build_filename(directory, "Foto á.dng");
    const auto rawBytes = Glib::file_get_contents(argv[2]);
    // A camera portrait has EXIF Orientation=6 with no manual rotation.
    // Test both the first generation and the geometry-only cache path.
    auto cameraBytes = rawBytes;
    const auto little16 = [&cameraBytes](size_t offset) {
        CHECK(offset + 1 < cameraBytes.size());
        return static_cast<unsigned char>(cameraBytes[offset])
            | (static_cast<unsigned char>(cameraBytes[offset + 1]) << 8);
    };
    CHECK(cameraBytes.substr(0, 2) == "II");
    bool orientationPatched = false;
    for (int i = 0; i < little16(8); ++i) {
        const auto offset = size_t(10 + 12 * i);
        if (little16(offset) == 274) {
            cameraBytes[offset + 8] = 6; cameraBytes[offset + 9] = 0;
            orientationPatched = true; break;
        }
    }
    CHECK(orientationPatched);
    const Glib::ustring cameraPortrait = Glib::build_filename(directory, "Vertical de cámara.dng");
    Glib::file_set_contents(cameraPortrait, cameraBytes);
    ProcParams cameraParams;
    const auto cameraCopy = VirtualCopy::create(cameraPortrait, cameraParams);
    for (int pass = 0; pass < 2; ++pass) {
        auto item = get(cameraCopy); CHECK(item);
        int w = 0, h = 160; item->getThumbnailSize(w, h); CHECK(w < h);
        auto turned = cameraParams; turned.coarse.rotate = 90;
        h = 160; item->getThumbnailSize(w, h, &turned); CHECK(w > h);
    }
    CHECK(g_remove(cameraCopy.c_str()) == 0 && g_remove(cameraPortrait.c_str()) == 0);
    std::cout << "PASS: camera EXIF portrait copy in cold and warm caches\n" << std::flush;
    Glib::file_set_contents(raw, rawBytes);
    auto original = get(raw); CHECK(original && !original->isVirtualCopy());
    auto initial = original->getProcParams();
    initial.toneCurve.brightness = 7; initial.toneCurve.contrast = 3;
    initial.coarse.rotate = 90;
    initial.negativeLevels.enabled = true;
    initial.negativeLevels.black = {{.01, .02, .03}};
    initial.negativeLevels.white = {{.9, .92, .95}};
    original->setProcParams(initial);
    const auto originalProfile = Glib::file_get_contents(raw + ".pp3");
    const auto first = VirtualCopy::create(raw, original->snapshotForCopy());
    auto copy = get(first); CHECK(copy && copy.get() != original.get());
    CHECK(copy->getFileName() == raw && copy->getIdentity() == first && copy->isVirtualCopy());
    CHECK(copy->getProfilePath() == first && VirtualCopy::source(first) == raw);
    CHECK(ThumbnailPreview::sameRenderingParams(copy->getProcParams(), initial));
    int previewWidth = 0, previewHeight = 160;
    copy->getThumbnailSize(previewWidth, previewHeight);
    CHECK(previewWidth < previewHeight); // cold virtual-copy cache, before any pixels
    auto alternative = initial; alternative.coarse.rotate = 0;
    previewHeight = 160; copy->getThumbnailSize(previewWidth, previewHeight, &alternative);
    CHECK(previewWidth > previewHeight && copy->getProcParams().coarse.rotate == 90);
    Glib::ustring parsed; unsigned number = 0;
    CHECK(VirtualCopy::parse(first, parsed, number) && parsed == raw && number == 1);
    CHECK(!VirtualCopy::isCopy(raw + ".pp3") && !VirtualCopy::isCopy(raw + ".rtvc-1-invalid.pp3"));
    CHECK(!VirtualCopy::isCopy(first + ".pending"));
    CHECK(!VirtualCopy::exportSuffix(first).empty());
    auto edited = copy->getProcParams(); edited.toneCurve.brightness = -28;
    edited.toneCurve.saturation = 0; edited.negativeLevels.monochrome = true;
    copy->setProcParams(edited);
    const auto second = VirtualCopy::create(raw, copy->snapshotForCopy());
    auto other = get(second); CHECK(other && other.get() != copy.get());
    CHECK(VirtualCopy::exportSuffix(second) != VirtualCopy::exportSuffix(first));
    CHECK(ThumbnailPreview::sameRenderingParams(other->getProcParams(), edited));
    CHECK(ThumbnailPreview::sameRenderingParams(original->getProcParams(), initial));
    CHECK(Glib::file_get_contents(raw + ".pp3") == originalProfile && Glib::file_get_contents(raw) == rawBytes);

    // Copies persist regardless of ordinary sidecar/cache preferences.
    options.saveParamsFile = false; options.saveParamsCache = false; options.paramsLoadLocation = PLL_Cache;
    edited.toneCurve.brightness = -19; copy->setProcParams(edited); copy->loadProcParams();
    CHECK(copy->getProcParams().toneCurve.brightness == -19);
    options.thumbnailRankColorMode = Options::ThumbnailPropertyMode::XMP;
    copy->setRank(5); copy->setColorLabel(2); copy->updateCache(); copy->loadProcParams();
    CHECK(copy->getProcParams().rank == 5 && copy->getProcParams().colorlabel == 2);
    CHECK(!Glib::file_test(Thumbnail::xmpSidecarPath(raw), Glib::FILE_TEST_EXISTS));
    options.thumbnailRankColorMode = Options::ThumbnailPropertyMode::PROCPARAMS;
    copy->clearProcParams(); CHECK(Glib::file_test(first, Glib::FILE_TEST_IS_REGULAR));
    copy->setProcParams(edited);
    options.saveParamsFile = true; options.saveParamsCache = true; options.paramsLoadLocation = PLL_Input;
    CHECK(Glib::file_get_contents(raw + ".pp3") == originalProfile);

    // Physical rename transfers all profiles and updates open cache entries.
    const Glib::ustring renamed = Glib::build_filename(directory, "Renombrada.dng");
    auto oldMD5 = original->getMD5();
    Gio::File::create_for_path(raw)->move(Gio::File::create_for_path(renamed));
    cacheMgr->transferVirtualCopies(raw, oldMD5, renamed, true);
    cacheMgr->renameEntry(raw, oldMD5, renamed);
    CHECK(copy->getFileName() == renamed && copy->getIdentity() != first);
    CHECK(VirtualCopy::list(raw).empty() && VirtualCopy::list(renamed).size() == 2);
    const auto renamedMD5 = original->getMD5();
    Gio::File::create_for_path(renamed)->move(Gio::File::create_for_path(raw));
    cacheMgr->transferVirtualCopies(renamed, renamedMD5, raw, true);
    cacheMgr->renameEntry(renamed, renamedMD5, raw);
    CHECK(copy->getIdentity() == first && copy->getFileName() == raw);
    // A conflicting destination must roll back profiles already moved.
    const Glib::ustring conflict = renamed + second.substr(raw.length());
    Glib::file_set_contents(conflict, "existing profile");
    Gio::File::create_for_path(raw)->move(Gio::File::create_for_path(renamed));
    bool failed = false;
    try { cacheMgr->transferVirtualCopies(raw, original->getMD5(), renamed, true); }
    catch (const Glib::Error&) { failed = true; }
    CHECK(failed && Glib::file_test(first, Glib::FILE_TEST_EXISTS) && Glib::file_test(second, Glib::FILE_TEST_EXISTS));
    CHECK(Glib::file_get_contents(conflict) == "existing profile");
    g_remove(conflict.c_str());
    Gio::File::create_for_path(renamed)->move(Gio::File::create_for_path(raw));
    const Glib::ustring duplicated = Glib::build_filename(directory, "Copia física.dng");
    Gio::File::create_for_path(raw)->copy(Gio::File::create_for_path(duplicated));
    cacheMgr->transferVirtualCopies(raw, original->getMD5(), duplicated, false);
    CHECK(VirtualCopy::list(duplicated).size() == 2 && VirtualCopy::list(raw).size() == 2);
    for (const auto& id : VirtualCopy::list(duplicated)) {
        auto item = get(id); CHECK(item && item->getFileName() == duplicated);
        CHECK(g_remove(id.c_str()) == 0);
    }
    CHECK(g_remove(duplicated.c_str()) == 0);

    // Both versions develop the same bytes through their own preview cache.
    double scale = 1.;
    std::unique_ptr<rtengine::IImage8> originalPreview(original->processAccuratePreview(original->snapshotProcParams(), 96, scale, [] { return false; }));
    std::unique_ptr<rtengine::IImage8> copyPreview(copy->processAccuratePreview(copy->snapshotProcParams(), 96, scale, [] { return false; }));
    CHECK(originalPreview && copyPreview);
    const auto pixelHash = [](rtengine::IImage8& image) {
        return Glib::Checksum::compute_checksum(Glib::Checksum::CHECKSUM_MD5, image.getData(), image.getWidth() * image.getHeight() * 3);
    };
    CHECK(pixelHash(*originalPreview) != pixelHash(*copyPreview));
    std::cout << "PASS: independent profiles, source transfers and distinct rendered thumbnails\n" << std::flush;

    // An export is a snapshot and survives deletion of its virtual-copy profile.
    const auto queuedIdentity = VirtualCopy::create(raw, edited);
    {
        auto queuedThumb = get(queuedIdentity); CHECK(queuedThumb);
        auto job = rtengine::ProcessingJob::create(raw, true, edited);
        auto entry = new BatchQueueEntry(job, edited, queuedIdentity, 160, 120, queuedThumb.get());
        CHECK(entry->filename == raw && entry->sourceIdentity == queuedIdentity);
        auto another = edited; another.toneCurve.brightness = 31;
        auto next = new BatchQueueEntry(rtengine::ProcessingJob::create(raw, true, another), another, queuedIdentity, 160, 120, queuedThumb.get());
        BatchQueue queue(nullptr); queue.addEntries({entry, next});
        CHECK(queue.hasJobs());
        CHECK(entry->savedParamsFile != next->savedParamsFile);
        // A standalone queue fixture must join the shared preview worker
        // before destroying its entries (the application keeps this queue).
        batchQueueEntryUpdater.terminate(); drain();
    }
    CHECK(g_remove(queuedIdentity.c_str()) == 0);
    {
        BatchQueue queue(nullptr); CHECK(queue.loadBatchQueue()); CHECK(queue.getEntries().size() == 2);
        auto entry = dynamic_cast<BatchQueueEntry*>(queue.getEntries()[0]); CHECK(entry);
        CHECK(entry->filename == raw && entry->sourceIdentity == queuedIdentity);
        CHECK(ThumbnailPreview::sameRenderingParams(*entry->params, edited));
        auto job = dynamic_cast<rtengine::ProcessingJobImpl*>(entry->job);
        CHECK(job && job->fname == raw && job->pparams == *entry->params);
        auto next = dynamic_cast<BatchQueueEntry*>(queue.getEntries()[1]); CHECK(next);
        CHECK(next->params->toneCurve.brightness == 31 && entry->params->toneCurve.brightness == edited.toneCurve.brightness);
        batchQueueEntryUpdater.terminate(); drain();
        const auto entries = queue.getEntries(); queue.cancelItems(entries);
    }

    // The real browser discovers copies, opens distinct versions, copies the
    // current editor values, and removes versions without touching the source.
    auto catalog = window.fpanel->fileCatalog;
    catalog->dirSelected(directory, "");
    waitFor([&] { return catalog->fileBrowser->getEntries().size() == 3; });
    CHECK(tile(*catalog, raw) && tile(*catalog, first) && tile(*catalog, second));
    {
        auto browser=catalog->fileBrowser;
        BrowserFilter visible;visible.showTrash=false;visible.showNotTrash=true;browser->applyFilter(visible);
        const auto firstBytes=Glib::file_get_contents(first),secondBytes=Glib::file_get_contents(second);
        const auto originalParams=original->snapshotProcParams();
        CHECK(FileBrowserEntry::virtualCopyIcon&&FileBrowserEntry::virtualCopyIcon->hasSurface());
        auto icons=tile(*catalog,first)->getIconsOnImageArea();
        CHECK(!icons.empty()&&icons.front()==FileBrowserEntry::virtualCopyIcon);
        auto originals=tile(*catalog,raw)->getIconsOnImageArea();
        CHECK(std::find(originals.begin(),originals.end(),FileBrowserEntry::virtualCopyIcon)==originals.end());
        auto badge=tile(*catalog,first);badge->updateBackBuffer();bool found=false;int bx=0,by=0;
        for(int y=badge->getY();y<badge->getY()+badge->getEffectiveHeight()&&!found;++y)
            for(int x=badge->getX();x<badge->getX()+badge->getEffectiveWidth();++x)
                if(std::get<0>(badge->getToolTip(x,y))==M("VIRTUALCOPY_BADGE")){found=true;bx=x;by=y;break;}
        CHECK(found&&!std::get<1>(badge->getToolTip(bx,by)));
        const int ox=badge->getStartX()-badge->getX(),oy=badge->getStartY()-badge->getY();
        badge->setOffset(ox+5,oy+7);CHECK(std::get<0>(badge->getToolTip(bx-5,by-7))==M("VIRTUALCOPY_BADGE"));
        badge->setOffset(ox,oy);
        selectTile(*catalog,raw);browser->rightClicked();auto menu=contextMenu(*browser);
        auto action=find<Gtk::MenuItem>(*menu,"thumbnail-remove-selection");CHECK(action&&action->get_sensitive());
        CHECK(action->get_label()==M("FILEBROWSER_POPUPTRASH"));menu->popdown();
        confirmNextDialog(Gtk::RESPONSE_NO);action->activate();CHECK(!original->getTrashed());
        confirmNextDialog();action->activate();CHECK(original->getTrashed());CHECK(tile(*catalog,raw)->filtered);
        ProcParams persisted;CHECK(persisted.load(raw+App::PARAM_FILE_EXTENSION)==0&&persisted.inTrash);
        CHECK(Glib::file_get_contents(raw)==rawBytes&&Glib::file_get_contents(first)==firstBytes&&Glib::file_get_contents(second)==secondBytes);
        CHECK(ThumbnailPreview::sameRenderingParams(originalParams,original->snapshotProcParams()));
        // Restore through the existing context action, then verify saved state.
        BrowserFilter all;all.showTrash=all.showNotTrash=true;browser->applyFilter(all);
        selectTile(*catalog,raw);browser->rightClicked();menu=contextMenu(*browser);
        auto restore=menuLabel(*menu,M("FILEBROWSER_POPUPUNTRASH"));CHECK(restore&&restore->get_sensitive());menu->popdown();restore->activate();
        CHECK(!original->getTrashed());CHECK(persisted.load(raw+App::PARAM_FILE_EXTENSION)==0&&!persisted.inTrash);catalog->filterChanged();
        // A copy's top-level action has no permanent-RAW/output variants.
        const auto temporary=VirtualCopy::create(raw,initial);catalog->reparseDirectory();waitFor([&]{return tile(*catalog,temporary)!=nullptr;});
        selectTile(*catalog,temporary);browser->rightClicked();menu=contextMenu(*browser);action=find<Gtk::MenuItem>(*menu,"thumbnail-remove-selection");
        CHECK(action&&action->get_label()==M("VIRTUALCOPY_REMOVE"));
        CHECK(!menuLabel(*menu,M("FILEBROWSER_POPUPREMOVE"))->get_visible());menu->popdown();
        confirmNextDialog(Gtk::RESPONSE_NO);action->activate();CHECK(Glib::file_test(temporary,Glib::FILE_TEST_EXISTS));
        confirmNextDialog();action->activate();waitFor([&]{return !tile(*catalog,temporary);});
        CHECK(!Glib::file_test(temporary,Glib::FILE_TEST_EXISTS));
        // A single confirmation handles a mixture without touching siblings.
        const auto mixed=VirtualCopy::create(raw,initial);catalog->reparseDirectory();waitFor([&]{return tile(*catalog,mixed)!=nullptr;});
        selectTile(*catalog,raw);browser->rightClicked();menu=contextMenu(*browser);auto selectAll=menuLabel(*menu,M("FILEBROWSER_POPUPSELECTALL"));CHECK(selectAll);menu->popdown();selectAll->activate();
        browser->rightClicked();menu=contextMenu(*browser);action=find<Gtk::MenuItem>(*menu,"thumbnail-remove-selection");CHECK(action->get_label()==M("VIRTUALCOPY_REMOVE_MIXED"));menu->popdown();
        confirmNextDialog(Gtk::RESPONSE_NO);action->activate();CHECK(!original->getTrashed()&&Glib::file_test(mixed,Glib::FILE_TEST_EXISTS));
        confirmNextDialog();catalog->removeSelectedRequested({tile(*catalog,raw),tile(*catalog,mixed)});
        CHECK(original->getTrashed()&&!Glib::file_test(mixed,Glib::FILE_TEST_EXISTS));
        CHECK(Glib::file_get_contents(first)==firstBytes&&Glib::file_get_contents(second)==secondBytes);
        all.showTrash=all.showNotTrash=true;browser->applyFilter(all);selectTile(*catalog,raw);browser->rightClicked();menu=contextMenu(*browser);restore=menuLabel(*menu,M("FILEBROWSER_POPUPUNTRASH"));CHECK(restore);menu->popdown();restore->activate();catalog->filterChanged();
        waitFor([&]{return browser->getEntries().size()==3&&!tile(*catalog,raw)->filtered;});
        CHECK(ThumbnailPreview::sameRenderingParams(originalParams,original->snapshotProcParams()));
        std::cout<<"PASS: copy badge/tooltip/scroll; contextual labels; cancellation; internal trash persistence/restore; isolated copy removal; mixed selection and unchanged sibling edits\n"<<std::flush;
    }
    CHECK(tile(*catalog, first)->getDesiredPreviewSize().first.width < tile(*catalog, first)->getDesiredPreviewSize().first.height);
    const auto portraitWidth = tile(*catalog, first)->getMinimalWidth();
    auto rotated = copy->snapshotProcParams(); rotated.coarse.rotate = 0;
    copy->setProcParams(rotated);
    waitFor([&] {
        const auto size = tile(*catalog, first)->getDesiredPreviewSize().first;
        return size.width > size.height && tile(*catalog, first)->getMinimalWidth() > portraitWidth;
    });
    // Rotation updates the actual container without switching a notebook page.
    CHECK(tile(*catalog, raw)->getDesiredPreviewSize().first.width < tile(*catalog, raw)->getDesiredPreviewSize().first.height);
    rotated.coarse.rotate = 270; copy->setProcParams(rotated);
    waitFor([&] {
        const auto size = tile(*catalog, first)->getDesiredPreviewSize().first;
        return size.width < size.height;
    });
    rotated.coarse.rotate = 90; copy->setProcParams(rotated);
    std::cout << "PASS: cold portrait copy and immediate independent container rotation without tab switches\n" << std::flush;
    catalog->openRequested({original.get()});
    waitFor([&] { auto e = editor(window, raw); return e && !e->getIsProcessing(); });
    waitFor([&] { GThreadLock lock; auto t=tile(*catalog,raw); return t&&t->activeEditor; });
    const auto verifyFilmstrip=[&](EditorPanel* active,const Glib::ustring& identity) {
        auto entry=tile(*catalog,identity);CHECK(entry&&entry->activeEditor);
        std::vector<std::pair<Glib::ustring,bool>> selection;
        for(auto e:catalog->fileBrowser->getEntries())selection.push_back({e->filename,e->selected});
        if(!options.tabbedUI){GdkEventKey event{};event.keyval=GDK_KEY_b;event.state=GDK_MOD1_MASK;
            CHECK(active->handleShortcutKey(&event));drain();CHECK(active->handleShortcutKey(&event));drain();}
        CHECK(tile(*catalog,identity)->activeEditor);
        for(auto old:selection)CHECK(tile(*catalog,old.first)->selected==old.second);
    };
    verifyFilmstrip(editor(window,raw),raw);
    ProcParams expectedOriginal;
    CHECK(editor(window, raw)->getHotfolderParams(expectedOriginal));
    catalog->openRequested({copy.get()});
    waitFor([&] { auto e = editor(window, first); return e && !e->getIsProcessing(); });
    auto panel = editor(window, first); CHECK(panel && panel->getFileName() == raw);
    waitFor([&] { GThreadLock lock; auto t=tile(*catalog,first); return t&&t->activeEditor; });
    CHECK(!tile(*catalog,raw)->activeEditor);verifyFilmstrip(panel,first);
    auto tools = find<Gtk::Notebook>(*panel, "ToolPanelNotebook"); CHECK(tools);
    tools->set_current_page(1); drain(); // Exposure tools are attached lazily.
    auto tone = find<::ToneCurve>(*panel); CHECK(tone);
    tone->setPrintTone(22, -11, true);
    ProcParams current; CHECK(panel->getHotfolderParams(current));
    CHECK(current.toneCurve.brightness == 22 && current.toneCurve.contrast == -11);
    catalog->virtualCopyRequested({tile(*catalog, first)});
    waitFor([&] { return catalog->fileBrowser->getEntries().size() == 4; });
    Glib::ustring newest;
    for (const auto& id : VirtualCopy::list(raw)) if (id != first && id != second) newest = id;
    CHECK(!newest.empty());
    ProcParams fromCopy; CHECK(fromCopy.load(newest) == 0);
    CHECK(ThumbnailPreview::sameRenderingParams(current, fromCopy));
    catalog->openRequested({original.get()});
    waitFor([&] { auto e = editor(window, raw); return e && !e->getIsProcessing(); });
    ProcParams fromOriginal; CHECK(editor(window, raw)->getHotfolderParams(fromOriginal));
    CHECK(ThumbnailPreview::sameRenderingParams(fromOriginal, expectedOriginal));
    if (options.tabbedUI) CHECK(editor(window, first) != editor(window, raw));
    catalog->openRequested({copy.get()});
    waitFor([&] { auto e = editor(window, first); return e && !e->getIsProcessing(); });
    // Finder/Explorer can remove a copy while the confirmation is open.
    // The directory monitor then deletes the tile before the user responds.
    const auto vanished = VirtualCopy::create(raw, edited);
    catalog->reparseDirectory();
    waitFor([&] { return tile(*catalog, vanished) != nullptr; });
    struct Removal { FileCatalog* catalog; Glib::ustring identity; } removal{catalog, vanished};
    g_timeout_add(20, [](gpointer data) -> gboolean {
        auto state = static_cast<Removal*>(data);
        CHECK(g_remove(state->identity.c_str()) == 0);
        state->catalog->reparseDirectory();
        for (auto window : Gtk::Window::list_toplevels())
            if (auto dialog = dynamic_cast<Gtk::MessageDialog*>(window)) dialog->response(Gtk::RESPONSE_YES);
        return false;
    }, &removal);
    catalog->deleteRequested({tile(*catalog, vanished)}, false, true);
    CHECK(!tile(*catalog, vanished) && Glib::file_test(raw, Glib::FILE_TEST_EXISTS));
    if (const auto screenshot = g_getenv("RT_VIRTUAL_COPY_SCREENSHOT")) {
        if (options.tabbedUI) {
            window.SetMainCurrent(); window.present();
            // Wait for GTK's frame clock to paint the selected page before
            // capturing the window, without depending on offscreen tiles.
            for (int i = 0; i < 100; ++i) { drain(); g_usleep(10000); }
            Gdk::Pixbuf::create(window.get_window(), 0, 0, window.get_allocated_width(), window.get_allocated_height())->save(screenshot, "png");
            CHECK(window.selectEditorPanel(first));
        }
    }
    // Closing a still-open deleted copy must not resurrect its adjustments.
    confirmNextDialog(); catalog->deleteRequested({tile(*catalog, first)}, true, true);
    CHECK(!Glib::file_test(first, Glib::FILE_TEST_EXISTS));
    CHECK(Glib::file_get_contents(raw) == rawBytes && Glib::file_test(second, Glib::FILE_TEST_EXISTS));
    panel = editor(window, first); CHECK(panel);
    panel->saveProfile(); CHECK(!Glib::file_test(first, Glib::FILE_TEST_EXISTS));
    if (options.tabbedUI) window.remEditorPanel(panel);
    else {
        catalog->openRequested({original.get()});
        waitFor([&] { auto e = editor(window, raw); return e && !e->getIsProcessing(); });
    }
    CHECK(!Glib::file_test(first, Glib::FILE_TEST_EXISTS));
    catalog->closeDir(); catalog->dirSelected(directory, "");
    waitFor([&] { return catalog->fileBrowser->getEntries().size() == 3; });
    CHECK(tile(*catalog, raw) && tile(*catalog, second) && tile(*catalog, newest));
    CHECK(Glib::file_get_contents(raw) == rawBytes);
    // Mixed selection: deleting the source must not dereference already
    // removed copy tiles. No other sources are involved in this fixture.
    confirmNextDialog(); catalog->deleteRequested({tile(*catalog, raw), tile(*catalog, second)}, false, true);
    CHECK(!Glib::file_test(raw, Glib::FILE_TEST_EXISTS));
    CHECK(!original->showInFileManager()); // a missing source fails without opening a folder
    CHECK(!Glib::file_test(second, Glib::FILE_TEST_EXISTS) && !Glib::file_test(newest, Glib::FILE_TEST_EXISTS));
    std::cout << "PASS: independent profiles/cache, preferences, XMP isolation, rename/rollback, queued snapshots, real gallery/editor, latest edits, safe deletion and reload (" << argv[4] << ")\n";
}

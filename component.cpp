#include "infinite.h"
#include <atomic>
#include <filesystem>
#include <memory>
#include <foobar2000/SDK/foobar2000.h>
#include <foobar2000/SDK/library_callbacks.h>

DECLARE_COMPONENT_VERSION("Infinite", "0.3.0", "Continue the playing playlist with related tracks from the Media Library.");
VALIDATE_COMPONENT_FILENAME("foo_infinite.dll");

namespace {
using namespace infinite;
namespace fs = std::filesystem;
fs::path dataDir() {
    string profile = core_api::get_profile_path();
    if (profile.starts_with("file://")) profile.erase(0,7);
    return fs::u8path(profile)/"foo_infinite_data";
}
#ifdef _WIN32
fs::path analyzerPath() {
    auto bundled=fs::u8path(core_api::get_my_full_path()).parent_path()/"infinite_analyzer.exe";
    std::error_code ec;
    if (fs::is_regular_file(bundled,ec)) return bundled;
    return dataDir()/"analyzer"/"Scripts"/"python.exe";
}
constexpr GUID analyzeId = {0x2e9be126,0x54b3,0x447b,{0xb0,0xc2,0xfb,0xa5,0x0c,0xf1,0xc1,0x42}};
#endif
constexpr GUID orderId = {0x1f10c288,0x06fb,0x41f6,{0x8a,0x73,0xaa,0x71,0x3c,0x6a,0xd5,0x76}};
constexpr GUID toggleId = {0xf3bb31a4,0xd80c,0x41d7,{0xba,0x4a,0x5d,0xe2,0xea,0xf5,0x69,0xa4}};
constexpr GUID menuId = {0x6d808a7c,0x306c,0x4897,{0x95,0x79,0x70,0x00,0x95,0x14,0x45,0x83}};
constexpr GUID linkId = {0x25909074,0x701d,0x4504,{0x9d,0xb9,0xc4,0x58,0xd3,0x65,0x67,0xf2}};
constexpr GUID unlinkId = {0x25909075,0x701d,0x4504,{0x9d,0xb9,0xc4,0x58,0xd3,0x65,0x67,0xf2}};
cfg_string savedGroups({0x2b906bc8,0xefd1,0x4e7c,{0xb0,0x96,0xdd,0xda,0x13,0xf9,0x69,0x53}}, "");

string key(const metadb_handle_ptr& h) {
    return std::to_string(h->get_subsong_index()) + "|" + h->get_path();
}
bool musicPath(const string& path) {
    if (!path.starts_with("file://") && path.find("://")!=string::npos) return false;
    for (size_t end=path.find_last_of("\\/"); end!=string::npos && end>0; ) {
        auto start = path.find_last_of("\\/",end-1);
        auto name = words(path.substr(start+1,end-(start+1)));
        if (name=="sample packs" || name=="sample pack" || name=="archive guide") return false;
        end = start;
    }
    return true;
}
Track readTrack(const metadb_handle_ptr& h, const AudioIndex* index=nullptr) {
    Track t;
    t.id = key(h);
    string path = h->get_path();
    auto slash = path.find_last_of("\\/");
    t.folder = path.substr(0,slash);
    t.eligible = musicPath(path);
    if (index && t.eligible && !h->get_subsong_index()) {
        auto stat = h->get_filestats();
        t.audio=index->find(path,stat.m_size,stat.m_timestamp);
    }
    metadb_info_container::ptr ref;
    string version;
    if (h->get_info_ref(ref)) {
        auto& info = ref->info();
        auto tag = [&](const char* name) -> string {
            auto p = info.meta_get(name,0);
            return p ? p : "";
        };
        t.title = tag("TITLE");
        t.artist = tag("ARTIST");
        if (t.artist.empty()) t.artist = tag("ALBUM ARTIST");
        t.album = tag("ALBUM");
        t.genre = tag("GENRE");
        t.label = tag("LABEL");
        if (t.label.empty()) t.label = tag("PUBLISHER");
        t.isrc = tag("ISRC");
        t.recording = tag("MUSICBRAINZ_TRACKID");
        version = tag("VERSION");
    }
    if (t.title.empty()) {
        t.title = path.substr(slash+1);
        t.title = t.title.substr(0,t.title.rfind('.'));
    }
    prepare(t,version);
    return t;
}
struct Catalog {
    metadb_handle_list handles;
    Tracks tracks;
    std::unique_ptr<AudioIndex> audio;
};
std::shared_ptr<Catalog> cache;
bool enabled = false;
std::atomic_uint64_t revision{0};
Set removed;
GUID sessionList = {};
bool appending = false;

struct Position {
    size_t list, row, count;
    GUID guid;
    bool get() {
        auto pm = playlist_manager_v5::get();
        if (!enabled || pm->playback_order_get_active() != 0 ||
            !pm->get_playing_item_location(&list,&row) || pm->playlist_lock_is_present(list)) return false;
        count = pm->playlist_get_item_count(list);
        guid = pm->playlist_get_guid(list);
        return row < count && count-row <= 3;
    }
};

void refill(uint64_t ticket) {
    Position pos;
    if (ticket != revision || !pos.get()) return;
    auto pm = playlist_manager_v5::get();
    if (pos.guid != sessionList) { removed.clear(); sessionList = pos.guid; }
    auto catalog = cache;
    if (!catalog) {
        catalog = std::make_shared<Catalog>();
        library_manager::get()->get_all_items(catalog->handles);
    }
    auto groups = decode(savedGroups.get().c_str());
    size_t history = 50;
    for (auto& g : groups) history = (std::max)(history,g.size());
    size_t start = pos.row > history ? pos.row-history : 0;
    std::vector<metadb_handle_ptr> tail;
    for (size_t i=start;i<pos.count;++i) tail.push_back(pm->playlist_get_item_handle(pos.list,i));
    fb2k::splitTask([=, excluded=removed] {
        try {
            if (catalog->tracks.empty()) {
                std::ifstream file(dataDir()/"audio-v1.bin",std::ios::binary);
                if (file) {
                    try { catalog->audio=std::make_unique<AudioIndex>(file); }
                    catch (const std::exception& e) { FB2K_console_formatter() << "Infinite: " << e.what() << ". Using tags."; }
                }
                size_t matched=0;
                catalog->tracks.reserve(catalog->handles.get_count());
                for (size_t i=0;i<catalog->handles.get_count();++i) {
                    if (ticket != revision || fb2k::mainAborter().is_aborting()) return;
                    catalog->tracks.push_back(readTrack(catalog->handles[i],catalog->audio.get()));
                    if (catalog->tracks.back().audio) ++matched;
                }
                if (catalog->audio) FB2K_console_formatter() << "Infinite: audio vectors matched " << matched << " tracks.";
            }
            Tracks context;
            for (auto& h : tail) context.push_back(readTrack(h,catalog->audio.get()));
            auto picks = recommend(catalog->tracks,context,pos.row-start,groups,excluded,std::random_device{}());
            fb2k::inMainThread([=] {
                Position now;
                if (ticket != revision || !now.get() || now.guid != pos.guid ||
                    now.row != pos.row || now.count != pos.count) return;
                cache = catalog;
                if (picks.empty()) {
                    if (now.row+1 == now.count) console::print("Infinite: no eligible tracks. Check Media Library and linked tracks.");
                    return;
                }
                auto manager = playlist_manager_v5::get();
                metadb_handle_list batch;
                for (auto i : picks) batch.add_item(catalog->handles[i]);
                manager->playlist_undo_backup(now.list);
                struct Guard { Guard(){ appending=true; } ~Guard(){ appending=false; } } guard;
                if (!manager->playlist_add_items(now.list,batch,pfc::bit_array_false()))
                    console::print("Infinite: playlist rejected new items.");
            });
        } catch (const std::exception& e) { FB2K_console_formatter() << "Infinite: " << e.what(); }
    });
}

void schedule() {
    auto ticket = ++revision;
    if (enabled) fb2k::inMainThread([ticket]{ refill(ticket); });
}
void disable() {
    enabled = false;
    ++revision;
    removed.clear();
    cache.reset();
}
std::unordered_set<fb2k::toolbarDropDownNotify*> orderListeners;
void notifyOrder() {
    auto snapshot=orderListeners;
    for (auto* listener : snapshot)
        if (orderListeners.contains(listener)) listener->selectionChanged();
}

void setInfinite(bool value) {
    if (value == enabled) return;
    if (value) {
        if (!library_manager::get()->is_library_enabled()) {
            popup_message::g_show("Add a music folder in Preferences > Media Library first.","Infinite");
            notifyOrder();
            return;
        }
        auto pm=playlist_manager::get();
        if (pm->playback_order_get_active()!=0) pm->playback_order_set_active(0);
        enabled=true;
        schedule();
    } else disable();
    notifyOrder();
}

// The host owns its playback-order list. Expose those entries and a virtual last entry.
class Order : public fb2k::toolbarDropDown {
public:
    GUID getGuid() override { return orderId; }
    void getShortName(pfc::string_base& out) override { out="Order"; }
    void getLongName(pfc::string_base& out) override { out="Playback Order (Infinite)"; }
    size_t getNumValues() override { return playlist_manager::get()->playback_order_get_count()+1; }
    void getValue(size_t i,pfc::string_base& out) override {
        auto pm=playlist_manager::get();
        out=i<pm->playback_order_get_count() ? pm->playback_order_get_name(i) : "Infinite";
    }
    void setSelectedIndex(size_t i) override {
        auto pm=playlist_manager::get();
        const auto count=pm->playback_order_get_count();
        if (i==count) setInfinite(true);
        else if (i<count) {
            if (enabled) disable();
            if (i!=pm->playback_order_get_active()) pm->playback_order_set_active(i);
            else notifyOrder();
        }
    }
    size_t getSelectedIndex() override {
        auto pm=playlist_manager::get();
        return enabled ? pm->playback_order_get_count() : pm->playback_order_get_active();
    }
    void addNotify(fb2k::toolbarDropDownNotify* n) override { orderListeners.insert(n); }
    void removeNotify(fb2k::toolbarDropDownNotify* n) override { orderListeners.erase(n); }
    void onDropDown() override {}
};
service_factory_single_t<Order> toolbarOrder;

class Events : public play_callback_impl_base, public playlist_callback_impl_base {
public:
    Events() : play_callback_impl_base(flag_on_playback_new_track | flag_on_playback_stop),
        playlist_callback_impl_base(flag_on_items_added | flag_on_items_removing | flag_on_items_removed |
          flag_on_items_reordered | flag_on_items_replaced | flag_on_playback_order_changed) {}
    void on_playback_new_track(metadb_handle_ptr) override { schedule(); }
    void on_playback_stop(play_control::t_stop_reason) override { ++revision; }
    void on_playback_order_changed(size_t order) override {
        if (order && enabled) disable();
        notifyOrder();
    }
    void edited(size_t list) {
        if (enabled && !appending && playlist_manager::get()->get_playing_playlist()==list) schedule();
    }
    void on_items_added(size_t list,size_t,metadb_handle_list_cref,const bit_array&) override { edited(list); }
    void on_items_removed(size_t list,const bit_array&,size_t,size_t) override { edited(list); }
    void on_items_reordered(size_t list,const size_t*,size_t) override { edited(list); }
    void on_items_replaced(size_t list,const bit_array&,const pfc::list_base_const_t<t_on_items_replaced_entry>&) override { edited(list); }
    void on_items_removing(size_t list,const bit_array& mask,size_t,size_t) override {
        if (!enabled) return;
        auto pm = playlist_manager_v5::get();
        if (pm->playlist_get_guid(list) != sessionList) return;
        metadb_handle_list gone;
        pm->playlist_get_items(list,gone,mask);
        for (size_t i=0;i<gone.get_count();++i) removed.insert(key(gone[i]));
    }
};
class LibraryEvents : public library_callback_dynamic_impl_base {
    void refresh() { if (enabled) { cache.reset(); schedule(); } }
    void on_items_added(metadb_handle_list_cref) override { refresh(); }
    void on_items_removed(metadb_handle_list_cref) override { refresh(); }
    void on_items_modified(metadb_handle_list_cref) override {
        if (!library_callback::is_modified_from_hook()) refresh();
    }
};
class Lifecycle : public initquit {
    std::unique_ptr<Events> events;
    std::unique_ptr<LibraryEvents> library;
    void on_init() override {
        events = std::make_unique<Events>();
        library = std::make_unique<LibraryEvents>();
    }
    void on_quit() override { disable(); library.reset(); events.reset(); }
};
initquit_factory_t<Lifecycle> init;

class Toggle : public mainmenu_commands {
public:
    t_uint32 get_command_count() override { return 1; }
    GUID get_command(t_uint32) override { return toggleId; }
    GUID get_parent() override { return mainmenu_groups::playback; }
    void get_name(t_uint32,pfc::string_base& out) override { out="Infinite"; }
    bool get_description(t_uint32,pfc::string_base& out) override {
        out="Use default playback order and append related tracks to the playing playlist."; return true;
    }
    bool get_display(t_uint32 i,pfc::string_base& out,t_uint32& flags) override {
        get_name(i,out); flags = enabled ? flag_checked : 0; return true;
    }
    void execute(t_uint32,ctx_t) override { setInfinite(!enabled); }
};
mainmenu_commands_factory_t<Toggle> toggle;

#ifdef _WIN32
bool scanning=false;
void scanLibrary() {
    if (scanning) return;
    auto handles=std::make_shared<metadb_handle_list>();
    library_manager::get()->get_all_items(*handles);
    auto exe=analyzerPath(), dir=dataDir();
    scanning=true;
    console::print("Infinite: analyzing local audio. Playback can continue.");
    fb2k::splitTask([handles,exe,dir] {
        string message;
        bool updated=false;
        try {
            fs::create_directories(dir);
            auto list=dir/"library.txt";
            std::ofstream file;
            file.exceptions(std::ios::failbit|std::ios::badbit);
            file.open(list,std::ios::binary|std::ios::trunc);
            for (size_t i=0;i<handles->get_count();++i) {
                auto h=(*handles)[i];
                string path=h->get_path();
                if (h->get_subsong_index() || !musicPath(path)) continue;
                if (path.starts_with("file://")) path.erase(0,7);
                file<<path<<'\n';
            }
            file.close();
            std::wstring command=L"\""+exe.wstring()+L"\"";
            if (exe.filename()=="python.exe")
                command+=L" -I -X utf8 \""+(dir/"analyzer"/"analyze.py").wstring()+L"\"";
            command+=L" --output \""+dir.wstring()+L"\" --manifest \""+list.wstring()+L"\"";
            STARTUPINFOW si{};
            si.cb=sizeof(si);
            PROCESS_INFORMATION pi{};
            if (!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,
                    CREATE_NO_WINDOW|BELOW_NORMAL_PRIORITY_CLASS,nullptr,dir.c_str(),&si,&pi))
                throw std::runtime_error("could not start the audio analyzer");
            CloseHandle(pi.hThread);
            while (WaitForSingleObject(pi.hProcess,250)==WAIT_TIMEOUT) {
                if (fb2k::mainAborter().is_aborting()) { CloseHandle(pi.hProcess); return; }
            }
            DWORD code=1;
            GetExitCodeProcess(pi.hProcess,&code);
            CloseHandle(pi.hProcess);
            updated=code==0 || code==2;
            message=code==0 ? "Audio index updated." :
                code==2 ? "Index updated with skipped files. See foo_infinite_data/analysis-errors.txt." :
                "Analysis failed. Check the local files and analyzer installation.";
        } catch (const std::exception& e) { message=e.what(); }
        fb2k::inMainThread([updated,message] {
            scanning=false;
            if (updated) { cache.reset(); schedule(); }
            FB2K_console_formatter() << "Infinite: " << message.c_str();
        });
    });
}

class Analyze : public mainmenu_commands {
public:
    t_uint32 get_command_count() override { return 1; }
    GUID get_command(t_uint32) override { return analyzeId; }
    GUID get_parent() override { return mainmenu_groups::library; }
    void get_name(t_uint32,pfc::string_base& out) override { out="Analyze audio for Infinite"; }
    bool get_description(t_uint32,pfc::string_base& out) override {
        out="Update audio similarity for new and changed local tracks. See View > Console for results.";
        return true;
    }
    bool get_display(t_uint32 i,pfc::string_base& out,t_uint32& flags) override {
        std::error_code ec;
        if (!fs::is_regular_file(analyzerPath(),ec)) return false;
        get_name(i,out);
        flags=scanning ? flag_disabled : 0;
        if (scanning) out="Analyzing audio for Infinite...";
        return true;
    }
    void execute(t_uint32,ctx_t) override { scanLibrary(); }
};
mainmenu_commands_factory_t<Analyze> analysisCommand;
#endif
contextmenu_group_popup_factory menu(menuId,contextmenu_groups::root,"Infinite",0);
class Link : public contextmenu_item_simple {
public:
    GUID get_parent() override { return menuId; }
    unsigned get_num_items() override { return 2; }
    GUID get_item_guid(unsigned i) override { return i ? unlinkId : linkId; }
    void get_item_name(unsigned i,pfc::string_base& out) override {
        out = i ? "Unlink tracks" : "Always recommend together";
    }
    bool get_item_description(unsigned i,pfc::string_base& out) override {
        out = i ? "Dissolve groups containing selected tracks." : "Keep selected tracks together in playlist order.";
        return true;
    }
    bool context_get_display(unsigned i,metadb_handle_list_cref data,pfc::string_base& out,unsigned& flags,const GUID& caller) override {
        if (data.get_count() < (i ? 1u : 2u)) return false;
        if (i) {
            auto groups = decode(savedGroups.get().c_str());
            Set linked;
            for (auto& group : groups) linked.insert(group.begin(),group.end());
            bool found = false;
            for (size_t k=0; k<data.get_count() && !found; ++k) found=linked.contains(key(data[k]));
            if (!found) return false;
        }
        return contextmenu_item_simple::context_get_display(i,data,out,flags,caller);
    }
    void context_command(unsigned i,metadb_handle_list_cref data,const GUID&) override {
        auto groups = decode(savedGroups.get().c_str());
        IDs ids;
        for (size_t k=0;k<data.get_count();++k) ids.push_back(key(data[k]));
        Set selected(ids.begin(),ids.end());
        if (i) {
            std::erase_if(groups,[&](const auto& g){return intersects(g,selected);});
        } else {
            if (ids.size()<2 || selected.size()!=ids.size()) {
                popup_message::g_show("Select at least two distinct tracks.","Infinite"); return;
            }
            for (size_t k=0;k<data.get_count();++k) {
                if (!library_manager::get()->is_item_in_library(data[k]) || !readTrack(data[k]).eligible) {
                    popup_message::g_show("Select local tracks in the Media Library.","Infinite"); return;
                }
            }
            for (auto& g : groups) if (intersects(g,selected)) {
                popup_message::g_show("Unlink the existing group before changing its order or members.","Infinite"); return;
            }
            groups.push_back(std::move(ids));
        }
        savedGroups = encode(groups).c_str();
        schedule();
    }
};
contextmenu_item_factory_t<Link> linkCommands;
} // namespace

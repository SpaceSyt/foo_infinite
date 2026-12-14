#pragma once
#include "audio.h"
#include <algorithm>
#include <cstdint>
#include <cctype>
#include <cstring>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace infinite {
using std::string;
using IDs = std::vector<string>;
using Groups = std::vector<IDs>;
using Set = std::unordered_set<string>;

struct Track {
    string id, title, artist, album, genre, label, folder, recording, isrc;
    string family, collection;
    Audio audio;
    bool instrumental = false, variant = false, eligible = true;
};

// Keep UTF-8 text intact and normalize common title separators and full-width brackets.
inline string words(string value) {
    for (auto mark : {"（","）","【","】","［","］","「","」","　","／","－","–","—","〜","～","・"}) {
        size_t p = 0;
        while ((p = value.find(mark,p)) != string::npos) value.replace(p,strlen(mark)," ");
    }
    string out;
    bool space = false;
    for (unsigned char c : value) {
        if (c < 128 && !std::isalnum(c)) { space = true; continue; }
        if (space && !out.empty()) out += ' ';
        space = false;
        out += char(c >= 'A' && c <= 'Z' ? c + 32 : c);
    }
    return out;
}

inline void prepare(Track& t, const string& version = {}) {
    t.artist = words(t.artist);
    for (auto token : {" feat ", " ft ", " featuring "}) {
        auto p = t.artist.find(token);
        if (p != string::npos) t.artist.resize(p);
    }
    auto parent = t.folder.find_last_of("\\/");
    if (parent != string::npos) t.collection = t.folder.substr(0,parent);
    t.album = words(t.album);
    t.genre = words(t.genre);
    t.label = words(t.label);
    if (t.artist=="unknown artist" || t.artist=="未知艺术家") t.artist.clear();
    if (t.genre=="unknown" || t.genre=="未知流派") t.genre.clear();
    auto title = words(t.title);
    auto marked = " " + title + " " + words(version) + " ";
    for (auto token : {" instrumental "," instrumentals "," inst "," off vocal "," offvocal ",
                       " no vocal "," karaoke "," backing track "," minus one "," vo less ",
                       " インスト "," インストゥルメンタル "," カラオケ "," オフボーカル "," 伴奏 "})
        if (marked.find(token) != string::npos) t.instrumental = true;

    // Match the annotation, including named remixers, without stripping ordinary subtitles.
    auto raw = t.title;
    while (!raw.empty() && (raw.back()=='-' || raw.back()=='~' || raw.back()==' ')) raw.pop_back();
    auto cut = raw.find_last_of("([{~");
    if (cut == string::npos) cut = raw.rfind(" -");
    for (auto mark : {"（","【","［"," - "," – "," — "," ～"," 〜"}) {
        auto p = raw.rfind(mark);
        if (p != string::npos && (cut == string::npos || p > cut)) cut = p;
    }
    auto suffix = cut == string::npos ? string{} : " " + words(t.title.substr(cut)) + " ";
    for (auto token : {" instrumental "," inst "," karaoke "," off vocal "," offvocal ",
                       " remix "," rmx "," mix "," extended "," edit "," remaster "," remastered ",
                       " version "," ver "," vip "," rework "," radio edit "," bootleg "," dub ",
                       " acoustic "," live "," reprise "," cover "," short "," long "," tv size ",
                       " game size "," original mix "," album mix "," full ver "," リミックス ",
                       " インスト "," カラオケ "," 伴奏 "}) {
        if (suffix.find(token) != string::npos && cut > 0) {
            title = words(t.title.substr(0,cut));
            t.variant = true;
            break;
        }
    }
    for (auto token : {" instrumental"," inst"," off vocal"," offvocal"," karaoke"," extended mix",
                       " extended version"," original mix"," radio edit"," album version"," short ver",
                       " long ver"," full ver"," remastered"," vip"," remix"," bootleg"," カラオケ"," インスト"}) {
        if (title.size() > strlen(token) && title.ends_with(token)) {
            title.resize(title.size()-strlen(token));
            t.variant = true;
        }
    }
    if (!version.empty()) t.variant = true;
    if (t.instrumental && cut != string::npos && cut > 0) title = words(raw.substr(0,cut));
    if (!title.empty()) t.family = (t.artist.empty() ? t.folder : t.artist) + "\t" + title;
    else t.family = t.id;
}

inline Groups decode(const string& data) {
    Groups out;
    size_t pos = 0;
    while (pos < data.size()) {
        auto end = data.find('\n', pos);
        auto row = data.substr(pos, end - pos);
        IDs group;
        for (size_t i = 0; i < row.size();) {
            auto j = row.find('\t',i);
            group.push_back(row.substr(i,j-i));
            if (j == string::npos) break;
            i = j+1;
        }
        if (group.size() >= 2) out.push_back(std::move(group));
        if (end == string::npos) break;
        pos = end+1;
    }
    return out;
}
inline string encode(const Groups& groups) {
    string out;
    for (const auto& group : groups) {
        for (const auto& id : group) { out += id; out += '\t'; }
        if (!group.empty()) out.back() = '\n';
    }
    return out;
}
inline bool intersects(const IDs& group, const Set& ids) {
    return std::any_of(group.begin(),group.end(),[&](auto& id){return ids.contains(id);});
}

inline int affinity(const Track& a, const Track& b) {
    int score = 0;
    if (!a.artist.empty() && a.artist == b.artist) score += 6;
    if (!a.genre.empty() && a.genre == b.genre) score += 5;
    if (!a.label.empty() && a.label == b.label) score += 3;
    if (!a.collection.empty() && a.collection == b.collection) score += 2;
    if ((!a.album.empty() && a.album == b.album) ||
        (!a.folder.empty() && a.folder == b.folder)) score += 1;
    if (a.audio && b.audio) {
        const float cosine=std::inner_product(a.audio->begin(),a.audio->end(),b.audio->begin(),0.0f);
        score += int(std::lround(26*std::clamp(cosine,-1.f,1.f)));
    }
    return score;
}

using Tracks = std::vector<Track>;
struct Seen {
    Set paths, families, recordings, isrcs;
    std::unordered_set<std::string_view> vectors;
    static std::string_view signature(const Track& t) {
        return {reinterpret_cast<const char*>(t.audio->data()),sizeof(Embedding)};
    }
    void add(const Track& t) {
        if (t.audio) vectors.insert(signature(t));
        paths.insert(t.id);
        families.insert(t.family);
        if (!t.recording.empty()) recordings.insert(t.recording);
        if (!t.isrc.empty()) isrcs.insert(t.isrc);
    }
    bool has(const Track& t) const {
        return (t.audio && vectors.contains(signature(t))) ||
            paths.contains(t.id) || families.contains(t.family) ||
            recordings.contains(t.recording) || isrcs.contains(t.isrc);
    }
};

// tail ends at the last queued playlist row. current is the playing row in that snapshot.
inline std::vector<size_t> recommend(const Tracks& library, const Tracks& tail, size_t current,
                                    const Groups& groups, const Set& removed, uint32_t seed) {
    std::vector<size_t> result;
    if (current >= tail.size() || tail.size()-current > 3) return result;
    std::unordered_map<string,size_t> byId;
    Set grouped;
    Seen originals, blocked, linked;
    for (auto& g : groups) grouped.insert(g.begin(),g.end());
    for (size_t i=0; i<library.size(); ++i) {
        const auto& t = library[i];
        if (removed.contains(t.id)) blocked.add(t);
        if (!t.eligible) continue;
        if (grouped.contains(t.id)) {
            byId.emplace(t.id,i);
            linked.add(t);
        }
        else if (!t.instrumental && !t.variant) originals.add(t);
    }
    using Unit = std::vector<size_t>;
    std::vector<Unit> choices;
    for (auto& group : groups) {
        Unit unit;
        for (auto& id : group) {
            if (!byId.contains(id) || removed.contains(id)) break;
            unit.push_back(byId.at(id));
        }
        if (unit.size() != group.size()) continue; // Never split an incomplete group.
        // If the user started the group manually, complete its matching prefix at the tail.
        auto match = std::find(group.begin(),group.end(),tail.back().id);
        if (match != group.end() && match+1 != group.end()) {
            size_t n = size_t(match-group.begin())+1;
            if (tail.size() >= n && std::equal(group.begin(),match+1,tail.end()-n,
                [](const string& id,const Track& t){return id == t.id;}))
                result.insert(result.end(), unit.begin()+n,unit.end());
        }
        choices.push_back(std::move(unit));
    }
    for (size_t i=0; i<library.size(); ++i) {
        const auto& t = library[i];
        if (t.eligible && !t.instrumental && !linked.has(t) &&
            !(t.variant && originals.has(t))) choices.push_back({i});
    }
    for (size_t i=current; i<tail.size(); ++i) blocked.add(tail[i]);
    for (auto i : result) blocked.add(library[i]);
    Seen recent;
    for (size_t i=0; i<current; ++i) recent.add(tail[i]);
    std::mt19937 rng(seed);
    while (result.size() < 5) {
        const auto& last = result.empty() ? tail.back() : library[result.back()];
        const Unit* best = nullptr;
        int bestScore = -1;
        for (const auto& unit : choices) {
            bool repeat = false, skip = false;
            for (auto i : unit) {
                if (blocked.has(library[i])) { skip = true; break; }
                repeat |= recent.has(library[i]);
            }
            if (skip || (repeat && !result.empty())) continue;
            const auto& t = library[unit.front()];
            int score = affinity(t,last)*3 + affinity(t,tail[current])*2;
            if (current) score += affinity(t,tail[current-1]);
            if (!t.artist.empty() && last.artist == t.artist) score -= 12;
            if (repeat) {
                // In a small library recycle the least recently represented unit first.
                size_t lastUse = 0;
                for (size_t n=0; n<current; ++n) {
                    for (auto i : unit) {
                        const auto& member = library[i];
                        if ((tail[n].audio && member.audio && *tail[n].audio==*member.audio) ||
                            tail[n].family==member.family || tail[n].id==member.id ||
                            (!member.isrc.empty() && tail[n].isrc==member.isrc) ||
                            (!member.recording.empty() && tail[n].recording==member.recording))
                            lastUse = n;
                    }
                }
                score = int((std::min)(size_t(50), current-lastUse))*16;
            } else score += 1000;
            score += int(rng()%22);
            if (score > bestScore) { bestScore = score; best = &unit; }
        }
        if (!best) break;
        for (auto i : *best) { result.push_back(i); blocked.add(library[i]); }
        if (recent.has(library[best->front()])) break;
    }
    return result;
}
} // namespace infinite

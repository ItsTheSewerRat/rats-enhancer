// SPDX-License-Identifier: MIT
#pragma once
#include "capture.hpp"
#include <array>

namespace silverpalace::ui_capture {
struct FontNames {
    struct Face { const char* typeface; const char* asset; };

    // The font face names are stable even if a composite has been replaced.
    // Common_Art reports "Unnamed" in its full-name record. Its typographic
    // family is Mirra Auriolic. Martian is a separate, selectable face.
    static constexpr std::array<Face,5> english{{
        {"Inter 18pt", "SPUIFace_EN_Default"},
        {"EB Garamond", "SPUIFace_EN_Serif"},
        {"Mirra Auriolic", "SPUIFace_Common_Art"},
        {"Trajan Pro 3 Bold", "SPUIFace_Common_Numeric"},
        {"SPUISerif Regular", "SPUIFace_Martian"}
    }};
    std::array<Face,5> faces = english;

private:
    // Validate the entire standalone SFNT envelope before passing a private
    // copy to the font renderer. Collections and compressed fonts are not SFNTs.
    static bool ValidFace(const std::vector<uint8_t>& bytes) {
        const auto word = [&](size_t i) { return uint32_t(bytes[i]) << 8 | bytes[i+1]; };
        const auto dword = [&](size_t i) { return word(i) << 16 | word(i+2); };
        if (bytes.size() < 12) return false;
        const bool otto = dword(0) == 0x4f54544f;
        const auto count = word(4);
        if ((!otto && dword(0) != 0x10000) || count < 7 || count > 128 || 12+16*count > bytes.size()) return false;
        // A directory is sorted by tag, not by the location of each table.
        std::array<std::pair<uint32_t,uint32_t>,128> ranges{};
        uint32_t previous = 0, glyphs = 0, metrics = 0, metricBytes = 0, locationBytes = 0;
        uint32_t locationSize = 0, names = 0, maps = 0, outlines = 0;
        uint32_t sum = 0;
        for (size_t i = 0; i < 12+16*count; i += 4) sum += dword(i);
        for (size_t i = 0; i < count; ++i) {
            const auto entry = 12+16*i;
            const auto tag = dword(entry), start = dword(entry+8), length = dword(entry+12);
            if (tag <= previous || start % 4 || start < 12+16*count || start >= bytes.size()
                    || !length || length > bytes.size()-start) return false;
            previous = tag;
            ranges[i] = {start,start+length};
        }
        std::sort(ranges.begin(),ranges.begin()+count);
        for (size_t i = 1; i < count; ++i)
            if (ranges[i-1].second > ranges[i].first) return false;
        for (size_t i = 12; i < 12+16*count; i += 16) {
            const auto start = dword(i+8), length = dword(i+12);
            const std::string_view tag(reinterpret_cast<const char*>(bytes.data()+i),4);
            uint32_t checksum = 0;
            // The final table may omit its zero padding on disk.
            size_t j = start;
            for (; j+4 <= start+length; j += 4) checksum += dword(j);
            for (; j < start+length; ++j) checksum += uint32_t(bytes[j]) << (24-8*(j%4));
            sum += checksum;
            if (tag == "head") {
                if (length < 54 || dword(start) != 0x10000 || dword(start+12) != 0x5f0f3cf5
                        || word(start+18) < 16 || word(start+18) > 16384 || word(start+50) > 1) return false;
                locationSize = 2+2*word(start+50);
                checksum -= dword(start+8);
            } else if (tag == "maxp") {
                if (length < (otto ? 6u : 32u) || dword(start) != (otto ? 0x5000u : 0x10000u)) return false;
                glyphs = word(start+4);
            } else if (tag == "hhea") {
                if (length < 36) return false;
                metrics = word(start+34);
            } else if (tag == "hmtx") metricBytes = length;
            else if (tag == "name") {
                if (length < 6 || word(start) > 1) return false;
                names = word(start+2);
                const auto strings = word(start+4);
                if (strings < 6+12*names || strings > length) return false;
                for (auto row = start+6; row < start+6+12*names; row += 12)
                    if (word(row+8)+word(row+10) > length-strings) return false;
            } else if (tag == "cmap") {
                if (length < 4 || word(start)) return false;
                maps = word(start+2);
                if (4+8*maps > length) return false;
                for (auto row = start+4; row < start+4+8*maps; row += 8)
                    if (dword(row+4) < 4+8*maps || dword(row+4) > length-4) return false;
            } else if (tag == "loca") locationBytes = length;
            else if (otto ? tag == "CFF " || tag == "CFF2" : tag == "glyf") ++outlines;
            if (checksum != dword(i+4)) return false;
        }
        return names && maps && locationSize && metrics && metrics <= glyphs && metricBytes >= 2*(metrics+glyphs)
            && outlines == 1 && (otto || locationBytes == locationSize*(glyphs+1)) && sum == 0xb1b0afba;
    }

    static std::vector<uint8_t> SharedData(Session& s, uintptr_t location) {
        std::array<uintptr_t,2> ref{}, check{};
        Array data{}, again{};
        constexpr int limit = 32*1024*1024;
        if (!s.Value(location,&ref) || !Pointer(ref[0]) || !Pointer(ref[1]) || ref[0] == ref[1]
                || !s.Value(ref[0],&data) || !Pointer(data.data) || data.count < 124
                || data.capacity < data.count || data.capacity > limit) return {};
        std::array<uint8_t,12> header{};
        if (!s.Value(data.data,&header) || (std::memcmp(header.data(),"OTTO",4) && std::memcmp(header.data(),"\0\1\0\0",4))) return {};
        std::vector<uint8_t> bytes(data.count);
        if (!s.Read(data.data,bytes.data(),bytes.size()) || !std::equal(header.begin(),header.end(),bytes.begin())
                || !s.Value(ref[0],&again) || again.data != data.data || again.count != data.count || again.capacity != data.capacity
                || !s.Value(location,&check) || check != ref || !ValidFace(bytes)) return {};
        return bytes;
    }

public:
    // The global manager preloads .ufont payloads separately from UFontFace.
    // The transient face implements IFontFaceInterface directly. Its generated
    // object name is not the asset name. Use the cache's FSoftObjectPath key.
    static std::vector<uint8_t> Cached(Session& s, uintptr_t managerHandle, std::string_view expected) {
        if (!Pointer(managerHandle) || !s.super_offset_ || s.case_names_
                || !expected.starts_with("SPUIFace_") || expected.size() > 32) return {};
        s.BeginWidgetRead();
        uintptr_t manager = 0;
        Object owner{}, cache{}, face{};
        Slot ownerSlot{}, cacheSlot{}, faceSlot{};
        if (!s.Value(managerHandle,&manager) || !s.Live(manager,&owner,&ownerSlot) || (owner.flags & 0x30)
                || s.Path(owner.type) != "/Script/SPGameFramework.SPGlobalFontManager") return {};
        const auto& props = s.Properties(owner.type);
        const auto object = s.ObjectField(manager,props,"ResidentFontCache");
        if (!object || !s.Live(object,&cache,&cacheSlot) || (cache.flags & 0x30)
                || s.Path(cache.type) != "/Script/SPGameFramework.SPFontResidentCache") return {};
        const auto& fields = s.Properties(cache.type);
        const auto it = fields.find("ResidentFaces");
        if (it == fields.end() || it->second.type != "MapProperty" || it->second.owner != cache.type
                || it->second.size != 0x50) return {};
        struct Entry {
            uint32_t package, packageNumber, asset, assetNumber;
            Array subpath;
            uintptr_t value;
            uint32_t links[2];
        };
        static_assert(sizeof(Entry) == 0x30);
        const auto lookup = [&]() -> uintptr_t {
            std::vector<Entry> entries;
            if (!s.MapEntries(object+it->second.offset,&entries,256)) return 0;
            uintptr_t result = 0;
            for (const auto& entry : entries) {
                if (!Pointer(entry.value) || entry.assetNumber || entry.packageNumber || entry.subpath.count
                        || s.Name(entry.asset) != expected) continue;
                const auto package = s.Name(entry.package);
                if (!package.starts_with("/Game/Font/") || !package.ends_with("/"+std::string(expected))) continue;
                if (result) return 0;
                result = entry.value;
            }
            return result;
        };
        const auto address = lookup();
        int32_t size = 0;
        uintptr_t interfaceTable = 0;
        if (!address || !s.Live(address,&face,&faceSlot) || (face.flags & 0x30)
                || s.Path(face.type) != "/Script/SPGameFramework.SPResidentFontFace"
                || !s.Value(face.type+s.super_offset_+0x18,&size) || size < 0x40 || size > 0x100
                || !s.Value(address+0x28,&interfaceTable) || !s.InImage(interfaceTable)) return {};

        // Only the UObject and the interface at 0x28 have fixed offsets.
        // Accept a single validated FFontFaceData shared reference within
        // this instance's reflected size. Never retain game-owned pointers.
        std::vector<uint8_t> bytes;
        for (int32_t offset=0x30; offset+16<=size; offset+=8) {
            auto candidate = SharedData(s,address+offset);
            if (candidate.empty()) continue;
            if (!bytes.empty()) return {};
            bytes = std::move(candidate);
        }
        uintptr_t held = 0;
        Object current{};
        if (bytes.empty() || !s.Value(managerHandle,&held) || held != manager
                || !s.Live(Identity{manager,owner.index,ownerSlot.serial,owner.type},&current) || current != owner
                || s.ObjectField(manager,props,"ResidentFontCache") != object
                || !s.Live(Identity{object,cache.index,cacheSlot.serial,cache.type},&current) || current != cache
                || lookup() != address || !s.Live(Identity{address,face.index,faceSlot.serial,face.type},&current)
                || current != face) return {};
        return bytes;
    }

    // Only the already-loaded game face supplied by the UI is eligible.
    // There is no reflected byte getter. A different private layout is a miss.
    static std::vector<uint8_t> Resident(Session& s, uintptr_t handle, std::string_view expected) {
        if (!Pointer(handle) || !s.super_offset_ || !expected.starts_with("SPUIFace_") || expected.size() > 32) return {};
        s.BeginWidgetRead();
        uintptr_t address = 0;
        Object face{}, type{}, package{};
        Slot slot{};
        if (!s.Value(handle,&address) || !s.Live(address,&face,&slot) || (face.flags & 0x30) || face.number
                || s.Name(face.name) != expected || !s.Live(face.type,&type)
                || s.Path(type.type) != "/Script/CoreUObject.Class" || s.Path(face.type) != "/Script/Engine.FontFace"
                || !s.Live(face.outer,&package) || package.outer || s.Path(package.type) != "/Script/CoreUObject.Package") return {};
        const auto packageName = s.Name(package.name,package.number);
        if (!packageName.starts_with("/Game/Font/") || !packageName.ends_with("/"+std::string(expected))) return {};

        int32_t size = 0;
        if (!s.Value(face.type+s.super_offset_+0x18,&size) || size != 0x90) return {};
        std::map<std::string,Property> fields;
        if (!s.Fields(face.type,&fields,false)) {
            fields.clear();
            if (!s.Fields(face.type,&fields,true)) return {};
        }
        for (const auto& [_,prop] : fields)
            if (prop.offset < 0x68 && prop.offset+prop.size > 0x58) return {};
        const auto field = [&](const char* name, const char* kind, int offset, int width) {
            const auto it = fields.find(name);
            return it != fields.end() && it->second.owner == face.type && it->second.type == kind
                && it->second.offset == offset && it->second.size == width;
        };
        if (!field("SourceFilename","StrProperty",0x30,16) || !field("LoadingPolicy","EnumProperty",0x41,1)
                || !field("DescendOverriddenValue","IntProperty",0x4c,4) || !field("bIsDescendOverridden","BoolProperty",0x50,1)
                || !field("bEnableDistanceFieldRendering","BoolProperty",0x68,1)
                || !field("MinDistanceFieldPpem","IntProperty",0x6c,4)) return {};

        // The aligned gap between these two flags admits exactly one pair
        // of pointers. Do not search surrounding fields or the allocation.
        auto bytes = SharedData(s,address+0x58);
        Object current{};
        uintptr_t held{};
        if (bytes.empty() || !s.Value(handle,&held) || held != address
                || !s.Live(Identity{address,face.index,slot.serial,face.type},&current) || current != face) return {};
        return bytes;
    }

    void Update(Session& s) {
        const auto root = s.RefreshMainWidget();
        if (!root) return;
        const auto manager = s.ObjectField(root->manager.address, s.Properties(root->manager.type), "FontManager");
        Object object{};
        if (!manager || !s.Live(manager, &object) || s.Path(object.type) != "/Script/SPGameFramework.SPGlobalFontManager") return;
        const auto& fields = s.Properties(object.type);
        const auto active = fields.find("ActiveProfile");
        if (active == fields.end() || active->second.type != "StructProperty" || active->second.size != 0x78) return;
        const auto profile = manager + active->second.offset;
        uint32_t langId{};
        if (!s.Value(profile, &langId)) return;
        auto code = s.Name(langId);
        // The game reports c_en, c_zhhk, etc. Several locales share a pack.
        for (auto& ch : code) if (ch >= 'a' && ch <= 'z') ch -= 'a'-'A';
        if (code.starts_with("C_")) code.erase(0,2);
        if (code.size() < 2 || code == "NONE") return;
        code.resize(2);
        faces = ForLanguage(code);
    }

    static std::array<Face,5> ForLanguage(std::string_view code) {
        // Only the first two faces vary by pack. Other supported Latin
        // languages share the English pair.
        auto faces = english;
        if (code == "JA") {
            faces[0] = {"Source Han Sans JP Regular", "SPUIFace_JA_Default"};
            faces[1] = {"TsukushiMincho-B-TT", "SPUIFace_JA_Serif"};
        } else if (code == "KO") {
            faces[0] = {"KoPubWorldBatang_Pro Medium", "SPUIFace_KO_Default"};
            faces[1] = {"Noto Serif CJK KR Medium", "SPUIFace_KO_Serif"};
        } else if (code == "RU") {
            faces[0] = {"PT Sans Regular", "SPUIFace_RU_Default"};
            faces[1] = {"Cormorant Garamond Medium", "SPUIFace_RU_Serif"};
        } else if (code == "TH") {
            faces[0] = {"Ekkamai Vibe Bold", "SPUIFace_TH_Default"};
            faces[1] = {"Pridi Regular", "SPUIFace_TH_Serif"};
        } else if (code == "ZH") {
            faces[0] = {"Source Han Sans SC Medium", "SPUIFace_ZH_Default"};
            faces[1] = {"Source Han Serif CN Bold", "SPUIFace_ZH_Serif"};
        }
        return faces;
    }
};
} // namespace silverpalace::ui_capture

// SPDX-License-Identifier: MIT
#pragma once
#include "discovery.hpp"

namespace silverpalace::sound {
// Presentation vocabulary only. A word cannot create a route or select a sound.
// DT_CharacterSwitchAudio -> DT_AudioData (ActiveCharacter_Cxx) -> NameIcon.
// Keep the code visible since internal names can differ from localized names.
// C20 is from the 1508 character asset. Leave unverified codes unchanged.
inline std::string CharacterTitle(std::string_view code) {
    static const std::unordered_map<std::string_view,std::string_view> actors{
        {"C01","Munin"},{"C02","Gratia"},{"C03","Alf"},{"C04","Cynthia"},{"C05","Rex"},
        {"C06","Lorin"},{"C07","Firtho"},{"C08","Ashley"},{"C09","Grimm"},{"C10","Rosy"},
        {"C11","Argos"},{"C12","Hugin"},{"C13","Bentham"},{"C14","Lisa"},{"C15","Guna"},
        {"C16","Cordelia"},{"C17","Morgane"},{"C18","Skink"},{"C20","Bensen"},{"C21","Susan"},
        {"C22","Faessy"},{"C29","Tinsley"}
    };
    if (auto match=actors.find(code);match!=actors.end())
        return std::string(match->second)+" ("+std::string(code)+")";
    return "Character "+std::string(code);
}

inline std::string Readable(std::string_view name) {
    static const std::unordered_map<std::string,std::string> words{
        {"amb","Ambience"},{"aux","Auxiliary"},{"mus","Music"},{"vo","Voices"},{"sfx","Sound effects"},
        {"char","Character"},{"mon","Monster"},{"imp","Impact"},{"sys","System"},{"cg","Cinematics"},
        {"btl","Battle"},{"mov","Movement"},{"gen","General"},{"atk","Attack"},{"hvy","Heavy"},{"lit","Light"},
        {"cri","Critical"},{"ult","Ultimate"},{"explo","Explosion"},{"excute","Execute"},{"prefect","Perfect"},
        {"sp","Special"},{"step","Footsteps"},{"tdown","Landings"},{"fdown","Fall"},{"dia","Dialogue"},
        {"rvb","Reverb"},{"rv","Reverb"},{"sc","Sidechain"},{"fx","Effects"},{"env","Environment"},
        {"seq","Sequence"},{"btn","Button"},{"bg","Background"},{"func","Function"},{"lp","Loop"},
        {"foleycombat","Combat foley"},{"guns","Gunfire"},{"akt","Actions"},{"idel","Idle"},
        {"skl","Skill"},{"gp","Gameplay"},{"mob","Non-boss enemies"},{"execu","Execution"},
        {"qte","Quick time event"},{"duck","Ducking"},{"oneshot","One-shot"},{"shell drop","Shell drop"},
        {"chvy","Heavy"},{"cmid","Medium"},{"clit","Light"},{"dwater","Deep water"},
        {"hheels","High heels"},{"sheels","Heels (S)"},{"3c","Movement"},{"role","Character"},
        {"focusatk","Focus attack"},{"spshoot","Special shot"},{"shortgun","Short gun"},{"smalltalk","Small talk"},{"sh","Shouts"},{"squat","Crouch"},
        {"eskill","E skill"},{"dot","Damage over time"},{"1p","First person"},
        {"3p","Third person"},{"outdoor","Outdoor"},{"exp","EXP"},{"ui","UI"},{"hdr","HDR"},{"npc","NPC"},{"fix","Fixed"}
    };
    std::string text;
    while (!name.empty()) {
        const auto token=name.substr(0,name.find('_'));
        name.remove_prefix((std::min)(name.size(),token.size()+1));
        if (token.empty()) continue;
        std::string key(token);
        for (auto& ch:key) ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        // Wwise often appends the intensity to a noun, e.g. Atk_Hvy.
        const auto it=words.find(key);
        if (!text.empty() && (key=="lit" || key=="hvy" || key=="cri")) {
            auto pos=text.rfind(' ')+1;
            text.insert(pos,it->second+" ");
            continue;
        }
        if (key.size()==3 && key.front()=='c' && key.find_first_not_of("0123456789",1)==key.npos) {
            if (text=="Character") text.clear();
            else if (text.starts_with("Character ")) text.erase(0,10);
            text=CharacterTitle(token)+(text.empty() ? "" : " / "+text);
            continue;
        }
        if (!text.empty()) text+=' ';
        if (it!=words.end()) text+=it->second;
        else if (const auto digit=key.find_first_of("0123456789");digit!=key.npos &&
            key.find_first_not_of("0123456789",digit)==key.npos && words.contains(key.substr(0,digit)))
            text+=words.at(key.substr(0,digit))+" "+key.substr(digit);
        else for (char c:token) {
            if (((c>='A' && c<='Z') || (c>='0' && c<='9')) && !text.empty() && text.back()>='a' && text.back()<='z') text+=' ';
            text+=c;
        }
    }
    return text;
}

// These are views of the bank, never new Wwise parents or edit targets.
enum class Category { all, combat, movement, enemies, voices, music, ambience, world, menus, cinematics, other, routing, count };
inline constexpr std::array<const char*,static_cast<size_t>(Category::count)> categories{
    "All categories","Combat","Characters & movement","Enemies","Voices & dialogue","Music",
    "Ambience","Exploration & vehicles","Menus & interface","Cinematics","Other","Output routing"
};

inline Category CategoryFor(std::string_view name,Category inherited) {
    using enum Category;
    if (inherited==routing) return routing;
    const auto root=name.substr(0,name.find('_'));
    const auto branch=[&](std::string_view key) {
        return name.starts_with(key) && (name.size()==key.size() || name[key.size()]=='_');
    };
    if (root=="Imp" || branch("Char_Battle") || branch("Char_Skill") ||
        branch("Char_Other_Gen_Dodge") || branch("Char_Other_Gen_Warn") || branch("Sys_Expose")) return combat;
    if (root=="Char" && inherited!=combat) return movement;
    if (root=="VO") return voices;
    if (root=="Mon" && inherited!=voices) return enemies;
    if (root=="Mus") return music;
    if (root=="Amb") return ambience;
    if (root=="Item") return world;
    if (root=="CG") return cinematics;
    if (root=="Sys" && inherited!=combat) return menus;
    return inherited;
}

// A battle cue can live on a music or dialogue bus. Include it when filtering
// for combat, without including the rest of that bus's siblings.
inline bool BattleCue(std::string_view name) {
    return name.ends_with("_Battle") || name.find("_Battle_")!=name.npos ||
        (name.starts_with("Mon_") && (name.ends_with("_Skill") || name.find("_Skill_")!=name.npos))
        || name=="Char_Other_Gen_Excute";
}

// Translate phrases, not numeric IDs. Match whole tokens, longest stem first,
// so newly discovered children retain their distinguishing suffix.
inline std::string BusTitle(std::string_view name) {
    static const std::unordered_map<std::string_view,std::string_view> phrases{
        {"Master Audio Bus","Master output"},{"SFX_HDR","Sound effects (HDR)"},{"Passthrough Mix","Passthrough mix"},
        {"VO_External_Bus","External voice output"},{"External_Bus","External output"},
        {"Auxiliary","Auxiliary sends"},{"Aux_Reverb","Reverb sends"},{"Aux_Ducking","Ducking"},
        {"SC_Imp_Hit","Hit sidechain"},{"SC_Mus_Fix","Fixed music sidechain"},
        {"SC_SFX_Balance","Effects balance sidechain"},{"SC_SFX_Hit","Hit effects sidechain"},
        {"SC_VO_Battle","Combat voice sidechain"},{"SC_VO_Dia_All","Dialogue sidechain"},
        {"SC_VO_GP","Gameplay voice sidechain"},
        {"Char","Character mix"},{"Char_Battle","Character combat"},{"Char_Skill","Skills"},
        {"Char_Skill_Akt","Attack actions"},{"Char_Skill_Normal","Normal attacks"},
        {"Char_Skill_Atk_Hvy","Heavy attacks"},{"Char_Skill_Atk_Lit","Light attacks"},
        {"Char_Skill_Recover","Recovery"},{"Char_Skill_Spell","Spells"},{"Char_Skill_ESkill","E skills"},
        {"Char_Skill_Buff","Buffs"},{"Char_Skill_Chain","Chain skills"},{"Char_Skill_Counter","Counters"},
        {"Char_Skill_Design_Whoosh","Skill whooshes"},{"Char_Skill_Excute","Executions"},
        {"Char_Skill_Explo","Explosions"},{"Char_Skill_FoleyCombat","Combat foley"},
        {"Char_Skill_Guns","Gunfire"},{"Char_Skill_Guns_Normal","Normal gunfire"},
        {"Char_Skill_Guns_Normal_Eject","Casing ejection"},{"Char_Skill_Guns_Normal_Shoot","Normal gunshots"},
        {"Char_Skill_Guns_Normal_Trigger","Trigger pulls"},{"Char_Skill_Guns_Other","Other firearm sounds"},
        {"Char_Skill_Guns_ShellDrop","Casings hitting the ground"},{"Char_Skill_Guns_Spell","Spell gunfire"},
        {"Char_Skill_Guns_Spell_Shoot","Spell gunshots"},{"Char_Skill_Guns_Ult","Ultimate gunfire"},
        {"Char_Skill_Guns_Ult_Shoot","Ultimate gunshots"},{"Char_Skill_Smash","Smashes"},
        {"Char_Skill_Explo_Normal","Normal attack explosions"},{"Char_Skill_Explo_Spell","Spell explosions"},
        {"Char_Skill_Explo_Ult","Ultimate explosions"},{"Char_Skill_Smash_Normal","Normal attack smashes"},
        {"Char_Skill_Smash_Spell","Spell smashes"},{"Char_Skill_Smash_Ult","Ultimate smashes"},
        {"Char_Skill_Ult","Ultimates"},{"Char_Skill_GP","Ultimate gameplay"},
        {"Char_Skill_GP_Ult_Act","Ultimate actions"},{"Char_Skill_GP_Ult_Idel","Ultimate idle"},
        {"Char_Skill_Ult_Act","Ultimate actions"},{"Char_Skill_Ult_Idle","Ultimate idle"},
        {"Char_Skill_Ult_Seq","Ultimate sequences"},
        {"Char_Foley","Character foley"},{"Char_Foley_3C","Movement foley"},
        {"Char_Mov","Movement"},{"Char_Mov_Down","Falls and landings"},{"Char_Mov_FDown","Falling"},
        {"Char_Mov_TDown","Landings"},{"Char_Mov_SP","Special movement"},{"Char_Mov_Step","Footsteps"},
        {"Char_Mov_Step_Run","Running footsteps"},{"Char_Mov_Step_Sprint","Sprinting footsteps"},
        {"Char_Mov_Step_Walk","Walking footsteps"},{"Char_Mov_Step_Squat","Crouching footsteps"},
        {"Char_Other","Other character sounds"},{"Char_Other_Gen","General actions"},
        {"Char_Other_Gen_Dodge","Dodges"},{"Char_Other_Gen_Warn","Attack warnings"},
        {"Char_Other_Gen_Excute","Execution cues"},
        {"Imp","Impacts"},{"Imp_1P","First-person impacts"},{"Imp_Block","Blocks"},
        {"Imp_Block_Gen","General blocks"},{"Imp_Break","Break effects"},{"Imp_Dot","Damage over time"},
        {"Imp_Element_Dot","Elemental damage over time"},{"Imp_Element_Debuff","Elemental debuffs"},
        {"Imp_Element_Spell","Elemental hits"},{"Imp_Firearm","Firearm impacts"},
        {"Imp_Firearm_Gun","Bullet impacts"},{"Imp_Firearm_Launch","Launcher impacts"},
        {"Imp_Hit","Physical hits"},{"Imp_Role","Character impacts"},{"Imp_Role_Execute","Execution impacts"},
        {"Imp_Role_Hit","Character hits"},{"Imp_Role_Hit_Dot","Character damage over time"},
        {"Imp_Hit_Cut","Slashing hits"},{"Imp_Hit_Punch","Punches"},{"Imp_Hit_Stab","Stabbing hits"},
        {"Mon","Enemies"},{"Mon_All","Enemy effects"},{"Mon_Born","Enemy spawns"},
        {"Mon_Boss","Bosses"},{"Mon_Boss_Skill","Boss skills"},{"Mon_Boss_Skill_Launcher","Boss launchers"},
        {"Mon_Boss_Skill_Shoot","Boss gunfire"},{"Mon_Mob","Non-boss enemies"},
        {"Mon_Mob_Skill_Gen","General enemy skills"},{"Mon_Mob_Foley_Gen","General enemy foley"},
        {"Mon_Mob_ME","Elite enemies"},{"Mon_Mob_MN","Normal enemies"},
        {"Mon_Mob_ME_Skill","Elite enemy skills"},{"Mon_Mob_MN_Skill","Normal enemy skills"},
        {"Mon_Mob_ME_Skill_Launch","Elite enemy projectiles"},{"Mon_Mob_MN_Skill_Launch","Normal enemy projectiles"},
        {"Mon_Mob_ME_Shout","Elite enemy shouts"},{"Mon_Mob_MN_Shout","Normal enemy shouts"},
        {"Sys_Expose","Combat cues (Expose)"},{"Sys_Expose_Role","Character cues (Expose)"},
        {"VO","Voices"},{"VO_External","External voices"},{"VO_Game","In-game voices"},
        {"VO_External_F_Battle_2D","External combat voices (F, 2D)"},
        {"VO_External_F_Battle_3D","External combat voices (F, 3D)"},
        {"VO_Game_HDR","In-game voices (HDR)"},{"VO_Game_Battle","Combat voices"},
        {"VO_Game_Battle_Char","Character combat voices"},{"VO_Game_Battle_Mon","Enemy combat voices"},
        {"VO_Game_Battle_Char_Dia","Character combat dialogue"},{"VO_Game_Battle_Char_Shout","Character combat shouts"},
        {"VO_Game_Battle_Mon_Boss_Dia","Boss dialogue"},{"VO_Game_Battle_Mon_Boss_Shout","Boss shouts"},
        {"VO_Game_Explore","Exploration voices"},{"VO_Game_Explore_Dia","Exploration dialogue"},
        {"VO_Game_Explore_Shout","Exploration shouts"},{"VO_Game_Menu","Menu voices"},
        {"VO_Game_Menu_Dia","Menu dialogue"},{"VO_Game_Menu_GP","Menu gameplay voices"},
        {"VO_Game_GP","Gameplay voices"},{"VO_Movie","Movie voices"},
        {"RV_Btl_SC","Character shout reverb"},{"RV_Btl_DM","Boss dialogue reverb"},{"RV_Btl_SM","Boss shout reverb"},
        {"RV_Exp_SH","Exploration shout reverb"},{"RV_ES_CG","External cinematic reverb"},
        {"RV_ES_GP","External gameplay reverb"},{"RV_Menu_D","Menu dialogue reverb"},{"RV_Menu_G","Menu gameplay reverb"},
        {"RVB_Btl_SC","Character shout reverb bus"},{"RVB_Btl_DM","Boss dialogue reverb bus"},
        {"RVB_Btl_SM","Boss shout reverb bus"},{"RVB_Exp_SH","Exploration shout reverb bus"},
        {"RVB_ES_CG","External cinematic reverb bus"},{"RVB_ES_GP","External gameplay reverb bus"},
        {"RVB_Menu_D","Menu dialogue reverb bus"},{"RVB_Menu_G","Menu gameplay reverb bus"},
        {"Reverb_VO_Game_Battle_Dia","Combat dialogue reverb"},{"Reverb_VO_Game_Explore_Dia","Exploration dialogue reverb"},
        {"Reverb_VO_Game_GP_Dia","Gameplay dialogue reverb"},
        {"Amb","Ambience"},{"Amb_Dungeon","Dungeon ambience"},{"Amb_Dungeon_Bed","Dungeon background"},
        {"Amb_Dungeon_Bed_Battle","Dungeon combat background"},{"Amb_Dungeon_Battle","Dungeon combat ambience"},
        {"Amb_Dungeon_Point","Dungeon sound sources"},{"Amb_World","World ambience"},
        {"Amb_World_Area","Areas"},{"Amb_World_Bed","World background"},{"Amb_World_Bed_Map","Map ambience"},
        {"Amb_World_Eco","Ecosystem"},{"Amb_World_Point","World sound sources"},
        {"Amb_World_Point_OutDoor","Outdoor sound sources"},{"Amb_World_Point_Outdoor","Outdoor sound sources"},
        {"Amb_World_VO","Ambient voices"},{"Amb_World_VO_Env","Environmental voices"},
        {"Amb_World_Volume","Ambient zones"},{"Aux_Reverb_Amb_Global","Global ambience reverb"},
        {"Item","Objects and vehicles"},{"Item_Explore","Exploration objects"},{"Item_Explore_Indoor","Indoor objects"},
        {"Item_Explore_Indoor_LP","Indoor loops"},{"Item_Explore_OneShot","One-shot effects"},
        {"Item_Explore_Impact","Object impacts"},{"Item_Explore_OutDoor","Outdoor objects"},
        {"Item_Mission","Mission objects"},{"Item_Vehicle","Vehicles"},{"Item_Vehicle_Horse","Horse"},
        {"Item_Vehicle_Horse_Fly","Horse flight"},{"Item_Vehicle_Horse_Step","Hoofbeats"},
        {"CG_Battle","Combat cinematics"},{"CG","Cinematics"},{"CG_Cutscene","Cutscenes"},{"Mus","Music"},{"Mus_Login","Login music"},
        {"Mus_Global","Global music"},{"Mus_CG","Cinematic music"},{"Mus_Explore","Exploration music"},{"Mus_Task","Mission music"},
        {"Mus_ItemAward","Item reward music"},{"Mus_Cutscene","Cutscene music"},{"Mus_Story","Story music"},{"Mus_Battle","Battle music"},
        {"Mus_OneShot","Musical stingers"},{"Mus_OneShot_Sys","System stingers"},
        {"Sys","System sounds"},{"Sys_Login","Login interface"},{"Sys_Show","Showcases"},
        {"Sys_Show_Affinity","Affinity"},{"Sys_Show_Gacha","Gacha showcase"},
        {"Sys_Show_Gacha_Ritual","Gacha ritual"},{"Sys_Show_Gacha_Ritual_Normal","Normal ritual"},
        {"Sys_Show_Role","Character showcase"},{"Sys_UI","Interface"},{"Sys_UI_Button","Buttons"},
        {"Sys_UI_Gacha","Gacha interface"},{"Sys_UI_Normal","General interface"},
        {"Sys_UI_PS","Popups and screens"},{"Sys_UI_Pop","Popups"},{"Sys_UI_Screen","Screens"},
        {"Sys_UI_Pop_Battle_Duck","Combat popup ducking"},
        {"Sys_UI_Screen_OneShot","Screen one-shots"},{"Sys_UI_Menu_Pop_Main","Main menu popup"},
        {"Sys_UI_Menu_Pop_Gacha_Bg","Gacha popup background"},{"Sys_UI_Button_Gen_Normal","Standard buttons"},
        {"Sys_UI_Button_Gen_Ducking","Buttons with ducking"},{"Sys_UI_LP","Interface loops"}
    };
    auto stem=name;
    while (!stem.empty()) {
        if (auto match=phrases.find(stem);match!=phrases.end()) {
            std::string title(match->second);
            if (stem.size()==name.size()) return title;
            auto tail=name.substr(stem.size()+1);
            const auto part=tail.substr(0,tail.find('_'));
            if (part=="Lit" || part=="Hvy" || part=="Cri") {
                title.front()=static_cast<char>(std::tolower(static_cast<unsigned char>(title.front())));
                title=Readable(part)+" "+title;
                tail.remove_prefix((std::min)(part.size()+1,tail.size()));
            }
            if (tail=="ShortGun_Short") return title+" / Short gun (short variant)";
            if (tail.starts_with("C") && tail.size()>3 && tail[3]=='_' &&
                tail.substr(1,2).find_first_not_of("0123456789")==tail.npos) {
                title+=" / "+CharacterTitle(tail.substr(0,3));
                tail.remove_prefix(4);
            }
            if (!tail.empty()) title+=" / "+Readable(tail);
            return title;
        }
        const auto split=stem.rfind('_');
        if (split==stem.npos) break;
        stem=stem.substr(0,split);
    }
    return Readable(name);
}

// Movement events encode the character weight class before the footwear.
// Remove the repeated action only when the actual output describes that action.
inline std::string MovementDetail(std::string_view event,std::string_view output) {
    constexpr std::string_view movement="Char_Mov_",foley="Char_Foley_";
    const bool is_foley=event.starts_with(foley) && output.starts_with("Char_Foley_3C");
    if (!is_foley && (!event.starts_with(movement) || !output.starts_with(movement))) return {};
    event.remove_prefix(is_foley ? foley.size() : movement.size());
    const auto weight=event.substr(0,event.find('_'));
    if (weight.size()==event.size() || (weight!="CHvy" && weight!="CMid" && weight!="CLit")) return {};
    event.remove_prefix(weight.size()+1);
    if (is_foley) {
        if (!event.starts_with("3C_")) return {};
        event.remove_prefix(3);
    }
    const auto material=event.substr(0,event.find('_'));
    if (material.size()==event.size()) return {};
    event.remove_prefix(material.size()+1);
    if (!is_foley) {
        const auto action=output.substr(movement.size());
        if (action.starts_with("Step_") && event.starts_with(action) && event.size()>action.size() &&
            event[action.size()]=='_') event.remove_prefix(action.size()+1);
        else if (action.starts_with("TDown_") && event.starts_with("TDown_") &&
                 event.ends_with(action.substr(5)) && event.size()>action.size()+1) {
            event.remove_prefix(6);
            event.remove_suffix(action.size()-5);
        } else return {};
    }
    return Readable(event)+" / "+Readable(material)+" ("+Readable(weight)+")";
}
}

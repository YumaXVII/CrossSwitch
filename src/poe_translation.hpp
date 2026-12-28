#pragma once

#include <array>
#include <cwctype>
#include <regex>
#include <string>
#include <utility>
#include <vector>

namespace poe {
struct Translation {
    std::wstring text;
    unsigned matched = 0, unmatched = 0;
};

inline std::wstring normalize(const std::wstring& text) {
    std::wstring result;
    for (wchar_t c : text) {
        if (iswspace(c) || c == L'\u00a0' || c == L'\u202f') {
            if (!result.empty() && result.back() != L' ') result += L' ';
        } else {
            result += c == L'İ' || c == L'ı' ? L'i' : wchar_t(towlower(c));
        }
    }
    while (!result.empty() && (result.back() == L' ' || result.back() == L'.')) result.pop_back();
    return result;
}

inline std::wstring modifierLabel(const std::wstring& modifier) {
    if (modifier == L"increased") return L"artırılmış (Increased)";
    if (modifier == L"reduced") return L"azaltılmış (Reduced)";
    if (modifier == L"more") return L"daha fazla (More)";
    return L"daha az (Less)";
}

inline std::wstring damageType(const std::wstring& type) {
    if (type == L"physical") return L"Fiziksel";
    if (type == L"fire") return L"Ateş";
    if (type == L"cold") return L"Soğuk";
    if (type == L"lightning") return L"Yıldırım";
    return L"Kaos";
}

inline std::wstring translateEquipment(const std::wstring& key) {
    static const std::wregex quality(LR"(^quality: *([+−-]?[0-9]+(?:[.,][0-9]+)?) *(?:%|[09]/0|96)$)");
    static const std::wregex defense(LR"(^(armour|evasion rating|energy shield): *([0-9]+)$)");
    static const std::wregex level(LR"(^requires: *level ([0-9]+)$)");
    static const std::wregex increased(LR"(^([0-9]+) *(?:%|[09]/0|96) increased (maximum life|energy shield)$)");
    static const std::wregex corruptedLife(
        LR"(^([0-9]+) *(?:%|[09]/0|96) increased maximum life for each corrupted item equipped$)");
    static const std::wregex corruptSkill(LR"(^([+−-]?[0-9]+) to\.? level of all corrupted skill gems$)");
    static const std::wregex socketedCores(
        LR"(^this item gains bonuses from (?:socketed|so[çÇ]k5t5p) soul cores as though it was also gloves$)");
    std::wsmatch match;
    if (std::regex_match(key, match, quality)) return L"Kalite: " + match[1].str() + L"%";
    if (std::regex_match(key, match, defense)) {
        const std::wstring stat = match[1] == L"armour" ? L"Zırh" :
            match[1] == L"evasion rating" ? L"Kaçınma" : L"Enerji Kalkanı";
        return stat + L": " + match[2].str();
    }
    if (std::regex_match(key, match, level)) return L"Gereken Seviye: " + match[1].str();
    if (std::regex_match(key, match, increased)) {
        const std::wstring stat = match[2] == L"maximum life" ? L"Maksimum Can" : L"Enerji Kalkanı";
        return stat + L" %" + match[1].str() + L" artırılır";
    }
    if (std::regex_match(key, match, corruptedLife))
        return L"Takılı her bozulmuş eşya için Maksimum Can %" + match[1].str() + L" artırılır";
    if (std::regex_match(key, match, corruptSkill))
        return L"Tüm Bozulmuş Beceri Taşlarının Seviyesi " + match[1].str();
    if (key == L"vaal body armour") return L"Vaal Gövde Zırhı";
    if (key == L"corrupted") return L"Bozulmuş";
    if (key == L"has no attribute requirements") return L"Nitelik Gereksinimi Yok";
    if (key == L"corrupting will always result in change") return L"Bozmak eşyayı her zaman değiştirir";
    if (key == L"only soul cores can be socketed in this item") return L"Yalnızca Ruh Çekirdeği yuvalanabilir";
    if (std::regex_match(key, socketedCores))
        return L"Yuvalı Ruh Çekirdekleri eldiven bonuslarını da verir";
    return {};
}

inline std::wstring translateItemOrSkill(const std::wstring& key) {
    static const std::wstring number = LR"([0-9]+(?:[.,][0-9]+)?)";
    static const std::wstring range = L"(" + number + L"|\\(" + number + L" *[-–—] *" + number + L"\\))";
    static const std::wstring types = L"(physical|fire|cold|lightning|chaos)";
    static const std::wregex added(L"^adds " + range + L" to " + range + L" " + types + L" damage$");
    static const std::wregex maximum(L"^([+−-]?)" + range + L" (?:to|tc\\)) maximum (life|mana|energy shield)$");
    static const std::wregex resistance(L"^([+−-]?)" + range +
        L" *(?:%|[09]/0|96) to (all elemental resistances|maximum (fire|cold|lightning|chaos) resistance|(fire|cold|lightning|chaos) resistance)$");
    static const std::wregex scalar(L"^" + range + L" *(?:%|9/0|96) (increased|reduced|more|less) "
        L"(attack speed|movement speed|cast speed|skill speed|cooldown recovery rate|critical hit chance|freeze buildup|chill duration on enemies|magnitude of chill you inflict)$");
    static const std::wregex execute(L"^supported skills deal " + range +
        L" *% (increased|reduced|more|less) damage with hits "
        L"(against enemies that are on low life|while you are on low life)$");
    static const std::wregex zenith(L"^supports spell skills\\. supported skills "
        L"(have increased mana cost efficiency and )?deal more damage while you are above " + range +
        L" *% of your maximum mana\\. cannot support skills used by minions$");
    static const std::wregex sprint(L"^lose " + range + L" *% of maximum life per second while sprinting, " +
        range + L" *% increased movement speed while sprinting$");
    static const std::wregex lifeOnHit(L"^gain " + range + L" life per enemy hit with attacks$");
    static const std::wregex swordSpeed(L"^" + range +
        L" *% increased attack speed with swords per enemy killed recently, up to a maximum of " + range + L" *%$");
    static const std::wregex totem(L"^" + range + L" *% reduced duration of chill inflicted on you while you have a totem$");
    // In this stat the numeric value is followed by a percent sign, which OCR can read as 9/0.
    static const std::wregex conversion(L"^converts " + range + L" *(?:%|9/0|96) of " +
        types + L" damage to " + types + L" damage$");
    static const std::wregex maim(L"^" + range + L" *% chance to maim on hit$");
    static const std::wregex baseStat(L"^(attack speed|attack damage): *" + range + L" *% *(of base)?$");
    static const std::wregex reach(LR"(^\+([0-9]+[. ,][0-9]+|0-[0-9]) metres to melee strike range$)");
    std::wsmatch match;
    if (std::regex_match(key, match, added))
        return match[1].str() + L" ile " + match[2].str() + L" arasında " + damageType(match[3].str()) + L" Hasarı ekler.";
    if (std::regex_match(key, match, maximum)) {
        const std::wstring stat = match[3] == L"life" ? L"Can" : match[3] == L"mana" ? L"Mana" : L"Enerji Kalkanı";
        const std::wstring sign = match[1].length() ? match[1].str() : L"+";
        return L"Maksimum " + stat + L" " + sign + match[2].str();
    }
    if (std::regex_match(key, match, resistance)) {
        std::wstring stat = L"Tüm Element Dirençleri";
        if (match[4].matched) stat = L"Maksimum " + damageType(match[4].str()) + L" Direnci";
        if (match[5].matched) stat = damageType(match[5].str()) + L" Direnci";
        return stat + L" " + match[1].str() + L"%" + match[2].str();
    }
    if (std::regex_match(key, match, scalar)) {
        static constexpr std::array<std::pair<const wchar_t*, const wchar_t*>, 9> stats{{
            {L"attack speed", L"Saldırı Hızı"}, {L"movement speed", L"Hareket Hızı"},
            {L"cast speed", L"Büyü Yapma Hızı"}, {L"skill speed", L"Beceri Hızı"},
            {L"cooldown recovery rate", L"Bekleme Süresi Yenilenme Hızı"},
            {L"critical hit chance", L"Kritik Vuruş Şansı"},
            {L"freeze buildup", L"Donma Birikimi (Freeze Buildup)"},
            {L"chill duration on enemies", L"Düşmanlar üzerindeki Soğuma (Chill) Süresi"},
            {L"magnitude of chill you inflict", L"Uyguladığın Soğumanın (Chill) Şiddeti"}
        }};
        for (const auto& [english, turkish] : stats) {
            if (match[3] == english)
                return L"%" + match[1].str() + L" " + modifierLabel(match[2].str()) + L" " + turkish;
        }
    }
    if (std::regex_match(key, match, execute)) {
        const std::wstring condition = match[3] == L"while you are on low life"
            ? L"Düşük Candayken (Low Life)"
            : L"Düşük Candaki (Low Life) düşmanlara karşı";
        return condition + L" desteklenen becerilerin vuruşları %" + match[1].str() +
            L" " + modifierLabel(match[2].str()) + L" hasar verir.";
    }
    if (std::regex_match(key, match, zenith)) {
        const std::wstring efficiency = match[1].matched
            ? L"Mana Maliyeti Verimliliği artırılır (Increased) ve " : L"";
        return L"Büyü becerilerini destekler. Manan, maksimum Mananın %" + match[2].str() +
            L" değerinin üzerindeyken desteklenen becerilerin " + efficiency +
            L"hasarı daha fazla olur (More). Minyonların kullandığı becerileri destekleyemez.";
    }
    if (std::regex_match(key, match, sprint))
        return L"Depar atarken (Sprinting) saniyede maksimum Canının %" + match[1].str() +
            L" kadarını kaybedersin ve Hareket Hızın %" + match[2].str() + L" artırılır (Increased).";
    if (std::regex_match(key, match, lifeOnHit))
        return L"Saldırılarınla isabet ettiğin düşman başına " + match[1].str() + L" Can kazanırsın.";
    if (std::regex_match(key, match, swordSpeed))
        return L"Yakın Zamanda (Recently) öldürülen düşman başına Kılıçlarla Saldırı Hızı %" +
            match[1].str() + L" artırılır (Increased). Toplam artış en fazla %" + match[2].str() + L".";
    if (std::regex_match(key, match, totem))
        return L"Bir Totemin varken sana uygulanan Soğumanın (Chill) süresi %" +
            match[1].str() + L" azaltılır (Reduced).";
    if (std::regex_match(key, match, conversion))
        return damageType(match[2].str()) + L" Hasarın %" + match[1].str() +
            L" kadarını " + damageType(match[3].str()) + L" Hasarına dönüştürür.";
    if (std::regex_match(key, match, maim))
        return L"İsabet ettiğinde %" + match[1].str() + L" Sakatlama (Maim) şansı.";
    if (std::regex_match(key, match, baseStat)) {
        const std::wstring label = match[1] == L"attack speed" ? L"Saldırı Hızı" : L"Saldırı Hasarı";
        return label + (match[3].matched ? L": Taban değerin %" : L": %") + match[2].str();
    }
    if (std::regex_match(key, match, reach)) {
        auto distance = match[1].str();
        if (const auto separator = distance.find_first_of(L" -"); separator != std::wstring::npos)
            distance[separator] = L',';
        return L"Yakın Dövüş Vuruş Menzili +" + distance + L" m";
    }
    return {};
}

inline std::wstring translateLine(const std::wstring& line) {
    if (line.size() > 240) return {};
    const auto key = normalize(line);
    if (key == L"normal strikes") return L"Normal Vuruşlar";
    if (key == L"third strike") return L"Üçüncü Vuruş";
    if (key == L"additional effects from quality:" || key == L"additional effects from quality" ||
        key == L"additional effects from waliw:" || key == L"additional effects from quauw:")
        return L"Kaliteden Gelen Ek Etkiler:";
    if (key == L"skills can be managed in the skills panel" || key == L"skilzs can be managed in the skills panel")
        return L"Beceriler, Beceri Panelinden yönetilebilir.";
    static const std::wregex iceStrike(LR"(^(?:perform|pelform) a fast icy strike *[.\-–—]? *using this attack three times in quick succession causes a final (?:strike|stilke) that is slower and more powerful[–—-]?$)");
    if (std::regex_match(key, iceStrike))
        return L"Hızlı ve buzlu bir vuruş yap. Bu saldırıyı kısa aralıklarla üç kez kullanırsan son vuruş daha yavaş ve daha güçlü olur.";
    if (key == L"supports any skill that hits, making those hits penetrate target elemental resistances")
        return L"İsabet eden becerileri destekler. Bu vuruşlar hedefin Element Dirençlerini deler.";
    if (key == L"supports any skill that hits, causing inflicted ignites to deal more damage but its hits to deal less damage")
        return L"İsabet eden becerileri destekler. Uygulanan Tutuşma (Ignite) daha fazla (More), vuruşlar daha az (Less) hasar verir.";
    if (key == L"hold to interact") return L"Etkileşim için basılı tut.";
    if (key == L"blind chilled enemies on hit") return L"İsabet ettiğinde Soğutulmuş (Chilled) düşmanları kör et.";
    if (key == L"cannot be stunned while channeling" || key == L"cannot be stunned while channelling")
        return L"Beceriyi sürdürürken sersemletilemezsin.";
    if (key == L"you cannot be frozen while your energy shield is full")
        return L"Enerji Kalkanın doluyken Dondurulamazsın (Frozen).";
    if (key == L"immune to freeze and chill while affected by an archon buff")
        return L"Bir Archon güçlendirmesinin etkisindeyken Donma (Freeze) ve Soğumaya (Chill) bağışıklısın.";
    static const std::wregex duration(LR"(^([0-9]+)% increased chill and freeze duration on enemies$)");
    static const std::wregex hits(LR"(^([0-9]+)% (increased|more) damage with hits against (chilled|frozen) enemies$)");
    static const std::wregex stationary(LR"(^take ([0-9]+)% less damage while stationary$)");
    static const std::wregex mana(LR"(^gain ([0-9]+) mana when you hit a chilled enemy$)");
    static const std::wregex buildup(LR"(^([0-9]+)% increased freeze buildup$)");
    std::wsmatch match;
    if (std::regex_match(key, match, duration))
        return L"Düşmanlar üzerindeki Soğuma (Chill) ve Donma (Freeze) süresi %" + match[1].str() + L" artırılır.";
    if (std::regex_match(key, match, hits)) {
        const std::wstring status = match[3] == L"chilled" ? L"Soğutulmuş (Chilled)" : L"Dondurulmuş (Frozen)";
        const std::wstring modifier = match[2] == L"increased" ? L" artırılmış (Increased)" : L" daha fazla (More)";
        return status + L" düşmanlara isabet eden vuruşlar %" + match[1].str() + modifier + L" hasar verir.";
    }
    if (std::regex_match(key, match, stationary))
        return L"Hareketsizken %" + match[1].str() + L" daha az hasar alırsın.";
    if (std::regex_match(key, match, mana))
        return L"Soğutulmuş (Chilled) bir düşmana isabet ettiğinde " + match[1].str() + L" Mana kazanırsın.";
    if (std::regex_match(key, match, buildup))
        return L"Donma birikimi (Freeze Buildup) %" + match[1].str() + L" artırılır.";
    auto translated = translateEquipment(key);
    return translated.empty() ? translateItemOrSkill(key) : translated;
}

struct Block {
    size_t start, count;
    std::wstring text;
};

inline std::vector<Block> translateBlocks(const std::vector<std::wstring>& lines, const std::vector<bool>& connected) {
    std::vector<Block> blocks;
    for (size_t start = 0; start < lines.size();) {
        auto combined = lines[start];
        auto translation = translateLine(combined);
        size_t count = 1;
        if (translation.empty()) {
            for (size_t next = start + 1; next < lines.size() && next - start < 4 && connected[next]; ++next) {
                combined += L" " + lines[next];
                if (combined.size() > 240) break;
                translation = translateLine(combined);
                if (!translation.empty()) {
                    count = next - start + 1;
                    break;
                }
            }
        }
        blocks.push_back({start, count, std::move(translation)});
        start += count;
    }
    return blocks;
}

inline Translation summarize(const std::vector<std::wstring>& lines, const std::vector<Block>& blocks) {
    Translation output;
    for (const auto& block : blocks) {
        if (!output.text.empty()) output.text += L"\r\n";
        if (block.text.empty()) {
            ++output.unmatched;
            output.text += L"[EN] " + lines[block.start];
        } else {
            ++output.matched;
            output.text += block.text;
        }
    }
    return output;
}

inline Translation translate(const std::wstring& source) {
    std::vector<std::wstring> lines;
    std::vector<bool> connected;
    bool follows = false;
    for (size_t start = 0; start < source.size();) {
        const auto end = source.find_first_of(L"\r\n", start);
        const auto line = source.substr(start, end == std::wstring::npos ? end : end - start);
        if (!normalize(line).empty()) {
            lines.push_back(line);
            connected.push_back(follows);
            follows = true;
        } else follows = false;
        if (end == std::wstring::npos) break;
        start = end + (source[end] == L'\r' && end + 1 < source.size() && source[end + 1] == L'\n' ? 2 : 1);
    }
    return summarize(lines, translateBlocks(lines, connected));
}
} // namespace poe

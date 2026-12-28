#include "../src/poe_translation.hpp"
#include <iostream>
int main() {
    auto r = poe::translate(L"Blind Chilled enemies on Hit\r\n30% more Damage with Hits against Frozen Enemies\r\nGain a charge");
    if (r.matched != 2 || r.unmatched != 1) return 1;
    if (r.text.find(L"Soğutulmuş (Chilled)") == std::wstring::npos ||
        r.text.find(L"Dondurulmuş (Frozen)") == std::wstring::npos ||
        r.text.find(L"%30 daha fazla (More)") == std::wstring::npos ||
        r.text.find(L"[EN] Gain a charge") == std::wstring::npos) return 2;
    if (poe::translateLine(L"15% increased Chill and Freeze Duration on Enemies").find(L"%15") ==
        std::wstring::npos) return 3;
    if (!poe::translateLine(L"Take 20% leşs damage while stationary").empty()) return 4;
    if (poe::translateLine(L"+52 to maximum Life") != L"Maksimum Can +52") return 5;

    const std::pair<const wchar_t*, const wchar_t*> cases[] = {
        {L"QUALITY: +2896", L"Kalite: +28%"},
        {L"QUALITY: +280/0", L"Kalite: +28%"},
        {L"+2496 to all elemental resistances", L"Tüm Element Dirençleri +%24"},
        {L"+73 TC) MAXIMUM ENERGY SHIELD", L"Maksimum Enerji Kalkanı +73"},
        {L"ARMOUR: 349", L"Zırh: 349"},
        {L"EVASION RATING: 317", L"Kaçınma: 317"},
        {L"ENERGY SHIELD: 748", L"Enerji Kalkanı: 748"},
        {L"REQUIRES: LEVEL 65", L"Gereken Seviye: 65"},
        {L"5% increased maximum life", L"Maksimum Can %5 artırılır"},
        {L"1% increased maximum life for each corrupted item equipped",
         L"Takılı her bozulmuş eşya için Maksimum Can %1 artırılır"},
        {L"+1 to level of all corrupted skill gems", L"Tüm Bozulmuş Beceri Taşlarının Seviyesi +1"},
        {L"+1 TO. LEVEL OF ALL CORRUPTED SKILL GEMS", L"Tüm Bozulmuş Beceri Taşlarının Seviyesi +1"},
        {L"Only Soul Cores can be socketed in this item", L"Yalnızca Ruh Çekirdeği yuvalanabilir"},
        {L"This item gains bonuses from Socketed Soul Cores as though it was also Gloves",
         L"Yuvalı Ruh Çekirdekleri eldiven bonuslarını da verir"},
        {L"THIS İTEM GAINS BONUSES FROM SOÇK5T5P SOUL CORES AS THOUGH IT WAS ALSO GLOVES",
         L"Yuvalı Ruh Çekirdekleri eldiven bonuslarını da verir"},
        {L"Has no attribute requirements", L"Nitelik Gereksinimi Yok"},
        {L"292% increased energy shield", L"Enerji Kalkanı %292 artırılır"},
        {L"Corrupted", L"Bozulmuş"},
        {L"Adds (8—10) to (13—15) Cold Damage", L"(8—10) ile (13—15) arasında Soğuk Hasarı ekler."},
        {L"Adds 13.5 to 16,25 Fire Damage", L"13.5 ile 16,25 arasında Ateş Hasarı ekler."},
        {L"+(30—40) to maximum Life", L"Maksimum Can +(30—40)"},
        {L"−12 to maximum Energy Shield", L"Maksimum Enerji Kalkanı −12"},
        {L"+5% to Maximum Fire Resistance", L"Maksimum Ateş Direnci +%5"},
        {L"+(10–15)\u202f% to all Elemental Resistances", L"Tüm Element Dirençleri +%(10–15)"},
        {L"-7% to Cold Resistance", L"Soğuk Direnci -%7"},
        {L"(0—20)% increased Attack Speed", L"%(0—20) artırılmış (Increased) Saldırı Hızı"},
        {L"(0 - 20)% more Critical Hit Chance", L"%(0 - 20) daha fazla (More) Kritik Vuruş Şansı"},
        {L"50% less Attack Speed", L"%50 daha az (Less) Saldırı Hızı"},
        {L"10% reduced Cast Speed", L"%10 azaltılmış (Reduced) Büyü Yapma Hızı"},
        {L"30% increased Chill Duration on Enemies", L"%30 artırılmış (Increased) Düşmanlar üzerindeki Soğuma (Chill) Süresi"},
        {L"30% increased Magnitude of Chill you inflict", L"%30 artırılmış (Increased) Uyguladığın Soğumanın (Chill) Şiddeti"},
        {L"Supported Skills deal 30% more Damage with Hits against Enemies that are on Low Life",
         L"Düşük Candaki (Low Life) düşmanlara karşı desteklenen becerilerin vuruşları %30 daha fazla (More) hasar verir."},
        {L"Supported Skills deal 22% more Damage with Hits while you are on Low Life",
         L"Düşük Candayken (Low Life) desteklenen becerilerin vuruşları %22 daha fazla (More) hasar verir."},
        {L"Supports Spell Skills. Supported Skills deal more damage while you are above 90% of your maximum Mana. Cannot Support Skills used by Minions.",
         L"Büyü becerilerini destekler. Manan, maksimum Mananın %90 değerinin üzerindeyken desteklenen becerilerin hasarı daha fazla olur (More). Minyonların kullandığı becerileri destekleyemez."},
        {L"Lose 5% of maximum Life per second while Sprinting, 25% increased Movement Speed while Sprinting",
         L"Depar atarken (Sprinting) saniyede maksimum Canının %5 kadarını kaybedersin ve Hareket Hızın %25 artırılır (Increased)."},
        {L"Gain 3 Life per Enemy Hit with Attacks", L"Saldırılarınla isabet ettiğin düşman başına 3 Can kazanırsın."},
        {L"2% increased Attack Speed with Swords per Enemy killed Recently, up to a maximum of 20%",
         L"Yakın Zamanda (Recently) öldürülen düşman başına Kılıçlarla Saldırı Hızı %2 artırılır (Increased). Toplam artış en fazla %20."},
        {L"50% reduced duration of Chill inflicted on you while you have a Totem",
         L"Bir Totemin varken sana uygulanan Soğumanın (Chill) süresi %50 azaltılır (Reduced)."},
        {L"Converts 80% of Physical damage to Cold damage", L"Fiziksel Hasarın %80 kadarını Soğuk Hasarına dönüştürür."},
        {L"CONVERTS 809/0 OF PHYSICAL DAMAGE TO COLD DAMAGE", L"Fiziksel Hasarın %80 kadarını Soğuk Hasarına dönüştürür."},
        {L"(10—15)% chance to Maim on Hit", L"İsabet ettiğinde %(10—15) Sakatlama (Maim) şansı."},
        {L"(30—50)% increased Freeze Buildup", L"%(30—50) artırılmış (Increased) Donma Birikimi (Freeze Buildup)"},
        {L"50% less Attack Speed while moving", L""},
        {L"Adds 13 to 16 Fire Damage against enemies on Low Life", L""},
        {L"Gain 3 Life per Enemy Hit with Spells", L""},
        {L"5% increased Attack Speed, cannot deal Damage", L""},
        {L"Adds (8—10) to (13—15 Cold Damage", L""}
    };
    for (size_t index = 0; index < std::size(cases); ++index) {
        if (poe::translateLine(cases[index].first) != cases[index].second) {
            std::cerr << "PoE2 fixture failed: " << index + 1 << '\n';
            return 6;
        }
    }
    const std::wstring first = L"Perform a fast icy Strike- Using this Attack three times in quick succession";
    const std::wstring second = L"causes a final stilke that is slower and more powerful";
    auto skill = poe::translate(first + L"\r\n" + second + L"\r\nNormal Strikes\r\nThird Strİke");
    if (skill.matched != 3 || skill.unmatched ||
        skill.text.find(L"kısa aralıklarla üç kez") == std::wstring::npos) return 7;
    auto separate = poe::translate(first + L"\r\n\r\n" + second);
    if (separate.matched || separate.unmatched != 2) return 8;
    if (poe::translateLine(L"5096 less Attack Speed") != L"%50 daha az (Less) Saldırı Hızı") return 9;
    auto support = poe::translate(L"Supports any Skill that Hits, causing inflicted Ignites to deal\r\n"
        L"more damage but its Hits to deal less damage.");
    if (support.matched != 1 || support.unmatched || support.text.find(L"(Less)") == std::wstring::npos)
        return 10;
}

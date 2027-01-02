#include "character_library.hpp"
#include "models.hpp"
#include "npcs_internal.hpp"
#include <algorithm>
#include <utility>

namespace npcs {
using character::Packed;
using character::Tint;

struct Dice {
    uint32_t state;
    uint32_t next() {
        state += 0x9e3779b9u;
        uint32_t z = (state ^ (state >> 16)) * 0x21f0aaadu;
        z = (z ^ (z >> 15)) * 0x735a2d97u;
        return z ^ (z >> 15);
    }
    float roll() { return (next() >> 8) / 16777216.f; }
    float between(float lo, float hi) { return lo + (hi - lo) * roll(); }
    bool chance(float odds) { return roll() < odds; }
    template <class T> const T& pick(const std::vector<T>& from) { return from[next() % from.size()]; }
};

using Names = std::vector<const char*>;
struct Wardrobe { Names tops, bottoms, shoes, over, hats; float overOdds, hatOdds; };

static const std::vector<Tint> skins = {
    {0.98f, 0.79f, 0.64f}, {0.90f, 0.68f, 0.55f}, {0.81f, 0.66f, 0.55f}, {0.81f, 0.63f, 0.49f}, {0.77f, 0.59f, 0.45f},
    {0.73f, 0.55f, 0.41f}, {0.58f, 0.44f, 0.33f}, {0.50f, 0.36f, 0.26f}, {0.41f, 0.29f, 0.21f}, {0.34f, 0.24f, 0.18f}};
static const std::vector<Tint> hairTints = {
    {0.10f, 0.10f, 0.10f}, {0.17f, 0.15f, 0.13f}, {0.25f, 0.19f, 0.14f}, {0.31f, 0.22f, 0.13f}, {0.34f, 0.20f, 0.06f},
    {0.49f, 0.17f, 0.11f}, {0.57f, 0.38f, 0.21f}, {0.64f, 0.49f, 0.16f}, {0.78f, 0.62f, 0.30f}};
static const std::vector<Tint> greys = {{0.47f, 0.46f, 0.44f}, {0.62f, 0.61f, 0.59f}, {0.74f, 0.73f, 0.71f}};
static const std::vector<Tint> cloth = {
    {0.85f, 0.85f, 0.83f}, {0.20f, 0.21f, 0.23f}, {0.40f, 0.44f, 0.60f}, {0.22f, 0.30f, 0.42f}, {0.45f, 0.20f, 0.18f}, {0.30f, 0.38f, 0.27f},
    {0.62f, 0.55f, 0.43f}, {0.55f, 0.42f, 0.28f}, {0.70f, 0.60f, 0.35f}, {0.45f, 0.35f, 0.45f}, {0.60f, 0.65f, 0.68f}, {0.68f, 0.45f, 0.40f}};
static const std::vector<Tint> trousers = {
    {0.24f, 0.30f, 0.42f}, {0.17f, 0.21f, 0.30f}, {0.35f, 0.42f, 0.54f}, {0.15f, 0.15f, 0.16f}, {0.42f, 0.36f, 0.27f}, {0.32f, 0.32f, 0.32f}, {0.30f, 0.32f, 0.24f}};
static const std::vector<Tint> leather = {{0.14f, 0.13f, 0.13f}, {0.26f, 0.17f, 0.11f}, {0.38f, 0.26f, 0.16f}, {0.62f, 0.60f, 0.57f}};

static const Names maleHair = {"closebuzzcut", "buzzcut", "receding", "balding", "peaked", "spiky", "tony", "batemanhair", "thefranklin", "bowlcut", "midfringe", "afro", "longslickedback", "shoulderlengthhair", "messybob"};
static const Names femaleHair = {"side-partbob", "messybob", "midfringe", "waveyhair", "shoulderlengthhair", "longcurlyhair", "fringeponytail", "lowbun", "highbun", "doubletopknot", "longslickedback", "afro"};
static const Names faces = {"neutralface", "neutralface", "slightsmile", "slightsmile", "slightpout", "smugpout", "slightfrown"};
static const Names beards = {"stubble", "stubble", "goatee", "chevronmustache", "swirlymustache"};
static const Names maleNames = {"Aaron", "Barry", "Caleb", "Clive", "Curtis", "Darnell", "Duncan", "Elliot", "Felix", "Gareth", "Ivan", "Jamal", "Jonas", "Kenji", "Lamar", "Lars", "Marvin", "Mateo", "Nathan", "Omar", "Pavel", "Quentin", "Ravi", "Roland", "Silas", "Terrence", "Victor", "Wendell"};
static const Names femaleNames = {"Adele", "Aisha", "Bianca", "Carmen", "Cheryl", "Dalia", "Deborah", "Elena", "Farah", "Gloria", "Hazel", "Imani", "Ingrid", "Joan", "Keiko", "Lorraine", "Maribel", "Monique", "Nadia", "Noreen", "Paula", "Priya", "Renee", "Rhonda", "Sabine", "Simone", "Tamara", "Ursula", "Vera", "Yolanda"};

static const Names dressy = {"buttonupshirt", "buttonupshirt", "buttonupshirtrolled", "tuckedtshirt"};
static const Names easy = {"tshirt", "tuckedtshirt", "vneckshirt", "buttonupshirtrolled", "flannelbuttonupshirt"};

static bool masked(Look look) { return look >= Look::Masked1 && look <= Look::Masked3; }
static bool guarding(Look look) { return (look >= Look::Guard1 && look <= Look::Swat) || look == Look::Cash; }
static Wardrobe wardrobe(Look look, bool male) {
    switch (look) {
        case Look::Worker: return {{"tshirt", "tuckedtshirt", "flannelbuttonupshirt"}, {"overalls", "cargopants", "cargopants"}, {"combatboots"}, {}, {"cap", "beanie"}, 0, 0.55f};
        case Look::Office: return {dressy, {"jeans"}, {male ? "dressshoes" : "flats"}, {"blazer"}, {}, 0.65f, 0};
        case Look::Party: return {male ? Names{"buttonupshirtrolled", "vneckshirt"} : Names{"vneckshirt", "tubetop"}, male ? Names{"jeans"} : Names{"skirt", "jeans"}, male ? Names{"dressshoes", "sneakers"} : Names{"flats", "sandals"}, {"collarjacket"}, {}, 0.25f, 0};
        case Look::Street: return {{"tshirt", "flannelbuttonupshirt"}, {"cargopants", "jorts", "jeans"}, {"sneakers"}, {"openvest", "collarjacket"}, {"beanie", "cap", "buckethat"}, 0.35f, 0.5f};
        case Look::Crew1: return {{"tshirt", "vneckshirt"}, {"cargopants", "jeans"}, {"combatboots", "sneakers"}, {"collarjacket"}, {"beanie"}, 0.6f, 0.6f};
        case Look::Crew2: return {{"flannelbuttonupshirt", "tshirt"}, {"jeans", "cargopants"}, {"combatboots"}, {"openvest"}, {"cap"}, 0.7f, 0.5f};
        case Look::Crew3: return {{"buttonupshirtrolled", "vneckshirt"}, {"jeans"}, {male ? "dressshoes" : "flats"}, {"blazer"}, {"flatcap"}, 0.7f, 0.3f};
        case Look::Masked1:
        case Look::Masked2:
        case Look::Masked3: return {{"tshirt"}, {"cargopants", "jeans"}, {"combatboots"}, {"collarjacket"}, {"beanie"}, 1, 1};
        case Look::Guard1: return {{"tshirt"}, {"cargopants"}, {"combatboots"}, {"tacticalvest"}, {}, 1, 0};
        case Look::Guard2: return {{"buttonupshirtrolled", "tuckedtshirt"}, {"cargopants"}, {"combatboots"}, {"tacticalvest"}, {"cap"}, 1, 1};
        case Look::Guard3: return {{"buttonupshirt"}, {"cargopants"}, {"combatboots"}, {"policetacticalvest"}, {"cap"}, 1, 1};
        case Look::Swat: return {{"buttonupshirt"}, {"cargopants"}, {"combatboots"}, {"policetacticalvest"}, {"beanie"}, 1, 1};
        case Look::Courier: return {{"tshirt"}, {"jeans"}, {"sneakers"}, {}, {"cap"}, 0, 1};
        case Look::Cash: return {{"buttonupshirt"}, {"cargopants"}, {"combatboots"}, {"policetacticalvest"}, {"cap"}, 1, 1};
        case Look::Medic: return {{"buttonupshirt"}, {"cargopants"}, {"combatboots"}, {}, {"cap"}, 0, 0.6f};
        case Look::Tough: return {{"tshirt", "vneckshirt"}, {"jeans", "cargopants"}, {"combatboots"}, {"collarjacket", "openvest"}, {}, 0.8f, 0};
        default: return {easy, male ? Names{"jeans", "jeans", "cargopants", "jorts"} : Names{"jeans", "jeans", "skirt", "jorts"}, male ? Names{"sneakers", "dressshoes", "sandals"} : Names{"sneakers", "flats", "sandals"}, {"openvest", "blazer", "collarjacket"}, {"cap", "flatcap", "buckethat"}, 0.25f, 0.15f};
    }
}

Spec settled(Spec s) {
    static uint32_t salt = GetTickCount();
    if (!s.seed) s.seed = Dice{salt += 7919}.next() | 1;
    Dice dice{s.seed ^ 0x51ed27u};
    static const std::vector<Look> usual = {Look::Casual, Look::Casual, Look::Casual, Look::Worker, Look::Office, Look::Street};
    if (s.sex == Sex::Any) s.sex = dice.chance(0.5f) ? Sex::Male : Sex::Female;
    if (s.look == Look::Any || s.look >= Look::Count) s.look = dice.pick(usual);
    if (s.name.empty()) s.name = dice.pick(s.sex == Sex::Male ? maleNames : femaleNames);
    return s;
}

struct Piece { std::string id; Tint tint; };

static Object* packedArray(const std::vector<Piece>& pieces) {
    std::vector<const Piece*> known;
    for (auto& piece : pieces)
        if (character::avatarObject(piece.id)) known.push_back(&piece);
    il::Held array;
    array.set(il::newArray(il::cls("ScheduleOne.Core.Avatar", "SerializedAvatarObject"), known.size()));
    bool ok = array.object != nullptr;
    for (size_t i = 0; ok && i < known.size(); i++) {
        Packed p;
        ok = character::packed(known[i]->id, &known[i]->tint, p);
        if (ok) ((Packed*)((char*)array.object + 0x20))[i] = p;
    }
    if (ok) il::stored(array.object, known.size() * sizeof(Packed));
    Object* made = ok ? array.object : nullptr;
    array.set(nullptr);
    return made;
}

static Object* scriptable(const char* name, il::Held& kept) {
    if (il::alive(kept.object)) return kept.object;
    Object* made = il::callStatic(il::cls("UnityEngine", "ScriptableObject"), "CreateInstance", {il::typeOf(il::cls("ScheduleOne.Core.Avatar", name))}, "Type");
    if (!il::alive(made)) return nullptr;
    models::keep(made);
    kept.set(made);
    return made;
}

static Object* donorFace(bool male, Dice& dice) {
    Object* manager = il::singleton(il::cls("ScheduleOne.Employees", "EmployeeManager"));
    auto all = il::list(manager ? il::get<Object*>(manager, male ? "MaleAppearances" : "FemaleAppearances", nullptr) : nullptr);
    if (all.empty()) return nullptr;
    Object* holder = il::get<Object*>(all[dice.next() % all.size()], "AppearanceObject", nullptr);
    Object* naked = il::alive(holder) ? il::get<Object*>(holder, "Appearance", nullptr) : nullptr;
    return naked ? il::call(naked, "Clone") : nullptr;
}

template <class T> static void put(Object* o, const char* field, int inside, T value) {
    int at = il::offset(il::classOf(o), field);
    if (at > 0) *(T*)((char*)o + at + inside) = value;
}

static void colour(Object* naked, const Tint& skin, const Tint& hair) {
    il::write(naked, "SkinColor", skin), il::write(naked, "HairColor", hair);
    for (auto* field : {"LeftEyebrowSettings", "RightEyebrowSettings"}) put(naked, field, 16, hair);
    for (auto* field : {"LeftEyelidSettings", "RightEyelidSettings"}) put(naked, field, 0, skin);
}

static Object* face(const Spec& s, Dice& dice) {
    bool male = s.sex == Sex::Male, older = dice.chance(0.3f);
    Object* naked = donorFace(male, dice);
    if (!naked) return nullptr;
    Tint skin = dice.pick(skins), hair = dice.pick(older && dice.chance(0.7f) ? greys : hairTints);
    il::write(naked, "Height", male ? dice.between(1.76f, 1.93f) : dice.between(1.70f, 1.83f));
    float heavy = dice.roll();
    il::write(naked, "Weight", 0.08f + 0.75f * heavy * heavy);
    colour(naked, skin, hair);
    std::vector<Piece> pieces = {{dice.pick(faces), {0, 0, 0, 1}}, {"eyeshadow", {0, 0, 0, dice.between(0.35f, 0.8f)}}};
    if (older) pieces.push_back({"oldpersonwrinkles", {0, 0, 0, dice.between(0.3f, 0.8f)}});
    else if (dice.chance(0.18f)) pieces.push_back({"freckles", {0, 0, 0, 0.5f}});
    if (male && !masked(s.look) && s.look != Look::Swat && dice.chance(0.45f)) pieces.push_back({dice.pick(beards), hair});
    pieces.push_back({dice.pick(male ? maleHair : femaleHair), hair});
    Object* array = packedArray(pieces);
    return array && il::setRef(naked, "AvatarObjects", array) ? naked : nullptr;
}

static bool rough(Look look) { return look >= Look::Tough && look < Look::Courier; }
static Tint shade(Look look, const Tint& usual) {
    static const Tint crews[] = {{0.13f, 0.45f, 0.43f}, {0.66f, 0.33f, 0.12f}, {0.40f, 0.20f, 0.52f}};
    if (look == Look::Courier) return {0.62f, 0.07f, 0.08f};
    return look >= Look::Crew1 && look <= Look::Crew3 ? crews[(int)look - (int)Look::Crew1] : usual;
}

static void darken(std::vector<Piece>& worn) {
    for (auto& p : worn) p.tint = {0.07f, 0.07f, 0.08f};
    static bool told;
    bool there = character::avatarObject("respirator") != nullptr;
    if (!std::exchange(told, true)) logf("npcs: masks %s", there ? "ok" : "not found");
    worn.push_back({"respirator", {0.12f, 0.12f, 0.13f}});
}

static void uniform(std::vector<Piece>& worn, Look look) {
    static const Tint shirts[] = {{0.30f, 0.31f, 0.33f}, {0.13f, 0.14f, 0.17f}, {0.08f, 0.08f, 0.09f}, {0.05f, 0.055f, 0.07f}};
    for (size_t i = 0; i < worn.size(); i++) worn[i].tint = i ? Tint{0.07f, 0.07f, 0.08f} : look == Look::Cash ? Tint{0.16f, 0.20f, 0.17f} : shirts[(int)look - (int)Look::Guard1];
    if (look == Look::Guard1) return;
    worn.push_back({"belt", {0.06f, 0.06f, 0.06f}});
    if (look >= Look::Guard3 || look == Look::Cash) worn.push_back({"gloves", {0.05f, 0.05f, 0.06f}});
    if (look == Look::Swat && character::avatarObject("respirator")) worn.push_back({"respirator", {0.06f, 0.06f, 0.07f}});
}

static void scrubs(std::vector<Piece>& worn) {
    for (size_t i = 0; i < worn.size(); i++) worn[i].tint = i == 0 ? Tint{0.88f, 0.90f, 0.91f} : i == 2 ? Tint{0.07f, 0.07f, 0.08f} : Tint{0.09f, 0.13f, 0.24f};
    if (worn.size() > 3 && worn.back().id == "belt") worn.pop_back();
    worn.push_back({"gloves", {0.25f, 0.45f, 0.70f}});
}

static std::vector<Piece> clothes(const Spec& s, Dice& dice) {
    bool male = s.sex == Sex::Male;
    Wardrobe w = wardrobe(s.look, male);
    std::string bottom = dice.pick(w.bottoms);
    std::vector<Piece> out;
    if (bottom == "skirt") out.push_back({"femaleunderwear", {0.15f, 0.15f, 0.16f}});
    out.push_back({dice.pick(w.tops), shade(s.look, dice.pick(cloth))});
    out.push_back({bottom, dice.pick(trousers)});
    out.push_back({dice.pick(w.shoes), dice.pick(leather)});
    if (bottom != "skirt" && bottom != "overalls" && !guarding(s.look) && dice.chance(0.3f)) out.push_back({"belt", dice.pick(leather)});
    if (!w.over.empty() && bottom != "overalls" && dice.chance(w.overOdds)) out.push_back({dice.pick(w.over), shade(s.look, dice.pick(trousers))});
    if (!w.hats.empty() && dice.chance(w.hatOdds)) out.push_back({dice.pick(w.hats), shade(s.look, dice.pick(cloth))});
    if (masked(s.look)) return darken(out), out;
    if (s.look == Look::Medic) return scrubs(out), out;
    if (guarding(s.look)) return uniform(out, s.look), out;
    if (dice.chance(0.22f)) out.push_back({dice.chance(0.6f) ? "rectangularframeglasses" : "smallroundglasses", {0.10f, 0.10f, 0.10f}});
    return out;
}

static Object* styledFace(const Style& s, bool male, Dice& dice) {
    Object* naked = donorFace(male, dice);
    if (!naked) return nullptr;
    il::write(naked, "Height", s.height), il::write(naked, "Weight", s.heavy);
    colour(naked, s.skin, s.hair);
    std::vector<Piece> pieces = {{s.face, {0, 0, 0, 1}}, {"eyeshadow", {0, 0, 0, s.tired}}};
    if (s.lines > 0) pieces.push_back({"oldpersonwrinkles", {0, 0, 0, s.lines}});
    if (s.beard) pieces.push_back({s.beard, s.hair});
    pieces.push_back({s.cut, s.hair});
    Object* array = packedArray(pieces);
    return array && il::setRef(naked, "AvatarObjects", array) ? naked : nullptr;
}

static std::vector<Piece> styledClothes(const Style& s) {
    std::vector<Piece> out;
    for (auto& w : s.clothes) out.push_back({w.id, w.tint});
    return out;
}

static il::Held pattern;
void forgetLooks() { pattern.set(nullptr); }

static Object* patternData() {
    if (pattern.object) return pattern.object;
    for (const char* id : {"anna_chesterfield", "kathy_henderson", "kyle_cooley", "beth_penn", "chloe_bowers"}) {
        Object* npc = il::callStatic(il::cls("ScheduleOne.NPCs", "NPCManager"), "GetNPC", {il::str(id)});
        Object* data = il::alive(npc) ? il::call(npc, "get_NPCData") : nullptr;
        if (!data) continue;
        pattern.set(data);
        logf("npcs: people are patterned on %s", id);
        break;
    }
    return pattern.object;
}

static Object* voiceFor(bool male, uint32_t seed) {
    Object* manager = il::singleton(il::cls("ScheduleOne.Employees", "EmployeeManager"));
    auto all = il::array(manager ? il::get<Object*>(manager, male ? "MaleVoices" : "FemaleVoices", nullptr) : nullptr);
    return all.empty() ? nullptr : all[seed % all.size()];
}

static bool separate(Object* copy, Object* original) {
    for (const char* name : {"get_BasicInfo", "get_Appearance", "get_Health", "get_Movement", "get_Interaction", "get_Relationship", "get_Messaging", "get_Voice", "get_Behaviour"}) {
        Object *mine = il::call(copy, name), *theirs = il::call(original, name);
        if (!mine || mine == theirs) return logf("npcs: %s could not be copied", name), false;
    }
    return true;
}

static void describe(Object* data, const Person& p, Object* appearance, Object* outfit) {
    Object *info = il::call(data, "get_BasicInfo"), *look = il::call(data, "get_Appearance"), *health = il::call(data, "get_Health"), *behaviour = il::call(data, "get_Behaviour");
    il::setRef(info, "ID", il::str("leet_person_" + std::to_string(p.id)));
    il::setRef(info, "LocalizedFirstName", nullptr), il::setRef(info, "LocalizedLastName", nullptr);
    il::setRef(look, "DefaultAppearance", appearance), il::setRef(look, "DefaultOutfit", outfit), il::setRef(look, "Impostor", nullptr);
    for (auto* list : {"AlternativeAppearances", "AlternativeOutfits"}) il::setRef(look, list, il::newArray(il::nested(il::cls("ScheduleOne.NPCs.Framework", "Appearance"), list[11] == 'A' ? "LabelledAppearance" : "LabelledOutfit"), 0));
    il::write(health, "MaxHealth", p.spec.health > 0 ? p.spec.health : 100.f);
    il::write(health, "Invincible", false), il::write(health, "CanRevive", false);
    il::write(behaviour, "CanCallPolice", !rough(p.spec.look));
    il::write(behaviour, "DefaultAggression", guarding(p.spec.look) ? 0.f : rough(p.spec.look) ? 0.7f : p.spec.look == Look::Street ? 0.25f : 0.f);
    il::write(il::call(data, "get_Movement"), "WalkSpeed", 1.15f + (p.spec.seed % 7) * 0.07f);
    il::write(il::call(data, "get_Interaction"), "CanBeSummoned", false);
    il::write(il::call(data, "get_Relationship"), "DisplayRelationshipValue", false);
    il::write(il::call(data, "get_Messaging"), "CreateConversationOnStart", false);
    if (Object* voice = voiceFor(p.spec.sex == Sex::Male, p.spec.seed)) il::setRef(il::call(data, "get_Voice"), "VoiceDatabase", voice);
}

Object* dressed(Person& p) {
    Object* original = patternData();
    Object* data = original ? il::call(original, "GetDeepCopy") : nullptr;
    if (!data || !separate(data, original)) return nullptr;
    il::Held kept, naked;
    kept.set(data);
    Dice dice{p.spec.seed};
    const Style* style = p.named >= 0 ? &cast()[p.named].style : nullptr;
    naked.set(style ? styledFace(*style, p.spec.sex == Sex::Male, dice) : face(p.spec, dice));
    Object *appearance = scriptable("NakedAppearanceObject", p.appearance), *outfit = scriptable("Outfit", p.outfit);
    Object* worn = appearance && outfit && naked.object ? packedArray(style ? styledClothes(*style) : clothes(p.spec, dice)) : nullptr;
    bool ok = worn && il::setRef(appearance, "Appearance", naked.object) && il::setRef(outfit, "AvatarObjects", worn);
    if (ok) describe(data, p, appearance, outfit);
    kept.set(nullptr), naked.set(nullptr);
    return ok ? data : nullptr;
}
}

#include <boost/test/unit_test.hpp>

#include "parse/Parse.h"
#include "parse/PythonParser.h"
#include "Empire/Government.h"
#include "universe/BuildingType.h"
#include "universe/Conditions.h"
#include "universe/Effects.h"
#include "universe/Encyclopedia.h"
#include "universe/FieldType.h"
#include "universe/Planet.h"
#include "universe/Tech.h"
#include "universe/UnlockableItem.h"
#include "universe/ValueRefs.h"
#include "universe/NamedValueRefManager.h"
#include "universe/ShipHull.h"
#include "universe/System.h"
#include "util/i18n.h"
#include "util/CheckSums.h"
#include "util/Directories.h"
#include "util/GameRules.h"
#include "util/Pending.h"
#include "util/PythonCommon.h"
#include "util/VarText.h"

#include "ParserAppFixture.h"

namespace {
    template <typename T, size_t N>
    inline std::vector<std::unique_ptr<T>> array_to_vector(std::array<std::unique_ptr<T>, N>&& a)
    { return {std::make_move_iterator(a.begin()), std::make_move_iterator(a.end())}; }

    template <typename T, size_t N>
    inline std::vector<std::pair<std::string, std::unique_ptr<T>>> pair_array_to_vector(
        std::array<std::pair<std::string, std::unique_ptr<T>>, N>&& a)
    { return {std::make_move_iterator(a.begin()), std::make_move_iterator(a.end())}; }

    template <typename T, size_t N>
    inline std::vector<std::pair<std::string, std::unique_ptr<T>>> pair_array_to_vector(
        std::array<std::pair<std::string_view, std::unique_ptr<T>>, N>&& a)
    {
        std::vector<std::pair<std::string, std::unique_ptr<T>>> retval;
        retval.reserve(a.size());
        std::transform(std::make_move_iterator(a.begin()), std::make_move_iterator(a.end()),
                       std::back_inserter(retval),
                       [](auto&& p) { return std::pair{std::string(p.first), std::move(p.second)}; });
        return retval;
    }
}

class TestParserAppFixture : public ParserAppFixture {
public:
    TestParserAppFixture() :
        ParserAppFixture(true)
    { }
};

BOOST_FIXTURE_TEST_SUITE(TestPythonParser, TestParserAppFixture)

BOOST_AUTO_TEST_CASE(parse_game_rules) {
    PythonParser parser(m_python);

    auto game_rules_p = Pending::ParseSynchronously(parse::game_rules, parser,  m_scripting_dir / "game_rules.focs.py");
    auto game_rules_opt = Pending::WaitForPendingUnlocked(std::move(game_rules_p));

    BOOST_REQUIRE(game_rules_opt);

    const auto game_rules = *std::move(game_rules_opt);

    BOOST_REQUIRE(!game_rules.empty());
    BOOST_REQUIRE(game_rules.contains("RULE_HABITABLE_SIZE_MEDIUM"));
    BOOST_REQUIRE(GameRule::Type::TOGGLE == game_rules.at("RULE_ENABLE_ALLIED_REPAIR").type);
}

BOOST_AUTO_TEST_CASE(parse_game_rules_failed) {
    PythonParser parser(m_python);

    auto game_rules_p = Pending::ParseSynchronously(parse::game_rules, parser,  m_scripting_dir / "game_rules_failed.focs.py");
    auto game_rules_opt = Pending::WaitForPendingUnlocked(std::move(game_rules_p));

    BOOST_REQUIRE(!game_rules_opt);
}

BOOST_AUTO_TEST_CASE(parse_techs) {
    PythonParser parser(m_python);

    auto techs_p = Pending::ParseSynchronously(parse::techs<TechManager::TechParseTuple>, parser, m_scripting_dir / "techs");
    auto techs_opt = Pending::WaitForPendingUnlocked(std::move(techs_p));

    BOOST_REQUIRE(techs_opt);

    auto [techs, tech_categories, categories_seen] = *std::move(techs_opt);
    BOOST_REQUIRE(!tech_categories.empty());

    BOOST_REQUIRE(tech_categories.contains("PRODUCTION_CATEGORY"));
    BOOST_REQUIRE(tech_categories.contains("GROWTH_CATEGORY"));

    const auto cat_it = tech_categories.find("CONSTRUCTION_CATEGORY");
    BOOST_REQUIRE(tech_categories.end() != cat_it);

    BOOST_REQUIRE_EQUAL("CONSTRUCTION_CATEGORY", cat_it->second.name);
    BOOST_REQUIRE_EQUAL("construction.png", cat_it->second.graphic);
    static constexpr std::array<uint8_t, 4> test_colour{241, 233, 87, 255};
    BOOST_REQUIRE(test_colour == cat_it->second.colour);

    BOOST_REQUIRE(!techs.empty());
    BOOST_REQUIRE(!categories_seen.empty());

    BOOST_REQUIRE(!categories_seen.contains("PRODUCTION_CATEGORY"));
    BOOST_REQUIRE(categories_seen.contains("GROWTH_CATEGORY"));

    {
        const auto tech_it = techs.find("LRN_ALGO_ELEGANCE");
        BOOST_REQUIRE(techs.end() != tech_it);
        BOOST_REQUIRE_EQUAL("LRN_ALGO_ELEGANCE", tech_it->second.Name());
        BOOST_REQUIRE_EQUAL("LRN_ALGO_ELEGANCE_DESC", tech_it->second.Description());
        BOOST_REQUIRE_EQUAL("RESEARCH_SHORT_DESC", tech_it->second.ShortDescription());
        BOOST_REQUIRE_EQUAL("LEARNING_CATEGORY", tech_it->second.Category());
        BOOST_REQUIRE_EQUAL(true, tech_it->second.Researchable());
        BOOST_REQUIRE_EQUAL("icons/tech/algorithmic_elegance.png", tech_it->second.Graphic());

        BOOST_REQUIRE_CLOSE(0.0, tech_it->second.ResearchCost(ALL_EMPIRES, m_context), 0.1);
        BOOST_REQUIRE_EQUAL(3, tech_it->second.ResearchTime(ALL_EMPIRES, m_context));
        BOOST_REQUIRE_EQUAL(0, tech_it->second.Effects().size());
        BOOST_REQUIRE_EQUAL(0, tech_it->second.UnlockedTechs().size());
        BOOST_REQUIRE_EQUAL(0, tech_it->second.Prerequisites().size());

        const auto& tech_tags = tech_it->second.Tags();
        BOOST_REQUIRE_EQUAL(1, tech_tags.size());
        BOOST_REQUIRE(tech_it->second.HasTag("PEDIA_LEARNING_CATEGORY"));

        const auto& tech_items = tech_it->second.UnlockedItems();
        BOOST_REQUIRE_EQUAL(1, tech_items.size());
        BOOST_REQUIRE_EQUAL(UnlockableItemType::UIT_POLICY, tech_items[0].type);
        BOOST_REQUIRE_EQUAL("PLC_ALGORITHMIC_RESEARCH", tech_items[0].name);

        const Tech tech{
            "LRN_ALGO_ELEGANCE",
            "LRN_ALGO_ELEGANCE_DESC",
            "RESEARCH_SHORT_DESC",
            "LEARNING_CATEGORY",
            std::make_unique<ValueRef::Operation<double>>(ValueRef::OpType::TIMES,
                std::make_unique<ValueRef::Constant<double>>(10.0),
                std::make_unique<ValueRef::ComplexVariable<double>>(
                    "GameRule",
                    nullptr,
                    nullptr,
                    nullptr,
                    std::make_unique<ValueRef::Constant<std::string>>("RULE_TECH_COST_FACTOR"),
                    nullptr
                )),
            std::make_unique<ValueRef::Constant<int>>(3),
            true,
            {"PEDIA_LEARNING_CATEGORY"},
            std::vector<Effect::EffectsGroup>{},
            {},
            {UnlockableItem{UnlockableItemType::UIT_POLICY, "PLC_ALGORITHMIC_RESEARCH"}},
            "icons/tech/algorithmic_elegance.png"
        };
        BOOST_REQUIRE(tech == tech_it->second);
    }

    {
        const auto tech_it = techs.find("CON_ORBITAL_HAB");
        BOOST_REQUIRE(techs.end() != tech_it);

        BOOST_REQUIRE_EQUAL(1, tech_it->second.Effects().size());
        const auto& tech_effect_gr = tech_it->second.Effects().front();
        BOOST_REQUIRE_EQUAL("", tech_effect_gr.StackingGroup());
        BOOST_REQUIRE_EQUAL("", tech_effect_gr.GetDescription());
        BOOST_REQUIRE_EQUAL("", tech_effect_gr.AccountingLabel());
        BOOST_REQUIRE_EQUAL(17, tech_effect_gr.Priority());

        // scope
        const auto tech_effect_scope = tech_effect_gr.Scope();
        BOOST_REQUIRE_EQUAL(true, tech_effect_scope->RootCandidateInvariant());
        BOOST_REQUIRE_EQUAL(false, tech_effect_scope->LocalCandidateInvariant());
        BOOST_REQUIRE_EQUAL(true, tech_effect_scope->TargetInvariant());
        BOOST_REQUIRE_EQUAL(false, tech_effect_scope->SourceInvariant());

        const auto tech_effect_scope_and = dynamic_cast<Condition::And*>(tech_effect_scope);
        BOOST_REQUIRE(tech_effect_scope_and != nullptr);
        BOOST_REQUIRE_EQUAL(2, tech_effect_scope_and->Operands().size());


        // effects list
        BOOST_REQUIRE_EQUAL(1, tech_effect_gr.Effects().size());
        const auto& tech_effect = tech_effect_gr.Effects().front();
        BOOST_REQUIRE_EQUAL(true, tech_effect->IsMeterEffect());
        BOOST_REQUIRE_EQUAL(false, tech_effect->IsEmpireMeterEffect());
        BOOST_REQUIRE_EQUAL(false, tech_effect->IsAppearanceEffect());
        BOOST_REQUIRE_EQUAL(false, tech_effect->IsSitrepEffect());
        BOOST_REQUIRE_EQUAL(false, tech_effect->IsConditionalEffect());

        const auto& prereqs = tech_it->second.Prerequisites();
        BOOST_REQUIRE_EQUAL(1, prereqs.size());
        BOOST_REQUIRE_EQUAL(1, std::count(prereqs.begin(), prereqs.end(), "PRO_MICROGRAV_MAN"));

        static constexpr auto create_effect = []() {
            return std::make_unique<Effect::SetMeter>(
                MeterType::METER_TARGET_POPULATION,
                std::make_unique<ValueRef::Operation<double>>(
                    ValueRef::OpType::PLUS,
                    std::make_unique<ValueRef::Variable<double>>(ValueRef::ReferenceType::EFFECT_TARGET_VALUE_REFERENCE),
                    std::make_unique<ValueRef::Operation<double>>(
                        ValueRef::OpType::TIMES,
                        std::make_unique<ValueRef::Constant<double>>(1.0),
                        std::make_unique<ValueRef::Variable<double>>(ValueRef::ReferenceType::EFFECT_TARGET_REFERENCE, "HabitableSize"))
                ),
                "ORBITAL_HAB_LABEL");
        };

        static constexpr auto create_eg = []() {
            std::vector<std::unique_ptr<Effect::Effect>> effects;
            effects.push_back(create_effect());
            return std::make_shared<Effect::EffectsGroup>(
                std::make_unique<Condition::And>(
                    std::make_unique<Condition::Species>(),
                    std::make_unique<Condition::EmpireAffiliation>(
                        std::make_unique<ValueRef::Variable<int>>(ValueRef::ReferenceType::SOURCE_REFERENCE, "Owner")
                    )
                ),
                nullptr, std::move(effects), "", "", 17, "", ""
            );
        };

        const Tech tech{
            "CON_ORBITAL_HAB",
            "CON_ORBITAL_HAB_DESC",
            "POPULATION_SHORT_DESC",
            "GROWTH_CATEGORY",
            std::make_unique<ValueRef::Operation<double>>(ValueRef::OpType::TIMES,
                std::make_unique<ValueRef::Constant<double>>(250.0),
                std::make_unique<ValueRef::ComplexVariable<double>>(
                    "GameRule",
                    nullptr,
                    nullptr,
                    nullptr,
                    std::make_unique<ValueRef::Constant<std::string>>("RULE_TECH_COST_FACTOR"),
                    nullptr
                )),
            std::make_unique<ValueRef::Constant<int>>(7),
            true,
            {"PEDIA_GROWTH_CATEGORY"},
            {create_eg()},
            {"PRO_MICROGRAV_MAN"},
            {},
            "icons/tech/orbital_gardens.png"
        };
        BOOST_REQUIRE(tech.Name() == tech_it->second.Name());
        BOOST_REQUIRE(tech.Description() == tech_it->second.Description());
        BOOST_REQUIRE(tech.ShortDescription() == tech_it->second.ShortDescription());
        BOOST_REQUIRE(tech.Category() == tech_it->second.Category());
        BOOST_REQUIRE(tech.Researchable() == tech_it->second.Researchable());
        BOOST_REQUIRE(tech.Tags() == tech_it->second.Tags());
        BOOST_REQUIRE(tech.PediaTags() == tech_it->second.PediaTags());
        BOOST_REQUIRE(tech.HasTag("PEDIA_GROWTH_CATEGORY") == tech_it->second.HasTag("PEDIA_GROWTH_CATEGORY"));
        BOOST_REQUIRE(tech.HasTag("NOT_A_TAG") == tech_it->second.HasTag("NOT_A_TAG"));
        BOOST_REQUIRE(tech.Effects().size() == tech_it->second.Effects().size());
        BOOST_REQUIRE(tech.Prerequisites() == tech_it->second.Prerequisites());
        BOOST_REQUIRE(tech.Graphic() == tech_it->second.Graphic());
        BOOST_REQUIRE(tech.UnlockedItems() == tech_it->second.UnlockedItems());
        BOOST_REQUIRE(tech.ResearchCostRef() && tech_it->second.ResearchCostRef() && *tech.ResearchCostRef() == *tech_it->second.ResearchCostRef());
        BOOST_REQUIRE(tech.ResearchTurnsRef() && tech_it->second.ResearchTurnsRef() && *tech.ResearchTurnsRef() == *tech_it->second.ResearchTurnsRef());
        BOOST_REQUIRE(tech.UnlockedTechs() == tech_it->second.UnlockedTechs());
        BOOST_REQUIRE(tech.Dump() == tech_it->second.Dump());
        BOOST_REQUIRE(tech == tech_it->second);
    }

    // test it last
    BOOST_REQUIRE_EQUAL(2, techs.size());
    BOOST_REQUIRE_EQUAL(9, tech_categories.size());
    BOOST_REQUIRE_EQUAL(2, categories_seen.size());
}

BOOST_AUTO_TEST_CASE(parse_species) {
    PythonParser parser(m_python);

    auto species_p = Pending::ParseSynchronously(parse::species, parser, m_scripting_dir / "species");
    auto species_opt = Pending::WaitForPendingUnlocked(std::move(species_p));

    BOOST_REQUIRE(species_opt);

    const auto [species_map, ordering] = *std::move(species_opt);

    BOOST_REQUIRE(!ordering.empty());
    BOOST_CHECK(!species_map.empty());

    BOOST_REQUIRE_EQUAL("LITHIC", ordering[0]);
    BOOST_REQUIRE_EQUAL("ORGANIC", ordering[1]);
    BOOST_REQUIRE_EQUAL("GASEOUS", ordering[6]);

    {
        const auto species_it = species_map.find("SP_ABADDONI");
        BOOST_REQUIRE(species_it != species_map.end());

        auto& species = species_it->second;
        BOOST_REQUIRE_EQUAL("SP_ABADDONI", species.Name());
        BOOST_REQUIRE_EQUAL("SP_ABADDONI_DESC", species.Description());
        // BOOST_REQUIRE_EQUAL("SP_ABADDONI_GAMEPLAY_DESC", species.GameplayDescription()); // already resolved to user string

        BOOST_REQUIRE(species.Location() != nullptr);
        BOOST_REQUIRE(species.CombatTargets() == nullptr);

        BOOST_REQUIRE_EQUAL(14, species.Foci().size());
        BOOST_REQUIRE_EQUAL("FOCUS_INDUSTRY", species.Foci()[0].Name());
        BOOST_REQUIRE_EQUAL("FOCUS_DOMINATION", species.Foci()[13].Name());
        BOOST_CHECK_EQUAL("FOCUS_INDUSTRY", species.DefaultFocus());

        BOOST_CHECK_EQUAL(11, species.PlanetEnvironments().size());
        BOOST_CHECK_EQUAL(PlanetEnvironment::PE_POOR, species.GetPlanetEnvironment(PlanetType::PT_BARREN));
        BOOST_CHECK_EQUAL(PlanetEnvironment::PE_ADEQUATE, species.GetPlanetEnvironment(PlanetType::PT_TOXIC));

        BOOST_REQUIRE_EQUAL(1.0, species.SpawnRate());
        BOOST_REQUIRE_EQUAL(9999, species.SpawnLimit());
        BOOST_CHECK_EQUAL(true, species.Playable());
        BOOST_CHECK_EQUAL(false, species.Native());
        BOOST_CHECK_EQUAL(true, species.CanColonize());
        BOOST_CHECK_EQUAL(true, species.CanProduceShips());

        BOOST_REQUIRE_EQUAL(6, species.Tags().size());
        BOOST_CHECK_EQUAL("AVERAGE_SUPPLY", species.Tags()[0]);
        BOOST_CHECK_EQUAL("PEDIA_LITHIC_SPECIES_CLASS", species.Tags()[5]);

        BOOST_CHECK_EQUAL(12, species.Likes().size());

        BOOST_CHECK_EQUAL(13, species.Dislikes().size());

        BOOST_CHECK_EQUAL("icons/species/abaddonnian.png", species.Graphic());

        BOOST_REQUIRE_EQUAL(98, species.Effects().size());
        const auto& effect_group = species.Effects().front();
        BOOST_REQUIRE_EQUAL("", effect_group.StackingGroup());
        BOOST_REQUIRE_EQUAL("", effect_group.GetDescription());
        BOOST_REQUIRE_EQUAL("FOCUS_INDUSTRY_LABEL", effect_group.AccountingLabel());
        BOOST_REQUIRE_EQUAL(98, effect_group.Priority());

        BOOST_REQUIRE_EQUAL(1693, effect_group.Scope()->GetCheckSum());
        BOOST_REQUIRE_EQUAL(12762, effect_group.Activation()->GetCheckSum());
        BOOST_REQUIRE_EQUAL("", effect_group.GetDescription());

        BOOST_REQUIRE_EQUAL(true, effect_group.HasMeterEffects());
        BOOST_REQUIRE_EQUAL(false, effect_group.HasAppearanceEffects());
        BOOST_REQUIRE_EQUAL(false, effect_group.HasSitrepEffects());
        BOOST_REQUIRE_EQUAL(1, effect_group.Effects().size());
        BOOST_REQUIRE_EQUAL(8004093, effect_group.Effects()[0]->GetCheckSum());
        BOOST_REQUIRE_EQUAL(8021476, effect_group.GetCheckSum());

        BOOST_REQUIRE_NE(nullptr, effect_group.Scope());
        BOOST_REQUIRE_NE(nullptr, effect_group.Activation());

        BOOST_REQUIRE_EQUAL(1, effect_group.Effects().size());
        const auto& effect = effect_group.Effects().front();
        BOOST_REQUIRE_EQUAL(true, effect->IsMeterEffect());
        BOOST_REQUIRE_EQUAL(false, effect->IsEmpireMeterEffect());
        BOOST_REQUIRE_EQUAL(false, effect->IsAppearanceEffect());
        BOOST_REQUIRE_EQUAL(false, effect->IsSitrepEffect());
        BOOST_REQUIRE_EQUAL(false, effect->IsConditionalEffect());

        BOOST_REQUIRE_EQUAL(831, CheckSums::GetCheckSum(species.Name()));
        BOOST_REQUIRE_EQUAL(1218, CheckSums::GetCheckSum(species.Description()));
        BOOST_REQUIRE_EQUAL(53880, CheckSums::GetCheckSum(species.GameplayDescription()));
        BOOST_REQUIRE_EQUAL(318549, CheckSums::GetCheckSum(species.Foci()));
        BOOST_REQUIRE_EQUAL(1135, CheckSums::GetCheckSum(species.DefaultFocus()));
        BOOST_REQUIRE_EQUAL(16966, CheckSums::GetCheckSum(species.Likes()));
        BOOST_REQUIRE_EQUAL(16450, CheckSums::GetCheckSum(species.Dislikes()));
        BOOST_REQUIRE_EQUAL(328, CheckSums::GetCheckSum(species.PlanetEnvironments()));
        BOOST_REQUIRE_EQUAL(0, CheckSums::GetCheckSum(species.CombatTargets()));
        BOOST_REQUIRE_EQUAL(4040525, CheckSums::GetCheckSum(species.AnnexationCondition()));

        const auto* annex_cost_op = dynamic_cast<const ValueRef::Operation<double>*>(species.AnnexationCost());
        BOOST_REQUIRE_EQUAL(static_cast<int16_t>(annex_cost_op->GetOpType()),
                            static_cast<int16_t>(ValueRef::OpType::MAXIMUM));
        BOOST_REQUIRE_EQUAL(static_cast<int16_t>(annex_cost_op->GetReferenceType()),
                            static_cast<int16_t>(ValueRef::ReferenceType::INVALID_REFERENCE_TYPE));
        const auto& operands = annex_cost_op->Operands();
        BOOST_REQUIRE_EQUAL(2, operands.size());

        const auto* op0 = dynamic_cast<const ValueRef::ComplexVariable<double>*>(operands.at(0));
        BOOST_REQUIRE_EQUAL(static_cast<int16_t>(op0->GetContainerType()),
                            static_cast<int16_t>(ValueRef::ContainerType::NONE));
        BOOST_REQUIRE_EQUAL(static_cast<int16_t>(op0->GetReferenceType()),
                            static_cast<int16_t>(ValueRef::ReferenceType::INVALID_REFERENCE_TYPE));
        BOOST_REQUIRE_EQUAL(op0->Property(), ValueRef::Property::GameRule);
        BOOST_REQUIRE_EQUAL(op0->IntRef1(), nullptr);
        BOOST_REQUIRE_EQUAL(op0->IntRef2(), nullptr);
        BOOST_REQUIRE_EQUAL(op0->IntRef3(), nullptr);
        BOOST_REQUIRE_EQUAL(op0->StringRef2(), nullptr);

        const auto* op0str1 = dynamic_cast<const ValueRef::Constant<std::string>*>(op0->StringRef1());
        BOOST_REQUIRE_EQUAL(op0str1->Value(), "RULE_ANNEX_COST_MINIMUM");
        BOOST_REQUIRE_EQUAL(op0str1->GetCheckSum(), 4414);

        BOOST_REQUIRE_EQUAL(7677, CheckSums::GetCheckSum("ValueRef::ComplexVariable", "GameRule", false,
                                                         nullptr, nullptr, nullptr, op0str1, nullptr));
        BOOST_REQUIRE_EQUAL(7677, op0->GetCheckSum());

        const auto* op1 = dynamic_cast<const ValueRef::Operation<double>*>(operands.at(1));
        BOOST_REQUIRE_EQUAL(100685, op1->GetCheckSum());

        BOOST_REQUIRE_EQUAL(110261, CheckSums::GetCheckSum(species.AnnexationCost()));

        BOOST_REQUIRE_EQUAL(3631210, CheckSums::GetCheckSum(species.Effects()));
        BOOST_REQUIRE_EQUAL(10478, CheckSums::GetCheckSum(species.Location()));
        BOOST_REQUIRE_EQUAL(1, CheckSums::GetCheckSum(species.Playable()));
        BOOST_REQUIRE_EQUAL(0, CheckSums::GetCheckSum(species.Native()));
        BOOST_REQUIRE_EQUAL(1, CheckSums::GetCheckSum(species.CanColonize()));
        BOOST_REQUIRE_EQUAL(1, CheckSums::GetCheckSum(species.CanProduceShips()));
        BOOST_REQUIRE_EQUAL(4000000, CheckSums::GetCheckSum(species.SpawnRate()));
        BOOST_REQUIRE_EQUAL(9999, CheckSums::GetCheckSum(species.SpawnLimit()));
        BOOST_REQUIRE_EQUAL(6705, CheckSums::GetCheckSum(species.Tags()));
        BOOST_REQUIRE_EQUAL(2917, CheckSums::GetCheckSum(species.Graphic()));

        BOOST_TEST_MESSAGE("Dump " << species.Name() << ":");
        BOOST_TEST_MESSAGE(species.Dump(0));

        BOOST_REQUIRE_EQUAL(2169489, species.GetCheckSum());

        const Species test_species{"SP_ABADDONI",
            "SP_ABADDONI_DESC",
            "SP_ABADDONI_GAMEPLAY_DESC",
            {
                {"FOCUS_INDUSTRY", "FOCUS_INDUSTRY_DESC", std::make_unique<Condition::Type>(UniverseObjectType::OBJ_PLANET), "icons/focus/industry.png"},
                {"FOCUS_RESEARCH", "FOCUS_RESEARCH_DESC", std::make_unique<Condition::Type>(UniverseObjectType::OBJ_PLANET), "icons/focus/research.png"},
                {"FOCUS_INFLUENCE", "FOCUS_INFLUENCE_DESC", std::make_unique<Condition::Type>(UniverseObjectType::OBJ_PLANET), "icons/focus/influence.png"},
                {"FOCUS_GROWTH", "FOCUS_GROWTH_DESC", std::make_unique<Condition::Or>(array_to_vector<Condition::Condition, 10>({
                    std::make_unique<Condition::And>(
                        std::make_unique<Condition::Homeworld>(array_to_vector<ValueRef::ValueRef<std::string>, 1>({std::make_unique<ValueRef::Variable<std::string>>(ValueRef::ReferenceType::SOURCE_REFERENCE, "Species")})),
                        std::make_unique<Condition::Not>(std::make_unique<Condition::HasTag>("SELF_SUSTAINING"))
                    ),
                    std::make_unique<Condition::HasSpecial>("POSITRONIUM_SPECIAL"),
                    std::make_unique<Condition::HasSpecial>("SUPERCONDUCTOR_SPECIAL"),
                    std::make_unique<Condition::HasSpecial>("MONOPOLE_SPECIAL"),
                    std::make_unique<Condition::HasSpecial>("SPICE_SPECIAL"),
                    std::make_unique<Condition::HasSpecial>("FRUIT_SPECIAL"),
                    std::make_unique<Condition::HasSpecial>("PROBIOTIC_SPECIAL"),
                    std::make_unique<Condition::HasSpecial>("ELERIUM_SPECIAL"),
                    std::make_unique<Condition::HasSpecial>("CRYSTALS_SPECIAL"),
                    std::make_unique<Condition::HasSpecial>("MINERALS_SPECIAL")
                })), "icons/focus/growth.png"},
                {"FOCUS_PROTECTION", "FOCUS_PROTECTION_DESC", std::make_unique<Condition::Type>(UniverseObjectType::OBJ_PLANET), "icons/focus/protection.png"},
                {"FOCUS_LOGISTICS", "FOCUS_LOGISTICS_DESC", std::make_unique<Condition::OwnerHasTech>(std::make_unique<ValueRef::Constant<std::string>>("SHP_INTSTEL_LOG")), "icons/focus/supply.png"},
                {"FOCUS_STOCKPILE", "FOCUS_STOCKPILE_DESC", std::make_unique<Condition::OwnerHasTech>(std::make_unique<ValueRef::Constant<std::string>>("PRO_GENERIC_SUPPLIES")), "icons/focus/stockpile.png"},
                {"FOCUS_STEALTH", "FOCUS_STEALTH_DESC", std::make_unique<Condition::Or>(
                    std::make_unique<Condition::Contains<>>(std::make_unique<Condition::Building>("BLD_PLANET_CLOAK")),
                    std::make_unique<Condition::And>(
                        std::make_unique<Condition::Contains<>>(std::make_unique<Condition::Building>("BLD_TRANSFORMER")),
                        std::make_unique<Condition::OwnerHasTech>(std::make_unique<ValueRef::Constant<std::string>>("DEF_PLANET_CLOAK"))
                    )
                ), "icons/focus/stealth.png"},
                {"FOCUS_BIOTERROR", "FOCUS_BIOTERROR_DESC", std::make_unique<Condition::Or>(
                    std::make_unique<Condition::Contains<>>(std::make_unique<Condition::Building>("BLD_BIOTERROR_PROJECTOR")),
                    std::make_unique<Condition::And>(
                        std::make_unique<Condition::Contains<>>(std::make_unique<Condition::Building>("BLD_TRANSFORMER")),
                        std::make_unique<Condition::OwnerHasTech>(std::make_unique<ValueRef::Constant<std::string>>("GRO_BIOTERROR"))
                    )
                ), "icons/focus/bioterror.png"},
                {"FOCUS_STARGATE_SEND", "FOCUS_STARGATE_SEND_DESC", std::make_unique<Condition::Or>(
                    std::make_unique<Condition::Contains<>>(std::make_unique<Condition::Building>("BLD_STARGATE")),
                    std::make_unique<Condition::And>(
                        std::make_unique<Condition::Contains<>>(std::make_unique<Condition::Building>("BLD_TRANSFORMER")),
                        std::make_unique<Condition::OwnerHasTech>(std::make_unique<ValueRef::Constant<std::string>>("CON_STARGATE"))
                    )
                ), "icons/focus/stargate_send.png"},
                {"FOCUS_STARGATE_RECEIVE", "FOCUS_STARGATE_RECEIVE_DESC", std::make_unique<Condition::Or>(
                    std::make_unique<Condition::Contains<>>(std::make_unique<Condition::Building>("BLD_STARGATE")),
                    std::make_unique<Condition::And>(
                        std::make_unique<Condition::Contains<>>(std::make_unique<Condition::Building>("BLD_TRANSFORMER")),
                        std::make_unique<Condition::OwnerHasTech>(std::make_unique<ValueRef::Constant<std::string>>("CON_STARGATE"))
                    )
                ), "icons/focus/stargate_receive.png"},
                {"FOCUS_PLANET_DRIVE", "FOCUS_PLANET_DRIVE_DESC", std::make_unique<Condition::Or>(
                    std::make_unique<Condition::Contains<>>(std::make_unique<Condition::Building>("BLD_PLANET_DRIVE")),
                    std::make_unique<Condition::And>(
                        std::make_unique<Condition::Contains<>>(std::make_unique<Condition::Building>("BLD_TRANSFORMER")),
                        std::make_unique<Condition::OwnerHasTech>(std::make_unique<ValueRef::Constant<std::string>>("CON_PLANET_DRIVE"))
                    )
                ), "icons/building/planetary_stardrive.png"},
                {"FOCUS_DISTORTION", "FOCUS_DISTORTION_DESC", std::make_unique<Condition::Or>(
                    std::make_unique<Condition::Contains<>>(std::make_unique<Condition::Building>("BLD_SPATIAL_DISTORT_GEN")),
                    std::make_unique<Condition::And>(
                        std::make_unique<Condition::Contains<>>(std::make_unique<Condition::Building>("BLD_TRANSFORMER")),
                        std::make_unique<Condition::OwnerHasTech>(std::make_unique<ValueRef::Constant<std::string>>("LRN_SPATIAL_DISTORT_GEN"))
                    )
                ), "icons/focus/distortion.png"},
                {"FOCUS_DOMINATION", "FOCUS_DOMINATION_DESC", std::make_unique<Condition::And>(
                    std::make_unique<Condition::HasTag>("TELEPATHIC"),
                    std::make_unique<Condition::OwnerHasTech>(std::make_unique<ValueRef::Constant<std::string>>("LRN_PSY_DOM"))
                ), "icons/focus/psi_domination.png"}
            },
            "FOCUS_INDUSTRY",
            {
                {PlanetType::PT_SWAMP, PlanetEnvironment::PE_POOR},
                {PlanetType::PT_TOXIC, PlanetEnvironment::PE_ADEQUATE},
                {PlanetType::PT_INFERNO, PlanetEnvironment::PE_GOOD},
                {PlanetType::PT_RADIATED, PlanetEnvironment::PE_ADEQUATE},
                {PlanetType::PT_BARREN, PlanetEnvironment::PE_POOR},
                {PlanetType::PT_TUNDRA, PlanetEnvironment::PE_POOR},
                {PlanetType::PT_DESERT, PlanetEnvironment::PE_HOSTILE},
                {PlanetType::PT_TERRAN, PlanetEnvironment::PE_HOSTILE},
                {PlanetType::PT_OCEAN, PlanetEnvironment::PE_POOR},
                {PlanetType::PT_ASTEROIDS, PlanetEnvironment::PE_UNINHABITABLE},
                {PlanetType::PT_GASGIANT, PlanetEnvironment::PE_UNINHABITABLE},
            },
            array_to_vector<Effect::EffectsGroup, 1>({
                std::make_unique<Effect::EffectsGroup>(
                    std::make_unique<Condition::Source>(),
                    std::make_unique<Condition::And>(
                        std::make_unique<Condition::Type>(UniverseObjectType::OBJ_PLANET),
                        std::make_unique<Condition::MeterValue>(MeterType::METER_TARGET_INDUSTRY,
                            std::make_unique<ValueRef::Constant<double>>(0.0),
                            nullptr),
                        std::make_unique<Condition::MeterValue>(MeterType::METER_HAPPINESS,
                            std::make_unique<ValueRef::Constant<double>>(0.0),
                            nullptr),
                        std::make_unique<Condition::FocusType>(array_to_vector<ValueRef::ValueRef<std::string>, 1>({std::make_unique<ValueRef::Constant<std::string>>("FOCUS_INDUSTRY")}))
                    ),
                    array_to_vector<Effect::Effect, 1>({std::make_unique<Effect::SetMeter>(MeterType::METER_TARGET_INDUSTRY,
                        std::make_unique<ValueRef::Operation<double>>(ValueRef::OpType::PLUS,
                            std::make_unique<ValueRef::Variable<double>>(ValueRef::ReferenceType::EFFECT_TARGET_VALUE_REFERENCE),
                            std::make_unique<ValueRef::Operation<double>>(ValueRef::OpType::TIMES,
                                std::make_unique<ValueRef::Variable<double>>(ValueRef::ReferenceType::EFFECT_TARGET_REFERENCE, "Population"),
                                std::make_unique<ValueRef::NamedRef<double>>("INDUSTRY_FOCUS_TARGET_INDUSTRY_PERPOP")
                            )
                        )
                    )}),
                    "FOCUS_INDUSTRY_LABEL",
                    "",
                    98
                )
            }),
            nullptr,
            true,
            false,
            true,
            true,
            {"LITHIC", "BAD_RESEARCH", "GREAT_INFLUENCE", "GOOD_HAPPINESS", "AVERAGE_SUPPLY", "PEDIA_LITHIC_SPECIES_CLASS"},
            {"FOCUS_INDUSTRY", "SHIMMER_SILK_SPECIAL", "FRACTAL_GEODES_SPECIAL", "SUPERCONDUCTOR_SPECIAL", "PROBIOTIC_SPECIAL", "MINERALS_SPECIAL", "CRYSTALS_SPECIAL", "PLC_DIVINE_AUTHORITY", "PLC_CONFORMANCE", "PLC_TERROR_SUPPRESSION", "PLC_INDOCTRINATION", "PLC_BUREAUCRACY"},
            {"BLD_SCRYING_SPHERE", "BLD_MEGALITH", "BLD_PLANET_DRIVE", "BLD_GATEWAY_VOID", "BLD_GAS_GIANT_GEN", "FORTRESS_SPECIAL", "HONEYCOMB_SPECIAL", "PHILOSOPHER_SPECIAL", "TIDAL_LOCK_SPECIAL", "PLC_DIVERSITY", "PLC_LIBERTY", "PLC_ARTISAN_WORKSHOPS", "PLC_CONFEDERATION"},
            nullptr,
            nullptr,
            "icons/species/abaddonnian.png",
            1.0,
            9999};
        BOOST_WARN(test_species == species);
        BOOST_WARN(test_species.Name() == species.Name());
        // TODO: test equality of Effects once they are stored by value not pointer
        BOOST_WARN(test_species.Likes() == species.Likes());
        BOOST_WARN(test_species.Dislikes() == species.Dislikes());
        BOOST_WARN(test_species.CombatTargets() == species.CombatTargets());
        BOOST_WARN(test_species.Tags() == species.Tags());
        BOOST_WARN(test_species.Foci() == species.Foci());
    }

    // test it last
    BOOST_CHECK_EQUAL(7, ordering.size());
    BOOST_CHECK_EQUAL(1, species_map.size());
}

BOOST_AUTO_TEST_CASE(parse_buildings) {
    PythonParser parser(m_python);

    auto buildings_p = Pending::ParseSynchronously(parse::buildings, parser, m_scripting_dir / "buildings");
    auto buildings_opt = Pending::WaitForPendingUnlocked(std::move(buildings_p));

    BOOST_REQUIRE(buildings_opt);

    const auto buildings = *std::move(buildings_opt);

    BOOST_REQUIRE(!buildings.empty());

    BOOST_CHECK_EQUAL(1, buildings.size());
    BOOST_CHECK_EQUAL(true, buildings.contains("BLD_ART_BLACK_HOLE"));

    const auto building_it = buildings.find("BLD_ART_BLACK_HOLE");
    BOOST_REQUIRE(building_it != buildings.end());

    const auto& building = building_it->second;

    BOOST_REQUIRE(building);

    std::set<std::string> test_tags{};

    const BuildingType test_building{
        "BLD_ART_BLACK_HOLE",
        "BLD_ART_BLACK_HOLE_DESC",
        CommonParams{
            std::make_unique<ValueRef::Operation<double>>(ValueRef::OpType::TIMES,
                std::make_unique<ValueRef::Constant<double>>(45.0),
                std::make_unique<ValueRef::ComplexVariable<double>>(
                    "GameRule",
                    nullptr,
                    nullptr,
                    nullptr,
                    std::make_unique<ValueRef::Constant<std::string>>("RULE_BUILDING_COST_FACTOR"),
                    nullptr
                )),
            std::make_unique<ValueRef::Constant<int>>(6),
            true,
            test_tags,
            std::make_unique<Condition::And>(
                std::make_unique<Condition::Type>(UniverseObjectType::OBJ_PLANET),
                std::make_unique<Condition::Not>(std::make_unique<Condition::Contains<>>(
                    std::make_unique<Condition::Building>(array_to_vector<ValueRef::ValueRef<std::string>, 1>({
                       std::make_unique<ValueRef::Constant<std::string>>("BLD_ART_BLACK_HOLE")
                    }))
                )),
                std::make_unique<Condition::EmpireAffiliation>(
                    std::make_unique<ValueRef::Variable<int>>(ValueRef::ReferenceType::SOURCE_REFERENCE, "Owner")
                ),
                std::make_unique<Condition::StarType>(array_to_vector<ValueRef::ValueRef< ::StarType>, 1>({
                    std::make_unique<ValueRef::Constant< ::StarType>>(::StarType::STAR_RED)
                }))
            ),
            array_to_vector<Effect::EffectsGroup, 2>({
                std::make_unique<Effect::EffectsGroup>(
                    std::make_unique<Condition::And>(
                        std::make_unique<Condition::ObjectID>(
                            std::make_unique<ValueRef::Variable<int>>(ValueRef::ReferenceType::SOURCE_REFERENCE, "SystemID")
                        ),
                        std::make_unique<Condition::Type>(UniverseObjectType::OBJ_SYSTEM)
                    ),
                    std::make_unique<Condition::StarType>(array_to_vector<ValueRef::ValueRef< ::StarType>, 1>({
                        std::make_unique<ValueRef::Constant< ::StarType>>(::StarType::STAR_RED)
                    })),
                    array_to_vector<Effect::Effect, 2>({
                        std::make_unique<Effect::SetStarType>(
                            std::make_unique<ValueRef::Constant< ::StarType>>(::StarType::STAR_BLACK)
                        ),
                        std::make_unique<Effect::GenerateSitRepMessage>(
                            std::string{"EFFECT_BLACKHOLE"},
                            std::string{"icons/building/blackhole.png"},
                            pair_array_to_vector<ValueRef::ValueRef<std::string>, 1>({
                                std::pair(VarText::SYSTEM_ID_TAG, std::make_unique<ValueRef::StringCast<int>>(
                                    std::make_unique<ValueRef::Variable<int>>(ValueRef::ReferenceType::SOURCE_REFERENCE, "SystemID")
                                ))
                            }),
                            std::make_unique<ValueRef::Variable<int>>(ValueRef::ReferenceType::SOURCE_REFERENCE, "Owner"),
                            EmpireAffiliationType::AFFIL_SELF,
                            std::string{"EFFECT_BLACKHOLE_LABEL"}
                        )
                    }),
                    "",
                    "ART_BLACK_HOLE",
                    100
                ),
                std::make_unique<Effect::EffectsGroup>(
                    std::make_unique<Condition::Source>(),
                    nullptr,
                    array_to_vector<Effect::Effect, 1>({
                        std::make_unique<Effect::Destroy>()
                    }),
                    "",
                    "",
                    100
                )
            }),
            {},
            {},
            std::make_unique<Condition::And>(
                std::make_unique<Condition::Not>(std::make_unique<Condition::Contains<>>(
                    std::make_unique<Condition::And>(
                        std::make_unique<Condition::Building>(array_to_vector<ValueRef::ValueRef<std::string>, 1>({
                            std::make_unique<ValueRef::Constant<std::string>>(std::string{ValueRef::Constant<std::string>::current_content})
                        })),
                        std::make_unique<Condition::EmpireAffiliation>(
                            std::make_unique<ValueRef::Variable<int>>(ValueRef::ReferenceType::SOURCE_REFERENCE, "Owner")
                        )
                    )
                )),
                std::make_unique<Condition::Not>(std::make_unique<Condition::Enqueued>(
                    BuildType::BT_BUILDING,
                    std::make_unique<ValueRef::Constant<std::string>>(std::string{ValueRef::Constant<std::string>::current_content})
                )),
                std::make_unique<Condition::EmpireAffiliation>(
                    std::make_unique<ValueRef::Variable<int>>(ValueRef::ReferenceType::SOURCE_REFERENCE, "Owner")
                )
            )
        },
        CaptureResult::CR_CAPTURE,
        "icons/building/blackhole.png",
        BuildingType::SubType::NONE
    };

    BOOST_CHECK_EQUAL(test_building.Name(), building->Name());
    BOOST_CHECK_EQUAL(test_building.Description(), building->Description());
    BOOST_CHECK_EQUAL(test_building.ProductionCostTimeLocationInvariant(), building->ProductionCostTimeLocationInvariant());
    BOOST_CHECK((*test_building.Cost()) == (*building->Cost()));
    BOOST_CHECK((*test_building.Time()) == (*building->Time()));
    BOOST_CHECK_EQUAL(test_building.Producible(), building->Producible());
    BOOST_CHECK(test_building.ProductionMeterConsumption() == building->ProductionMeterConsumption());
    BOOST_CHECK(test_building.ProductionSpecialConsumption() == building->ProductionSpecialConsumption());
    BOOST_CHECK(test_building.Tags() == building->Tags());

    const Condition::And* location_cond = dynamic_cast<const Condition::And*>(building->Location());
    BOOST_REQUIRE(location_cond != nullptr);
    const auto location_conds = location_cond->OperandsRaw();
    BOOST_REQUIRE_EQUAL(4, location_conds.size());
    BOOST_CHECK(dynamic_cast<const Condition::Type*>(location_conds[0]) != nullptr);
    BOOST_CHECK(dynamic_cast<const Condition::Not*>(location_conds[1]) != nullptr);
    BOOST_CHECK(dynamic_cast<const Condition::EmpireAffiliation*>(location_conds[2]) != nullptr);
    BOOST_CHECK(dynamic_cast<const Condition::StarType*>(location_conds[3]) != nullptr);
    BOOST_CHECK_EQUAL(18980, location_cond->GetCheckSum());
    BOOST_CHECK_EQUAL(1497, location_conds[0]->GetCheckSum());
    BOOST_CHECK_EQUAL(9118, location_conds[1]->GetCheckSum());
    BOOST_CHECK_EQUAL(5108, location_conds[2]->GetCheckSum());
    BOOST_CHECK_EQUAL(1913, location_conds[3]->GetCheckSum());

    const Condition::And* test_location_cond = dynamic_cast<const Condition::And*>(test_building.Location());
    BOOST_REQUIRE(test_location_cond != nullptr);
    const auto test_location_conds = test_location_cond->OperandsRaw();
    BOOST_REQUIRE_EQUAL(4, test_location_conds.size());
    BOOST_CHECK(dynamic_cast<const Condition::Type*>(test_location_conds[0]) != nullptr);
    BOOST_CHECK(dynamic_cast<const Condition::Not*>(test_location_conds[1]) != nullptr);
    BOOST_CHECK(dynamic_cast<const Condition::EmpireAffiliation*>(test_location_conds[2]) != nullptr);
    BOOST_CHECK(dynamic_cast<const Condition::StarType*>(test_location_conds[3]) != nullptr);
    BOOST_CHECK_EQUAL(18980, test_location_cond->GetCheckSum());
    BOOST_CHECK_EQUAL(1497, test_location_conds[0]->GetCheckSum());
    BOOST_CHECK_EQUAL(9118, test_location_conds[1]->GetCheckSum());
    BOOST_CHECK_EQUAL(5108, test_location_conds[2]->GetCheckSum());
    BOOST_CHECK_EQUAL(1913, test_location_conds[3]->GetCheckSum());

    BOOST_CHECK((*test_building.Location()) == (*building->Location()));
    BOOST_CHECK_EQUAL(test_building.Location()->GetCheckSum(), building->Location()->GetCheckSum());
    BOOST_CHECK((*test_building.EnqueueLocation()) == (*building->EnqueueLocation()));
    BOOST_REQUIRE_EQUAL(test_building.Effects().size(), building->Effects().size());
    BOOST_CHECK(test_building.Effects() == building->Effects());
    BOOST_CHECK(test_building.Effects()[0] == building->Effects()[0]);
    BOOST_CHECK_EQUAL(test_building.Effects()[0].GetCheckSum(), building->Effects()[0].GetCheckSum());
    BOOST_CHECK(test_building.Effects()[1] == building->Effects()[1]);
    BOOST_CHECK_EQUAL(test_building.Effects()[1].GetCheckSum(), building->Effects()[1].GetCheckSum());
    BOOST_CHECK_EQUAL(test_building.Icon(), building->Icon());
    BOOST_CHECK_EQUAL(test_building.GetCheckSum(), building->GetCheckSum());
}

BOOST_AUTO_TEST_CASE(parse_empire_statistics) {
    PythonParser parser(m_python);

    auto empire_statistics_p = Pending::ParseSynchronously(parse::statistics, parser, m_scripting_dir / "empire_statistics");
    auto empire_statistics_opt = Pending::WaitForPendingUnlocked(std::move(empire_statistics_p));

    BOOST_REQUIRE(empire_statistics_opt);

    const auto empire_statistics = *std::move(empire_statistics_opt);
    BOOST_REQUIRE_EQUAL(1, empire_statistics.size());

    const auto statistic_it = empire_statistics.find("ARMED_MONSTER_COUNT");

    BOOST_REQUIRE(statistic_it != empire_statistics.end());

    BOOST_REQUIRE_EQUAL("ARMED_MONSTER_COUNT", statistic_it->first);

    const auto* statistic = dynamic_cast<const ValueRef::Statistic<double>*>(statistic_it->second.get());

    BOOST_REQUIRE(statistic != nullptr);

    BOOST_REQUIRE_EQUAL(ValueRef::StatisticType::COUNT, statistic->GetStatisticType());

    const auto* condition = dynamic_cast<const Condition::And*>(statistic->GetSamplingCondition());

    BOOST_REQUIRE(condition != nullptr);
    BOOST_REQUIRE_EQUAL(4, condition->OperandsRaw().size());
    BOOST_CHECK_EQUAL(1495, condition->OperandsRaw()[0]->GetCheckSum());
    BOOST_CHECK_EQUAL(1813, condition->OperandsRaw()[1]->GetCheckSum());
    BOOST_CHECK_EQUAL(1556, condition->OperandsRaw()[2]->GetCheckSum());
    BOOST_CHECK_EQUAL(2830, condition->OperandsRaw()[3]->GetCheckSum());
}

BOOST_AUTO_TEST_CASE(parse_encyclopedia_articles) {
    PythonParser parser(m_python);

    auto encyclopedia_articles_p = Pending::ParseSynchronously(parse::encyclopedia_articles, parser, m_scripting_dir / "encyclopedia");
    auto encyclopedia_articles_opt = Pending::WaitForPendingUnlocked(std::move(encyclopedia_articles_p));

    BOOST_REQUIRE(encyclopedia_articles_opt);

    const auto encyclopedia_articles = *std::move(encyclopedia_articles_opt);
    BOOST_REQUIRE_EQUAL(1, encyclopedia_articles.size());

    const auto articles_it = encyclopedia_articles.find("ENC_SPECIES");
    BOOST_REQUIRE(articles_it != encyclopedia_articles.end());

    BOOST_REQUIRE_EQUAL(1, articles_it->second.size());
    const auto article = articles_it->second[0];

    BOOST_CHECK_EQUAL("ENC_SPECIES", article.name);
    BOOST_CHECK_EQUAL("ENC_SPECIES", article.category);
    BOOST_CHECK_EQUAL("", article.short_description);
    BOOST_CHECK_EQUAL("ENC_SPECIES_DESC", article.description);
    BOOST_CHECK_EQUAL("icons/species/humanoid-01.png", article.icon);
}

BOOST_AUTO_TEST_CASE(parse_fields) {
    PythonParser parser(m_python);

    auto fields_p = Pending::ParseSynchronously(parse::fields, parser, m_scripting_dir / "fields");
    auto fields_opt = Pending::WaitForPendingUnlocked(std::move(fields_p));

    BOOST_REQUIRE(fields_opt);

    const auto fields = *std::move(fields_opt);
    BOOST_CHECK_EQUAL(1, fields.size());

    const auto fields_it = fields.find("FLD_SUBSPACE_RIFT");
    BOOST_REQUIRE(fields_it != fields.end());
    
    const auto& field = fields_it->second;
    BOOST_CHECK_EQUAL("FLD_SUBSPACE_RIFT", field->Name());
    BOOST_CHECK_EQUAL("FLD_SUBSPACE_RIFT_DESC", field->Description());
    BOOST_CHECK_EQUAL(0.0, field->Stealth());
    BOOST_CHECK_EQUAL("nebulae/nebula9.png", field->Graphic());

    const auto& effects = field->Effects();
    BOOST_REQUIRE_EQUAL(4, effects.size());
    BOOST_CHECK_EQUAL(4025364, effects[0].GetCheckSum());
    BOOST_CHECK_EQUAL(4025672, effects[1].GetCheckSum());
    BOOST_CHECK_EQUAL(4014941, effects[2].GetCheckSum());
    BOOST_CHECK_EQUAL(4012908, effects[3].GetCheckSum());
}

BOOST_AUTO_TEST_CASE(parse_named_values) {
    PythonParser parser(m_python);

    auto named_values_p = Pending::ParseSynchronously(parse::named_value_refs, parser, m_scripting_dir / "macros");
    auto named_values_opt = Pending::WaitForPendingUnlocked(std::move(named_values_p));

    BOOST_REQUIRE(named_values_opt);

    const auto named_values = *std::move(named_values_opt);
    BOOST_CHECK_EQUAL(0, named_values.size());

    BOOST_CHECK_EQUAL(2, GetNamedValueRefManager().GetItems().size());

    const auto* value_ref_ptr = GetNamedValueRefManager().GetValueRefBase("BLD_BLACK_HOLE_POW_GEN_MIN_STABILITY");
    BOOST_REQUIRE(value_ref_ptr != nullptr);

    const auto* value_ref_ptr_const = dynamic_cast<const ValueRef::Constant<double>*>(value_ref_ptr);
    BOOST_REQUIRE(value_ref_ptr_const != nullptr);
    BOOST_CHECK_EQUAL(20, value_ref_ptr_const->Value());

    const auto* value_ref_ptr_int = GetNamedValueRefManager().GetValueRefBase("MIN_MONSTER_DISTANCE");
    BOOST_REQUIRE(value_ref_ptr_int != nullptr);

    const auto* value_ref_ptr_int_op = dynamic_cast<const ValueRef::Operation<int>*>(value_ref_ptr_int);
    BOOST_REQUIRE(value_ref_ptr_int_op != nullptr);
    BOOST_CHECK(ValueRef::OpType::MINUS == value_ref_ptr_int_op->GetOpType());
}

BOOST_AUTO_TEST_CASE(parse_ship_hulls) {
    PythonParser parser(m_python);

    auto ship_hulls_p = Pending::ParseSynchronously(parse::ship_hulls, parser, m_scripting_dir / "ship_hulls");
    auto ship_hulls_opt = Pending::WaitForPendingUnlocked(std::move(ship_hulls_p));

    BOOST_REQUIRE(ship_hulls_opt);

    const auto ship_hulls = *std::move(ship_hulls_opt);
    BOOST_CHECK_EQUAL(1, ship_hulls.size());

    const auto ship_hulls_it = ship_hulls.find("SH_BASIC_SMALL");
    BOOST_REQUIRE(ship_hulls_it != ship_hulls.end());

    const auto& ship_hull = ship_hulls_it->second;
    BOOST_CHECK_EQUAL("SH_BASIC_SMALL", ship_hull->Name());
    BOOST_CHECK_EQUAL("SH_BASIC_SMALL_DESC", ship_hull->Description());
    BOOST_CHECK_EQUAL(75, ship_hull->Speed());
    BOOST_CHECK_EQUAL(8, ship_hull->Fuel());
    BOOST_CHECK_EQUAL(5, ship_hull->Stealth());
    BOOST_CHECK_EQUAL(40, ship_hull->Structure());
    BOOST_CHECK_EQUAL(0, ship_hull->Shields());
    BOOST_CHECK_EQUAL(0, ship_hull->ColonyCapacity());
    BOOST_CHECK_EQUAL(0, ship_hull->TroopCapacity());
    BOOST_CHECK_EQUAL(0, ship_hull->Detection());
    BOOST_CHECK_EQUAL(true, ship_hull->Producible());
    BOOST_CHECK_EQUAL("hulls_design/basic-small-hull.png", ship_hull->Graphic());
    BOOST_CHECK_EQUAL("icons/ship_hulls/basic-small-hull_small.png", ship_hull->Icon());

    const auto& slots = ship_hull->Slots();
    std::vector<ShipHull::Slot> test_slots{
        {ShipSlotType::SL_EXTERNAL, 0.50, 0.45}
    };
    BOOST_CHECK(test_slots == slots);

    const auto& tags = ship_hull->Tags();
    BOOST_REQUIRE_EQUAL(2, tags.size());
    BOOST_CHECK_EQUAL("GREAT_FUEL_EFFICIENCY", tags[0]);
    BOOST_CHECK_EQUAL("PEDIA_HULL_LINE_GENERIC", tags[1]);

    BOOST_CHECK_EQUAL(0, ship_hull->Exclusions().size());

    // Location
    const auto location = ship_hull->Location();
    BOOST_REQUIRE(location != nullptr);
    BOOST_CHECK_EQUAL(false, location->InitialCandidatesAllMatch());
    BOOST_CHECK_EQUAL(true, location->RootCandidateInvariant());
    BOOST_CHECK_EQUAL(false, location->LocalCandidateInvariant());
    BOOST_CHECK_EQUAL(true, location->TargetInvariant());
    BOOST_CHECK_EQUAL(false, location->SourceInvariant());
    const auto location_and = dynamic_cast<const Condition::And*>(location);
    BOOST_REQUIRE(location_and != nullptr);
    const auto& location_opers = location_and->OperandsRaw();
    BOOST_REQUIRE_EQUAL(3, location_opers.size());
    BOOST_CHECK(dynamic_cast<const Condition::Type*>(location_opers[0]) != nullptr);
    BOOST_CHECK(dynamic_cast<const Condition::EmpireAffiliation*>(location_opers[1]) != nullptr);
    BOOST_CHECK(dynamic_cast<const Condition::Contains<std::unique_ptr<Condition::Condition>>*>(location_opers[2]) != nullptr);
    BOOST_CHECK_EQUAL(1497, location_opers[0]->GetCheckSum());
    BOOST_CHECK_EQUAL(5108, location_opers[1]->GetCheckSum());
    BOOST_CHECK_EQUAL(14121, location_opers[2]->GetCheckSum());

    // Effects
    const auto& effects = ship_hull->Effects();
    const std::initializer_list<std::tuple<const char*, const char*, const char*, int,
            bool, bool, bool,
            const char*, uint32_t, size_t>> expected_effects{
        {"", "", "", 0,
            true, false, false,
            "", 4016120, 1},
        {"", "", "", 0,
            true, false, false,
            "", 4025912, 1},
        {"", "", "", 0,
            true, false, false,
            "", 4037341, 1},
        {"", "HULL_FUEL_EFFICIENCY_DESC", "GREAT_FUEL_EFFICIENCY_LABEL", 120,
            true, false, false,
            "SH_BASIC_SMALL", 4033005, 1},
        {"", "MAX_FUEL_LESS_THAN_ONE_DESC", "MAX_FUEL_LESS_THAN_ONE_LABEL", 700,
            true, false, false,
            "SH_BASIC_SMALL", 4017306, 1},
        {"", "", "TT_SHIP_HULL", 199,
            true, false, false,
            "SH_BASIC_SMALL", 14042, 1},
        {"BASE_FUEL_REGEN", "AVERAGE_BASE_FUEL_REGEN_DESC", "BASE_FUEL_REGEN_LABEL", 500,
            true, false, false,
            "SH_BASIC_SMALL", 4023792, 1},
        {"", "", "", 100,
            false, false, true,
            "SH_BASIC_SMALL", 4085940, 1},
        {"", "", "", 100,
            true, false, false,
            "SH_BASIC_SMALL", 4021518, 1},
        {"", "", "", 100,
            true, false, false,
            "SH_BASIC_SMALL", 8013271, 1},
        {"", "", "GOOD_VISION_LABEL", 100,
            true, false, false,
            "SH_BASIC_SMALL", 4028686, 1},
        {"MONSTER_FLEET_MOVE_STACK", "", "", 100,
            false, false, false,
            "SH_BASIC_SMALL", 4054078, 1}
    };

    BOOST_CHECK_EQUAL(expected_effects.size(), effects.size());

    for (std::size_t i = 0; const auto& [stacking_group, description, accounting_label, priority,
            has_meter_effects, has_appearance_effects, has_sitrep_effects,
            content_name, checksum, effects_size]
        : expected_effects)
    {
        BOOST_REQUIRE_GT(effects.size(), i);
        const auto& effect = effects[i];
        BOOST_TEST_CONTEXT("at effect #" << i) {
            BOOST_CHECK_EQUAL(stacking_group, effect.StackingGroup());
            BOOST_CHECK_EQUAL(description, effect.GetDescription());
            BOOST_CHECK_EQUAL(accounting_label, effect.AccountingLabel());
            BOOST_CHECK_EQUAL(priority, effect.Priority());

            BOOST_CHECK_EQUAL(has_meter_effects, effect.HasMeterEffects());
            BOOST_CHECK_EQUAL(has_appearance_effects, effect.HasAppearanceEffects());
            BOOST_CHECK_EQUAL(has_sitrep_effects, effect.HasSitrepEffects());

            BOOST_CHECK_EQUAL(content_name, effect.TopLevelContent());
            BOOST_CHECK_EQUAL(checksum, effect.GetCheckSum());
            BOOST_CHECK_EQUAL(effects_size, effect.Effects().size());
        }
        i ++;
    }
}

BOOST_AUTO_TEST_CASE(parse_policies) {
    PythonParser parser(m_python);

    auto policies_p = Pending::StartAsyncParsing(parse::policies<ContentMap<Policy>>, m_scripting_dir / "policies");
    auto policies_opt = Pending::WaitForPendingUnlocked(std::move(policies_p));

    BOOST_REQUIRE(policies_opt);

    const auto policies = *std::move(policies_opt);
    BOOST_CHECK_EQUAL(1, policies.size());

    const auto policies_it = policies.find("PLC_ARTISAN_WORKSHOPS");
    BOOST_REQUIRE(policies_it != policies.end());

    BOOST_CHECK_EQUAL("PLC_ARTISAN_WORKSHOPS", policies_it->first);

    const auto& policy = policies_it->second;

    BOOST_CHECK_EQUAL("PLC_ARTISAN_WORKSHOPS", policy.Name());
    BOOST_CHECK_EQUAL("PLC_ARTISAN_WORKSHOPS_DESC", policy.Description());
    BOOST_CHECK_EQUAL("PLC_ARTISAN_WORKSHOPS_SHORT_DESC", policy.ShortDescription());
    BOOST_CHECK_EQUAL("SOCIAL_CATEGORY", policy.Category());
    BOOST_CHECK_EQUAL("icons/policies/social_artisans.png", policy.Graphic());

    BOOST_CHECK(std::vector<std::string>{} == policy.Prerequisites());
    std::vector<std::string> test_exclusions{"PLC_CONFORMANCE", "PLC_INDOCTRINATION", "PLC_TERROR_SUPPRESSION"};
    BOOST_CHECK(test_exclusions == policy.Exclusions());

    BOOST_CHECK(std::vector<UnlockableItem>{} == policy.UnlockedItems());

    const auto& effects = policy.Effects();
    BOOST_REQUIRE_EQUAL(4, effects.size());
    BOOST_CHECK_EQUAL(7996874, effects[0].GetCheckSum());
    BOOST_CHECK_EQUAL(34728, effects[1].GetCheckSum());
    BOOST_CHECK_EQUAL(1515956, effects[2].GetCheckSum());
    BOOST_CHECK_EQUAL(3553583, effects[3].GetCheckSum());
}

BOOST_AUTO_TEST_SUITE_END()


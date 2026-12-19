#include <boost/test/unit_test.hpp>

#include "parse/Parse.h"
#include "parse/PythonParser.h"
#include "Empire/Government.h"
#include "universe/BuildingType.h"
#include "universe/ShipHull.h"
#include "universe/Conditions.h"
#include "universe/Effects.h"
#include "universe/Encyclopedia.h"
#include "universe/FieldType.h"
#include "universe/Planet.h"
#include "universe/Tech.h"
#include "universe/UnlockableItem.h"
#include "universe/ValueRefs.h"
#include "universe/NamedValueRefManager.h"
#include "util/i18n.h"
#include "util/CheckSums.h"
#include "util/Directories.h"
#include "util/GameRules.h"
#include "util/Pending.h"
#include "util/PythonCommon.h"

#include "ParserAppFixture.h"

namespace {
    template <typename T>
    void DumpEntity(const T& t) {
        const char* filename = std::getenv("FO_DUMP_FILE");
        if (filename != nullptr) {
            std::ofstream f(filename);
            const auto dump = t.Dump(0);
            f << "// CheckSum: " << std::to_string(t.GetCheckSum()) << std::endl;
            f.write(dump.c_str(), dump.size());
            f.flush();           
        } else {
            BOOST_TEST_MESSAGE(t.Dump(0));
        }
    }

    template <typename T>
    void DumpEntitiesList(const T& t) {
        const char* filename = std::getenv("FO_DUMP_LIST_FILE");
        if (filename != nullptr) {
            std::set<std::string> names;
            std::transform(t.begin(), t.end(), std::inserter(names, names.end()), [](const auto& pair) { return pair.first; });
            std::ofstream f(filename);
            std::copy(names.begin(), names.end(), std::ostream_iterator<std::string>(f, "\n"));
            f.flush();
        }
    }
}

/**
 * Each test can dump parsed entity to file with environment variable FO_DUMP_FILE and dump names of all entities to file with environment variable FO_DUMP_LIST_FILE
 */

class DefaultParserAppFixture : public ParserAppFixture {
public:
    DefaultParserAppFixture() :
        ParserAppFixture(false)
    { }
};

BOOST_FIXTURE_TEST_SUITE(TestDefaultPythonParser, DefaultParserAppFixture)

/**
 * Checks count of techs and tech categories in real scripts
 * FO_CHECKSUM_TECHS_NAME determines tech name to be check for FO_CHECKSUM_TECHS_VALUE checksum
 */

BOOST_AUTO_TEST_CASE(parse_techs_full) {
    PythonParser parser(m_python);

    auto named_values = Pending::ParseSynchronously(parse::named_value_refs, parser, m_scripting_dir / "macros");

    auto techs_p = Pending::ParseSynchronously(parse::techs<TechManager::TechParseTuple>, parser, m_scripting_dir / "techs");
    auto techs_opt = Pending::WaitForPendingUnlocked(std::move(techs_p));

    BOOST_REQUIRE(techs_opt);

    auto [techs, tech_categories, categories_seen] = *std::move(techs_opt);

    BOOST_CHECK(!techs.empty());
    BOOST_CHECK(!tech_categories.empty());
    BOOST_CHECK(!categories_seen.empty());

    BOOST_REQUIRE_EQUAL(213, techs.size());
    BOOST_REQUIRE_EQUAL(9, tech_categories.size());
    BOOST_REQUIRE_EQUAL(9, categories_seen.size());

    // validate tags for having only underscore or uppercase latin letters
    for (const auto& tech : techs) {
        for (const auto& tag : tech.second.Tags()) {
            for (const auto c : tag) {
                if (c != '_' && (c < 'A' || c > 'Z')) {
                    BOOST_ERROR("Incorrect symbol \'" << c << "\' in tech " << tech.second.Name() << "\'s tag " << tag);
                }
            }
        }
    }

    DumpEntitiesList(techs);
    if (const char* tech_name = std::getenv("FO_CHECKSUM_TECHS_NAME")) {
        const auto tech_it = techs.find(tech_name);
        BOOST_REQUIRE_MESSAGE(techs.end() != tech_it, "Missing " << tech_name);
        BOOST_REQUIRE_EQUAL(tech_name, tech_it->second.Name());

        BOOST_TEST_MESSAGE("Dump " << tech_name << ":");
        DumpEntity(tech_it->second);

        if (const char *tech_checksum_str = std::getenv("FO_CHECKSUM_TECHS_VALUE")) {
            unsigned int tech_checksum = boost::lexical_cast<unsigned int>(tech_checksum_str);
            unsigned int value{0};
            CheckSums::CheckSumCombine(value, *tech_it);
            BOOST_REQUIRE_EQUAL(tech_checksum, value);
        }
    }
}

/**
 * Checks count of species and species census ordering in real scripts
 * FO_CHECKSUM_SPECIES_NAME determines species name to be check for FO_CHECKSUM_SPECIES_VALUE checksum
 */

BOOST_AUTO_TEST_CASE(parse_species_full) {
    PythonParser parser(m_python);

    auto named_values = Pending::ParseSynchronously(parse::named_value_refs, parser, m_scripting_dir / "macros");

    auto species_p = Pending::ParseSynchronously(parse::species, parser, m_scripting_dir / "species");
    auto species_opt = Pending::WaitForPendingUnlocked(std::move(species_p));

    BOOST_REQUIRE(species_opt);

    const auto [species, ordering] = *std::move(species_opt);

    BOOST_CHECK(!ordering.empty());
    BOOST_CHECK(!species.empty());

    BOOST_REQUIRE_EQUAL(7, ordering.size());
    BOOST_REQUIRE_EQUAL(50, species.size());

    for (const auto& s : species) {
        for (const auto& effects : s.second.Effects()) {
            BOOST_REQUIRE_MESSAGE(effects.Scope(), s.second.Name());
        }
        BOOST_CHECK_MESSAGE(UserStringExists(s.second.Name()), s.second.Name());
        for (const auto& l : s.second.Likes()) {
            BOOST_CHECK_MESSAGE(UserStringExists(l), l);
        }
        for (const auto& l : s.second.Dislikes()) {
            BOOST_CHECK_MESSAGE(UserStringExists(l), l);
        }
    }

    DumpEntitiesList(species);
    if (const char *species_name = std::getenv("FO_CHECKSUM_SPECIES_NAME")) {
        const auto species_it = species.find(species_name);
        BOOST_REQUIRE_MESSAGE(species.end() != species_it, "Missing " << species_name);
        BOOST_REQUIRE_EQUAL(species_name, species_it->second.Name());

        BOOST_TEST_MESSAGE("Dump " << species_name << ":");
        DumpEntity(species_it->second);

        if (const char *species_checksum_str = std::getenv("FO_CHECKSUM_SPECIES_VALUE")) {
            uint32_t species_checksum = boost::lexical_cast<uint32_t>(species_checksum_str);
            uint32_t value{0};
            CheckSums::CheckSumCombine(value, species_it->second);
            BOOST_REQUIRE_EQUAL(species_checksum, value);
        }
    }
}

/**
 * Checks count of buildings in real scripts
 * FO_CHECKSUM_BUILDINGS_NAME determines building name to be check for FO_CHECKSUM_BUILDINGS_VALUE checksum
 */

BOOST_AUTO_TEST_CASE(parse_buildings_full) {
    PythonParser parser(m_python);

    auto named_values = Pending::ParseSynchronously(parse::named_value_refs, parser, m_scripting_dir / "macros");

    auto buildings_p = Pending::ParseSynchronously(parse::buildings, parser, m_scripting_dir / "buildings");
    auto buildings_opt = Pending::WaitForPendingUnlocked(std::move(buildings_p));

    BOOST_REQUIRE(buildings_opt);

    const auto buildings = *std::move(buildings_opt);

    BOOST_CHECK(!buildings.empty());

    BOOST_REQUIRE_EQUAL(110, buildings.size());

    DumpEntitiesList(buildings);
    if (const char *buildings_name = std::getenv("FO_CHECKSUM_BUILDINGS_NAME")) {
        const auto buildings_it = buildings.find(buildings_name);
        BOOST_REQUIRE_MESSAGE(buildings.end() != buildings_it, "Missing " << buildings_name);
        BOOST_REQUIRE_EQUAL(buildings_name, buildings_it->second.Name());

        BOOST_TEST_MESSAGE("Dump " << buildings_name << ":");
        DumpEntity(buildings_it->second);

        if (const char *buildings_checksum_str = std::getenv("FO_CHECKSUM_BUILDINGS_VALUE")) {
            uint32_t buildings_checksum = boost::lexical_cast<uint32_t>(buildings_checksum_str);
            uint32_t value{0};
            CheckSums::CheckSumCombine(value, buildings_it->second);
            BOOST_REQUIRE_EQUAL(buildings_checksum, value);
        }
    }
}

/**
 * Checks count of empire statistics in real scripts
 * FO_CHECKSUM_EMPIRE_STATISTICS_NAME determines building name to be check for FO_CHECKSUM_EMPIRE_STATISTICS_VALUE checksum
 */

BOOST_AUTO_TEST_CASE(parse_empire_statistics_full) {
    PythonParser parser(m_python);

    auto named_values = Pending::ParseSynchronously(parse::named_value_refs, parser, m_scripting_dir / "macros");

    auto empire_statistics_p = Pending::ParseSynchronously(parse::statistics, parser, m_scripting_dir / "empire_statistics");
    auto empire_statistics_opt = Pending::WaitForPendingUnlocked(std::move(empire_statistics_p));

    BOOST_REQUIRE(empire_statistics_opt);

    const auto empire_statistics = *std::move(empire_statistics_opt);

    BOOST_CHECK(!empire_statistics.empty());

    BOOST_REQUIRE_EQUAL(22, empire_statistics.size());

    DumpEntitiesList(empire_statistics);
    if (const char *empire_statistic_name = std::getenv("FO_CHECKSUM_EMPIRE_STATISTICS_NAME")) {
        const auto empire_statistic_it = empire_statistics.find(empire_statistic_name);
        BOOST_REQUIRE_MESSAGE(empire_statistics.end() != empire_statistic_it, "Missing " << empire_statistic_name);

        BOOST_TEST_MESSAGE("Dump " << empire_statistic_name << ":");
        DumpEntity(*(empire_statistic_it->second));

        if (const char *empire_statistic_checksum_str = std::getenv("FO_CHECKSUM_EMPIRE_STATISTICS_VALUE")) {
            uint32_t empire_statistic_checksum = boost::lexical_cast<uint32_t>(empire_statistic_checksum_str);
            uint32_t value{0};
            CheckSums::CheckSumCombine(value, empire_statistic_it->second);
            BOOST_REQUIRE_EQUAL(empire_statistic_checksum, value);
        }
    }
}

/**
 * Checks count of encyclopedia articles categories in real scripts
 * FO_COUNT_ENCYCLOPEDIA_CATEGORY_NAME determines encyclopedia artclies' category name to be check for FO_COUNT_ENCYCLOPEDIA_CATEGORY_VALUE count
 */

BOOST_AUTO_TEST_CASE(parse_encyclopedia_articles_counts) {
    PythonParser parser(m_python);

    auto encyclopedia_articles_p = Pending::ParseSynchronously(parse::encyclopedia_articles, parser, m_scripting_dir / "encyclopedia");
    auto encyclopedia_articles_opt = Pending::WaitForPendingUnlocked(std::move(encyclopedia_articles_p));

    BOOST_REQUIRE(encyclopedia_articles_opt);

    const auto encyclopedia_articles = *std::move(encyclopedia_articles_opt);
    BOOST_CHECK(!encyclopedia_articles.empty());
    BOOST_REQUIRE_EQUAL(18, encyclopedia_articles.size());

    DumpEntitiesList(encyclopedia_articles);
    if (const char *encyclopedia_category_name = std::getenv("FO_COUNT_ENCYCLOPEDIA_CATEGORY_NAME")) {
        const auto encyclopedia_category_it = encyclopedia_articles.find(encyclopedia_category_name);
        BOOST_REQUIRE_MESSAGE(encyclopedia_articles.end() != encyclopedia_category_it, "Missing " << encyclopedia_category_name);
        BOOST_CHECK(!encyclopedia_category_it->second.empty());

        if (const char *encyclopedia_category_count_str = std::getenv("FO_COUNT_ENCYCLOPEDIA_CATEGORY_VALUE")) {
            size_t encyclopedia_category_count = boost::lexical_cast<size_t>(encyclopedia_category_count_str);
            BOOST_CHECK_EQUAL(encyclopedia_category_count, encyclopedia_category_it->second.size());
        }
    }
}

/**
 * Checks count of field in real scripts
 * FO_CHECKSUM_FIELDS_NAME determines field name to be check for FO_CHECKSUM_FIELDS_VALUE checksum
 */

BOOST_AUTO_TEST_CASE(parse_fields_full) {
    PythonParser parser(m_python);

    auto named_values = Pending::ParseSynchronously(parse::named_value_refs, parser, m_scripting_dir / "macros");

    auto fields_p = Pending::ParseSynchronously(parse::fields, parser, m_scripting_dir / "fields");
    auto fields_opt = Pending::WaitForPendingUnlocked(std::move(fields_p));

    BOOST_REQUIRE(fields_opt);

    const auto fields = *std::move(fields_opt);
    BOOST_CHECK_EQUAL(10, fields.size());

    DumpEntitiesList(fields);
    if (const char *field_name = std::getenv("FO_CHECKSUM_FIELDS_NAME")) {
        const auto field_it = fields.find(field_name);
        BOOST_REQUIRE_MESSAGE(fields.end() != field_it, "Missing " << field_name);

        BOOST_TEST_MESSAGE("Dump " << field_name << ":");
        DumpEntity(*(field_it->second));

        if (const char *field_checksum_str = std::getenv("FO_CHECKSUM_FIELDS_VALUE")) {
            uint32_t field_checksum = boost::lexical_cast<uint32_t>(field_checksum_str);
            uint32_t value{0};
            CheckSums::CheckSumCombine(value, field_it->second);
            BOOST_REQUIRE_EQUAL(field_checksum, value);
        }
    }

}

/**
 * Checks count of named values in real scripts
 * FO_CHECKSUM_NAMED_VALUES_NAME determines named value name to be check for FO_CHECKSUM_NAMED_VALUES_VALUE checksum
 */

BOOST_AUTO_TEST_CASE(parse_named_values_full) {
    PythonParser parser(m_python);

    auto named_values_p = Pending::ParseSynchronously(parse::named_value_refs, parser, m_scripting_dir / "macros");
    auto named_values_opt = Pending::WaitForPendingUnlocked(std::move(named_values_p));

    BOOST_REQUIRE(named_values_opt);

    const auto named_values_empty = *std::move(named_values_opt);
    BOOST_CHECK_EQUAL(0, named_values_empty.size());

    const auto named_values = GetNamedValueRefManager().GetItems();
    BOOST_WARN_EQUAL(73, named_values.size()); // Can have named values from other sources

    DumpEntitiesList(named_values);
    if (const char *named_value_name = std::getenv("FO_CHECKSUM_NAMED_VALUES_NAME")) {
        const auto named_value_it = named_values.find(named_value_name);
        BOOST_REQUIRE_MESSAGE(named_values.end() != named_value_it, "Missing " << named_value_name);

        BOOST_TEST_MESSAGE("Dump " << named_value_name << ":");
        DumpEntity(named_value_it->second.get());

        if (const char *named_value_checksum_str = std::getenv("FO_CHECKSUM_NAMED_VALUES_VALUE")) {
            uint32_t named_value_checksum = boost::lexical_cast<uint32_t>(named_value_checksum_str);
            uint32_t value{0};
            CheckSums::CheckSumCombine(value, named_value_it->second.get());
            BOOST_REQUIRE_EQUAL(named_value_checksum, value);
        }
    }
}

/**
 * Checks count of ship hulls in real scripts
 * FO_CHECKSUM_SHIP_HULLS_NAME determines ship hull name to be check for FO_CHECKSUM_SHIP_HULLS_VALUE checksum
 */

BOOST_AUTO_TEST_CASE(parse_ship_hulls_full) {
    PythonParser parser(m_python);

    auto named_values = Pending::ParseSynchronously(parse::named_value_refs, parser, m_scripting_dir / "macros");

    auto ship_hulls_p = Pending::ParseSynchronously(parse::ship_hulls, parser, m_scripting_dir / "ship_hulls");
    auto ship_hulls_opt = Pending::WaitForPendingUnlocked(std::move(ship_hulls_p));

    BOOST_REQUIRE(ship_hulls_opt);

    const auto ship_hulls = *std::move(ship_hulls_opt);
    BOOST_CHECK(!ship_hulls.empty());
    BOOST_REQUIRE_EQUAL(68, ship_hulls.size());

    DumpEntitiesList(ship_hulls);
    if (const char *ship_hull_name = std::getenv("FO_CHECKSUM_SHIP_HULLS_NAME")) {
        const auto ship_hull_it = ship_hulls.find(ship_hull_name);
        BOOST_REQUIRE_MESSAGE(ship_hulls.end() != ship_hull_it, "Missing " << ship_hull_name);
        BOOST_REQUIRE_EQUAL(ship_hull_name, ship_hull_it->second->Name());

        BOOST_TEST_MESSAGE("Dump " << ship_hull_name << ":");
        DumpEntity(*(ship_hull_it->second));

        if (const char *ship_hull_checksum_str = std::getenv("FO_CHECKSUM_SHIP_HULLS_VALUE")) {
            uint32_t ship_hull_checksum = boost::lexical_cast<uint32_t>(ship_hull_checksum_str);
            uint32_t value{0};
            CheckSums::CheckSumCombine(value, ship_hull_it->second);
            BOOST_REQUIRE_EQUAL(ship_hull_checksum, value);
        }
    }
}

BOOST_AUTO_TEST_CASE(parse_policies_full) {
    PythonParser parser(m_python);

    auto named_values = Pending::ParseSynchronously(parse::named_value_refs, parser, m_scripting_dir / "macros");

    auto policies_p = Pending::ParseSynchronously(parse::policies<ContentMap<Policy>>, parser, m_scripting_dir / "policies");
    auto policies_opt = Pending::WaitForPendingUnlocked(std::move(policies_p));

    BOOST_REQUIRE(policies_opt);

    const auto policies = *std::move(policies_opt);
    BOOST_REQUIRE_EQUAL(52, policies.size());

    DumpEntitiesList(policies);
    if (const char *policy_name = std::getenv("FO_CHECKSUM_POLICIES_NAME")) {
        const auto policy_it = policies.find(policy_name);
        BOOST_REQUIRE_MESSAGE(policies.end() != policy_it, "Missing " << policy_name);
        BOOST_REQUIRE_EQUAL(policy_name, policy_it->second.Name());

        BOOST_TEST_MESSAGE("Dump " << policy_name << ":");
        DumpEntity(policy_it->second);

        if (const char *policy_checksum_str = std::getenv("FO_CHECKSUM_POLICIES_VALUE")) {
            uint32_t policy_checksum = boost::lexical_cast<uint32_t>(policy_checksum_str);
            uint32_t value{0};
            CheckSums::CheckSumCombine(value, policy_it->second);
            BOOST_REQUIRE_EQUAL(policy_checksum, value);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

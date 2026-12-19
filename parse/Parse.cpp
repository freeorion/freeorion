#include "Parse.h"
#include "ParseImpl.h"

#include "ConditionParserImpl.h"
#include "EffectParser.h"
#include "EnumParser.h"
#include "ValueRefParser.h"

#include "../Empire/EmpireManager.h"
#include "../Empire/Government.h"
#include "../universe/BuildingType.h"
#include "../universe/Encyclopedia.h"
#include "../universe/FieldType.h"
#include "../universe/NamedValueRefManager.h"
#include "../universe/Special.h"
#include "../universe/Species.h"
#include "../universe/ShipDesign.h"
#include "../universe/ShipPart.h"
#include "../universe/ShipHull.h"
#include "../universe/Tech.h"
#include "../universe/UnlockableItem.h"
#include "../util/Logger.h"
#include "../util/Directories.h"
#include "../util/GameRules.h"
#include "../util/Pending.h"

#include <boost/xpressive/xpressive.hpp>
#include <boost/algorithm/string/replace.hpp>
#include <boost/phoenix.hpp>
#include <boost/algorithm/string/find_iterator.hpp>

#include <filesystem>
#include <fstream>


#define DEBUG_PARSERS 0

#if DEBUG_PARSERS
namespace std {
    inline ostream& operator<<(ostream& os, const std::vector<Effect::Effect*>&) { return os; }
    inline ostream& operator<<(ostream& os, const UnlockableItem&) { return os; }
}
#endif

extern template TechManager::TechParseTuple parse::techs<TechManager::TechParseTuple>(const PythonParser& parser, const std::filesystem::path& path, bool& success);

namespace {
    using namespace boost::xpressive;
    // avoid static initialization fiasco

    const sregex& GetMacroKey() {
        static const sregex macro_key = +_w;   // word character (alnum | _), one or more times, greedy
        return macro_key;
    }
    const sregex& GetMacroText() {
        static const sregex macro_text = -*_;  // any character, zero or more times, not greedy
        return macro_text;
    }
    const sregex& GetMacroDefinition() {
        static const sregex macro_definition = (s1 = GetMacroKey()) >> _n >> "'''" >> (s2 = GetMacroText()) >> "'''" >> _n;
        return macro_definition;
    }
    const sregex& GetMacroInsertion() {
        static const sregex macro_insertion = "[[" >> *space >> (s1 = GetMacroKey()) >> *space >> !("(" >> (s2 = +~(set = ')', '\n')) >> ")") >> "]]";
        return macro_insertion;
    }
    const sregex& GetFilenameText() {
        static const sregex filename_text = -+_;   // any character, one or more times, not greedy
        return filename_text;
    }
    const sregex& GetFilenameInsertion() {
        static const sregex filename_insertion = bol >> "#include" >> *space >> "\"" >> (s1 = GetFilenameText()) >> "\"" >> *space >> _n;
        return filename_insertion;
    }

}

namespace parse {
    using namespace boost::xpressive;

    void parse_and_erase_macro_definitions(std::string& text, std::map<std::string, std::string>& macros) {
        try {
            auto text_it = text.begin();
            while (true) {
                // find next macro definition
                smatch match;
                if (!regex_search(text_it, text.end(), match, GetMacroDefinition(), regex_constants::match_default))
                    break;

                //const std::string& matched_text = match.str();  // [[MACRO_KEY]] '''macro text'''
                //DebugLogger() << "found macro definition:\n" << matched_text;

                // get macro key and macro text from match
                const std::string& macro_key = match[1];
                assert(macro_key != "");
                const std::string& macro_text = match[2];
                assert(macro_text != "");

                //DebugLogger() << "key: " << macro_key;
                //DebugLogger() << "text:\n" << macro_text;

                // store macro
                if (!macros.contains(macro_key)) {
                    macros[macro_key] = macro_text;
                } else {
                    ErrorLogger() << "Duplicate macro key foud: " << macro_key << ".  Ignoring duplicate.";
                }

                // remove macro definition from text by replacing with a newline that is ignored by later parsing
                text.replace(text_it + match.position(), text_it + match.position() + match.length(), "\n");
                // subsequent scanning starts after macro defininition
                text_it = text.end() - match.suffix().length();
            }
        } catch (const std::exception& e) {
            ErrorLogger() << "Exception caught regex parsing script file: " << e.what();
            std::cerr << "Exception caught regex parsing script file: " << e.what() << std::endl;
            return;
        }
    }

    std::set<std::string> macros_directly_referenced_in_text(const std::string& text) {
        std::set<std::string> retval;
        try {
            std::size_t position = 0; // position in the text, past the already processed part
            smatch match;
            while (regex_search(text.begin() + position, text.end(), match, GetMacroInsertion(), regex_constants::match_default)) {
                position += match.position() + match.length();
                retval.insert(match[1]);
            }
        } catch (const std::exception& e) {
            ErrorLogger() << "Exception caught regex parsing script file: " << e.what();
            std::cerr << "Exception caught regex parsing script file: " << e.what() << std::endl;
            return retval;
        }
        return retval;
    }

    bool macro_deep_referenced_in_text(const std::string& macro_to_find, const std::string& text,
                                       const std::map<std::string, std::string>& macros)
    {
        TraceLogger() << "Checking if " << macro_to_find << " deep referenced in text: " << text;
        // check of text directly references macro_to_find
        std::set<std::string> macros_directly_referenced_in_input_text = macros_directly_referenced_in_text(text);
        if (macros_directly_referenced_in_input_text.empty())
            return false;
        if (macros_directly_referenced_in_input_text.contains(macro_to_find))
            return true;
        // check if macros referenced in text reference macro_to_find
        for (const std::string& direct_referenced_macro_key : macros_directly_referenced_in_input_text) {
            // get text of directly referenced macro
            auto macro_it = macros.find(direct_referenced_macro_key);
            if (macro_it == macros.end()) {
                ErrorLogger() << "macro_deep_referenced_in_text couldn't find referenced macro: " << direct_referenced_macro_key;
                continue;
            }
            const std::string& macro_text = macro_it->second;
            // check of text of directly referenced macro has any reference to the macro_to_find
            if (macro_deep_referenced_in_text(macro_to_find, macro_text, macros))
                return true;
        }
        // didn't locate macro_to_find in any of the macros referenced in this text
        return false;
    }

    void check_for_cyclic_macro_references(const std::map<std::string, std::string>& macros) {
        for (const auto& macro : macros) {
            if (macro_deep_referenced_in_text(macro.first, macro.second, macros))
                ErrorLogger() << "Cyclic macro found: " << macro.first << " references itself (eventually)";
        }
    }

    void replace_macro_references(std::string& text,
                                  const std::map<std::string, std::string>& macros,
                                  const std::filesystem::path& file_path)
    {
        try {
            std::size_t position = 0; // position in the text, past the already processed part
            smatch match;
            while (regex_search(text.begin() + position, text.end(), match, GetMacroInsertion(), regex_constants::match_default)) {
                position += match.position();
                const std::string& matched_text = match.str();  // [[MACRO_KEY]] or [[MACRO_KEY(foo,bar,...)]]
                const std::string& macro_key = match[1];        // just MACRO_KEY
                // look up macro key to insert
                auto macro_lookup_it = macros.find(macro_key);
                if (macro_lookup_it != macros.end()) {
                    // verify that macro is safe: check for cyclic reference of macro to itself
                    if (macro_deep_referenced_in_text(macro_key, macro_lookup_it->second, macros)) {
                        ErrorLogger() << PathToString(file_path) << ": Skipping cyclic macro reference: " << macro_key;
                        position += match.length();
                    } else {
                        // insert macro text in place of reference
                        std::string replacement = macro_lookup_it->second;
                        std::string macro_params = match[2]; // arg1,arg2,arg3,etc.
                        if (!macro_params.empty()) { // found macro parameters
                            int replace_number = 1;
                            for (auto it = boost::make_split_iterator(
                                macro_params, boost::first_finder(",", boost::is_iequal()));
                                it != boost::split_iterator<std::string::iterator>();
                                ++it, ++replace_number)
                            {
                                // not using %1% (and boost::fmt) because the replaced text may itself have %s inside it that will get eaten
                                boost::replace_all(replacement, "@" + std::to_string(replace_number) + "@", boost::copy_range<std::string>(*it));
                            }
                        }
                        text.replace(position, matched_text.length(), replacement);
                        // recursive replacement allowed, so don't skip past
                        // start of replacement text, so that inserted text can
                        // be matched on the next pass
                    }
                } else {
                    ErrorLogger() << PathToString(file_path) << ": Unresolved macro reference: " << macro_key;
                    position += match.length();
                }
            }
        } catch (const std::exception& e) {
            ErrorLogger() << PathToString(file_path) << ": Exception caught regex parsing script file: " << e.what();
            std::cerr << PathToString(file_path) << ": Exception caught regex parsing script file: " << e.what() << std::endl;
            return;
        }
    }

    void macro_substitution(std::string& text, const std::filesystem::path& file_path) {
        //DebugLogger() << "macro_substitution for text:" << text;
        std::map<std::string, std::string> macros;

        parse_and_erase_macro_definitions(text, macros);
        check_for_cyclic_macro_references(macros);

        //DebugLogger() << "after macro pasring text:" << text;

        // recursively expand macro keys: replace [[MACRO_KEY]] in other macro
        // text with the macro text corresponding to MACRO_KEY.
        for (auto& macro : macros)
            replace_macro_references(macro.second, macros, file_path);

        // substitute macro keys - replace [[MACRO_KEY]] in the input text with
        // the macro text corresponding to MACRO_KEY
        replace_macro_references(text, macros, file_path);

        //DebugLogger() << "after macro substitution text: " << text;
    }

    std::set<std::string> missing_include_files;

    /** \brief Resolve script directives
     *
     * @param[in,out] text contents to search through
     * @param[in] file_search_path base path of content
     */
    void file_substitution(std::string& text,
                           const std::filesystem::path& file_search_path,
                           const std::string& filename)
    {
        if (!IsExistingDir(file_search_path)) {
            ErrorLogger() << "File parsing include substitution given search path that is not a directory: "
                          << PathToString(file_search_path);
            return;
        }
        try {
            std::set<std::filesystem::path> files_included;
            process_include_substitutions(text, file_search_path, files_included);
        } catch (const std::exception& e) {
            ErrorLogger() << "Exception caught regex parsing script file " << filename
                          << ": " << e.what();
            std::cerr << "Exception caught regex parsing script file " << filename
                      << ": " << e.what() << std::endl;
            return;
        }
    }

    /** \brief Replace all include statements with contents of file
     *
     * Search for any include statements in *text* and replace them with the contents
     * of the file given.  File lookup is relative to *file_search_path* and will not
     * be included if found in *files_included*.
     * Each included file is added to *files_included*.
     * This is a recursive function, processing the contents of any included files.
     *
     * @param[in,out] text content to search through
     * @param[in] file_search_path base path of content
     * @param[in,out] files_included canonical path of any files previously included
     * */
    void process_include_substitutions(std::string& text, const std::filesystem::path& file_search_path,
                                       std::set<std::filesystem::path>& files_included)
    {
        smatch match;
        while (regex_search(text.begin(), text.end(), match, GetFilenameInsertion(), regex_constants::match_default)) {
            const std::string& fn_match = match[1];
            if (fn_match.empty()) {
                continue;
            }
            const sregex INCL_ONCE_SEARCH = bol >> "#include" >> *space >> "\"" >> fn_match >> "\"" >> *space >> _n;
            std::filesystem::path base_path;
            std::filesystem::path match_path;
            // check for base path
            if (fn_match.substr(0, 1) == "/") {
                base_path = GetResourceDir();
                match_path = (base_path / fn_match.substr(1)).lexically_normal();
            } else {
                base_path = file_search_path;
                match_path = (base_path / fn_match).lexically_normal();
            }
            std::string fn_str = PathToString(StringToPath(fn_match).filename());
            if (fn_str.substr(0, 1) == "*") {
                if (match_path.parent_path().empty()) {
                    DebugLogger() << "Parse: " << PathToString(match_path.parent_path()) << " is empty, skipping.";
                    continue;
                }
                fn_str = fn_str.substr(1, fn_str.size() - 1);
                std::set<std::filesystem::path> match_list;
                // filter results
                for (const std::filesystem::path& file : ListDir(match_path.parent_path())) {
                    std::string it_str = PathToString(file.filename());
                    std::size_t it_len = it_str.length();
                    std::size_t match_len = fn_str.length();
                    if (it_len > match_len) {
                        if (it_str.substr(it_len - match_len, match_len) == fn_str) {
                            match_list.insert(file.lexically_normal());
                        }
                    }
                }
                // read in results
                std::string dir_text;
                for (const std::filesystem::path& file : match_list) {
                    if (files_included.insert(file).second) {
                        std::string new_text;
                        if (ReadFile(file, new_text)) {
                            new_text.append("\n");
                            dir_text.append(new_text);
                        } else {
                            ErrorLogger() << "Parse: Unable to read file " << PathToString(file);
                        }
                    }
                }
                text = regex_replace(text, INCL_ONCE_SEARCH, dir_text, regex_constants::format_first_only);
            } else if (files_included.insert(match_path).second) {
                std::string file_content;
                if (ReadFile(match_path, file_content)) {
                    file_content.append("\n");
                    process_include_substitutions(file_content, match_path.parent_path(), files_included);
                    text = regex_replace(text, INCL_ONCE_SEARCH, file_content, regex_constants::format_first_only);
                } else if (missing_include_files.insert(PathToString(match_path)).second) {
                    ErrorLogger() << "Parse: " << PathToString(match_path) << " was not found for inclusion (Path:"
                                  << PathToString(base_path) << ") (File:" << fn_str << ")";
                }
            }
            // remove any remaining includes of this file
            text = regex_replace(text, INCL_ONCE_SEARCH, "\n", regex_constants::match_default);
            // TraceLogger() << "Parse: contents after scrub of " << fn_match << ":\n" << text;
        }
    }

    void StartBackgroundParsing(const PythonParser& python, SpeciesManager& species_manager) {
        namespace fs = std::filesystem;

        const auto& rdir = GetResourceDir();
        if (!IsExistingDir(rdir)) {
            ErrorLogger() << "Background parse given non-existant resources directory: " << PathToString(rdir) ;
            return;
        }

        DebugLogger() << "Start background parsing...";

        // Pre-initialize the lexer on this thread before any async
        // parsing threads start. Solves use-after-free and crash
        // without .focs.txt in named values.
        {
            std::string dummy;
            auto df = dummy.cbegin();
            auto dl = dummy.cend();
            GetLexer().begin(df, dl);
        }

        // named value ref parsing can be done in parallel as the referencing happens after parsing
        if (IsExistingDir(rdir / "scripting/macros")) {
            GetNamedValueRefManager().SetNamedValueRefParse(Pending::ParseSynchronously(parse::named_value_refs, python, rdir / "scripting/macros"));
        } else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/macros");

        if (IsExistingDir(rdir / "scripting/buildings"))
            GetBuildingTypeManager().SetBuildingTypes(Pending::ParseSynchronously(parse::buildings, python, rdir / "scripting/buildings"));
        else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/buildings");

        if (IsExistingDir(rdir / "scripting/policies"))
            GetPolicyManager().SetPolicies(Pending::ParseSynchronously(parse::policies<ContentMap<Policy>>, python, rdir / "scripting/policies"));
        else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/policies");

        if (IsExistingDir(rdir / "scripting/encyclopedia"))
            GetEncyclopedia().SetArticles(Pending::ParseSynchronously(parse::encyclopedia_articles, python, rdir / "scripting/encyclopedia"));
        else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/encyclopedia");

        if (IsExistingDir(rdir / "scripting/fields"))
            GetFieldTypeManager().SetFieldTypes(Pending::ParseSynchronously(parse::fields, python, rdir / "scripting/fields"));
        else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/fields");

        if (IsExistingDir(rdir / "scripting/specials"))
            GetSpecialsManager().SetSpecialsTypes(Pending::StartAsyncParsing(parse::specials, rdir / "scripting/specials"));
        else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/specials");

        if (IsExistingDir(rdir / "scripting/species"))
            species_manager.SetSpeciesTypes(Pending::ParseSynchronously(parse::species, python, rdir / "scripting/species"));
        else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/species");

        if (IsExistingDir(rdir / "scripting/ship_parts"))
            GetShipPartManager().SetShipParts(Pending::StartAsyncParsing(parse::ship_parts, rdir / "scripting/ship_parts"));
        else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/ship_parts");

        if (IsExistingDir(rdir / "scripting/ship_hulls"))
            GetShipHullManager().SetShipHulls(Pending::ParseSynchronously(parse::ship_hulls, python, rdir / "scripting/ship_hulls"));
        else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/ship_hulls");

        if (IsExistingDir(rdir / "scripting/ship_designs"))
            GetPredefinedShipDesignManager().SetShipDesignTypes(Pending::StartAsyncParsing(parse::ship_designs, rdir / "scripting/ship_designs"));
        else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/ship_designs");

        if (IsExistingDir(rdir / "scripting/monster_designs"))
            GetPredefinedShipDesignManager().SetMonsterDesignTypes(Pending::StartAsyncParsing(parse::ship_designs, rdir / "scripting/monster_designs"));
        else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/monster_designs");

        if (IsExistingFile(rdir / "scripting/game_rules.focs.py"))
            GetGameRules().Add(Pending::ParseSynchronously(parse::game_rules, python, rdir / "scripting/game_rules.focs.py"));
        else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/game_rules.focs.py");

        if (IsExistingDir(rdir / "scripting/techs"))
            GetTechManager().SetTechs(Pending::ParseSynchronously(parse::techs<TechManager::TechParseTuple>, python, rdir / "scripting/techs"));
        else {
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/techs");
        }

        if (IsExistingFile(rdir / "scripting/empire_colors.xml"))
            InitEmpireColors(rdir / "scripting/empire_colors.xml");
        else
            ErrorLogger() << "Background parse path doesn't exist: " << PathToString(rdir / "scripting/empire_colors.xml");
    }

    namespace detail {
    double_grammar::double_grammar(const parse::lexer& tok) :
        double_grammar::base_type(double_, "double_grammar")
    {
        namespace phoenix = boost::phoenix;
        namespace qi = boost::spirit::qi;

        using phoenix::static_cast_;

        qi::_1_type _1;
        qi::_val_type _val;

        double_
            =    '-' >> tok.int_ [ _val = -static_cast_<double>(_1) ]
            |    tok.int_ [ _val = static_cast_<double>(_1) ]
            |    '-' >> tok.double_ [ _val = -_1 ]
            |    tok.double_ [ _val = _1 ]
            ;

        double_.name("real number");

#if DEBUG_PARSERS
        debug(double_);
#endif

    }

    int_grammar::int_grammar(const parse::lexer& tok) :
        int_grammar::base_type(int_, "int_grammar")
    {

        namespace phoenix = boost::phoenix;
        namespace qi = boost::spirit::qi;

        using phoenix::static_cast_;

        qi::_1_type _1;
        qi::_val_type _val;

        int_
            =    '-' >> tok.int_ [ _val = -_1 ]
            |    tok.int_ [ _val = _1 ]
            ;

        int_.name("integer");

#if DEBUG_PARSERS
        debug(detail::int_);
        debug(detail::double_);
#endif
    }

#define PARSING_LABELS_OPTIONAL false
    label_rule& Labeller::operator()(const parse::lexer::string_token_def& token) {
        auto it = m_rules.find(std::addressof(token));
        if (it != m_rules.end())
            return it->second;

        label_rule& retval = m_rules[std::addressof(token)];
        if (PARSING_LABELS_OPTIONAL) {
            retval = -(token >> '=');
        } else {
            retval =  (token >> '=');
        }
        retval.name(token.definition());    // so that parse errors will log "expected LABEL_TEXT here"
        return retval;
    }

    tags_grammar::tags_grammar(const parse::lexer& tok, Labeller& label) :
        tags_grammar::base_type(start, "tags_grammar"),
        one_or_more_string_tokens(tok)
    {
        namespace phoenix = boost::phoenix;
        namespace qi = boost::spirit::qi;

        using phoenix::insert;

        start %=
            -(
                label(tok.tags_)
                >>  one_or_more_string_tokens
            )
            ;

        start.name("Tags");

#if DEBUG_PARSERS
        debug(start);
#endif
    }

    typedef std::array<uint8_t, 4> ColorType;

    inline std::array<uint8_t, 4> construct_color(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
    { return {{r, g, b, a}}; }

    BOOST_PHOENIX_ADAPT_FUNCTION(ColorType, construct_color_, construct_color, 4)

    color_parser_grammar::color_parser_grammar(const parse::lexer& tok) :
        color_parser_grammar::base_type(start, "color_parser_grammar")
    {
        namespace phoenix = boost::phoenix;
        namespace qi = boost::spirit::qi;

        using phoenix::static_cast_;
        using phoenix::if_;

        qi::_1_type _1;
        qi::_2_type _2;
        qi::_3_type _3;
        qi::_4_type _4;
        qi::_pass_type _pass;
        qi::_val_type _val;
        qi::eps_type eps;

        channel = tok.int_ [ ( _val = _1, _pass = 0 <= _1 && _1 <= 255 ) ];
        alpha   = (',' > channel) [ _val = _1 ] | eps [ _val = 255 ];
        start
            =  ( ('(' >> channel )
            >    (',' >> channel )
            >    (',' >> channel )
            >    alpha
            >    ')'
               ) [ _val  = construct_color_(_1, _2, _3, _4)]
            ;

        channel.name("colour channel (0 to 255)");
        alpha.name("alpha channel (0 to 255) defaults to 255");
        start.name("Colour");

#if DEBUG_PARSERS
        debug(channel);
        debug(start);
#endif
    }

    unlockable_item_grammar::unlockable_item_grammar(const parse::lexer& tok, Labeller& label) :
        unlockable_item_grammar::base_type(start, "unlockable_item_grammar"),
        unlockable_item_type_enum(tok)
    {
        namespace phoenix = boost::phoenix;
        namespace qi = boost::spirit::qi;

        using phoenix::construct;

        qi::_1_type _1;
        qi::_2_type _2;
        qi::_val_type _val;
        qi::omit_type omit_;

        start
            =  ( omit_[tok.Item_]
            >    label(tok.type_) > unlockable_item_type_enum
            >    label(tok.name_) > tok.string
               ) [ _val = construct<UnlockableItem>(_1, _2) ]
            ;

        start.name("UnlockableItem");

#if DEBUG_PARSERS
        debug(start);
#endif
    }


    /** \brief Load and parse script file(s) from given path
        *
        * @param[in] path absolute path to a regular file
        * @param[in] l lexer instance to use
        * @param[out] filename filename of the given path
        * @param[out] file_contents parsed contents of file(s)
        * @param[out] first content iterator
        * @param[out] it lexer iterator
        */
    void parse_file_common(const std::filesystem::path& path, const parse::lexer& lexer,
                           std::string& filename, std::string& file_contents,
                           parse::text_iterator& first, parse::text_iterator& last, parse::token_iterator& it)
    {
        filename = PathToString(path);

        bool read_success = ReadFile(path, file_contents);
        if (!read_success) {
            ErrorLogger() << "Unable to open data file " << filename;
            return;
        }

        // add newline at end to avoid errors when one is left out, but is expected by parsers
        file_contents += "\n";

        file_substitution(file_contents, path.parent_path(), filename);
        macro_substitution(file_contents, path);

        first = file_contents.begin();
        last = file_contents.end();

        it = lexer.begin(first, last);
    }


    bool parse_file_end_of_file_warnings(const std::filesystem::path& path,
                                         bool parser_success,
                                         const std::string& file_contents,
                                         const text_iterator first,
                                         const text_iterator last)
    {
        if (!parser_success)
            WarnLogger() << "A parser failed while parsing " << PathToString(path);

        auto length_of_unparsed_file = std::distance(first, last);
        bool parse_length_good = ((length_of_unparsed_file == 0)
                                    || (length_of_unparsed_file == 1 && *first == '\n'));

        if (!parse_length_good
            && length_of_unparsed_file > 0
            && static_cast<std::string::size_type>(length_of_unparsed_file) <= file_contents.size())
        {
            auto unparsed_section = file_contents.substr(file_contents.size() - std::abs(length_of_unparsed_file));
            std::copy(first, last, std::back_inserter(unparsed_section));
            ErrorLogger() << "File \"" << PathToString(path) << "\" was incompletely parsed. \n"
                            << "Unparsed section of file, " << length_of_unparsed_file <<" characters:\n"
                            << unparsed_section;
        }

        return parser_success && parse_length_good;
    }
}}

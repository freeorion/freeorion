#include "EffectsPythonModuleParser.h"

#include <boost/python/def.hpp>
#include <boost/python/docstring_options.hpp>
#include <boost/python/module.hpp>
#include <boost/python/raw_function.hpp>
#include <boost/python/stl_iterator.hpp>

#include "EnumPythonParser.h"
#include "EffectPythonParser.h"
#include "ValueRefPythonParser.h"

#include "../universe/Effects.h"
#include "../universe/Species.h"

namespace py = boost::python;

namespace {
    effect_wrapper insert_move_in_orbit(const boost::python::tuple& args, const boost::python::dict& kw) {
        std::unique_ptr<ValueRef::ValueRef<double>> speed = pyobject_to_vref_or_cast<double, int>(kw["speed"]);

        if (kw.has_key("focus")) {
            auto focus = py::extract<condition_wrapper>(kw["focus"])();
            return effect_wrapper(std::make_shared<Effect::MoveInOrbit>(std::move(speed),
                ValueRef::CloneUnique(focus.condition)));
        } else if (kw.has_key("x") && kw.has_key("y")) {
            std::unique_ptr<ValueRef::ValueRef<double>> x = pyobject_to_vref_or_cast<double, int>(kw["x"]);
            std::unique_ptr<ValueRef::ValueRef<double>> y = pyobject_to_vref_or_cast<double, int>(kw["y"]);
            return effect_wrapper(std::make_shared<Effect::MoveInOrbit>(std::move(speed),
                std::move(x),
                std::move(y)));
        }

        auto error_str = std::string{"Either focus or x, y should be set for MoveInOrbit ("} + __func__ + ")";
        throw std::runtime_error(error_str);
    }

    effect_wrapper insert_create_planet(const boost::python::tuple& args, const boost::python::dict& kw) {
        std::unique_ptr<ValueRef::ValueRef<PlanetType>> type = pyobject_to_vref_enum<PlanetType>(kw["type"]);
        std::unique_ptr<ValueRef::ValueRef<PlanetSize>> size = pyobject_to_vref_enum<PlanetSize>(kw["planetsize"]);

        std::unique_ptr<ValueRef::ValueRef<std::string>> name;
        if (kw.has_key("name"))
            name = pyobject_to_vref<std::string>(kw["name"]);

        std::vector<std::unique_ptr<Effect::Effect>> effects;
        if (kw.has_key("initial_effects")) {
            boost::python::stl_input_iterator<effect_wrapper> effects_begin(kw["initial_effects"]), effects_end;
            for (auto it = effects_begin; it != effects_end; ++ it)
                effects.push_back(ValueRef::CloneUnique(it->effect));
        }

        return effect_wrapper(std::make_shared<Effect::CreatePlanet>(
            std::move(type),
            std::move(size),
            std::move(name),
            std::move(effects)));
    }

    effect_wrapper insert_generate_sit_rep_message_(const py::tuple& args, const py::dict& kw) {
        auto message = py::extract<std::string>(kw["message"])();
        auto label = py::extract<std::string>(kw["label"])();

        bool stringtable_lookup = true;
        if (kw.has_key("NoStringtableLookup")) {
            stringtable_lookup = false;
        }

        std::string icon;
        if (kw.has_key("icon")) {
            icon = py::extract<std::string>(kw["icon"])();
        }

        std::vector<std::pair<std::string, std::unique_ptr<ValueRef::ValueRef<std::string>>>> parameters;
        if (kw.has_key("parameters")) {
            py::dict param_args = py::extract<py::dict>(kw["parameters"]);
            py::stl_input_iterator<std::string> p_begin(param_args.keys()), p_end;
            for (auto it = p_begin; it != p_end; ++it) {
                if (auto p_arg_string_ref = py::extract<value_ref_wrapper<std::string>>(param_args[*it]); p_arg_string_ref.check()) {
                    parameters.emplace_back(*it, ValueRef::CloneUnique(p_arg_string_ref().value_ref));
                } else if (auto p_arg_double_ref = py::extract<value_ref_wrapper<double>>(param_args[*it]); p_arg_double_ref.check()) {
                    parameters.emplace_back(*it, std::make_unique<ValueRef::StringCast<double>>(ValueRef::CloneUnique(p_arg_double_ref().value_ref)));
                } else if (auto p_arg_int_ref = py::extract<value_ref_wrapper<int>>(param_args[*it]); p_arg_int_ref.check()) {
                    parameters.emplace_back(*it, std::make_unique<ValueRef::StringCast<int>>(ValueRef::CloneUnique(p_arg_int_ref().value_ref)));
                } else if (auto p_arg_string_constant = py::extract<std::string>(param_args[*it]); p_arg_string_constant.check()) {
                    parameters.emplace_back(*it, std::make_unique<ValueRef::Constant<std::string>>(p_arg_string_constant()));
                } else {
                    ErrorLogger() << "SitRep parameter was not a string ref, double ref, int ref, or constant string";
                }
            }
        }

        std::unique_ptr<ValueRef::ValueRef<int>> empire;
        if (kw.has_key("empire"))
            empire = pyobject_to_vref<int>(kw["empire"]);

        EmpireAffiliationType affiliation = EmpireAffiliationType::AFFIL_ANY;
        if (kw.has_key("empire")) {
            affiliation = EmpireAffiliationType::AFFIL_SELF;
        }
        if (kw.has_key("affiliation")) {
            affiliation = py::extract<enum_wrapper<EmpireAffiliationType>>(kw["affiliation"])().value;
        }

        std::unique_ptr<Condition::Condition> condition;
        if (kw.has_key("condition")) {
            condition = ValueRef::CloneUnique(py::extract<condition_wrapper>(kw["condition"])().condition);
        }

        if (kw.has_key("empire")) {
            return effect_wrapper(std::make_shared<Effect::GenerateSitRepMessage>(
                                        message,
                                        icon,
                                        std::move(parameters),
                                        std::move(empire),
                                        affiliation,
                                        std::move(label),
                                        stringtable_lookup));
        } else {
            return effect_wrapper(std::make_shared<Effect::GenerateSitRepMessage>(
                                        message,
                                        icon,
                                        std::move(parameters),
                                        affiliation,
                                        std::move(condition),
                                        std::move(label),
                                        stringtable_lookup));
        }
    }

    effect_wrapper insert_conditional_(const py::tuple& args, const py::dict& kw) {
        auto condition = ValueRef::CloneUnique(py::extract<condition_wrapper>(kw["condition"])().condition);

        std::vector<std::unique_ptr<Effect::Effect>> effects;
        boost::python::stl_input_iterator<effect_wrapper> effects_begin(kw["effects"]), effects_end;
        for (auto it = effects_begin; it != effects_end; ++ it) {
            effects.push_back(ValueRef::CloneUnique(it->effect));
        }

        std::vector<std::unique_ptr<Effect::Effect>> else_;
        if (kw.has_key("else_")) {
            boost::python::stl_input_iterator<effect_wrapper> else_begin(kw["else_"]);
            for (auto it = else_begin; it != effects_end; ++ it) {
                    else_.push_back(ValueRef::CloneUnique(it->effect));
            }
        }

        return effect_wrapper(std::make_shared<Effect::Conditional>(std::move(condition),
                                                                    std::move(effects),
                                                                    std::move(else_)));
    }

    effect_wrapper insert_set_meter_(const MeterType m, const py::tuple& args, const py::dict& kw) {
        auto value = pyobject_to_vref_or_cast<double, int>(kw["value"]);

        if (kw.has_key("accountinglabel")) {
            std::string accounting_label = py::extract<std::string>(kw["accountinglabel"])();
            return effect_wrapper(std::make_shared<Effect::SetMeter>(
                m, std::move(value), std::move(accounting_label)));
        } else {
            return effect_wrapper(std::make_shared<Effect::SetMeter>(
                m, std::move(value)));
        }
    }

    effect_wrapper insert_ship_part_set_meter_(const MeterType m, const py::tuple& args, const py::dict& kw) {
        auto value = pyobject_to_vref_or_cast<double, int>(kw["value"]);
        auto partname = pyobject_to_vref<std::string>(kw["partname"]);

        return effect_wrapper(std::make_shared<Effect::SetShipPartMeter>(
            m,
            std::move(partname),
            std::move(value)));
    }

    unlockable_item_wrapper insert_item_(const py::tuple& args, const py::dict& kw) {
        auto type = py::extract<enum_wrapper<UnlockableItemType>>(kw["type"])();
        auto name = py::extract<std::string>(kw["name"])();
        return unlockable_item_wrapper(UnlockableItem(type.value, std::move(name)));
    }

    effect_group_wrapper insert_effects_group_(const py::tuple& args, const py::dict& kw) {
        auto scope = py::extract<condition_wrapper>(kw["scope"])();
        int priority = 100;
        if (kw.has_key("priority"))
            priority = py::extract<int>(kw["priority"])();

        std::vector<std::unique_ptr<Effect::Effect>> effects;
        auto effects_args = py::extract<py::list>(kw["effects"]);
        if (effects_args.check()) {
            py::stl_input_iterator<effect_wrapper> effects_begin(effects_args), effects_end;
            for (auto it = effects_begin; it != effects_end; ++it)
                effects.push_back(ValueRef::CloneUnique(it->effect));
        } else {
            effects.push_back(ValueRef::CloneUnique(py::extract<effect_wrapper>(kw["effects"])().effect));
        }

        std::string stackinggroup;
        if (kw.has_key("stackinggroup"))
            stackinggroup = py::extract<std::string>(kw["stackinggroup"])();

        std::unique_ptr<Condition::Condition> activation;
        if (kw.has_key("activation")) {
           if (py::extract<py::object>(kw["activation"])().is_none()) {
               activation = std::make_unique<Condition::None>();
           } else {
               activation = ValueRef::CloneUnique(py::extract<condition_wrapper>(kw["activation"])().condition);
           }
        }

        std::string accountinglabel;
        if (kw.has_key("accountinglabel"))
            accountinglabel = py::extract<std::string>(kw["accountinglabel"])();

        std::string description;
        if (kw.has_key("description"))
            description = py::extract<std::string>(kw["description"])();

        return effect_group_wrapper(std::make_shared<Effect::EffectsGroup>(ValueRef::CloneUnique(scope.condition),
                                                      std::move(activation),
                                                      std::move(effects),
                                                      std::move(accountinglabel),
                                                      std::move(stackinggroup),
                                                      priority,
                                                      std::move(description),
                                                      ""));
    }

    effect_wrapper set_empire_meter(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto meter = boost::python::extract<std::string>(kw["meter"])();

        auto value = pyobject_to_vref_or_cast<double, int>(kw["value"]);

        if (kw.has_key("empire")) {
            auto empire = pyobject_to_vref<int>(kw["empire"]);
            return effect_wrapper(std::make_shared<Effect::SetEmpireMeter>(std::move(empire),
                                                                           meter,
                                                                           std::move(value)));
        } else {
            return effect_wrapper(std::make_shared<Effect::SetEmpireMeter>(meter,
                                                                           std::move(value)));
        }
    }


    effect_wrapper insert_set_empire_stockpile(const boost::python::tuple& args, const boost::python::dict& kw) {
        std::unique_ptr<ValueRef::ValueRef<int>> empire;
        if (kw.has_key("empire"))
            empire = pyobject_to_vref<int>(kw["empire"]);

        auto resource = boost::python::extract<enum_wrapper<ResourceType>>(kw["resource"])();
        auto value = pyobject_to_vref_or_cast<double, int>(kw["value"]);

        if (empire)
            return effect_wrapper(std::make_shared<Effect::SetEmpireStockpile>(std::move(empire), resource.value, std::move(value)));
        else
            return effect_wrapper(std::make_shared<Effect::SetEmpireStockpile>(resource.value, std::move(value)));
    }

    effect_wrapper insert_set_owner_(const boost::python::tuple& args, const boost::python::dict& kw) {
        std::unique_ptr<ValueRef::ValueRef<int>> empire;
        if (kw.has_key("empire"))
            empire = pyobject_to_vref<int>(kw["empire"]);

        return effect_wrapper(std::make_shared<Effect::SetOwner>(std::move(empire)));
    }

    effect_wrapper insert_set_empire_capital(const boost::python::tuple& args, const boost::python::dict& kw) {
        if (kw.has_key("empire")) {
            auto empire = pyobject_to_vref<int>(kw["empire"]);
            return effect_wrapper(std::make_shared<Effect::SetEmpireCapital>(std::move(empire)));
        }

        return effect_wrapper(std::make_shared<Effect::SetEmpireCapital>());
    }

    effect_wrapper insert_set_star_type_(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto star_type = pyobject_to_vref_enum< ::StarType>(kw["type"]);
        return effect_wrapper(std::make_shared<Effect::SetStarType>(std::move(star_type)));
    }

    effect_wrapper insert_move_to_(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto destination = py::extract<condition_wrapper>(kw["destination"])();
        return effect_wrapper(std::make_shared<Effect::MoveTo>(ValueRef::CloneUnique(destination.condition)));
    }

    effect_wrapper insert_move_towards_(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto speed = pyobject_to_vref_or_cast<double, int>(kw["speed"]);

        if (kw.has_key("target")) {
            auto target = py::extract<condition_wrapper>(kw["target"])();
            return effect_wrapper(std::make_shared<Effect::MoveTowards>(std::move(speed),
                ValueRef::CloneUnique(target.condition)));
        } else if (kw.has_key("x") && kw.has_key("y")) {
            auto x = pyobject_to_vref_or_cast<double, int>(kw["x"]);
            auto y = pyobject_to_vref_or_cast<double, int>(kw["y"]);

            return effect_wrapper(std::make_shared<Effect::MoveTowards>(std::move(speed),
                std::move(x),
                std::move(y)));
        }

        throw std::runtime_error(std::string("Not implemented in ") + __func__);
    }

    effect_wrapper insert_set_planet_size_(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto planetsize = pyobject_to_vref_enum< ::PlanetSize>(kw["planetsize"]);
        return effect_wrapper(std::make_shared<Effect::SetPlanetSize>(std::move(planetsize)));
    }

    effect_wrapper insert_set_planet_type_(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto type = pyobject_to_vref_enum< ::PlanetType>(kw["type"]);
        return effect_wrapper(std::make_shared<Effect::SetPlanetType>(std::move(type)));
    }

    effect_wrapper insert_set_visibility_(const boost::python::tuple& args, const boost::python::dict& kw) {
        EmpireAffiliationType affiliation = EmpireAffiliationType::AFFIL_ANY;
        std::unique_ptr<ValueRef::ValueRef<int>> empire;
        if (kw.has_key("empire")) {
            empire = pyobject_to_vref<int>(kw["empire"]);
            affiliation = EmpireAffiliationType::AFFIL_SELF;
        }

        if (kw.has_key("affiliation"))
            affiliation = py::extract<enum_wrapper<EmpireAffiliationType>>(kw["affiliation"])().value;

        auto visibility = pyobject_to_vref_enum<Visibility>(kw["visibility"]);

        std::unique_ptr<Condition::Condition> condition;
        if (kw.has_key("condition"))
            condition = ValueRef::CloneUnique(py::extract<condition_wrapper>(kw["condition"])().condition);

        return effect_wrapper(std::make_shared<Effect::SetVisibility>(std::move(visibility),
            affiliation,
            std::move(empire),
            std::move(condition)));
    }

    effect_wrapper insert_add_starlanes_(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto endpoint = ValueRef::CloneUnique(py::extract<condition_wrapper>(kw["endpoint"])().condition);

        return effect_wrapper(std::make_shared<Effect::AddStarlanes>(std::move(endpoint)));
    }

    effect_wrapper insert_remove_starlanes_(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto endpoint = ValueRef::CloneUnique(py::extract<condition_wrapper>(kw["endpoint"])().condition);

        return effect_wrapper(std::make_shared<Effect::RemoveStarlanes>(std::move(endpoint)));
    }

    effect_wrapper insert_give_empire_item_(UnlockableItemType item, const boost::python::tuple& args, const boost::python::dict& kw) {
        std::unique_ptr<ValueRef::ValueRef<int>> empire;
        if (kw.has_key("empire"))
            empire = pyobject_to_vref<int>(kw["empire"]);

        auto name = pyobject_to_vref<std::string>(kw["name"]);

        return effect_wrapper(std::make_shared<Effect::GiveEmpireContent>(std::move(name),
            item,
            std::move(empire)));
    }

    effect_wrapper insert_set_species_opinion_(bool target, const boost::python::tuple& args, const boost::python::dict& kw) {
        auto species_name = pyobject_to_vref<std::string>(kw["species"]);
        auto opinion = pyobject_to_vref_or_cast<double, int>(kw["opinion"]);

        if (kw.has_key("empire")) {
            auto empire = pyobject_to_vref<int>(kw["empire"]);

            return effect_wrapper(std::make_shared<Effect::SetSpeciesEmpireOpinion>(std::move(species_name),
                std::move(empire),
                std::move(opinion),
                target));
        } else if (kw.has_key("species2")) {
            auto species2_name = pyobject_to_vref<std::string>(kw["species2"]);

            return effect_wrapper(std::make_shared<Effect::SetSpeciesSpeciesOpinion>(std::move(species_name),
                std::move(species2_name),
                std::move(opinion),
                target));
        } else {
            throw std::runtime_error(std::string("Unknown species opinion ") + __func__);
        }
    }

    effect_wrapper victory(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto reason = boost::python::extract<std::string>(kw["reason"])();
        return effect_wrapper(std::make_shared<Effect::Victory>(reason));
    }

    effect_wrapper add_special(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto name = pyobject_to_vref<std::string>(kw["name"]);

        std::unique_ptr<ValueRef::ValueRef<double>> capacity;
        if (kw.has_key("capacity"))
            capacity = pyobject_to_vref_or_cast<double, int>(kw["capacity"]);

        return effect_wrapper(std::make_shared<Effect::AddSpecial>(std::move(name), std::move(capacity)));
    }

    effect_wrapper remove_special(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto name = pyobject_to_vref<std::string>(kw["name"]);

        return effect_wrapper(std::make_shared<Effect::RemoveSpecial>(std::move(name)));
    }

    effect_wrapper create_ship(const boost::python::tuple& args, const boost::python::dict& kw) {
        std::unique_ptr<ValueRef::ValueRef<int>> empire_id;
        if (kw.has_key("empire"))
            empire_id = pyobject_to_vref<int>(kw["empire"]);

        std::unique_ptr<ValueRef::ValueRef<std::string>> species_name;
        if (kw.has_key("species"))
            species_name = pyobject_to_vref<std::string>(kw["species"]);

        std::unique_ptr<ValueRef::ValueRef<std::string>> ship_name;
        if (kw.has_key("name"))
            ship_name = pyobject_to_vref<std::string>(kw["name"]);

        std::vector<std::unique_ptr<Effect::Effect>> effects_to_apply_after;
        if (kw.has_key("effects")) {
            boost::python::stl_input_iterator<effect_wrapper> it_begin(kw["effects"]), it_end;
            for (auto it = it_begin; it != it_end; ++it) {
                effects_to_apply_after.push_back(ValueRef::CloneUnique(it->effect));
            }
        }

        if (kw.has_key("designid")) {
            auto ship_design_id = pyobject_to_vref<int>(kw["designid"]);
            return effect_wrapper(std::make_shared<Effect::CreateShip>(std::move(ship_design_id),
                std::move(empire_id),
                std::move(species_name),
                std::move(ship_name),
                std::move(effects_to_apply_after)));
        } else if (kw.has_key("designname")) {
            auto predefined_ship_design_name = pyobject_to_vref<std::string>(kw["designname"]);
            return effect_wrapper(std::make_shared<Effect::CreateShip>(std::move(predefined_ship_design_name),
                std::move(empire_id),
                std::move(species_name),
                std::move(ship_name),
                std::move(effects_to_apply_after)));
        } else {
            throw std::runtime_error(std::string(" ") + __func__);
        }
    }

    effect_wrapper create_building(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto type = pyobject_to_vref<std::string>(kw["type"]);

        std::unique_ptr<ValueRef::ValueRef<std::string>> name;
        if (kw.has_key("name"))
            name = pyobject_to_vref<std::string>(kw["name"]);

        std::vector<std::unique_ptr<Effect::Effect>> effects_to_apply_after;
        if (kw.has_key("effects")) {
            boost::python::stl_input_iterator<effect_wrapper> it_begin(kw["effects"]), it_end;
            for (auto it = it_begin; it != it_end; ++it) {
                effects_to_apply_after.push_back(ValueRef::CloneUnique(it->effect));
            }
        }

        return effect_wrapper(std::make_shared<Effect::CreateBuilding>(std::move(type),
            std::move(name),
            std::move(effects_to_apply_after)));
    }

    effect_wrapper set_focus(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto name = pyobject_to_vref<std::string>(kw["name"]);

        return effect_wrapper(std::make_shared<Effect::SetFocus>(std::move(name)));
    }

    effect_wrapper set_species(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto name = pyobject_to_vref<std::string>(kw["name"]);

        return effect_wrapper(std::make_shared<Effect::SetSpecies>(std::move(name)));
    }

    effect_wrapper create_field(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto type = pyobject_to_vref<std::string>(kw["type"]);
        auto size = pyobject_to_vref_or_cast<double, int>(kw["size"]);

        std::unique_ptr<ValueRef::ValueRef<std::string>> name;
        if (kw.has_key("name"))
            name = pyobject_to_vref<std::string>(kw["name"]);

        std::vector<std::unique_ptr<Effect::Effect>> effects;
        if (kw.has_key("effects")) {
            py::stl_input_iterator<effect_wrapper> effects_begin(kw["effects"]), effects_end;
            for (auto it = effects_begin; it != effects_end; ++ it) {
                effects.push_back(ValueRef::CloneUnique(it->effect));
            }
        }

        if (kw.has_key("x") && kw.has_key("y")) {
            auto x = pyobject_to_vref_or_cast<double, int>(kw["x"]);
            auto y = pyobject_to_vref_or_cast<double, int>(kw["y"]);

            return effect_wrapper(std::make_shared<Effect::CreateField>(std::move(type),
                                                                        std::move(x),
                                                                        std::move(y),
                                                                        std::move(size),
                                                                        std::move(name),
                                                                        std::move(effects)));
        } else {
            return effect_wrapper(std::make_shared<Effect::CreateField>(std::move(type),
                                                                        std::move(size),
                                                                        std::move(name),
                                                                        std::move(effects)));
        }
    }

    effect_wrapper set_destination(const boost::python::tuple& args, const boost::python::dict& kw) {
        auto destination = ValueRef::CloneUnique(py::extract<condition_wrapper>(kw["destination"])().condition);
        return effect_wrapper(std::make_shared<Effect::SetDestination>(std::move(destination)));
    }

    effect_wrapper create_system(const py::tuple&, const py::dict& kw) {
        std::unique_ptr<ValueRef::ValueRef< ::StarType>> type;
        if (kw.has_key("type"))
            type = pyobject_to_vref_enum< ::StarType>(kw["type"]);

        auto x = pyobject_to_vref_or_cast<double, int>(kw["x"]);
        auto y = pyobject_to_vref_or_cast<double, int>(kw["y"]);

        std::unique_ptr<ValueRef::ValueRef<std::string>> name;
        if (kw.has_key("name"))
            name = pyobject_to_vref<std::string>(kw["name"]);

        std::vector<std::unique_ptr<Effect::Effect>> effects;
        if (kw.has_key("effects")) {
            py::stl_input_iterator<effect_wrapper> effects_begin(kw["effects"]), effects_end;
            for (auto it = effects_begin; it != effects_end; ++it)
                effects.push_back(ValueRef::CloneUnique(it->effect));
        }

        return effect_wrapper(std::make_shared<Effect::CreateSystem>(
            std::move(type),
            std::move(x),
            std::move(y),
            std::move(name),
            std::move(effects)));
    }
}

BOOST_PYTHON_MODULE(_effects) {
    py::docstring_options doc_options(true, true, false);

    py::def("MoveInOrbit", boost::python::raw_function(insert_move_in_orbit));
    py::def("CreatePlanet", boost::python::raw_function(insert_create_planet));

    py::def("EffectsGroup", py::raw_function(insert_effects_group_));
    py::def("Item", py::raw_function(insert_item_));

    py::scope().attr("Destroy") = effect_wrapper(std::make_shared<Effect::Destroy>());
    py::scope().attr("NoOpEffect") = effect_wrapper(std::make_shared<Effect::NoOp>());

    py::def("GenerateSitRepMessage", py::raw_function(insert_generate_sit_rep_message_));
    py::def("Conditional", py::raw_function(insert_conditional_));

    py::def("SetEmpireMeter", py::raw_function(set_empire_meter));
    py::def("Victory", py::raw_function(victory));
    py::def("AddSpecial", py::raw_function(add_special));
    py::def("SetSpecialCapacity", py::raw_function(add_special));
    py::def("RemoveSpecial", py::raw_function(remove_special));
    py::def("CreateShip", py::raw_function(create_ship));
    py::def("CreateBuilding", py::raw_function(create_building));
    py::def("SetFocus", py::raw_function(set_focus));
    py::def("SetSpecies", py::raw_function(set_species));
    py::def("CreateField", py::raw_function(create_field));
    py::def("SetDestination", py::raw_function(set_destination));
    py::def("CreateSystem", py::raw_function(create_system));

    // set_non_ship_part_meter_enum_grammar
    for (const auto& meter : std::initializer_list<std::pair<const char*, MeterType>>{
            {"SetTargetConstruction", MeterType::METER_TARGET_CONSTRUCTION},
            {"SetTargetIndustry",     MeterType::METER_TARGET_INDUSTRY},
            {"SetTargetPopulation",   MeterType::METER_TARGET_POPULATION},
            {"SetTargetResearch",     MeterType::METER_TARGET_RESEARCH},
            {"SetTargetInfluence",    MeterType::METER_TARGET_INFLUENCE},
            {"SetTargetHappiness",    MeterType::METER_TARGET_HAPPINESS},

            {"SetMaxDefense",         MeterType::METER_MAX_DEFENSE},
            {"SetMaxFuel",            MeterType::METER_MAX_FUEL},
            {"SetMaxShield",          MeterType::METER_MAX_SHIELD},
            {"SetMaxStructure",       MeterType::METER_MAX_STRUCTURE},
            {"SetMaxTroops",          MeterType::METER_MAX_TROOPS},
            {"SetMaxSupply",          MeterType::METER_MAX_SUPPLY},
            {"SetMaxStockpile",       MeterType::METER_MAX_STOCKPILE},

            {"SetConstruction",       MeterType::METER_CONSTRUCTION},
            {"SetIndustry",           MeterType::METER_INDUSTRY},
            {"SetPopulation",         MeterType::METER_POPULATION},
            {"SetResearch",           MeterType::METER_RESEARCH},
            {"SetInfluence",          MeterType::METER_INFLUENCE},
            {"SetHappiness",          MeterType::METER_HAPPINESS},

            {"SetDefense",            MeterType::METER_DEFENSE},
            {"SetFuel",               MeterType::METER_FUEL},
            {"SetShield",             MeterType::METER_SHIELD},
            {"SetStructure",          MeterType::METER_STRUCTURE},
            {"SetTroops",             MeterType::METER_TROOPS},
            {"SetSupply",             MeterType::METER_SUPPLY},
            {"SetStockpile",          MeterType::METER_STOCKPILE},

            {"SetRebelTroops",        MeterType::METER_REBEL_TROOPS},
            {"SetStealth",            MeterType::METER_STEALTH},
            {"SetDetection",          MeterType::METER_DETECTION},
            {"SetSpeed",              MeterType::METER_SPEED},

            {"SetSize",               MeterType::METER_SIZE}})
    {
        const auto m = meter.second;
        py::def(meter.first, boost::python::raw_function([m](const boost::python::tuple& args, const boost::python::dict& kw) { return insert_set_meter_(m, args, kw); }));
    }

    // set_ship_part_meter_enum_grammar
    for (const auto& meter : std::initializer_list<std::pair<const char*, MeterType>>{
            {"SetMaxCapacity",      MeterType::METER_MAX_CAPACITY},
            {"SetMaxDamage",        MeterType::METER_MAX_CAPACITY},
            {"SetMaxSecondaryStat", MeterType::METER_MAX_SECONDARY_STAT},
            {"SetCapacity",         MeterType::METER_CAPACITY},
            {"SetDamage",           MeterType::METER_CAPACITY},
            {"SetSecondaryStat",    MeterType::METER_SECONDARY_STAT}})
    {
        const auto m = meter.second;
        py::def(meter.first, boost::python::raw_function([m](const boost::python::tuple& args, const boost::python::dict& kw) { return insert_ship_part_set_meter_(m, args, kw); }));
    }

    py::def("SetEmpireStockpile", py::raw_function(insert_set_empire_stockpile));
    py::def("SetEmpireCapital", py::raw_function(insert_set_empire_capital));
    py::def("SetOwner", py::raw_function(insert_set_owner_));
    py::def("SetStarType", py::raw_function(insert_set_star_type_));
    py::def("MoveTo", py::raw_function(insert_move_to_));
    py::def("MoveTowards", py::raw_function(insert_move_towards_));
    py::def("SetPlanetSize", py::raw_function(insert_set_planet_size_));
    py::def("SetPlanetType", py::raw_function(insert_set_planet_type_));
    py::def("SetVisibility", py::raw_function(insert_set_visibility_));
    py::def("AddStarlanes", py::raw_function(insert_add_starlanes_));
    py::def("RemoveStarlanes", py::raw_function(insert_remove_starlanes_));

    // give_empire_unlockable_item_enum_grammar
    for (const auto& uit : std::initializer_list<std::pair<const char*, UnlockableItemType>>{
            {"GiveEmpireBuilding", UnlockableItemType::UIT_BUILDING},
            {"GiveEmpireShipPart", UnlockableItemType::UIT_SHIP_PART},
            {"GiveEmpireShipHull", UnlockableItemType::UIT_SHIP_HULL},
            {"GiveEmpireTech", UnlockableItemType::UIT_TECH},
            {"GiveEmpirePolicy", UnlockableItemType::UIT_POLICY}})
    {
        const auto u = uit.second;
        py::def(uit.first, py::raw_function([u](const boost::python::tuple& args, const boost::python::dict& kw) { return insert_give_empire_item_(u, args, kw); }));
    }

    // set_species_opinion
    for (const auto& sso : std::initializer_list<std::pair<const char*, bool>>{
            {"SetSpeciesOpinion", false},
            {"SetSpeciesTargetOpinion", true}})
    {
        const auto d = sso.second;
        py::def(sso.first, py::raw_function([d](const boost::python::tuple& args, const boost::python::dict& kw) { return insert_set_species_opinion_(d, args, kw); }));
    }

    // set_aggression
    for (const auto& [name, aggr] : std::array{
        std::pair{"SetAggressive", FleetAggression::FLEET_AGGRESSIVE},
        std::pair{"SetObstructive", FleetAggression::FLEET_OBSTRUCTIVE},
        std::pair{"SetDefensive", FleetAggression::FLEET_DEFENSIVE},
        std::pair{"SetPassive", FleetAggression::FLEET_PASSIVE}})
    {
        py::scope().attr(name) = effect_wrapper(std::make_shared<Effect::SetAggression>(aggr));
    }
}



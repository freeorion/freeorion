from focs._conditions import (
    All,
    ContainedBy,
    Contains,
    HasDesign,
    InSystem,
    IsSource,
    NumberOf,
    Object,
    OwnedBy,
    Planet,
    Random,
    Ship,
    System,
    Turn,
    WithinStarlaneJumps,
)
from focs._effects import AddSpecial, CreateShip, Destroy, EffectsGroup, GenerateSitRepMessage
from focs._enums import AnyEmpire, External, GasGiantType, Internal
from focs._ship_hulls import Hull, Slot
from focs._sources import LocalCandidate, Source
from focs._value_refs import MaxOf, StatisticIf
from ship_hulls.monster.monster import GAS_GIANT_STEALTH_BONUS, MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, INFINITE_FUEL, MODERATE_VISION

Hull(
    name="SH_KRAKEN_1_BODY",
    description="SH_KRAKEN_1_BODY_DESC",
    speed=40,
    fuel=4,
    NoDefaultFuelEffect=True,
    stealth=5,
    structure=20,
    slots=[
        Slot(type=External, position=(0.25, 0.70)),
        Slot(type=Internal, position=(0.55, 0.45)),
    ],
    buildcost=1,
    buildtime=1,
    producible=False,
    tags=["PEDIA_HULL_MONSTER_KRAKEN"],
    location=All,
    effectsgroups=[
        EffectsGroup(  # remove self and recreate on first turn, so that it starts with age 0
            scope=IsSource,
            activation=Turn(high=1),
            effects=[
                CreateShip(designname="SM_KRAKEN_1"),
                Destroy,
            ],
        ),
        EffectsGroup(
            scope=NumberOf(
                number=2,
                condition=Planet()
                & Planet(type=[GasGiantType])
                & ~WithinStarlaneJumps(
                    jumps=3,
                    condition=System & Contains(Planet() & OwnedBy(affiliation=AnyEmpire)),
                ),
            ),
            activation=Turn(high=2),
            stackinggroup="GAME_START_MOD_STACK",
            effects=AddSpecial(name="KRAKEN_NEST_SPECIAL"),
        ),
        GAS_GIANT_STEALTH_BONUS,
        MONSTER_MOVE_ALWAYS,
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MONSTER_SHIELD_REGENERATION,
        EffectsGroup(
            scope=IsSource,
            activation=(
                InSystem()
                & ContainedBy(Object(id=Source.SystemID) & Contains(Planet(type=[GasGiantType])))
                & Turn(low=MaxOf(int, 30, LocalCandidate.LastTurnActiveInBattle + 1))
                # triple the chance of maturing when in a system with Krill
                & Random(
                    probability=(LocalCandidate.Age * 0.01 - 0.1)
                    * 3
                    ** StatisticIf(
                        float,
                        condition=(
                            IsSource
                            & InSystem()
                            & ContainedBy(
                                Object(id=Source.SystemID)
                                & Contains(
                                    InSystem(id=Source.SystemID)
                                    & Ship
                                    & (
                                        HasDesign(name="SM_KRILL_1")
                                        | HasDesign(name="SM_KRILL_2")
                                        | HasDesign(name="SM_KRILL_3")
                                        | HasDesign(name="SM_KRILL_4")
                                    )
                                )
                            )
                        ),
                    )
                )
            ),
            effects=[
                CreateShip(designname="SM_KRAKEN_2", empire=Source.Owner, name=Source.Name),
                Destroy,
                GenerateSitRepMessage(
                    message="EFFECT_TAME_MONSTER_MATURED",
                    label="EFFECT_TAME_MONSTER_MATURED_LABEL",
                    icon="icons/monsters/kraken-2.png",
                    parameters={"system": Source.SystemID, "predefinedshipdesign": "SM_KRAKEN_2"},
                    empire=Source.Owner,
                ),
            ],
        ),
        MODERATE_VISION,
    ],
    icon="",
    graphic="icons/monsters/kraken-1.png",
)

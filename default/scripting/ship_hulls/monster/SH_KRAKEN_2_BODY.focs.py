from focs._conditions import (
    All,
    ContainedBy,
    Contains,
    HasDesign,
    InSystem,
    IsSource,
    Object,
    Planet,
    Random,
    Ship,
    Turn,
)
from focs._effects import CreateShip, Destroy, EffectsGroup, GenerateSitRepMessage, SetCapacity, SetMaxCapacity
from focs._enums import External, GasGiantType, Internal
from focs._ship_hulls import Hull, Slot
from focs._sources import LocalCandidate, Source
from focs._value_refs import MaxOf, MinOf, StatisticIf, Value
from macros.misc_pre import SHIP_WEAPON_DAMAGE_FACTOR
from ship_hulls.monster.monster import GAS_GIANT_STEALTH_BONUS, MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, GOOD_VISION, INFINITE_FUEL

Hull(
    name="SH_KRAKEN_2_BODY",
    description="SH_KRAKEN_2_BODY_DESC",
    speed=45,
    fuel=4,
    NoDefaultFuelEffect=True,
    stealth=5,
    structure=100,
    slots=[
        Slot(type=External, position=(0.15, 0.60)),
        Slot(type=External, position=(0.35, 0.80)),
        Slot(type=External, position=(0.70, 0.20)),
        Slot(type=Internal, position=(0.55, 0.45)),
    ],
    buildcost=1,
    buildtime=1,
    producible=False,
    tags=["PEDIA_HULL_MONSTER_KRAKEN"],
    location=All,
    effectsgroups=[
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
                & Turn(low=MaxOf(int, 60, LocalCandidate.LastTurnActiveInBattle + 1))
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
                CreateShip(designname="SM_KRAKEN_3", empire=Source.Owner, name=Source.Name),
                Destroy,
                GenerateSitRepMessage(  # generate sitrep message for owner. does nothing when unowned.
                    message="EFFECT_TAME_MONSTER_MATURED",
                    label="EFFECT_TAME_MONSTER_MATURED_LABEL",
                    icon="icons/monsters/kraken-3.png",
                    parameters={"system": Source.SystemID, "predefinedshipdesign": "SM_KRAKEN_3"},
                    empire=Source.Owner,
                ),
            ],
        ),
        EffectsGroup(
            scope=IsSource,
            effects=[
                SetMaxCapacity(
                    partname="SR_TENTACLE",
                    value=Value + (MinOf(float, Source.Age * 0.15, 4) * SHIP_WEAPON_DAMAGE_FACTOR),
                ),
                SetCapacity(
                    partname="SR_TENTACLE",
                    value=Value + (MinOf(float, Source.Age * 0.15, 4) * SHIP_WEAPON_DAMAGE_FACTOR),
                ),
            ],
        ),
        GOOD_VISION,
    ],
    icon="",
    graphic="icons/monsters/kraken-2.png",
)

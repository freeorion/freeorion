from focs._conditions import (
    All,
    ContainedBy,
    Contains,
    IsSource,
    NumberOf,
    OwnedBy,
    Planet,
    Random,
    System,
    Turn,
    WithinStarlaneJumps,
)
from focs._effects import (
    AddSpecial,
    CreateShip,
    Destroy,
    EffectsGroup,
    GenerateSitRepMessage,
)
from focs._enums import AnyEmpire, External, Internal, Small
from focs._ship_hulls import Hull, Slot
from focs._sources import LocalCandidate, Source
from focs._value_refs import MaxOf
from ship_hulls.monster.monster import MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import (
    ADD_HULL_FUEL_TO_MAX_FUEL_METER,
    INFINITE_FUEL,
    VERY_GOOD_VISION,
)

Hull(
    name="SH_SNOWFLAKE_1_BODY",
    description="SH_SNOWFLAKE_1_BODY_DESC",
    speed=55,
    fuel=5,
    NoDefaultFuelEffect=True,
    stealth=15,
    structure=25,
    slots=[
        Slot(type=External, position=(0.20, 0.15)),
        Slot(type=External, position=(0.40, 0.15)),
        Slot(type=External, position=(0.60, 0.15)),
        Slot(type=Internal, position=(0.50, 0.65)),
    ],
    buildcost=1,
    buildtime=1,
    producible=False,
    tags=["PEDIA_HULL_MONSTER_SNOWFLAKE", "SNOWFLAKE_HULL"],
    location=All,
    effectsgroups=[
        EffectsGroup(  # remove self and recreate on first turn, so that it starts with age 0
            scope=IsSource,
            activation=Turn(high=1),
            effects=[
                CreateShip(designname="SM_SNOWFLAKE_1"),
                Destroy,
            ],
        ),
        EffectsGroup(
            scope=NumberOf(
                number=2,
                condition=Planet()
                & Planet(size=[Small])
                & ~WithinStarlaneJumps(
                    jumps=2,
                    condition=System & Contains(Planet() & OwnedBy(affiliation=AnyEmpire)),
                ),
            ),
            activation=~Turn(low=1),
            stackinggroup="GAME_START_MOD_STACK",
            accountinglabel="ADD_NEST_SPECIAL_EFFECT_1",
            effects=AddSpecial(name="SNOWFLAKE_NEST_SPECIAL"),
        ),
        MONSTER_MOVE_ALWAYS,
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MONSTER_SHIELD_REGENERATION,
        EffectsGroup(
            scope=IsSource & ContainedBy(System & Contains(Planet(size=[Small]))),
            activation=Turn(low=MaxOf(int, 30, LocalCandidate.LastTurnActiveInBattle + 1))
            & Random(probability=Source.Age * 0.01 - 0.1),
            accountinglabel="SNOWFLAKE_GROWTH_LABEL",
            effects=[
                CreateShip(designname="SM_SNOWFLAKE_2", empire=Source.Owner, name=Source.Name),
                Destroy,
                GenerateSitRepMessage(
                    message="EFFECT_TAME_MONSTER_MATURED",
                    label="EFFECT_TAME_MONSTER_MATURED_LABEL",
                    icon="icons/monsters/snowflake-2.png",
                    parameters={
                        "system": Source.SystemID,
                        "predefinedshipdesign": "SM_SNOWFLAKE_2",
                    },
                    empire=Source.Owner,
                ),
            ],
        ),
        VERY_GOOD_VISION,
    ],
    icon="",
    graphic="icons/monsters/snowflake-1.png",
)

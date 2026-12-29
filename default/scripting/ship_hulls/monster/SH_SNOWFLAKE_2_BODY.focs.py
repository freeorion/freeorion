from focs._conditions import (
    All,
    ContainedBy,
    Contains,
    IsSource,
    Planet,
    Random,
    System,
    Turn,
)
from focs._effects import (
    CreateShip,
    Destroy,
    EffectsGroup,
    GenerateSitRepMessage,
    SetCapacity,
    SetMaxCapacity,
)
from focs._enums import External, Internal, Small
from focs._ship_hulls import Hull, Slot
from focs._sources import LocalCandidate, Source
from focs._value_refs import MaxOf, MinOf, Value
from ship_hulls.monster.monster import MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import (
    ADD_HULL_FUEL_TO_MAX_FUEL_METER,
    INFINITE_FUEL,
    VERY_GOOD_VISION,
)

Hull(
    name="SH_SNOWFLAKE_2_BODY",
    description="SH_SNOWFLAKE_2_BODY_DESC",
    speed=60,
    fuel=5,
    NoDefaultFuelEffect=True,
    stealth=5,
    structure=60,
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
        MONSTER_MOVE_ALWAYS,
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MONSTER_SHIELD_REGENERATION,
        EffectsGroup(
            scope=IsSource & ContainedBy(System & Contains(Planet(size=[Small]))),
            activation=Turn(low=MaxOf(int, 60, LocalCandidate.LastTurnActiveInBattle + 1))
            & Random(probability=Source.Age * 0.01 - 0.1),
            effects=[
                CreateShip(designname="SM_SNOWFLAKE_3", empire=Source.Owner, name=Source.Name),
                Destroy,
                GenerateSitRepMessage(
                    message="EFFECT_TAME_MONSTER_MATURED",
                    label="EFFECT_TAME_MONSTER_MATURED_LABEL",
                    icon="icons/monsters/snowflake-3.png",
                    parameters={
                        "system": Source.SystemID,
                        "predefinedshipdesign": "SM_SNOWFLAKE_3",
                    },
                    empire=Source.Owner,
                ),
            ],
        ),
        EffectsGroup(
            scope=IsSource,
            effects=[
                SetMaxCapacity(partname="SR_ICE_BEAM", value=Value + MinOf(float, Source.Age * 0.15, 4)),
                SetCapacity(partname="SR_ICE_BEAM", value=Value + MinOf(float, Source.Age * 0.15, 4)),
            ],
        ),
        VERY_GOOD_VISION,
    ],
    icon="",
    graphic="icons/monsters/snowflake-2.png",
)

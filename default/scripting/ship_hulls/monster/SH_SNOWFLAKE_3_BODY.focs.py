from focs._conditions import All, IsSource
from focs._effects import EffectsGroup, SetCapacity, SetMaxCapacity
from focs._enums import External, Internal
from focs._ship_hulls import Hull, Slot
from focs._sources import Source
from focs._value_refs import MinOf, Value
from ship_hulls.monster.monster import MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import (
    ADD_HULL_FUEL_TO_MAX_FUEL_METER,
    INFINITE_FUEL,
    VERY_GOOD_VISION,
)

Hull(
    name="SH_SNOWFLAKE_3_BODY",
    description="SH_SNOWFLAKE_3_BODY_DESC",
    speed=65,
    fuel=5,
    NoDefaultFuelEffect=True,
    stealth=5,
    structure=120,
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
            scope=IsSource,
            effects=[
                SetMaxCapacity(partname="SR_ICE_BEAM", value=Value + MinOf(float, Source.Age * 0.3, 18)),
                SetCapacity(partname="SR_ICE_BEAM", value=Value + MinOf(float, Source.Age * 0.3, 18)),
            ],
        ),
        VERY_GOOD_VISION,
    ],
    icon="",
    graphic="icons/monsters/snowflake-3.png",
)

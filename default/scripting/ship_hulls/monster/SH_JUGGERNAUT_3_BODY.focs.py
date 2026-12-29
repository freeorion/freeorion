from focs._conditions import All, IsSource
from focs._effects import EffectsGroup, SetCapacity, SetMaxCapacity
from focs._enums import Core, External, Internal
from focs._ship_hulls import Hull, Slot
from focs._sources import Source
from focs._value_refs import MinOf, Value
from macros.misc_pre import SHIP_WEAPON_DAMAGE_FACTOR
from ship_hulls.monster.monster import MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, EXCELLENT_VISION, INFINITE_FUEL

Hull(
    name="SH_JUGGERNAUT_3_BODY",
    description="SH_JUGGERNAUT_3_BODY_DESC",
    speed=25,
    fuel=5,
    NoDefaultFuelEffect=True,
    stealth=5,
    structure=1000,
    slots=[
        Slot(type=External, position=(0.35, 0.70)),
        Slot(type=External, position=(0.65, 0.75)),
        Slot(type=External, position=(0.95, 0.65)),
        Slot(type=Core, position=(0.20, 0.50)),
        Slot(type=Internal, position=(0.50, 0.30)),
    ],
    buildcost=1,
    buildtime=1,
    producible=False,
    tags=["PEDIA_HULL_MONSTER_JUGGERNAUT"],
    location=All,
    effectsgroups=[
        MONSTER_MOVE_ALWAYS,
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MONSTER_SHIELD_REGENERATION,
        EffectsGroup(
            scope=IsSource,
            effects=[
                SetMaxCapacity(
                    partname="SR_JAWS",
                    value=Value + (MinOf(float, Source.Age * 0.1, 8) * SHIP_WEAPON_DAMAGE_FACTOR),
                ),
                SetCapacity(
                    partname="SR_JAWS",
                    value=Value + (MinOf(float, Source.Age * 0.1, 8) * SHIP_WEAPON_DAMAGE_FACTOR),
                ),
            ],
        ),
        EXCELLENT_VISION,
    ],
    icon="",
    graphic="icons/monsters/juggernaut-3.png",
)

from focs._conditions import All, IsSource
from focs._effects import EffectsGroup, SetCapacity, SetMaxCapacity
from focs._enums import External, Internal
from focs._ship_hulls import Hull, Slot
from focs._sources import Source
from focs._value_refs import MinOf, Value
from macros.misc_pre import SHIP_WEAPON_DAMAGE_FACTOR
from ship_hulls.monster.monster import GAS_GIANT_STEALTH_BONUS, MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, GOOD_VISION, INFINITE_FUEL

Hull(
    name="SH_KRAKEN_3_BODY",
    description="SH_KRAKEN_3_BODY_DESC",
    speed=50,
    fuel=4,
    NoDefaultFuelEffect=True,
    stealth=5,
    structure=1000,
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
            effects=[
                SetMaxCapacity(
                    partname="SR_TENTACLE",
                    value=Value + (MinOf(float, Source.Age * 0.3, 15) * SHIP_WEAPON_DAMAGE_FACTOR),
                ),
                SetCapacity(
                    partname="SR_TENTACLE",
                    value=Value + (MinOf(float, Source.Age * 0.3, 15) * SHIP_WEAPON_DAMAGE_FACTOR),
                ),
            ],
        ),
        GOOD_VISION,
    ],
    icon="",
    graphic="icons/monsters/kraken-3.png",
)

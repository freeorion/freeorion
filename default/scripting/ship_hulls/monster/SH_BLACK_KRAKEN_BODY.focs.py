from focs._conditions import All, IsSource
from focs._effects import EffectsGroup, SetMaxSecondaryStat, SetSecondaryStat
from focs._enums import External, Internal
from focs._ship_hulls import Hull, Slot
from focs._value_refs import Value
from ship_hulls.monster.monster import (
    GAS_GIANT_STEALTH_BONUS,
    HUNT_BUILDINGS,
    MONSTER_MOVE_ALWAYS,
    MONSTER_SHIELD_REGENERATION,
)
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, EXCELLENT_VISION, INFINITE_FUEL

Hull(
    name="SH_BLACK_KRAKEN_BODY",
    description="SH_BLACK_KRAKEN_BODY_DESC",
    speed=200,
    fuel=100,
    NoDefaultFuelEffect=True,
    stealth=25,
    structure=4000,
    slots=[
        Slot(type=External, position=(0.15, 0.45)),
        Slot(type=External, position=(0.25, 0.70)),
        Slot(type=External, position=(0.48, 0.88)),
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
        HUNT_BUILDINGS,
        MONSTER_MOVE_ALWAYS,
        EXCELLENT_VISION,
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MONSTER_SHIELD_REGENERATION,
        EffectsGroup(
            scope=IsSource,
            effects=[
                SetMaxSecondaryStat(partname="SR_TENTACLE", value=Value + 6),
                SetSecondaryStat(partname="SR_TENTACLE", value=Value + 6),
            ],
        ),
    ],
    icon="",
    graphic="icons/monsters/kraken-4.png",
)

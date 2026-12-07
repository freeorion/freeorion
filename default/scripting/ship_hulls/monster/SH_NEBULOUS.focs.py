from focs._conditions import All
from focs._enums import External, Internal
from focs._ship_hulls import Hull, Slot
from ship_hulls.monster.monster import MONSTER_MOVE, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, INFINITE_FUEL

Hull(
    name="SH_NEBULOUS_BODY",
    description="SH_NEBULOUS_BODY",
    speed=100,
    fuel=1,
    NoDefaultFuelEffect=True,
    stealth=75,
    structure=5000,
    slots=[
        Slot(type=External, position=(0.60, 0.45)),
        Slot(type=Internal, position=(0.40, 0.55)),
    ],
    buildcost=1,
    buildtime=1,
    producible=False,
    tags=["PEDIA_HULL_MONSTER"],
    location=All,
    effectsgroups=[
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MONSTER_SHIELD_REGENERATION,
        MONSTER_MOVE(1, False),
    ],
    icon="",
    graphic="",
)

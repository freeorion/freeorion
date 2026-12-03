from focs._conditions import All
from focs._enums import External
from focs._ship_hulls import Hull, Slot
from ship_hulls.monster.monster import MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, INFINITE_FUEL, MODERATE_VISION

Hull(
    name="SH_DRONE_BODY",
    description="SH_DRONE_BODY_DESC",
    speed=30,
    fuel=3,
    NoDefaultFuelEffect=True,
    stealth=5,
    structure=10,
    slots=[
        Slot(type=External, position=(0.15, 0.64)),
        Slot(type=External, position=(0.41, 0.35)),
        Slot(type=External, position=(0.76, 0.48)),
    ],
    buildcost=1,
    buildtime=2,
    producible=False,
    tags=["PEDIA_HULL_MONSTER_GUARD"],
    location=All,
    effectsgroups=[
        MONSTER_MOVE_ALWAYS,
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MODERATE_VISION,
        MONSTER_SHIELD_REGENERATION,
    ],
    icon="",
    graphic="icons/monsters/drone.png",
)

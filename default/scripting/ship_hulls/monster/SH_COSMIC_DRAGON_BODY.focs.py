from focs._conditions import All, InSystem, NumberOf, OwnedBy, Planet, Stealth
from focs._effects import AddSpecial, EffectsGroup, RemoveSpecial
from focs._enums import AnyEmpire, External, Internal
from focs._ship_hulls import Hull, Slot
from focs._sources import Source
from ship_hulls.monster.monster import HUNT_PLANETS, MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, GOOD_VISION, INFINITE_FUEL

Hull(
    name="SH_COSMIC_DRAGON_BODY",
    description="SH_COSMIC_DRAGON_BODY_DESC",
    speed=25,
    fuel=100,
    NoDefaultFuelEffect=True,
    stealth=5,
    structure=50000,
    slots=[
        Slot(type=External, position=(0.90, 0.70)),
        Slot(type=External, position=(0.30, 0.45)),
        Slot(type=External, position=(0.55, 0.30)),
        Slot(type=Internal, position=(0.50, 0.65)),
    ],
    buildcost=1,
    buildtime=1,
    producible=False,
    tags=["PEDIA_HULL_MONSTER"],
    location=All,
    effectsgroups=[
        HUNT_PLANETS,
        MONSTER_MOVE_ALWAYS,
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MONSTER_SHIELD_REGENERATION,
        EffectsGroup(
            scope=NumberOf(
                number=1,
                condition=Planet()
                & InSystem(id=Source.SystemID)
                & OwnedBy(affiliation=AnyEmpire)
                & Stealth(high=Source.Detection),
            ),
            activation=InSystem(),
            effects=[
                AddSpecial(name="NOVA_BOMB_ACTIVATOR_SPECIAL"),
                RemoveSpecial(name="SUPERNOVA_SPECIAL"),
            ],
        ),
        GOOD_VISION,
    ],
    icon="",
    graphic="icons/monsters/dragon-2.png",
)

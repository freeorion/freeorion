from focs._conditions import All, ContainedBy, Contains, IsSource, Planet, Random, System
from focs._effects import CreateShip, EffectsGroup
from focs._enums import AsteroidsType, External, Internal
from focs._ship_hulls import Hull, Slot
from ship_hulls.monster.monster import MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, GOOD_VISION, INFINITE_FUEL

Hull(
    name="SH_KRILL_4_BODY",
    description="SH_KRILL_4_BODY_DESC",
    speed=20,
    fuel=4,
    NoDefaultFuelEffect=True,
    stealth=15,
    structure=1000,
    slots=[
        Slot(type=Internal, position=(0.20, 0.15)),
        Slot(type=External, position=(0.80, 0.15)),
        Slot(type=External, position=(0.50, 0.50)),
        Slot(type=External, position=(0.20, 0.75)),
        Slot(type=External, position=(0.80, 0.75)),
    ],
    buildcost=1,
    buildtime=1,
    producible=False,
    tags=["PEDIA_HULL_MONSTER_KRILL"],
    location=All,
    effectsgroups=[
        EffectsGroup(
            scope=IsSource & ContainedBy(System & Contains(Planet(type=[AsteroidsType]))),
            activation=Random(probability=0.06),
            stackinggroup="KRILL_4_ACTION_STACK",
            effects=[
                CreateShip(designname="SM_KRILL_1"),
                # GenerateSitRepMessage
                #     message = "EFFECT_MONSTER_SPAWNING"
                #     label = "EFFECT_MONSTER_SPAWNING_LABEL"
                #     parameters = [
                #         tag = "predefinedshipdesign" data = "SM_KRILL_1"
                #         tag = "system" data = Source.SystemID
                #     ]
            ],
        ),
        MONSTER_MOVE_ALWAYS,
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MONSTER_SHIELD_REGENERATION,
        GOOD_VISION,
    ],
    icon="",
    graphic="icons/monsters/krill-4.png",
)

from focs._conditions import (
    All,
    InSystem,
    IsSource,
    Monster,
    Number,
    Object,
    Random,
    Ship,
    Star,
    System,
    Turn,
)
from focs._effects import CreateShip, EffectsGroup, GenerateSitRepMessage
from focs._enums import Blue, CanSee, External, Internal, Orange, Red, White, Yellow
from focs._ship_hulls import Hull, Slot
from focs._sources import LocalCandidate, Source
from ship_hulls.monster.monster import MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, INFINITE_FUEL, MODERATE_VISION

Hull(
    name="SH_FLOATER_BODY",
    description="SH_FLOATER_BODY_DESC",
    speed=20,
    fuel=3,
    NoDefaultFuelEffect=True,
    stealth=15,
    structure=20,
    slots=[
        Slot(type=External, position=(0.20, 0.15)),
        Slot(type=Internal, position=(0.50, 0.15)),
        Slot(type=External, position=(0.80, 0.15)),
    ],
    buildcost=1,
    buildtime=2,
    producible=False,
    tags=["PEDIA_HULL_MONSTER_TREE"],
    location=All,
    effectsgroups=[
        MONSTER_MOVE_ALWAYS,
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MODERATE_VISION,
        MONSTER_SHIELD_REGENERATION,
        EffectsGroup(  # in systems with no other monsters, spawn trees
            scope=(
                Object(id=Source.SystemID)
                & System
                & Star(type=[Blue, White, Yellow, Orange, Red])
                & Number(high=1, condition=Ship & Monster & InSystem(id=Source.SystemID))
            ),
            activation=(Turn(low=LocalCandidate.LastTurnActiveInBattle + 1) & InSystem() & Random(probability=0.1)),
            stackinggroup="TREE_GROWTH",
            effects=[
                CreateShip(designname="SM_TREE", name=Source.Name),
                GenerateSitRepMessage(
                    message="EFFECT_TREE",
                    label="EFFECT_TREE_LABEL",
                    icon="icons/monsters/tree.png",
                    parameters={"system": Source.SystemID},
                    affiliation=CanSee,
                    condition=IsSource,
                ),
            ],
        ),
    ],
    icon="",
    graphic="icons/monsters/floater.png",
)

from focs._conditions import (
    All,
    ContainedBy,
    Contains,
    DesignHasHull,
    Fleet,
    InSystem,
    IsSource,
    Number,
    NumberOf,
    Object,
    Planet,
    Random,
    Ship,
    Stationary,
    System,
    Turn,
    WithinStarlaneJumps,
)
from focs._effects import CreateShip, Destroy, EffectsGroup, SetDestination
from focs._enums import AsteroidsType, External, Internal
from focs._ship_hulls import Hull, Slot
from focs._sources import LocalCandidate, Source
from focs._value_refs import MaxOf
from ship_hulls.monster.monster import MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, INFINITE_FUEL, MODERATE_VISION

Hull(
    name="SH_KRILL_2_BODY",
    description="SH_KRILL_2_BODY_DESC",
    speed=30,
    fuel=6,
    NoDefaultFuelEffect=True,
    stealth=15,
    structure=40,
    slots=[
        Slot(type=Internal, position=(0.20, 0.15)),
        Slot(type=External, position=(0.80, 0.15)),
    ],
    buildcost=1,
    buildtime=1,
    producible=False,
    tags=["PEDIA_HULL_MONSTER_KRILL"],
    location=All,
    effectsgroups=[
        EffectsGroup(
            scope=(
                Object(id=Source.SystemID)
                & System
                & Number(
                    low=2,
                    high=3,
                    condition=Ship & InSystem(id=Source.SystemID) & DesignHasHull(name="SH_KRILL_2_BODY"),
                )
            ),
            activation=Turn(low=MaxOf(int, 60, LocalCandidate.LastTurnActiveInBattle + 1)) & InSystem(),
            stackinggroup="KRILL_2_ACTION_STACK",
            effects=[
                CreateShip(designname="SM_KRILL_3"),
                # GenerateSitRepMessage
                #     message = "EFFECT_MONSTER_SPAWNING"
                #     label = "EFFECT_MONSTER_SPAWNING_LABEL"
                #     parameters = [
                #         tag = "predefinedshipdesign" data = "SM_KRILL_3"
                #         tag = "system" data = Source.SystemID
                #     ]
            ],
        ),
        EffectsGroup(
            scope=(
                Number(
                    low=2,
                    condition=InSystem(id=Source.SystemID) & Ship & DesignHasHull(name="SH_KRILL_2_BODY"),
                )
                & NumberOf(
                    number=2,
                    condition=InSystem(id=Source.SystemID) & Ship & DesignHasHull(name="SH_KRILL_2_BODY"),
                )
            ),
            activation=Turn(low=MaxOf(int, 60, LocalCandidate.LastTurnActiveInBattle + 1)) & InSystem(),
            effects=Destroy,
        ),
        EffectsGroup(
            scope=IsSource & ContainedBy(System & Contains(Planet(type=[AsteroidsType]))),
            activation=Turn(low=MaxOf(int, 60, LocalCandidate.LastTurnActiveInBattle + 1))
            & Random(probability=0.15)
            & InSystem(),
            stackinggroup="KRILL_2_ACTION_STACK",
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
        MODERATE_VISION,
        MONSTER_SHIELD_REGENERATION,
        EffectsGroup(
            scope=Object(id=Source.FleetID) & Fleet & Stationary,
            activation=Random(probability=0.70),
            stackinggroup="KRILL_2_ACTION_STACK",
            effects=SetDestination(
                destination=System & WithinStarlaneJumps(jumps=1, condition=IsSource) & ~InSystem(id=Source.SystemID)
            ),
        ),
    ],
    icon="",
    graphic="icons/monsters/krill-2.png",
)

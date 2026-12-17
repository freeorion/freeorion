from focs._conditions import (
    All,
    ContainedBy,
    Contains,
    InSystem,
    IsSource,
    NumberOf,
    OwnedBy,
    Planet,
    Random,
    System,
    Turn,
    WithinStarlaneJumps,
)
from focs._effects import (
    AddSpecial,
    CreateShip,
    Destroy,
    EffectsGroup,
    GenerateSitRepMessage,
)
from focs._enums import AnyEmpire, AsteroidsType, Core, External, Internal
from focs._ship_hulls import Hull, Slot
from focs._sources import Source
from focs._value_refs import MaxOf
from ship_hulls.monster.monster import MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, INFINITE_FUEL, MODERATE_VISION

Hull(
    name="SH_JUGGERNAUT_1_BODY",
    description="SH_JUGGERNAUT_1_BODY_DESC",
    speed=30,
    fuel=3,
    NoDefaultFuelEffect=True,
    stealth=5,
    structure=30,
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
        EffectsGroup(  # remove self and recreate on first turn, so that it starts with age 0
            scope=IsSource,
            activation=Turn(high=1),
            effects=[
                CreateShip(designname="SM_JUGGERNAUT_1"),
                Destroy,
            ],
        ),
        EffectsGroup(
            scope=NumberOf(
                number=2,
                condition=Planet()
                & Planet(type=[AsteroidsType])
                & ~WithinStarlaneJumps(
                    jumps=4,
                    condition=System & Contains(Planet() & OwnedBy(affiliation=AnyEmpire)),
                ),
            ),
            activation=~Turn(low=1),
            stackinggroup="GAME_START_MOD_STACK",
            effects=AddSpecial(name="JUGGERNAUT_NEST_SPECIAL"),
        ),
        MONSTER_MOVE_ALWAYS,
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MONSTER_SHIELD_REGENERATION,
        EffectsGroup(
            scope=IsSource,
            activation=(
                InSystem()
                & Turn(low=MaxOf(int, 30, Source.LastTurnActiveInBattle + 1))
                & ContainedBy(Contains(Planet(type=[AsteroidsType])))
                & Random(probability=Source.Age * 0.01 - 0.1)
            ),
            effects=[
                CreateShip(designname="SM_JUGGERNAUT_2", empire=Source.Owner, name=Source.Name),
                Destroy,
                GenerateSitRepMessage(
                    message="EFFECT_TAME_MONSTER_MATURED",
                    label="EFFECT_TAME_MONSTER_MATURED_LABEL",
                    icon="icons/monsters/juggernaut-2.png",
                    parameters={"system": Source.SystemID, "predefinedshipdesign": "SM_JUGGERNAUT_2"},
                    empire=Source.Owner,
                ),
            ],
        ),
        MODERATE_VISION,
    ],
    icon="",
    graphic="icons/monsters/juggernaut-1.png",
)

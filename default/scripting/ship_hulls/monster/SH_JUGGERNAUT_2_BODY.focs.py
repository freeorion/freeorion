from focs._conditions import All, ContainedBy, Contains, InSystem, IsSource, Planet, Random, Turn
from focs._effects import CreateShip, Destroy, EffectsGroup, GenerateSitRepMessage, SetCapacity, SetMaxCapacity
from focs._enums import AsteroidsType, Core, External, Internal
from focs._ship_hulls import Hull, Slot
from focs._sources import Source
from focs._value_refs import MaxOf, MinOf, Value
from macros.misc_pre import SHIP_WEAPON_DAMAGE_FACTOR
from ship_hulls.monster.monster import MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, GOOD_VISION, INFINITE_FUEL

Hull(
    name="SH_JUGGERNAUT_2_BODY",
    description="SH_JUGGERNAUT_2_BODY_DESC",
    speed=25,
    fuel=2,
    NoDefaultFuelEffect=True,
    stealth=5,
    structure=200,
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
            activation=(
                InSystem()
                & Turn(low=MaxOf(int, 60, Source.LastTurnActiveInBattle + 1))
                & ContainedBy(Contains(Planet(type=[AsteroidsType])))
                & Random(probability=Source.Age * 0.01 - 0.1)
            ),
            effects=[
                CreateShip(designname="SM_JUGGERNAUT_3", empire=Source.Owner, name=Source.Name),
                Destroy,
                GenerateSitRepMessage(
                    message="EFFECT_TAME_MONSTER_MATURED",
                    label="EFFECT_TAME_MONSTER_MATURED_LABEL",
                    icon="icons/monsters/juggernaut-3.png",
                    parameters={"system": Source.SystemID, "predefinedshipdesign": "SM_JUGGERNAUT_3"},
                    empire=Source.Owner,
                ),
            ],
        ),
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
        GOOD_VISION,
    ],
    icon="",
    graphic="icons/monsters/juggernaut-2.png",
)

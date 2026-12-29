from focs._conditions import (
    All,
    HasTag,
    IsSource,
    NumberOf,
    OwnerHasTech,
    Random,
    Ship,
    WithinStarlaneJumps,
)
from focs._effects import EffectsGroup, SetOwner
from focs._enums import External, Internal
from focs._ship_hulls import Hull, Slot
from focs._sources import Source
from ship_hulls.monster.monster import HUNT_SHIPS, MONSTER_MOVE_ALWAYS, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import (
    ADD_HULL_FUEL_TO_MAX_FUEL_METER,
    EXCELLENT_VISION,
    INFINITE_FUEL,
)

Hull(
    name="SH_PSIONIC_SNOWFLAKE_BODY",
    description="SH_PSIONIC_SNOWFLAKE_BODY_DESC",
    speed=300,
    fuel=100,
    NoDefaultFuelEffect=True,
    stealth=25,
    structure=1800,
    slots=[
        Slot(type=External, position=(0.20, 0.15)),
        Slot(type=External, position=(0.40, 0.15)),
        Slot(type=External, position=(0.60, 0.15)),
        Slot(type=Internal, position=(0.50, 0.65)),
    ],
    buildcost=1,
    buildtime=1,
    producible=False,
    tags=["PEDIA_HULL_MONSTER_SNOWFLAKE", "SNOWFLAKE_HULL"],
    location=All,
    effectsgroups=[
        HUNT_SHIPS,
        MONSTER_MOVE_ALWAYS,
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MONSTER_SHIELD_REGENERATION,
        EXCELLENT_VISION,
        EffectsGroup(
            scope=NumberOf(
                number=4,
                condition=Ship
                & WithinStarlaneJumps(jumps=1, condition=IsSource)
                &
                # @content_tag{ORGANIC} Can lose ownership of ships with tag to ships with this hull within 1 starlane jump
                HasTag(name="ORGANIC"),
            ),
            activation=Random(probability=0.2),
            effects=SetOwner(empire=Source.Owner),
        ),
        EffectsGroup(
            scope=NumberOf(
                number=12,
                condition=Ship
                & WithinStarlaneJumps(jumps=1, condition=IsSource)
                & HasTag(name="ORGANIC")
                &
                # @content_tag{TELEPATHIC} Prevents increased chance of ownership loss of ships with ORGANIC tag to ships with this hull
                ~HasTag(name="TELEPATHIC")
                & ~OwnerHasTech(name="LRN_PSY_DOM"),
            ),
            activation=Random(probability=0.8),
            effects=SetOwner(empire=Source.Owner),
        ),
    ],
    icon="",
    graphic="icons/monsters/snowflake-4.png",
)

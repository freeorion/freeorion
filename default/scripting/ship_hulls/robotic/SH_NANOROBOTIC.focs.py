from focs._conditions import Contains, InSystem, IsBuilding, IsSource, OwnedBy, Planet, Structure, Turn
from focs._effects import EffectsGroup, SetStructure
from focs._enums import External, Internal
from focs._ship_hulls import Hull, Slot
from focs._sources import LocalCandidate, Source
from focs._value_refs import Value
from macros.upkeep import FLEET_UPKEEP_MULTIPLICATOR, SHIP_HULL_COST_MULTIPLIER
from ship_hulls.ship_hulls import (
    ADD_HULL_FUEL_TO_MAX_FUEL_METER,
    AVERAGE_BASE_FUEL_REGEN,
    AVERAGE_FUEL_EFFICIENCY,
    REGULAR_HULL_DETECTION,
    SCAVANGE_FUEL_UNOWNED,
    UNOWNED_GOOD_VISION,
    UNOWNED_MOVE,
)

Hull(
    name="SH_NANOROBOTIC",
    description="SH_NANOROBOTIC_DESC",
    speed=80,
    fuel=1.5,
    NoDefaultFuelEffect=True,
    stealth=5,
    structure=30,
    slots=[
        Slot(type=External, position=(0.10, 0.25)),
        Slot(type=External, position=(0.25, 0.25)),
        Slot(type=External, position=(0.40, 0.15)),
        Slot(type=External, position=(0.55, 0.15)),
        Slot(type=External, position=(0.70, 0.25)),
        Slot(type=External, position=(0.85, 0.25)),
        Slot(type=Internal, position=(0.45, 0.50)),
    ],
    buildcost=50 * FLEET_UPKEEP_MULTIPLICATOR * SHIP_HULL_COST_MULTIPLIER,
    buildtime=2,
    tags=["ROBOTIC_HULL", "PEDIA_HULL_LINE_ROBOTIC", "AVERAGE_FUEL_EFFICIENCY"],
    location=(
        Planet()
        & OwnedBy(empire=Source.Owner)
        & Contains(IsBuilding(name="BLD_SHIPYARD_CON_NANOROBO") & OwnedBy(empire=Source.Owner))
        & Contains(IsBuilding(name="BLD_SHIPYARD_BASE") & OwnedBy(empire=Source.Owner))
        & Contains(IsBuilding(name="BLD_SHIPYARD_ORBITAL_DRYDOCK") & OwnedBy(empire=Source.Owner))
    ),
    effectsgroups=[
        EffectsGroup(
            scope=IsSource
            & (~InSystem() | (InSystem() & Turn(low=LocalCandidate.System.LastTurnBattleHere + 1)))
            & Structure(high=LocalCandidate.MaxStructure - 0.001),
            activation=Turn(low=Source.CreationTurn + 1),
            effects=SetStructure(value=Value + Value),
        ),
        *AVERAGE_FUEL_EFFICIENCY,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        *AVERAGE_BASE_FUEL_REGEN,
        REGULAR_HULL_DETECTION,
        SCAVANGE_FUEL_UNOWNED,
        UNOWNED_GOOD_VISION,
        UNOWNED_MOVE,
    ],
    icon="icons/ship_hulls/nano_robotic_hull_small.png",
    graphic="hulls_design/nano_robotic_hull.png",
)

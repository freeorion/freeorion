from focs._conditions import Contains, IsBuilding, OwnedBy, Planet
from focs._enums import Core, External, Internal
from focs._ship_hulls import Hull, Slot
from focs._sources import Source
from macros.upkeep import FLEET_UPKEEP_MULTIPLICATOR, SHIP_HULL_COST_MULTIPLIER
from ship_hulls.robotic.robotic import ROBOTIC_REPAIR
from ship_hulls.ship_hulls import (
    ADD_HULL_FUEL_TO_MAX_FUEL_METER,
    AVERAGE_BASE_FUEL_REGEN,
    BAD_FUEL_EFFICIENCY,
    REGULAR_HULL_DETECTION,
    SCAVANGE_FUEL_UNOWNED,
    UNOWNED_GOOD_VISION,
    UNOWNED_MOVE,
)

Hull(
    name="SH_TITANIC",
    description="SH_TITANIC_DESC",
    speed=80,
    fuel=1.2,
    NoDefaultFuelEffect=True,
    stealth=-35,
    structure=160,
    slots=[
        Slot(type=External, position=(0.10, 0.15)),
        Slot(type=External, position=(0.20, 0.15)),
        Slot(type=External, position=(0.30, 0.15)),
        Slot(type=External, position=(0.40, 0.15)),
        Slot(type=External, position=(0.50, 0.15)),
        Slot(type=External, position=(0.60, 0.15)),
        Slot(type=External, position=(0.70, 0.15)),
        # Slot(type=External, position=(0.80, 0.15),
        Slot(type=External, position=(0.85, 0.50)),
        Slot(type=External, position=(0.10, 0.85)),
        Slot(type=External, position=(0.20, 0.85)),
        Slot(type=External, position=(0.30, 0.85)),
        Slot(type=External, position=(0.40, 0.85)),
        Slot(type=External, position=(0.50, 0.85)),
        Slot(type=External, position=(0.60, 0.85)),
        Slot(type=External, position=(0.70, 0.85)),
        # Slot(type=External, position=(0.80, 0.85),
        Slot(type=Internal, position=(0.30, 0.50)),
        Slot(type=Internal, position=(0.60, 0.50)),
        Slot(type=Internal, position=(0.70, 0.50)),
        Slot(type=Core, position=(0.45, 0.50)),
    ],
    buildcost=180 * FLEET_UPKEEP_MULTIPLICATOR * SHIP_HULL_COST_MULTIPLIER,
    buildtime=5,
    tags=["ROBOTIC_HULL", "PEDIA_HULL_LINE_ROBOTIC", "BAD_FUEL_EFFICIENCY"],
    location=(
        Planet()
        & OwnedBy(empire=Source.Owner)
        & Contains(IsBuilding(name="BLD_SHIPYARD_CON_GEOINT") & OwnedBy(empire=Source.Owner))
        & Contains(IsBuilding(name="BLD_SHIPYARD_BASE") & OwnedBy(empire=Source.Owner))
        & Contains(IsBuilding(name="BLD_SHIPYARD_ORBITAL_DRYDOCK") & OwnedBy(empire=Source.Owner))
    ),
    effectsgroups=[
        ROBOTIC_REPAIR,
        *BAD_FUEL_EFFICIENCY,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        *AVERAGE_BASE_FUEL_REGEN,
        REGULAR_HULL_DETECTION,
        SCAVANGE_FUEL_UNOWNED,
        UNOWNED_GOOD_VISION,
        UNOWNED_MOVE,
    ],
    icon="icons/ship_hulls/titanic_hull_small.png",
    graphic="hulls_design/titanic_hull.png",
)

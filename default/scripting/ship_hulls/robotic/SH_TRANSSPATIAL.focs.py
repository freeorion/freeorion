from focs._conditions import Contains, IsBuilding, OwnedBy, Planet
from focs._enums import Core, External
from focs._ship_hulls import Hull, Slot
from focs._sources import Source
from macros.upkeep import FLEET_UPKEEP_MULTIPLICATOR, SHIP_HULL_COST_MULTIPLIER
from ship_hulls.robotic.robotic import ROBOTIC_REPAIR
from ship_hulls.ship_hulls import (
    ADD_HULL_FUEL_TO_MAX_FUEL_METER,
    AVERAGE_BASE_FUEL_REGEN,
    GOOD_FUEL_EFFICIENCY,
    GOOD_HULL_DETECTION,
    SCAVANGE_FUEL_UNOWNED,
    UNOWNED_GOOD_VISION,
    UNOWNED_MOVE,
)

Hull(
    name="SH_TRANSSPATIAL",
    description="SH_TRANSSPATIAL_DESC",
    speed=80,
    fuel=3,
    NoDefaultFuelEffect=True,
    stealth=15,
    structure=9,
    slots=[
        Slot(type=External, position=(0.40, 0.50)),
        Slot(type=Core, position=(0.60, 0.50)),
    ],
    buildcost=10 * FLEET_UPKEEP_MULTIPLICATOR * SHIP_HULL_COST_MULTIPLIER,
    buildtime=3,
    tags=["ROBOTIC_HULL", "PEDIA_HULL_LINE_ROBOTIC", "GOOD_FUEL_EFFICIENCY"],
    location=(
        Planet()
        & OwnedBy(empire=Source.Owner)
        & Contains(IsBuilding(name="BLD_SHIPYARD_BASE") & OwnedBy(empire=Source.Owner))
        & Contains(IsBuilding(name="BLD_SHIPYARD_ORBITAL_DRYDOCK") & OwnedBy(empire=Source.Owner))
    ),
    effectsgroups=[
        ROBOTIC_REPAIR,
        *GOOD_FUEL_EFFICIENCY,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        *AVERAGE_BASE_FUEL_REGEN,
        GOOD_HULL_DETECTION,
        SCAVANGE_FUEL_UNOWNED,
        UNOWNED_GOOD_VISION,
        UNOWNED_MOVE,
    ],
    icon="icons/ship_hulls/trans_spatial_hull_small.png",
    graphic="hulls_design/trans_spatial_hull.png",
)

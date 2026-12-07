from focs._conditions import All, InSystem, NumberOf, OwnedBy, Ship
from focs._effects import EffectsGroup, GenerateSitRepMessage, SetFuel
from focs._enums import AnyEmpire, External
from focs._ship_hulls import Hull, Slot
from focs._sources import Source, Target
from focs._value_refs import Value
from ship_hulls.monster.monster import MONSTER_MOVE, MONSTER_SHIELD_REGENERATION
from ship_hulls.ship_hulls import ADD_HULL_FUEL_TO_MAX_FUEL_METER, INFINITE_FUEL

Hull(
    name="SH_DAMPENING_CLOUD_BODY",
    description="SH_DAMPENING_CLOUD_BODY_DESC",
    speed=20,
    fuel=1,
    NoDefaultFuelEffect=True,
    stealth=45,
    structure=5000,
    slots=[
        Slot(type=External, position=(0.60, 0.45)),
    ],
    buildcost=1,
    buildtime=1,
    producible=False,
    tags=["PEDIA_HULL_MONSTER"],
    location=All,
    effectsgroups=[
        INFINITE_FUEL,
        ADD_HULL_FUEL_TO_MAX_FUEL_METER,
        MONSTER_SHIELD_REGENERATION,
        MONSTER_MOVE(0.10, True),
        EffectsGroup(
            scope=NumberOf(
                number=1,
                condition=Ship & InSystem(id=Source.SystemID) & OwnedBy(affiliation=AnyEmpire),
            ),
            activation=InSystem(),
            effects=[
                SetFuel(value=Value - 99),
                GenerateSitRepMessage(
                    message="EFFECT_DAMP_CLOUD",
                    label="EFFECT_DAMP_CLOUD_LABEL",
                    icon="icons/monsters/dampening-cloud.png",
                    parameters={
                        "ship": Target.ID,
                        "system": Source.SystemID,
                        "predefinedshipdesign": "SM_DAMPENING_CLOUD",
                    },
                    empire=Target.Owner,
                ),
            ],
        ),
    ],
    icon="",
    graphic="",
)

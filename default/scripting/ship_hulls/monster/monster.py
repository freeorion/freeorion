from focs._conditions import (
    ContainedBy,
    Contains,
    Fleet,
    IsBuilding,
    IsSource,
    Object,
    Planet,
    Random,
    Stationary,
    System,
    Turn,
    Unowned,
    WithinStarlaneJumps,
)
from focs._effects import EffectsGroup, SetDestination, SetShield, SetStealth
from focs._enums import GasGiantType
from focs._sources import Source, Target
from focs._value_refs import CurrentTurn, GameRule, Value
from macros.priorities import AFTER_ALL_TARGET_MAX_METERS_PRIORITY

MONSTER_SHIELD_REGENERATION = EffectsGroup(  # Increase shields to max when not in battle
    scope=IsSource,
    activation=(Source.LastTurnActiveInBattle < CurrentTurn),
    stackinggroup="SHIELD_REGENERATION_EFFECT",
    priority=AFTER_ALL_TARGET_MAX_METERS_PRIORITY,
    effects=SetShield(value=Target.MaxShield),
)

MONSTER_MOVE_ALWAYS = EffectsGroup(
    scope=Object(id=Source.FleetID) & Fleet,
    activation=(
        Turn(low=10)
        & Stationary
        & Unowned
        & ((GameRule(type=int, name="RULE_WANDERING_MONSTERS_CAN_STOP_INSYSTEM") == 0) | Random(probability=0.7))
    ),
    stackinggroup="MONSTER_FLEET_MOVE_STACK",
    accountinglabel="MONSTER_MOVE_ALWAYS_LABEL",
    effects=SetDestination(
        destination=System
        & ~Object(id=Source.SystemID)
        & WithinStarlaneJumps(jumps=1, condition=IsSource)
        & ~Contains(IsBuilding(name="BLD_EXPERIMENTOR_OUTPOST"))
    ),
)

GAS_GIANT_STEALTH_BONUS = EffectsGroup(
    scope=IsSource,
    activation=ContainedBy(Object(id=Source.SystemID) & Contains(Planet(type=[GasGiantType]))),
    accountinglabel="GAS_GIANT_STEALTH",
    effects=SetStealth(value=Value + 20),
)

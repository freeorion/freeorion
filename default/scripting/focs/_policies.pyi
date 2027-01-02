from focs._effects import _Item
from focs._types import _EffectGroup, _FloatParam

def Policy(
    *,
    name: str,
    description: str,
    short_description: str,
    category: str,
    adoptioncost: _FloatParam,
    prerequisites: list[str] | None = None,
    exclusions: list[str] | None = None,
    unlock: list[_Item] | None = None,
    effectsgroups: list[_EffectGroup] | None = None,
    graphic: str,
) -> None: ...

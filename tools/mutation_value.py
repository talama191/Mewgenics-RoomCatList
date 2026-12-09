"""How much a mutation is worth, as one number and a tier.

Every effect in a mutation definition is priced here, from the real game data, in "points" where
one point of Strength, Dexterity, Constitution or Intelligence is worth 3. The total is bent
upward so one strong effect outranks several small ones, then cut into tiers.

The planner already weighs the stats and the six aspects in build_trait_catalog.py by class.
`rate` returns only the difference between this model and that class-less sum, so the planner
adds it on top and a class-less cat scores exactly the power computed here.

All prices are estimates. Change the tables and rebuild; nothing else needs editing.
"""

# STR DEX CON INT SPD CHA LCK, the same weights the planner uses for a class-less cat.
GENERAL_STAT_WEIGHTS = (3, 3, 3, 3, 4, 2, 2)
GENERAL_ASPECT_WEIGHT = 2
ALL_STATS_UP = sum(GENERAL_STAT_WEIGHTS)

TIER_NAMES = ('Bad', 'Plain', 'Useful', 'Strong', 'Elite')
# Bent power at which each tier above Plain starts. Below zero, or a birth defect, is Bad.
TIER_FLOORS = (7, 12, 20)

# A conditional passive is worth a fraction of the same effect always on.
WET_FACTOR = 0.4
BLEEDING_FACTOR = 0.35

DIRECT_POINTS = {'shield': 1.3, 'divine_shield': 8, 'health_regen': 4, 'mana_regen': 6, 'speed': 8}

# Points per stack for the statuses an attack can add. Chance-based riders scale by their chance.
RIDER_POINTS = {'Bleed': 5, 'Burn': 5, 'Poison': 4, 'Bruise': 5, 'Slow': 4, 'Freeze': 6, 'Stun': 6,
                'Fear': 4, 'Knockback': 3, 'KnockUpAndAway': 4, 'Immobile': 5, 'Petrify': 6,
                'FlatLeech': 6, 'ChangeTile': 1, 'Fury': 30}
CHANCE_RIDER_FACTOR = 24

# Points per unit for what a trigger grants (turn start/end, taking damage, battle end ...).
STATUS_POINTS = {'SpeedUp': 8, 'IntelligenceUp': 6, 'RandomStatUp': 6, 'RandomStatDown': -3, 'LuckUp': 2,
                 'Charge': 2.5, 'RangeUp': 2, 'DamageUp': 3, 'PermanentIntelligence': 14, 'ManaGain': 1,
                 'HealthRegenUp': 4, 'Brace': 3, 'Shield': 1, 'HealthGain': 1, 'RandomMagicMissile': 0.5, 'AddMovement': 8, 'AddManaRegen': 6,
                 'MissChance': -0.4, 'AllStatsUp': ALL_STATS_UP, 'Thorns': 3, 'ChangeTilesUnder': 0,
                 'FindItemFromPool': 8, 'RandomStatusFromPool': 4}

# What a summon or pickup is worth, before multiplying by its chance.
SPAWN_POINTS = {'CharmedFly': 6, 'CharmedKitten': 5, 'CharmedFlea': 5, 'CharmedMaggot': 5, 'Coin': 2,
                'RandomPickup': 6, 'RandomFoodPickup': 2, 'SmallRock': 1}

STATUS_TRIGGERS = ('StatusEachTurnBegin', 'StatusEachTurnEnd', 'StatusOnTookDamage', 'StatusOnKill',
                   'StatusOnEndMove', 'StatusIfDidntMove', 'StatusOnTookDamageFromAbility',
                   'StatusOnBattleEnd', 'StatusKilledCharacters', 'StatusIfUnusedMovePoints',
                   'PassiveWhenAtFullMana', 'StatusOnCastSpell', 'StatusEveryXSpellCasts')
# Points per unit for plain numeric passives (value x points).
PER_UNIT = {'Thorns': 3, 'PoisonThorns': 3, 'BleedThorns': 3, 'KineticSpikes': 3, 'Brace': 3,
            'DamageUp': 3, 'BoostWeaponDamage': 5, 'AddKnockbackDamage': 3, 'AddDamageToElementDamage': 2,
            'AddBonusRange': 10, 'AddBonusMeleeRange': 6, 'MakeBasicAttackPull': 3, 'AddMovement': 8,
            'HealthRegenUp': 4, 'AddManaRegen': 6, 'FlatHealWhenDealDamage': 4, 'Quivered': 6,
            'GainManaWhenAnythingDies': 4, 'AddLevelUpRerolls': 4, 'AlphaTurns': 24, 'RandomStatUp': 6, 'ExtraBackflips': 0,
            'AddLootMultiplier': 8, 'ExtraBasicAttacks': 3, 'Trample': 2.5, 'BasicAttackCantMiss': 6}
FLAT = {'BackstabImmunity': 3, 'KnockbackImmunity': 2, 'IgnoreTiles': 3, 'WaterWalk': 2,
        'FreePathfindElement': 1, 'ShowHiddenThings': 3, 'CanRemoveCursedItems': 2, 'ConjureBonusAbility': 4,
        'SpawnOnDowned': 3, 'EquipTemporaryItem': 2, 'EquipRandomTemporaryItemFromPool': 3, 'StatusOnDie': 2,
        'StatusEachRoundEnd': 4, 'AbilityReaction': 4, 'MoveAwayFromDamageSource': 2, 'ClassManaCostReduction': 3,
        'ManaCostReduction': 4, 'MulticlassLevelUp': 4, 'ElementImmune': 3, 'AddElementsToBasicAttack': 2,
        # Penalties.
        'Immobile': -6, 'Slow': -6, 'Blind': -6, 'DepressionAura': -4, 'Vegan': -6, 'BackstabFront': -3,
        'MoveWhenDamaged': -1}
# Penalty stacks that read as "start each battle with N of this".
START_PENALTY = {'Bruise': 5, 'Bleed': 3, 'Poison': 3, 'Confusion': 2.5}
MOVEMENT_OVERRIDES = {'BasicJump': 6, 'BasicDig': 5, 'ToadJump_BasicMove': 6, 'Shadowstep': 7}


def number(value, default=0.0):
    """Read a GON scalar such as '25%', '3', '.5', or a ['[', '1', '3', ']'] range (its mean)."""
    if isinstance(value, list):
        parts = [number(part, None) for part in value if part not in ('[', ']')]
        parts = [part for part in parts if part is not None]
        if len(parts) == 2:
            return (parts[0] + parts[1]) / 2
        return parts[-1] if parts else default
    if not isinstance(value, str):
        return default
    text = value.strip().rstrip(',')
    try:
        return float(text[:-1]) / 100 if text.endswith('%') else float(text)
    except ValueError:
        return default


def chance_of(value):
    """A chance from '25%', '0.1', '10', or a ['[', '1,', '0.1', ']'] (count, chance) pair."""
    if isinstance(value, list):
        parts = [number(part, None) for part in value if part not in ('[', ']')]
        return parts[-1] if parts else 1.0
    chance = number(value, 1.0)
    return chance if chance <= 1 else chance / 100


def rider_points(riders):
    """Statuses an attack adds, each priced by kind and stacks or by its chance."""
    if isinstance(riders, str):
        return RIDER_POINTS.get(riders, 3)
    if not isinstance(riders, dict):
        return 0.0
    total = 0.0
    for status, value in riders.items():
        if isinstance(value, list):
            total += CHANCE_RIDER_FACTOR * chance_of(value) * RIDER_POINTS.get(status, 3) / 5
        elif isinstance(value, dict):
            total += RIDER_POINTS.get(status, 3)
        elif status == 'Fury':
            total += RIDER_POINTS['Fury'] * chance_of(value)
        else:
            total += RIDER_POINTS.get(status, 3) * min(2.0, max(1.0, abs(number(value, 1))))
    return total


def status_points(statuses):
    """Points for the block of statuses a trigger grants."""
    if not isinstance(statuses, dict):
        return 0.0
    total = 0.0
    for key, value in statuses.items():
        if key.startswith('Conditional_'):
            odds = chance_of(value.get('odds', '1')) if isinstance(value, dict) else 1.0
            total += status_points(value) * odds
        elif key == 'AutoReanimate':
            total += 12
        elif key == 'Quivered':
            total += 40 * chance_of(value)
        elif key == 'MoveQuivered':
            total += 25 * chance_of(value)
        elif key in STATUS_POINTS:
            total += STATUS_POINTS[key] * number(value, 1)
    # "Every X spell casts" pays out once per X casts, so spread it over a typical battle.
    if 'stacks' in statuses:
        total /= max(1.0, number(statuses['stacks'], 1.0) / 2)
    return total


def inner_points(passives):
    """Worth of a block of passives granted by a conditional passive."""
    if not isinstance(passives, dict):
        return 0.0
    total = 0.0
    for key, value in passives.items():
        if key == 'StatusEachTurnEnd':
            total += status_points(value)
        elif key in STATUS_POINTS:
            total += STATUS_POINTS[key] * number(value, 1)
    return total


def spawn_points(spawn, weight):
    # "good: false" marks hostile or neutral spawns; they are flavor or hazards.
    if spawn.get('good') == 'false':
        return 0.0
    count = max(1.0, number(spawn.get('number', '1'), 1.0) * 0.7)
    return SPAWN_POINTS.get(spawn.get('object', ''), 1) * chance_of(spawn.get('chance', '100%')) * weight * count


def passive_points(key, value):
    if key == 'DodgeChance':
        return 0.7 * 100 * chance_of(value) if isinstance(value, str) and value.endswith('%') else 70 * number(value)
    if key == 'DodgeChance_Status':
        return 0.7 * number(value)
    if key == 'CritChanceUp':
        return 0.5 * number(value)
    if key == 'ReflectProjectiles':
        return 12 * chance_of(value)
    if key == 'CounterAttack' and isinstance(value, dict):
        return 24 * chance_of(value.get('chance', '0'))
    if key in ('AddStatusToBasicAttack', 'AddStatusToBasicMeleeAttack', 'AddTemporaryEffectsToBasicAttack'):
        return rider_points(value) * (0.8 if key == 'AddStatusToBasicMeleeAttack' else 1.0)
    if key == 'StatusImmunity':
        kinds = [part for part in value if part not in ('[', ']')] if isinstance(value, list) else [value]
        return min(6, 2 * len(kinds))
    if key in ('ReplaceBasicMove', 'ReplaceBasicMove_Mutation'):
        return MOVEMENT_OVERRIDES.get(value, 0) if isinstance(value, str) else 0
    if key in START_PENALTY:
        return -START_PENALTY[key] * abs(number(value))
    if key == 'MissChance':
        return -0.4 * abs(number(value))
    if key == 'AddCorpseHealth':
        return min(3, 0.25 * number(value))
    if key == 'AddInitiative':
        return 0.1 * number(value)
    if key == 'StatusIfDidntMove':
        return 0.5 * status_points(value)
    if key in STATUS_TRIGGERS:
        return status_points(value)
    if key == 'RevengeDamage' and isinstance(value, dict):
        return 0.8 * rider_points(value.get('effects'))
    if key == 'MeleeRevengeDamage' and isinstance(value, dict):
        return 1.5 * number(value.get('knockback'), 0) + 3 * number(value.get('damage'), 0)
    if key == 'ChanceToBackflip' and isinstance(value, dict):
        return 20 * chance_of(value.get('chance', '0'))
    if key == 'BackflipWhenTargeted' and isinstance(value, dict):
        return 1.5 * number(value.get('stacks'), 1)
    if key == 'StatusOnEatFood':
        return 0.5 * status_points(value)
    if key == 'StatusEveryXSpellCastsEachTurn':
        return status_points(value)
    if key == 'StatusOnAllyCatDeath':
        return 0.6 * status_points(value)
    if key == 'PassiveWhenAffectedByElement' and isinstance(value, dict):
        return inner_points(value.get('passives')) * WET_FACTOR
    if key == 'PassiveWhileHasStatus' and isinstance(value, dict):
        return inner_points(value.get('passives')) * BLEEDING_FACTOR
    if key == 'SpawnThingOnDamage' and isinstance(value, dict):
        return spawn_points(value, 0.7)
    if key in ('SpawnEachTurn', 'SpawnOnBattleStartRandomEmptyTile', 'SpawnExtraThingsOnBattleStart') and isinstance(value, dict):
        return spawn_points(value, 1.0)
    if key in PER_UNIT:
        return PER_UNIT[key] * number(value, 1)
    return FLAT.get(key, 0.0)


def effect_points(definition):
    """Points for every effect that is not one of the seven stats."""
    total = 0.0
    for key, weight in DIRECT_POINTS.items():
        total += weight * number(definition.get(key), 0.0)
    if definition.get('override_move') in MOVEMENT_OVERRIDES:
        total += MOVEMENT_OVERRIDES[definition['override_move']]
    if definition.get('attack') == 'FetusSpit':
        total += 4
    passives = definition.get('passives', {})
    if isinstance(passives, dict):
        for key, value in passives.items():
            if value in ('0', 'false', 'None', ''):
                continue
            total += passive_points(key, value)
    return total


def bend(raw):
    """Make strong results worth much more than their share of small ones."""
    return raw + round(raw * raw / 16) if raw > 0 else raw


def tier_of(power, bad):
    if bad or power < 0:
        return 0
    return 1 + sum(power >= floor for floor in TIER_FLOORS)


def power_of(definition, stat_delta):
    raw = sum(w * d for w, d in zip(GENERAL_STAT_WEIGHTS, stat_delta)) + effect_points(definition)
    return bend(round(raw))


def rate(definition, stat_delta, mechanics, bad):
    """Return (bonus, tier, special).

    The planner adds `bonus` to its class-weighted stat and aspect points when it values a mutation
    for breeding. `special` is the same correction without the stats, for fighting: a cat's real
    stats already include its mutation stats, so only the other effects are added on top.
    """
    aspects = GENERAL_ASPECT_WEIGHT * sum(mechanics)
    base = sum(w * d for w, d in zip(GENERAL_STAT_WEIGHTS, stat_delta)) + aspects
    power = power_of(definition, stat_delta)
    special = max(-40, min(40, round(effect_points(definition)) - aspects))
    return power - base, tier_of(power, bad), special

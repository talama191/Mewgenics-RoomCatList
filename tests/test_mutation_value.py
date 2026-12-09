from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from mutation_value import TIER_NAMES, bend, chance_of, number, power_of, rate, tier_of
from build_trait_catalog import GameArchive, game_directory, load_catalog, mutation_mechanics


def rated(definition, bad=False):
    delta = tuple(int(definition.get(stat, 0)) for stat in ('str', 'dex', 'con', 'int', 'spd', 'cha', 'lck'))
    mechanics = mutation_mechanics(definition)
    bonus, tier, special = rate(definition, delta, mechanics, bad)
    base = sum(w * d for w, d in zip((3, 3, 3, 3, 4, 2, 2), delta)) + 2 * sum(mechanics)
    return base + bonus, tier, special


class MutationValueTests(unittest.TestCase):
    def test_parses_game_numbers(self):
        self.assertEqual(number('25%'), 0.25)
        self.assertEqual(number(['[', '1', '3', ']']), 2)
        self.assertEqual(chance_of(['[', '1,', '.05', ']']), 0.05)
        self.assertEqual(chance_of('10'), 0.1)
        self.assertEqual(chance_of('10%'), 0.1)

    def test_strong_effects_outrank_a_pile_of_small_ones(self):
        self.assertGreater(bend(24), 4 * bend(6))
        self.assertGreater(bend(12), 2 * bend(6))
        self.assertEqual(bend(-3), -3)

    def test_planner_sum_matches_power(self):
        for definition in ({'str': '2', 'dex': '1'}, {'passives': {'AlphaTurns': '1'}, 'spd': '-2'},
                           {'passives': {'AddBonusRange': '1'}}, {'shield': '5'}, {'con': '-2', 'spd': '1'}):
            power, _, _ = rated(definition)
            delta = tuple(int(definition.get(stat, 0)) for stat in ('str', 'dex', 'con', 'int', 'spd', 'cha', 'lck'))
            self.assertEqual(power, power_of(definition, delta))

    def test_tiers(self):
        self.assertEqual(rated({'con': '1'})[1], 1)
        self.assertEqual(rated({'passives': {'AlphaTurns': '1'}})[1], 4)
        self.assertEqual(rated({'str': '1', 'tag': 'birth_defect'}, bad=True)[1], 0)
        self.assertEqual(rated({'con': '-1'})[1], 0)
        self.assertEqual(tier_of(0, False), 1)
        self.assertEqual(TIER_NAMES[tier_of(40, False)], 'Elite')

    def test_chance_riders_scale_with_their_chance(self):
        sure = rated({'passives': {'AddStatusToBasicAttack': {'Bleed': '1'}}})[0]
        rare = rated({'passives': {'AddStatusToBasicAttack': {'Stun': ['[', '1,', '.05', ']']}}})[0]
        self.assertGreater(sure, rare)

    def test_conditional_effects_are_worth_less_than_the_same_effect_always_on(self):
        always = rated({'passives': {'HealthRegenUp': '2'}})[0]
        wet = rated({'passives': {'PassiveWhenAffectedByElement': {'element': 'water', 'passives': {'HealthRegenUp': '2'}}}})[0]
        self.assertGreater(always, wet)

    def test_installed_definitions_have_sensible_tiers(self):
        mutations, diseases, *_ = load_catalog(GameArchive(game_directory() / 'resources.gpak'))
        rows = {(m[0], m[1]): m for m in mutations}
        tier = lambda *key: rows[key][8]
        self.assertEqual(TIER_NAMES[tier('head', 759)], 'Elite')       # Extra turn at the start of the battle.
        self.assertGreaterEqual(tier('body', 322), 2)                  # Extra consumable after every battle.
        self.assertGreaterEqual(tier('tail', 322), 2)                  # +1 Speed each turn.
        self.assertGreaterEqual(tier('head', 314), 2)                  # +1 Intelligence each turn.
        self.assertEqual(tier('body', 300), 1)                         # +1 Constitution.
        self.assertGreater(rows['head', 759][7], rows['body', 300][7])
        good = [m for m in mutations if not m[2]]
        self.assertGreater(sum(m[8] >= 2 for m in good), 100)          # Many mutations are useful...
        self.assertLess(sum(m[8] >= 3 for m in good), len(good) // 8)  # ...and few are strong.
        self.assertTrue(all(m[8] == 0 for m in mutations if m[2]))     # Birth defects are always Bad.


if __name__ == '__main__':
    unittest.main()

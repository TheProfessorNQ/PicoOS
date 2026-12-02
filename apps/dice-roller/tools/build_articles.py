"""Build the Companion's offline catalog from the archived Open5e SRD fixtures."""
import json
import re
import struct
import textwrap
import unicodedata
import zlib
from collections import Counter, defaultdict
from pathlib import Path

APP = Path(__file__).resolve().parents[1]
SOURCES = APP.parents[1] / "outputs/5e-reference-sources"
OUT = APP / "resources"
KINDS = {
    "Rule": "Rule", "RuleSet": "Rules", "Spell": "Spell", "Creature": "Creature",
    "MagicItem": "Magic item", "Item": "Equipment", "Background": "Background",
    "CharacterClass": "Class", "ClassFeature": "Class feature", "Species": "Species",
    "Feat": "Feat", "WeaponProperty": "Weapon property", "Service": "Service",
    **{k + "Description": v for k, v in (("Ability", "Ability"), ("Alignment", "Alignment"),
       ("Condition", "Condition"), ("CreatureType", "Creature type"), ("DamageType", "Damage type"),
       ("Skill", "Skill"))}
}
CHILDREN = {"CreatureTrait", "CreatureAction", "FeatBenefit",
            "SpeciesTrait", "BackgroundBenefit", "SpellCastingOption", "ClassFeatureItem"}
SKIP = {"name", "document", "parent", "index", "initialHeaderLevel", "order", "order_in_statblock",
        "describes", "ruleset", "desc", "feature_type"}
# Fixture labels checked against the article text and the corresponding SRD.
TITLES = {
    "srd_actions-in-combat_use-an-object": "Use an Object",
    "srd_coins_exchange-rates": "Coin Exchange Rates",
    "srd_environment_darkvision": "Darkvision",
    "srd_magic-items_spells": "Casting Spells from Magic Items",
    "srd_monsters_reactions": "Monster Reactions",
    "srd_multiclassing_proficiency-bonus": "Multiclass Proficiency Bonus",
    "srd_spellcasting_reactions": "Casting a Spell as a Reaction",
    "srd-2024_cleric_core-traits": "Core Cleric Traits",
    "srd-2024_druid_wild-shape-uses": "Wild Shape Uses",
}
ABILITIES = dict(str="Strength", dex="Dexterity", con="Constitution",
                 int="Intelligence", wis="Wisdom", cha="Charisma")
SLOT = re.compile(r"([1-9])(?:st|nd|rd|th)$")
NOTICES = {
    2014: "This work includes material taken from the System Reference Document 5.1 "
          "(\"SRD 5.1\") by Wizards of the Coast LLC and available at "
          "https://dnd.wizards.com/resources/systems-reference-document. The SRD 5.1 is "
          "licensed under the Creative Commons Attribution 4.0 International License available "
          "at https://creativecommons.org/licenses/by/4.0/legalcode.",
    2024: "This work includes material from the System Reference Document 5.2 "
          "(\"SRD 5.2\") by Wizards of the Coast LLC, available at https://www.dndbeyond.com/srd. "
          "The SRD 5.2 is licensed under the Creative Commons Attribution 4.0 International "
          "License, available at https://creativecommons.org/licenses/by/4.0/legalcode."
}


def plain(value):
    value = value.translate(str.maketrans({"’": "'", "‘": "'", "“": '"', "”": '"',
                                          "—": " - ", "–": "-", "×": "x", "½": "1/2",
                                          "¼": "1/4", "¾": "3/4", "⅛": "1/8", "−": "-",
                                          "ʼ": "'", "\xad": ""}))
    value = re.sub(r"[-\u2010\u2011]*[\u2010\u2011][-\u2010\u2011]*", "-", value)
    value = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", value)
    return unicodedata.normalize("NFKD", value).encode("ascii", "ignore").decode()


def display(value):
    if isinstance(value, list):
        return ", ".join(map(display, value))
    if isinstance(value, dict):
        return ", ".join(f"{k}: {display(v)}" for k, v in value.items())
    if isinstance(value, bool):
        return "Yes" if value else "No"
    return re.sub(r"^srd(?:-(?:2014|2024))?_", "", str(value)).replace("_", " ")


def describe(fields):
    parts = [fields.get("desc", "") or ""]
    for key, value in fields.items():
        if key in SKIP or value is None or value == "" or value == [] or value is False:
            continue
        if key == "material_consumed" and fields.get("material_specified"):
            # The component wording identifies which items the spell consumes.
            continue
        if key in ("target_count", "target_type") and fields.get("school") and fields.get("desc"):
            # Several area spells have a placeholder count of one creature.
            continue
        label = key.replace("_", " ").capitalize()
        formatted = display(value)
        if fields.get("range_text") and key in ("range", "range_unit"):
            continue
        if key == "range_text":
            label = "Range"
        if key == "casting_time":
            formatted = re.sub(r"(\d)([A-Za-z])", r"\1 \2", formatted)
        if key in ("armor_class", "hit_points") and "weight" in fields and not value:
            continue
        if key in ("weapon", "armor") and "category" in fields:
            continue
        if key in ("cost", "weight", "material_cost"):
            if float(value) == 0 and "rarity" in fields:
                continue
            formatted = f"{float(value):g} " + ("lb" if key == "weight" else "gp")
        if key in ("range", "long_range") and "damage_dice" in fields:
            if not value:
                continue
            formatted = f"{value:g} ft"
        parts.append(f"{label}: {formatted}")
    return "\n".join(filter(None, parts))


def reader_text(text):
    """Render source Markdown for the plain-text, 49-character reader."""
    lines = []
    header = []
    for line in (text or "").replace(r"\n", "\n").splitlines():
        line = re.sub(r"^>\s?", "", line.strip())
        line = re.sub(r"^#{1,6}\s+", "", line).replace("**", "")
        line = re.sub(r"\*([^*\n]+)\*", r"\1", line)
        line = re.sub(r"\b(?:\w+ \[Area of Effect\]|Cover|Short Rest)\|XPHB\|", "", line)
        if line == "Cleric Level | Spells |":
            line = "|" + line
        # Some fixtures flattened whole tables into a single line. Adjacent
        # closing/opening pipes delimit rows, including the last prose suffix.
        if re.search(r"\|\s*:?-{3,}:?\s*\|", line) and re.search(r"\|\s+\|", line):
            begin = line.index("|")
            if line[:begin].strip():
                lines.append(line[:begin].strip())
            rows = re.split(r"\|\s+\|", line[begin:].strip("|"))
            last, pipe, after = rows[-1].rpartition("|")
            if pipe and not line.endswith("|"):
                rows[-1] = last
            else:
                after = ""
            lines.append(reader_text("\n".join("|" + row + "|" for row in rows)))
            if after.strip():
                lines.append(after.strip())
            header = []
            continue
        if line.startswith("|"):
            cells = [cell.strip() for cell in line.strip("|").split("|")]
            if not any(re.search(r"\w", cell) for cell in cells):
                continue
            if len(cells) == 2:
                line = ": ".join(cells)
            elif not header:
                header = cells
                line = " / ".join(cells)
            else:
                line = cells[0] + " - " + "; ".join(
                    (header[i] + ": " if i < len(header) and header[i] else "") + value
                    for i, value in enumerate(cells[1:], 1) if value)
        else:
            header = []
        lines.append(line)
    return "\n".join(lines).strip()


def slot_table(class_name, columns, children):
    ranks = {}
    for column in columns:
        rank = int(SLOT.fullmatch(column["fields"]["name"])[1])
        values = {}
        for _, item in children["ClassFeature", column["pk"]]:
            level = item["fields"]["level"]
            value = item["fields"]["column_value"]
            if level in values and values[level] != value:
                raise ValueError(f"Conflicting {column['pk']} at level {level}")
            values[level] = value
        ranks[rank] = values
    levels = range(1, max(ranks) + 1)
    header = "Level  " + " ".join(str(rank) for rank in levels)
    lines = [f"Find your {class_name} level in the left column. Columns 1-{max(ranks)} "
             "give the number of slots at each spell level. A dash means no slots."]
    for level in range(1, 21):
        if level in (1, 11):
            lines.extend(("", header))
        counts = [ranks[rank].get(level) for rank in levels]
        if any(v is not None and not v.isdecimal() for v in counts):
            raise ValueError(f"Non-numeric slot count for {class_name} level {level}: {counts}")
        lines.append(f"{level:>5}  " + " ".join(v or "-" for v in counts))
    return "\n".join(lines)


def class_overview(row, features, children, subclasses, slots):
    fields = row["fields"]
    name = fields["name"]
    traits, equipment, spells, features_by_level, progressions = [], [], [], [], []
    at_level = defaultdict(list)
    for feature in features:
        f = feature["fields"]
        title = f["name"]
        desc = reader_text(f.get("desc"))
        items = sorted((item["fields"] for _, item in children["ClassFeature", feature["pk"]]),
                       key=lambda item: item["level"])
        if title.startswith("Core ") and title.endswith(" Traits"):
            for line in desc.splitlines():
                (equipment if line.startswith("Starting Equipment:") else traits).append(line)
        elif title == "Proficiencies":
            traits.append(desc)
        elif title == "Equipment":
            equipment.append(desc)
        elif desc == "[Column data]":
            if SLOT.fullmatch(title):
                continue
            values = [f"{i['level']}: {i['column_value']}" for i in items if i.get("column_value") is not None]
            if values:
                progressions.append(title + " by class level\n" + "; ".join(dict.fromkeys(values)))
        elif title.endswith("Spell List"):
            spells.append(title + "\n" + desc)
        else:
            # The 2024 Bard Features table (SRD 5.2.1 p.31) includes
            # levels missing from the corresponding Open5e feature items.
            if row["pk"] == "srd-2024_bard":
                for level in {"Bard Subclass": [3], "Expertise": [9]}.get(title, []):
                    if not any(i["level"] == level for i in items):
                        items.append({"level": level})
            level = min((i["level"] for i in items), default=0)
            for i in items:
                suffix = f" ({i['detail']})" if i.get("detail") else ""
                at_level[i["level"]].append(title + suffix)
            heading = f"Level {level} - {title}" if level else title
            if desc:
                features_by_level.append((level, title, heading + "\n" + desc))

    if not any("Hit Point Die:" in line for line in traits) and fields.get("hit_dice"):
        traits.insert(0, "Hit die: " + fields["hit_dice"])
    parts = [reader_text(fields.get("desc"))]
    if name == "Bard":
        for level in (6, 14):
            at_level[level].append("Subclass feature")
        parts.append("Bards use music, words, or performance to cast spells and inspire allies. "
                     "Charisma powers their spellcasting. Bardic Inspiration starts as a d6.")
    if fields.get("subclass_of"):
        parts.append("Subclass of " + display(fields["subclass_of"]).replace("-", " ").title())
    if traits:
        parts.append("Class traits\n" + "\n".join(traits))
    if subclasses:
        parts.append("Subclass in this reference: " + ", ".join(sorted(subclasses)))
    if at_level:
        parts.append("Features by class level\n" + "\n".join(
            f"{level}: " + ", ".join(values) for level, values in sorted(at_level.items())))
    if equipment:
        parts.append("\n".join(equipment))
    parts.extend(entry for _, _, entry in sorted(features_by_level))
    parts.extend(progressions)
    if slots:
        parts.append("Spell slots by class level\n" + slots)
    parts.extend(spells)
    return "\n\n".join(filter(None, parts))


def creature_article(f, children):
    """A compact combat stat block using the selected edition's own records."""
    cr = float(f["challenge_rating"])
    rating = {0.125: "1/8", 0.25: "1/4", 0.5: "1/2"}.get(cr, f"{cr:g}")
    kind = f"{f['size']} {f['type']}"
    if f.get("subcategory"):
        kind += f" ({display(f['subcategory'])})"
    lines = [kind.capitalize() + (", " + f["alignment"] if f["alignment"] else "")]
    header = f"CR {rating}   AC {f['armor_class']}   HP {f['hit_points']}"
    if f.get("hit_dice"):
        header += f" ({f['hit_dice']})"
    lines.append(header)
    if f.get("armor_detail"):
        lines.append("Armor: " + f["armor_detail"])
    speeds = [f"{mode} {f[mode]:g} ft" + (" (hover)" if mode == "fly" and f["hover"] else "")
              for mode in ("walk", "burrow", "climb", "fly", "swim") if f.get(mode) is not None]
    if speeds:
        lines.append("Speed: " + ", ".join(speeds))
    abilities = []
    saves = []
    for short, name in ABILITIES.items():
        score = f["ability_score_" + name.lower()]
        abilities.append(f"{short.upper()} {score} ({(score-10)//2:+d})")
        save = f.get("saving_throw_" + name.lower())
        if save is not None:
            saves.append(f"{short.upper()} {save:+d}")
    lines.extend(("", "   ".join(abilities[:3]), "   ".join(abilities[3:])))
    if saves:
        lines.append("Saves: " + ", ".join(saves))
    for key, label in (("initiative_bonus", "Initiative"), ("proficiency_bonus", "Proficiency")):
        if f.get(key) is not None:
            lines.append(f"{label}: {f[key]:+d}")
    if f.get("experience_points_integer") is not None:
        lines.append(f"XP: {f['experience_points_integer']:,}")
    skills = [f"{k.removeprefix('skill_bonus_').replace('_', ' ')} {v:+d}"
              for k, v in f.items() if k.startswith("skill_bonus_") and v is not None]
    if skills:
        lines.append("Skills: " + ", ".join(skills))
    for key in ("damage_vulnerabilities", "damage_resistances", "damage_immunities", "condition_immunities"):
        value = f.get(key + "_display") or display(f[key])
        if value:
            lines.append(key.replace("_", " ").capitalize() + ": " + value)
    senses = [f"{s} {f[s+'_range']:g} ft" for s in ("darkvision", "blindsight", "tremorsense", "truesight")
              if f.get(s + "_range")]
    if f.get("passive_perception") is not None:
        senses.append(f"passive Perception {f['passive_perception']}")
    if senses:
        lines.append("Senses: " + ", ".join(senses))
    languages = f.get("languages_desc") or display(f["languages"])
    if f.get("telepathy_range") and "telepathy" not in languages.lower():
        languages = (languages + "; " if languages else "") + f"telepathy {f['telepathy_range']:g} ft"
    if languages:
        lines.append("Languages: " + languages)
    if f.get("environments"):
        lines.append("Habitat: " + display(f["environments"]).replace("-", " "))
    if float(f.get("weight") or 0):
        lines.append(f"Weight: {float(f['weight']):g} lb")
    if f.get("desc"):
        lines.extend(("", f["desc"]))
    groups = defaultdict(list)
    for child_kind, row in children:
        entry = row["fields"]
        group = entry.get("action_type") if child_kind == "CreatureAction" else "TRAIT"
        heading = entry["name"]
        count = entry.get("uses_param")
        if count and entry["uses_type"] == "PER_DAY" and "/day" not in heading.lower():
            heading += f" ({count}/day)"
        elif count and entry["uses_type"] in ("RECHARGE", "RECHARGE_ON_ROLL") and "recharge" not in heading.lower():
            heading += f" (Recharge {count}" + ("-6)" if count < 6 else ")")
        if group == "LEGENDARY_ACTION" and (entry.get("legendary_action_cost") or 0) > 1:
            heading += f" (costs {entry['legendary_action_cost']} actions)"
        if entry.get("limited_to_form"):
            heading += f" ({entry['limited_to_form']})"
        groups[group].append((entry.get("order_in_statblock") or 0, heading, entry["desc"]))
    for group, label in (("TRAIT", "Traits"), ("ACTION", "Actions"), ("BONUS_ACTION", "Bonus actions"),
                         ("REACTION", "Reactions"), ("LEGENDARY_ACTION", "Legendary actions")):
        entries = groups.pop(group, [])
        if entries:
            lines.extend(("", label.upper()))
            if group == "LEGENDARY_ACTION":
                # SRD 5.1 and 5.2.1 stat blocks. The latter grants a fourth
                # use in the lair except for these three creatures.
                uses = "3"
                if f["document"] == "srd-2024" and f["name"] not in ("Solar", "Tarrasque", "Unicorn"):
                    uses += " (4 in lair)"
                lines.extend(("Uses: " + uses, "Use one option at the end of another creature's turn. "
                              "Regain spent uses at the start of your turn.", ""))
            for _, heading, desc in sorted(entries):
                lines.extend((heading, desc, ""))
    if groups:
        raise ValueError(f"Unrecognized action groups for {f['name']}: {list(groups)}")
    return "\n".join(lines)


def articles(year, redirects=None):
    folder = SOURCES / f"dnd-{year}" / f"open5e-srd-{year}"
    tables = {p.stem: json.loads(p.read_text(encoding="utf8")) for p in sorted(folder.glob("*.json"))}
    assert tables["Spell"] and tables["Creature"] and tables["Rule"]
    for records in tables.values():
        for row in records:
            f = row["fields"]
            if row["pk"] in TITLES:
                f["name"] = TITLES[row["pk"]]
            if f.get("name") == "Unarmoed Movement":
                f["name"] = "Unarmored Movement"
            if row["pk"] == "srd_grappler_2":
                # SRD 5.1, Feats: Grappler, p. 75.
                f["desc"] = ("You can use your action to try to pin a creature grappled by you. "
                             "To do so, make another grapple check. If you succeed, you and the "
                             "creature are both restrained until the grapple ends.")
    # SRD 5.1 full caster tables: 2 second-level slots at level 3, 3 at 4.
    for row in tables["ClassFeatureItem"]:
        if re.fullmatch(r"srd_(bard|cleric|druid|sorcerer|wizard)_slots-2nd_3", row["pk"]):
            row["fields"]["level"] = 3
    if year == 2024:
        spell = next(r["fields"] for r in tables["Spell"] if r["pk"] == "srd-2024_greater-invisibility")
        if not spell.get("desc"):
            spell["desc"] = "A creature you touch has the Invisible condition until the spell ends."
    features, subclasses = defaultdict(list), defaultdict(list)
    for row in tables["ClassFeature"]:
        features[row["fields"]["parent"]].append(row)
    for row in tables["CharacterClass"]:
        subclasses[row["fields"].get("subclass_of")].append(row["fields"]["name"])
    children = defaultdict(list)
    parents = dict(CreatureTrait="Creature", CreatureAction="Creature", FeatBenefit="Feat", SpeciesTrait="Species", BackgroundBenefit="Background", SpellCastingOption="Spell", ClassFeatureItem="ClassFeature")
    for kind in sorted(CHILDREN):
        for row in tables.get(kind, []):
            children[parents[kind], row["fields"]["parent"]].append((kind, row))
    class_names = {r["pk"]: r["fields"]["name"] for r in tables["CharacterClass"]}
    slot_text, slot_records = {}, set()
    for parent, group in features.items():
        columns = [r for r in group if SLOT.fullmatch(r["fields"]["name"]) and r["fields"]["desc"] == "[Column data]"]
        if columns:
            title = class_names[parent] + " Spell Slots"
            slot_text[parent] = slot_table(class_names[parent], columns, children)
            identity = f"{year}/ClassFeature/{parent}_slots-1st"
            for r in columns:
                slot_records.add(r["pk"])
                old = f"{year}/ClassFeature/{r['pk']}"
                if old != identity and redirects is not None:
                    redirects.append((old, identity))
            first, second = slot_text[parent].rsplit("\n\n", 1)
            yield title, year, "Class table", identity, first + "\f" + second
    details = {t: {row["pk"]: row["fields"] for row in tables[t]} for t in ("Armor", "Weapon")}
    rule_titles = defaultdict(list)
    rulesets = {r["pk"]: r["fields"]["name"] for r in tables["RuleSet"]}
    rule_counts = Counter(r["fields"]["name"] for r in tables["Rule"])
    for rule in tables["Rule"]:
        f = rule["fields"]
        if rule_counts[f["name"]] > 1:
            f["name"] += " (" + rulesets[f["ruleset"]] + ")"
        rule_titles[f["ruleset"]].append(f["name"])
    properties = defaultdict(list)
    property_names = {r["pk"]: r["fields"]["name"] for r in tables["WeaponProperty"]}
    for row in tables["WeaponPropertyAssignment"]:
        fields = row["fields"]
        prop = property_names[fields["property"]]
        if fields["property"].endswith("-mastery"):
            prop = "Mastery: " + prop
        if fields.get("detail"):
            prop += " (" + fields["detail"] + ")"
        properties[fields["weapon"]].append(prop)
    def sections(kind, key):
        for child_kind, row in children[kind, key]:
            f = row["fields"]
            if child_kind == "ClassFeatureItem":
                continue
            if child_kind == "SpellCastingOption":
                detail = describe({k: v for k, v in f.items() if k != "type"})
                if detail:
                    label = f["type"].replace("slot_level_", "Spell slot level ").replace(
                        "player_level_", "Character level ").replace("_", " ")
                    yield detail if label == "default" else label.capitalize() + "\n" + detail
            else:
                yield "\n".join(filter(None, (f.get("name"), describe(f))))
    for kind, category in KINDS.items():
        for row in tables.get(kind, []):
            key, f = row["pk"], row["fields"]
            title = f.get("name") or display(f["describes"]).replace("-", " ").title()
            if kind == "Creature":
                body = creature_article(f, children[kind, key])
                yield plain(title), year, category, f"{year}/{kind}/{key}", plain(reader_text(body))
                continue
            if kind == "AbilityDescription":
                title = ABILITIES[f["describes"]] + " (" + f["describes"].upper() + ")"
            parts = [describe(f)]
            if year == 2024 and kind == "DamageTypeDescription":
                parts = [title + " damage\nExamples: " + f["desc"]]
            if kind == "CharacterClass":
                parts = [class_overview(row, features[key], children, subclasses[key], slot_text.get(key))]
            if kind == "ClassFeature":
                if key in slot_records:
                    continue
                parent = class_names[f["parent"]]
                levels = sorted((item["fields"] for _, item in children[kind, key]), key=lambda i: i["level"])
                entries = list(dict.fromkeys(
                    f"Level {i['level']}: " + " - ".join(str(v) for v in (i.get("column_value"), i.get("detail")) if v)
                    for i in levels if i.get("column_value") or i.get("detail")))
                if f.get("desc") == "[Column data]":
                    title = f"{title} by {parent} Level"
                    yield plain(title), year, "Class table", f"{year}/{kind}/{key}", plain(title + "\n\n" + "\n".join(entries))
                    continue
                title = f"{title} ({parent})"
                if levels:
                    parts.append(parent + " levels: " + ", ".join(str(n) for n in sorted({i["level"] for i in levels})))
                parts.extend(entries)
            if kind == "RuleSet" and rule_titles[key]:
                parts.append("Related articles\n" + "\n".join(rule_titles[key]))
            if kind == "Item":
                for detail_kind, table in details.items():
                    detail_key = f.get(detail_kind.lower()) or key
                    if detail_key in table:
                        parts.append(describe(table[detail_key]))
                weapon_key = f.get("weapon") or key
                if properties[weapon_key]:
                    parts.append("Properties: " + ", ".join(properties[weapon_key]))
            parts.extend(sections(kind, key))
            body = "\n\n".join(filter(None, parts))
            if body.strip():
                yield plain(title), year, category, f"{year}/{kind}/{key}", plain(body if kind == "CharacterClass" else reader_text(body))
    yield "Attribution and sources", year, "Credits", f"{year}/credits", (
        NOTICES[year] + "\n\nStructured data: Open5e v2.2.3. https://github.com/open5e/open5e-api"
        "\n\nAdaptations: joined records, corrected titles and class tables, converted typography and wrapped for the PicoCalc."
        + (" Greater Invisibility text checked against SRD 5.2.1, p. 137." if year == 2024 else ""))
    yield "Creative Commons Attribution 4.0", year, "License", f"{year}/license", plain(
        (SOURCES / "license/CC-BY-4.0.txt").read_text(encoding="utf8"))


def pack_page(text):
    """ASCII literals or a two-byte back-reference within this page (up to 34 bytes)."""
    out = bytearray()
    recent = defaultdict(list)
    i = 0
    while i < len(text):
        best, distance = 1, 0
        for pos in reversed(recent[text[i:i+3]][-32:]):
            length = 3
            while length < 34 and i+length < len(text) and text[pos+length] == text[i+length]:
                length += 1
            if length > best:
                best, distance = length, i-pos
        if best < 3:
            out.append(text[i])
        else:
            out.extend((128 | ((best-3) << 2) | ((distance-1) >> 8), (distance-1) & 255))
        for pos in range(i, i+best):
            if pos+3 <= len(text):
                recent[text[pos:pos+3]].append(pos)
        i += best
    return out


def build():
    OUT.mkdir(exist_ok=True)
    redirects = []
    rows = sorted((*articles(2014, redirects), *articles(2024, redirects)), key=lambda a: (a[0].lower(), a[1], a[2], a[3]))
    labels = set()
    index, book, keys = bytearray(), bytearray(), set()
    for title, year, category, identity, body in rows:
        label = (year, category, title.casefold())
        assert label not in labels, label
        labels.add(label)
        assert not re.fullmatch(r"[\d\W]+|[1-9](?:st|nd|rd|th)(?: \(.+\))?", title), title
        assert body.strip() and all(marker not in body for marker in ("[Column data]", "Type: default", "|XPHB|", r"\n")), title
        key = zlib.crc32(identity.encode())
        assert key not in keys and 0 < len(title) < 96 and len(category) < 16, title
        keys.add(key)
        pages = []
        for section in body.split("\f"):
            lines = []
            for paragraph in section.splitlines():
                lines.extend(textwrap.wrap(paragraph, 49) or [""])
            pages.extend(pack_page("\n".join(lines[n:n+20]).encode("ascii")) for n in range(0, len(lines), 20))
        start = len(book)
        offset = (len(pages) + 1) * 4
        for page in pages:
            book.extend(struct.pack("<I", offset))
            offset += len(page)
        book.extend(struct.pack("<I", offset))
        book.extend(b"".join(pages))
        index.extend(struct.pack("<IIIHH96s16s", key, start, len(book)-start, len(pages), year,
                                 title.encode("ascii"), category.encode("ascii")))
    assert 0 < len(rows) <= 8192
    pairs = []
    for old, current in sorted(redirects):
        source, target = (zlib.crc32(s.encode()) for s in (old, current))
        assert source not in keys and target in keys
        pairs.append(f"    {{0x{source:08x}u, 0x{target:08x}u}},\n")
    (APP / "src/slot_bookmarks.inc").write_text("// Generated by tools/build_articles.py\n" + "".join(pairs), encoding="ascii")
    (OUT / "titles.bin").write_bytes(index)
    (OUT / "articles.bin").write_bytes(book)
    print(f"{len(rows)} articles, {len(index)} index bytes, {len(book)} text bytes")
    for year in NOTICES:
        print(year, sum(r[1] == year for r in rows))


if __name__ == "__main__":
    build()

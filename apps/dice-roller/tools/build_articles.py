"""Build the Companion's offline catalog from the archived Open5e SRD fixtures."""
import json
import re
import struct
import textwrap
import unicodedata
import zlib
from collections import defaultdict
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
CHILDREN = {"CreatureTrait", "CreatureAction", "CreatureActionAttack", "FeatBenefit",
            "SpeciesTrait", "BackgroundBenefit", "SpellCastingOption", "ClassFeatureItem"}
SKIP = {"name", "document", "parent", "index", "initialHeaderLevel", "order", "order_in_statblock",
        "describes", "ruleset", "desc"}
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
                                          "¼": "1/4", "¾": "3/4", "−": "-"}))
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
        if key not in SKIP and value is not None and value != "" and value != [] and value is not False:
            parts.append(f"{key.replace('_', ' ').capitalize()}: {display(value)}")
    return "\n".join(filter(None, parts))


def class_text(text):
    """Lay out the source's Markdown tables and emphasis for the text reader."""
    lines = []
    for line in (text or "").splitlines():
        line = line.strip().replace("**", "").replace("*", "")
        if line.startswith("|") and line.endswith("|"):
            cells = [cell.strip() for cell in line[1:-1].split("|")]
            if not any(re.search(r"\w", cell) for cell in cells):
                continue
            line = ": ".join(cells) if len(cells) == 2 else " / ".join(cells)
        lines.append(line)
    return "\n".join(lines).strip()


def class_overview(row, features, children, subclasses):
    fields = row["fields"]
    name = fields["name"]
    traits, equipment, spells, features_by_level, progressions = [], [], [], [], []
    at_level = defaultdict(list)
    for feature in features:
        f = feature["fields"]
        title = f["name"]
        desc = class_text(f.get("desc"))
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
            values = [f"{i['level']}: {i['column_value']}" for i in items if i.get("column_value") is not None]
            if values:
                label = "Spell slots (" + title + ")" if re.fullmatch(r"\d+(st|nd|rd|th)", title) else title
                progressions.append(label + " by class level\n" + "; ".join(values))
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
    parts = [class_text(fields.get("desc"))]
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
    parts.extend(spells)
    return "\n\n".join(filter(None, parts))


def articles(year):
    folder = SOURCES / f"dnd-{year}" / f"open5e-srd-{year}"
    tables = {p.stem: json.loads(p.read_text(encoding="utf8")) for p in sorted(folder.glob("*.json"))}
    assert tables["Spell"] and tables["Creature"] and tables["Rule"]
    features, subclasses = defaultdict(list), defaultdict(list)
    for row in tables["ClassFeature"]:
        features[row["fields"]["parent"]].append(row)
    for row in tables["CharacterClass"]:
        subclasses[row["fields"].get("subclass_of")].append(row["fields"]["name"])
    children = defaultdict(list)
    parents = dict(CreatureTrait="Creature", CreatureAction="Creature", CreatureActionAttack="CreatureAction", FeatBenefit="Feat", SpeciesTrait="Species", BackgroundBenefit="Background", SpellCastingOption="Spell", ClassFeatureItem="ClassFeature")
    for kind in sorted(CHILDREN):
        for row in tables.get(kind, []):
            children[parents[kind], row["fields"]["parent"]].append((kind, row))
    details = {t: {row["pk"]: row["fields"] for row in tables[t]} for t in ("Armor", "Weapon")}
    rule_titles = defaultdict(list)
    for rule in tables["Rule"]:
        rule_titles[rule["fields"].get("ruleset")].append(rule["fields"]["name"])
    properties = defaultdict(list)
    for row in tables["WeaponPropertyAssignment"]:
        fields = row["fields"]
        properties[fields["weapon"]].append(display(fields["property"]))
    def sections(kind, key):
        for child_kind, row in children[kind, key]:
            f = row["fields"]
            yield "\n".join(filter(None, (f.get("name"), describe(f))))
            yield from sections(child_kind, row["pk"])
    for kind, category in KINDS.items():
        for row in tables.get(kind, []):
            key, f = row["pk"], row["fields"]
            title = f.get("name") or display(f["describes"]).replace("-", " ").title()
            parts = [describe(f)]
            if kind == "CharacterClass":
                parts = [class_overview(row, features[key], children, subclasses[key])]
            if kind == "ClassFeature":
                parent = display(f.get("parent", "")).replace("-", " ").title()
                title = f"{title} ({parent})" if parent else title
                if f.get("desc") == "[Column data]":
                    levels = sorted((item["fields"] for _, item in children[kind, key]),
                                    key=lambda item: item["level"])
                    progression = [f"Level {item['level']}: {item['column_value']}"
                                   for item in levels if item.get("column_value") is not None]
                    if progression and all(not item.get("detail") for item in levels):
                        yield plain(title), year, category, f"{year}/{kind}/{key}", "\n".join(progression)
                        continue
                    parts = []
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
                yield plain(title), year, category, f"{year}/{kind}/{key}", plain(body)
    yield "Attribution and sources", year, "Credits", f"{year}/credits", (
        NOTICES[year] + "\n\nStructured data: Open5e v2.2.3. https://github.com/open5e/open5e-api"
        "\n\nAdaptations: joined records, relabeled fields, converted typography and wrapped for the PicoCalc.")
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
    rows = sorted((*articles(2014), *articles(2024)), key=lambda a: (a[0].lower(), a[1], a[2], a[3]))
    index, book, keys = bytearray(), bytearray(), set()
    for title, year, category, identity, body in rows:
        key = zlib.crc32(identity.encode())
        assert key not in keys and 0 < len(title) < 96 and len(category) < 16, title
        keys.add(key)
        lines = []
        for paragraph in body.splitlines():
            lines.extend(textwrap.wrap(paragraph, 49) or [""])
        pages = [pack_page("\n".join(lines[n:n+20]).encode("ascii")) for n in range(0, len(lines), 20)]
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
    (OUT / "titles.bin").write_bytes(index)
    (OUT / "articles.bin").write_bytes(book)
    print(f"{len(rows)} articles, {len(index)} index bytes, {len(book)} text bytes")
    for year in NOTICES:
        print(year, sum(r[1] == year for r in rows))


if __name__ == "__main__":
    build()

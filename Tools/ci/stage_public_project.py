"""Prepare a minimal Pax Aeterna project for an independent public cook."""

import argparse
import ast
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import re
import struct


IMPORT_ROOT = "Content/Pax/UserAssets/20261117"
IMPORT_MOUNT = "/Game/Pax/UserAssets/20261117"
RESTRICTED_FOLDERS = ("Materials", "Meshes", "Textures", "UI")
RESTRICTED_STEM_PREFIXES = ("m_user_", "sm_user_", "t_user_", "t_chaotikkk_studiologo")
RESTRICTED_REFERENCES = [
    reference.encode(encoding)
    for reference in (*RESTRICTED_STEM_PREFIXES,
                      *(f"{IMPORT_MOUNT}/{folder}/".casefold() for folder in RESTRICTED_FOLDERS))
    for encoding in ("utf-8", "utf-16le")
]
STOCK_CONTENT = (
    "Asteroids", "Buildings", "Demo", "Maps", "Materials", "Planets",
    "Ships", "Station", "Textures", "UI", "TitleAssets",
)
PACKAGE_SUFFIXES = {".uasset", ".umap", ".ubulk", ".uexp", ".uptnl"}
OCEAN_WORLD_ROOT = "Content/Pax/Materials/OceanWorlds/"
OCEAN_WORLD_SOURCE = "Assets/Planets/OceanWorlds/manifest.json"
OCEAN_WORLD_FILES = (
    f"{OCEAN_WORLD_ROOT}M_PaxOceanWorld.uasset",
    *(f"{OCEAN_WORLD_ROOT}{kind}_PaxOceanWorld_{index:02d}.uasset"
      for kind in ("MI", "T") for index in range(4)),
)
STUDIO_AUDIO_ROOT = "Content/Pax/Audio/Studio"
STUDIO_AUDIO_SOURCE = "Assets/Audio/Studio/manifest.json"
STUDIO_AUDIO_CUES = (
    "Hover", "Click", "Selection", "OrderAccepted", "OrderRejected", "Focus", "Close",
    "Research", "Building", "Ship", "Refit", "Colony", "BattleStart", "BattleEnd",
    "FireKinetic", "FireEnergy", "FirePlasma", "FireTorpedo", "ShieldImpact", "ShieldBreak",
    "HullImpact", "ShipExplosion", "EnginePulse", "JumpTransit",
    "QuietSpace", "CombatSpace", "TitleSpace",
    "TacticHold", "TacticBreakthrough", "TacticShield", "TacticKeepRange",
    "Ability", "Victory", "Defeat",
    "Confirm", "Cancel", "Error", "Warning", "RaceSelect", "RoundStart",
    "TacticClashCounter", "TacticClashBreakthrough", "TacticClashStalemate", "TacticClashDistance",
    "MusicGalaxy", "MusicTension",
    "IncomingShield", "IncomingHull", "IncomingCritical",
    "ShieldRecharge", "DotTick", "EmptyMagazine", "CrewLoss", "MoraleShift",
    "BattleVictory", "BattleDefeat",
    "Miss", "ShieldAdaptation", "AmmoLow",
    "ReportOpen", "ReportPage", "ReportReveal", "ReportClose",
)
STUDIO_AUDIO_FILES = tuple(f"{STUDIO_AUDIO_ROOT}/S_{cue}.uasset" for cue in STUDIO_AUDIO_CUES)
TITLE_COMBAT_CUES = ("TitleDefenseLaser", "TitleRaiderLaser", "TitleHullRupture")
STUDIO_AUDIO_WITH_TITLE_FILES = STUDIO_AUDIO_FILES + tuple(
    f"{STUDIO_AUDIO_ROOT}/S_{cue}.uasset" for cue in TITLE_COMBAT_CUES)
SURVIVAL_ROOT = "Content/Pax/Survival/"
SURVIVAL_MAP = "Content/Pax/Maps/SectorSurvival.umap"
SURVIVAL_SOURCE_ROOT = "Assets/Survival/"
SURVIVAL_SOURCE_SCHEMAS = (
    ("catalog.json", "catalogSha256", "pax-sector-survival-asset-catalog-v1"),
    ("Models/manifest.json", "geometryManifestSha256", "pax-survival-geometry-v1"),
    ("Audio/manifest.json", "audioManifestSha256", "pax-survival-audio-v1"),
    ("LICENSE.txt", "licenseSha256", None),
)
SURVIVAL_RECEIPT = f"{SURVIVAL_SOURCE_ROOT}import-receipt.json"
SURVIVAL_SOURCE_FILES = (
    SURVIVAL_RECEIPT, *(SURVIVAL_SOURCE_ROOT + name for name, _, _ in SURVIVAL_SOURCE_SCHEMAS),
)
SURVIVAL_WEAPONS = (
    "coil_lance", "fusillade", "ion_fan", "prism_beam", "arc_relay", "grav_torpedo",
    "proxy_mine", "drone_ring", "plasma_bloom", "cryo_pulse", "shard_accelerator",
    "gravity_well", "sunburst", "disruptor_needle", "aegis_nova",
)
SURVIVAL_RUNTIME_FILES = tuple(f"{SURVIVAL_ROOT}{name}.uasset" for name in (
    *(f"Models/Players/{asset.format(player=player)}" for player in ("Terran", "Organic", "Crystal")
      for asset in ("SM_Survival_{player}", "SK_Survival_{player}", "SK_Survival_{player}_Skeleton",
                    "AN_Survival_{player}_Idle", "AN_Survival_{player}_Move")),
    *(f"Models/Enemies/SM_Survival_Enemy_{key}" for key in (
        "scrapper", "rift_runner", "corsair", "spore_bastion", "siege_brute",
        "prism_sentinel", "relay_warden", "signal_wraith")),
    *(f"Models/Weapons/SM_Survival_Weapon_{key}" for key in SURVIVAL_WEAPONS),
    *(f"Models/Props/SM_Survival_Prop_{key}" for key in (
        "cargo_vault", "power_relay", "broken_bulkhead", "crystal_spire", "mycelium_vent", "repair_anchor")),
    *(f"Materials/M_Survival_{key}" for key in (
        "Amber", "Ceramic", "Chitin", "Ember", "Frame", "Ion", "Mycelium", "Prism",
        "Rust", "Salt", "Steel", "Venom", "Violet")),
    *(f"Audio/S_Survival_{key}_{phase}" for key in SURVIVAL_WEAPONS for phase in ("Fire", "Hit")),
    *(f"VFX/NS_Survival_{phase}_{family}" for family in ("Ballistic", "Electric", "Crystal", "Heavy")
      for phase in ("Muzzle", "Impact")),
    *(f"VFX/M_SurvivalFX_{key}" for key in ("Flash", "Needle", "Ring", "Shield", "Spark")),
    "VFX/NS_Survival_Shield", "VFX/NS_Survival_Tracer", "VFX/NET_Survival_LocalCombat",
))
SURVIVAL_ENEMIES = (
    "scrapper", "rift_runner", "corsair", "spore_bastion", "siege_brute",
    "prism_sentinel", "relay_warden", "signal_wraith",
)
SURVIVAL_MOTIONS = ("Idle", "Move", "Attack", "Hit", "Death")
# Keep the original profile for historical checkouts; newer stock adds authored
# enemy animation and particle packages, never arbitrary files from the folder.
SURVIVAL_CURRENT_RUNTIME_FILES = (*SURVIVAL_RUNTIME_FILES, *(
    f"{SURVIVAL_ROOT}{name}.uasset" for name in (
        *(f"Models/Enemies/{asset}" for enemy in SURVIVAL_ENEMIES
          for asset in (f"SK_Survival_Enemy_{enemy}", f"SK_Survival_Enemy_{enemy}_Skeleton",
                        *(f"AN_Survival_Enemy_{enemy}_{motion}" for motion in SURVIVAL_MOTIONS))),
        *(f"VFX/NS_Survival_{phase}_{family}" for family in ("Ballistic", "Electric", "Crystal", "Heavy")
          for phase in ("MuzzleDetail", "ImpactDetail", "Death", "Trail")),
        "VFX/NS_Survival_Ambient_Dust",
    )
))
SURVIVAL_RUNTIME_PROFILES = (SURVIVAL_RUNTIME_FILES, SURVIVAL_CURRENT_RUNTIME_FILES)
MESHY_ATTRIBUTION = "Assets/Generated/Meshy/ATTRIBUTION.txt"
MESHY_GROUPS = (
    ("gas-giant", "SystemAssets_20261127", "System_GasGiant_Meshy01", "Assets/Generated/Meshy/20261127-system-assets/prepared-gas-giant"),
    ("asteroid", "SystemAssets_20261127", "System_Asteroid_Meshy01", "Assets/Generated/Meshy/20261127-system-assets/prepared-asteroid"),
    *((role, "VisualOverhaul_20261127", stem, f"Assets/Generated/Meshy/20261127-visual-overhaul/prepared-{role}")
      for role, stem in (("terran-corvette", "MeshyCorvette_Terran"), ("organic-corvette", "MeshyCorvette_Organic"),
                         ("crystalline-corvette", "MeshyCorvette_Crystalline"), ("terran-armor-fragment", "MeshyFragment_Terran"),
                         ("organic-carapace-fragment", "MeshyFragment_Organic"), ("crystalline-hull-fragment", "MeshyFragment_Crystalline"))),
)
DEBRIS_PROFILE = "smart-topology-debris-v1"
DEBRIS_SOURCE = "Assets/Generated/Meshy/20261128-faction-debris-smarttopology-r1/"
DEBRIS_GROUPS = (
    *((role, "VisualOverhaul_20261128", stem, f"Assets/Generated/Meshy/20261128-faction-debris/prepared-{role}")
      for role, stem in (("terran-armor-shard", "MeshyFragment_Terran_ArmorShard"),
                         ("terran-reactor-shard", "MeshyFragment_Terran_ReactorShard"),
                         ("organic-carapace-shard", "MeshyFragment_Organic_CarapaceShard"),
                         ("organic-biostrut-shard", "MeshyFragment_Organic_BiostrutShard"),
                         ("crystalline-prism-shard", "MeshyFragment_Crystalline_PrismShard"),
                         ("crystalline-lattice-shard", "MeshyFragment_Crystalline_LatticeShard"))),
)


def meshy_group_files(group):
    _, namespace, stem, _ = group
    root = f"Content/Pax/Generated/Meshy/{namespace}/"
    return (f"{root}Meshes/SM_{stem}.uasset", f"{root}Materials/M_{stem}.uasset",
            *(f"{root}Textures/T_{stem}_{kind}.uasset" for kind in ("BaseColor", "Normal", "ORM")))


MESHY_RUNTIME_FILES = tuple(name for group in MESHY_GROUPS for name in meshy_group_files(group))
MESHY_SOURCE_FILES = (MESHY_ATTRIBUTION, *(group[3] + "/unreal-import-receipt.json" for group in MESHY_GROUPS))
DEBRIS_RUNTIME_FILES = tuple(name for group in DEBRIS_GROUPS for name in meshy_group_files(group))
DEBRIS_SOURCE_FILES = tuple(group[3] + "/unreal-import-receipt.json" for group in DEBRIS_GROUPS)
PINNED_MESHY_IMPORTERS = {
    "03acf50c6c571822a4d6e35c7c9f308376e4c18c660ef830427b8e013a051b5c":
        "Assets/Generated/Meshy/20261128-cruisers-and-raid/importer-snapshots/import_meshy_system_asset-03acf50c.py",
}


def verified_meshy_importer_sha(root, expected):
    """Bind an import to its exact authoring bytes, including a pinned historical snapshot."""
    require(isinstance(expected, str) and re.fullmatch(r"[a-f0-9]{64}", expected),
            "Invalid Meshy importer source digest.")
    current = root / "Tools/unreal/Import/import_meshy_system_asset.py"
    check_path(root, current)
    if digest(current.read_bytes()) == expected:
        return expected
    relative = PINNED_MESHY_IMPORTERS.get(expected)
    require(relative is not None, "Meshy native importer changed without a pinned source snapshot.")
    snapshot = root / relative
    check_path(root, snapshot)
    require(digest(snapshot.read_bytes()) == expected, "Pinned Meshy importer snapshot changed after import.")
    return expected


COMMAND_MESHY_PROFILE = "command-ships-v1"
COMMAND_MESHY_ROOT = "Content/Pax/Meshy/CommandShips/"
COMMAND_MESHY_SOURCE = "Assets/Generated/Meshy/20261127-command-ships/"
COMMAND_MESHY_ATTRIBUTION = COMMAND_MESHY_SOURCE + "ATTRIBUTION.txt"
COMMAND_MESHY_ROLES = (
    ("terran-command", "MeshyCommand_Terran", 3008),
    ("organic-command", "MeshyCommand_Organic", 3043),
    ("crystalline-command", "MeshyCommand_Crystalline", 3035),
)
COMMAND_MESHY_LOD_LIMITS = (10000, 4500, 1200)
COMMAND_MESHY_TASK_ID = re.compile(r"[a-f0-9]{8}(?:-[a-f0-9]{4}){3}-[a-f0-9]{12}")
FACILITY_MESHY_PROFILE = "facilities-v1"
FACILITY_MESHY_ROOT = "Content/Pax/Meshy/Facilities/"
FACILITY_MESHY_SOURCE = "Assets/Generated/Meshy/20261127-building-facilities/"
FACILITY_MESHY_ATTRIBUTION = FACILITY_MESHY_SOURCE + "ATTRIBUTION.txt"
FACILITY_MESHY_ROLES = (
    ("planet-yard", "MeshyFacility_PlanetYard", 2106),
    ("orbital-yard", "MeshyFacility_OrbitalYard", 2030),
    ("gas-skimmer", "MeshyFacility_GasSkimmer", 2114),
)
FACILITY_MESHY_LOD_LIMITS = (3500, 1200, 400)
TRAFFIC_MESHY_PROFILE = "traffic-and-arks-v1"
TRAFFIC_MESHY_ROOT = "Content/Pax/Meshy/TrafficAndArks/"
TRAFFIC_MESHY_SOURCE = "Assets/Generated/Meshy/20261128-traffic-and-arks/"
TRAFFIC_MESHY_ATTRIBUTION = TRAFFIC_MESHY_SOURCE + "ATTRIBUTION.txt"
TRAFFIC_MESHY_ROLES = (
    ("title-iss-cargo-shuttle", "MeshyTraffic_ISSCargoShuttle", None),
    ("terran-colony-ark", "MeshyArk_Terran", 3007),
    ("organic-colony-ark", "MeshyArk_Organic", 3050),
    ("crystalline-colony-ark", "MeshyArk_Crystalline", 3030),
)
TRAFFIC_MESHY_LOD_LIMITS = (12500, 4500, 900)
ARK_MESHY_LOD_LIMITS = (10000, 4500, 1200)
ARK_MESHY_REPAIRED_CORNERS = {"terran-colony-ark": 2, "organic-colony-ark": 4}
CRUISERS_MESHY_PROFILE = "cruisers-and-raid-v1"
CRUISERS_MESHY_NO_FACTORY_PROFILE = "cruisers-and-raid-no-factory-v1"
CRUISERS_MESHY_SMART_FACTORY_PROFILE = "cruisers-and-raid-smart-factory-v1"
CRUISERS_MESHY_PROFILES = (CRUISERS_MESHY_PROFILE, CRUISERS_MESHY_NO_FACTORY_PROFILE,
                         CRUISERS_MESHY_SMART_FACTORY_PROFILE)
TITLE_RAID_VFX_MESHY_PROFILES = (CRUISERS_MESHY_NO_FACTORY_PROFILE, CRUISERS_MESHY_SMART_FACTORY_PROFILE)
SMART_FACTORY_MESHY_SOURCE = "Assets/Generated/Meshy/20261128-factory-smart-topology/"
SMART_FACTORY_MESHY_ATTRIBUTION = SMART_FACTORY_MESHY_SOURCE + "ATTRIBUTION.txt"
SMART_FACTORY_MESHY_SELECTION = SMART_FACTORY_MESHY_SOURCE + "public-release-selection.json"
SMART_FACTORY_MESHY_NATIVE_RECEIPT = SMART_FACTORY_MESHY_SOURCE + "prepared-r3/unreal-import-receipt.json"
SMART_FACTORY_MESHY_SOURCE_SHA256 = "731c75a10f6c8a7e4e75bbc584a747c8a079ca3127a2c528766b3553e3e31d26"
SMART_FACTORY_MESHY_FIXED_SOURCE_FILES = (SMART_FACTORY_MESHY_ATTRIBUTION, SMART_FACTORY_MESHY_SELECTION,
                                         SMART_FACTORY_MESHY_NATIVE_RECEIPT)
CRUISERS_MESHY_ROOT = "Content/Pax/Meshy/CruisersAndRaid/"
CRUISERS_MESHY_SOURCE = "Assets/Generated/Meshy/20261128-cruisers-and-raid/"
CRUISERS_MESHY_ATTRIBUTION = CRUISERS_MESHY_SOURCE + "ATTRIBUTION.txt"
CRUISERS_MESHY_SELECTION = CRUISERS_MESHY_SOURCE + "public-release-selection.json"
CRUISERS_MESHY_NO_FACTORY_SELECTION = CRUISERS_MESHY_SOURCE + "public-release-selection-no-factory.json"
CRUISERS_MESHY_IMPORT_CONTRACT = CRUISERS_MESHY_SOURCE + "runtime-import-contract.json"
CRUISERS_MESHY_SELECTION_SCHEMA = "pax-meshy-cruisers-and-raid-selection-v1"
CRUISERS_MESHY_NO_FACTORY_SELECTION_SCHEMA = "pax-meshy-cruisers-and-raid-no-factory-selection-v1"
CRUISERS_MESHY_ROLES = (
    ("terran-line-cruiser", "MeshyCruiser_Terran", 3010),
    ("organic-symbiosis-cruiser", "MeshyCruiser_Organic", 3053),
    ("crystalline-druse-cruiser", "MeshyCruiser_Crystalline", 3028),
    ("terran-kinetic-twin-turret", "MeshyTurret_Kinetic", "kinetik"),
    ("planetary-factory-hall", "MeshyFacility_FactoryHall", 2039),
    ("iss-raid-cutlass", "MeshyRaidCutlass", "title"),
)
CRUISERS_MESHY_FACTORY_ROLE = "planetary-factory-hall"
CRUISERS_MESHY_NO_FACTORY_ROLES = tuple(row for row in CRUISERS_MESHY_ROLES if row[0] != CRUISERS_MESHY_FACTORY_ROLE)
CRUISERS_MESHY_USE = {
    "cruiser": "cruiser-hull", "module": "kinetic-module", "facility": "planetary-factory", "raid": "title-raider"
}
CRUISERS_MESHY_BASE_LIMITS = {
    "cruiser": [30000, 9000, 1200], "module": [3000, 800, 80], "facility": [3500, 1200, 400], "raid": [30000, 9000, 1200]
}
CRUISERS_MESHY_R3_LIMITS = {
    "terran-line-cruiser": [30000, 9000, 2200],
    "terran-kinetic-twin-turret": [3000, 1200, 320],
    "iss-raid-cutlass": [30000, 9000, 1600],
}
CRUISERS_MESHY_TEXTURES = ("BaseColor", "Normal", "ORM")
CRUISERS_MESHY_COMPRESSION = {
    "BaseColor": "<TextureCompressionSettings.TC_DEFAULT: 0>",
    "Normal": "<TextureCompressionSettings.TC_NORMALMAP: 1>",
    "ORM": "<TextureCompressionSettings.TC_MASKS: 2>",
}
CRUISERS_MESHY_TEXTURE_GROUP = "TEXTUREGROUP_PROJECT01"
CRUISERS_MESHY_TEXTURE_SIDES = (4096, 2048)
CRUISERS_MESHY_REVISION = re.compile(r"r[1-9][0-9]*")
SHA256 = re.compile(r"[a-f0-9]{64}")


def supplemental_meshy_group_files(root, stem):
    return (f"{root}SM_{stem}.uasset", f"{root}Materials/M_{stem}.uasset",
            *(f"{root}Textures/T_{stem}_{kind}.uasset" for kind in ("BaseColor", "Normal", "ORM")))


COMMAND_MESHY_RUNTIME_FILES = tuple(name for _, stem, _ in COMMAND_MESHY_ROLES
                                   for name in supplemental_meshy_group_files(COMMAND_MESHY_ROOT, stem))
COMMAND_MESHY_SOURCE_FILES = (COMMAND_MESHY_ATTRIBUTION,
    *(f"{COMMAND_MESHY_SOURCE}prepared-{role}/unreal-import-receipt.json" for role, _, _ in COMMAND_MESHY_ROLES))
COMMAND_MESHY_REFERENCES = tuple(reference.encode(encoding)
    for reference in ("/game/pax/meshy/commandships/", "sm_meshycommand_", "m_meshycommand_", "t_meshycommand_")
    for encoding in ("utf-8", "utf-16le"))
FACILITY_MESHY_RUNTIME_FILES = tuple(name for _, stem, _ in FACILITY_MESHY_ROLES
                                    for name in supplemental_meshy_group_files(FACILITY_MESHY_ROOT, stem))
FACILITY_MESHY_SOURCE_FILES = (FACILITY_MESHY_ATTRIBUTION,
    *(f"{FACILITY_MESHY_SOURCE}prepared-{role}/unreal-import-receipt.json" for role, _, _ in FACILITY_MESHY_ROLES))
FACILITY_MESHY_REFERENCES = tuple(reference.encode(encoding)
    for reference in ("/game/pax/meshy/facilities/", "sm_meshyfacility_", "m_meshyfacility_", "t_meshyfacility_")
    for encoding in ("utf-8", "utf-16le"))
TRAFFIC_MESHY_RUNTIME_FILES = tuple(name for _, stem, _ in TRAFFIC_MESHY_ROLES
                                    for name in supplemental_meshy_group_files(TRAFFIC_MESHY_ROOT, stem))
TRAFFIC_MESHY_SOURCE_FILES = (TRAFFIC_MESHY_ATTRIBUTION,
    *(f"{TRAFFIC_MESHY_SOURCE}prepared-{role}/unreal-import-receipt.json" for role, _, _ in TRAFFIC_MESHY_ROLES))
TRAFFIC_MESHY_REFERENCES = tuple(reference.encode(encoding)
    for reference in ("/game/pax/meshy/trafficandarks/", "sm_meshytraffic_", "m_meshytraffic_", "t_meshytraffic_",
                      "sm_meshyark_", "m_meshyark_", "t_meshyark_")
    for encoding in ("utf-8", "utf-16le"))
CRUISERS_MESHY_RUNTIME_FILES = tuple(name for _, stem, _ in CRUISERS_MESHY_ROLES
                                     for name in supplemental_meshy_group_files(CRUISERS_MESHY_ROOT, stem))
CRUISERS_MESHY_FACTORY_RUNTIME_FILES = supplemental_meshy_group_files(CRUISERS_MESHY_ROOT, "MeshyFacility_FactoryHall")
CRUISERS_MESHY_NO_FACTORY_RUNTIME_FILES = tuple(name for name in CRUISERS_MESHY_RUNTIME_FILES
                                                if name not in CRUISERS_MESHY_FACTORY_RUNTIME_FILES)
CRUISERS_MESHY_FIXED_SOURCE_FILES = (CRUISERS_MESHY_ATTRIBUTION, CRUISERS_MESHY_SELECTION, CRUISERS_MESHY_IMPORT_CONTRACT)
CRUISERS_MESHY_NO_FACTORY_FIXED_SOURCE_FILES = (CRUISERS_MESHY_ATTRIBUTION, CRUISERS_MESHY_NO_FACTORY_SELECTION,
                                               CRUISERS_MESHY_IMPORT_CONTRACT)
CRUISERS_MESHY_REFERENCES = tuple(reference.encode(encoding)
    for reference in ("/game/pax/meshy/cruisersandraid/",
                      *(Path(name).stem.casefold() for name in CRUISERS_MESHY_RUNTIME_FILES))
    for encoding in ("utf-8", "utf-16le"))
CRUISERS_MESHY_FACTORY_REFERENCES = tuple(Path(name).stem.casefold().encode(encoding)
                                         for name in CRUISERS_MESHY_FACTORY_RUNTIME_FILES
                                         for encoding in ("utf-8", "utf-16le"))
PUBLIC_MESHY_PROFILES = (COMMAND_MESHY_PROFILE, FACILITY_MESHY_PROFILE, TRAFFIC_MESHY_PROFILE, *CRUISERS_MESHY_PROFILES)
TITLE_RAID_VFX_ROOT = "Content/Pax/VFX/"
TITLE_RAID_VFX_FILES = tuple(TITLE_RAID_VFX_ROOT + name for name in (
    "M_PaxRippleRing.uasset",
    "NS_Campaign_Explosion_Energy_Near.uasset",
    "M_CampaignFX_Flash.uasset",
    "M_CampaignFX_Spark.uasset",
    "NET_Campaign_LocalCombat.uasset",
))
TITLE_RAID_COMPACT_PROFILE = "compact-rupture-v1"
TITLE_RAID_COMPACT_FILE = TITLE_RAID_VFX_ROOT + "NS_Title_HullRupture.uasset"
CAMPAIGN_AND_TITLE_VFX_PROFILE = "campaign-and-title-v1"
CAMPAIGN_COMBAT_VFX_FILES = tuple(TITLE_RAID_VFX_ROOT + name + '.uasset' for name in (
    'NS_Campaign_Explosion', 'NS_Campaign_Impact', 'NS_Campaign_ShieldImpact', 'NS_Campaign_Engine',
    *(f'NS_Campaign_Explosion_{family}{suffix}' for family in ('Kinetic', 'Energy', 'Plasma', 'Torpedo')
      for suffix in ('', '_Near')), 'M_CampaignFX_Needle', 'M_CampaignFX_Ring'))
TITLE_RAID_COMPACT_REFERENCE = re.compile(
    rb'"/Game/Pax/VFX/NS_Title_HullRupture(?:[.]NS_Title_HullRupture)?"', re.IGNORECASE)
TITLE_SCENE_SOURCE = "Source/PaxGame/Private/PaxTitleSceneActor.cpp"
LICENSE_DIR = "Assets/UserImports/2026-11-17/LICENSES"
LICENSE_FILES = (
    f"{LICENSE_DIR}/kenney-interface-sounds-License.txt",
    f"{LICENSE_DIR}/kenney-sci-fi-sounds-License.txt",
)
CONFIG_FILES = (
    "Config/DefaultEngine.ini", "Config/DefaultGame.ini", "Config/DefaultInput.ini",
    "Config/Android/AndroidEngine.ini",
)
DEVICE_PROFILE_CONFIG = "Config/DefaultDeviceProfiles.ini"
AUDIT_FILE = "Source/PaxGame/Private/PaxRuntimeAssetAudit.generated.inl"
REQUIRED_FALLBACKS = (
    "Content/Pax/Maps/Galaxy.umap",
    "Content/Pax/Demo/DemoRound.umap",
    "Content/Pax/Planets/PLN_Rock_01.uasset",
    "Content/Pax/Planets/PLN_Ocean_01.uasset",
    "Content/Pax/Planets/PLN_Gas_01.uasset",
    "Content/Pax/Station/STN_Ring_01.uasset",
    "Content/Pax/Materials/M_PaxPlanet.uasset",
    "Content/Pax/Materials/M_PaxStar.uasset",
    "Content/Pax/Materials/M_PaxSolarSurface.uasset",
    "Content/Pax/Materials/M_PaxSolarHalo.uasset",
    "Content/Pax/Materials/M_PaxAtmosphere.uasset",
    "Content/Pax/Materials/M_PaxClouds.uasset",
    "Content/Pax/Materials/M_PaxHull.uasset",
)
PRIVATE_CONFIG = re.compile(
    r"(?im)^\s*[+\-!.]?\s*(?:securitytoken|keystorepassword|keypassword|"
    r"storepassword|encryptionkey|signingprivateexponent|signingmodulus)\s*="
)
AUDIT_ENTRY = re.compile(r'^\s*\{TEXT\("([^"]+)"\),EAuditKind::\w+,\d+,\d+,\d+\},$', re.MULTILINE)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def title_raid_vfx_roster(meshy_profile, title_raid_vfx_profile=None):
    if title_raid_vfx_profile == CAMPAIGN_AND_TITLE_VFX_PROFILE:
        return tuple(dict.fromkeys((*TITLE_RAID_VFX_FILES, TITLE_RAID_COMPACT_FILE, *CAMPAIGN_COMBAT_VFX_FILES)))
    if title_raid_vfx_profile is not None:
        require(title_raid_vfx_profile == TITLE_RAID_COMPACT_PROFILE, "Unknown title raid VFX profile.")
        return (*TITLE_RAID_VFX_FILES, TITLE_RAID_COMPACT_FILE)
    return TITLE_RAID_VFX_FILES if meshy_profile in TITLE_RAID_VFX_MESHY_PROFILES else ()


def required_fallback_files(files, meshy_profile=None, title_raid_vfx_profile=None, meshy_debris_profile=None):
    title = tuple(sorted(name for name in files if name.startswith("Content/Pax/TitleAssets/NASA20261125/")))
    if title:
        require("Assets/Title/NASA20261125/manifest.json" in files and all(name in title for name in (
            "Content/Pax/TitleAssets/NASA20261125/Meshes/SM_Title_ISS.uasset",
            "Content/Pax/TitleAssets/NASA20261125/Meshes/SM_Title_Earth.uasset",
            "Content/Pax/TitleAssets/NASA20261125/Materials/M_Title_Earth.uasset",
            "Content/Pax/TitleAssets/NASA20261125/Materials/M_Title_Clouds.uasset")),
            "The NASA title needs its source manifest and canonical Earth and ISS packages.")
    ocean = {name for name in files if name.startswith(OCEAN_WORLD_ROOT)}
    if ocean or OCEAN_WORLD_SOURCE in files:
        require(OCEAN_WORLD_SOURCE in files and ocean == set(OCEAN_WORLD_FILES),
                "Public inputs contain an incomplete or unapproved ocean-world roster.")
    survival_packages = {name for name in files if name.startswith(SURVIVAL_ROOT)}
    survival_sources = {name for name in files if name.startswith(SURVIVAL_SOURCE_ROOT)}
    survival = ()
    if survival_packages or survival_sources or SURVIVAL_MAP in files:
        roster = survival_runtime_profile(survival_packages)
        require(survival_sources == set(SURVIVAL_SOURCE_FILES) and SURVIVAL_MAP in files,
                "Public inputs contain an incomplete or unapproved Sector Survival roster.")
        survival = (*roster, SURVIVAL_MAP)
    title_raid_vfx = title_raid_vfx_roster(meshy_profile, title_raid_vfx_profile)
    actual = {name for name in files if name.casefold().startswith(TITLE_RAID_VFX_ROOT.casefold())}
    require(actual == set(title_raid_vfx), "Public inputs must admit the exact title raid VFX dependencies.")
    return (*REQUIRED_FALLBACKS, *(OCEAN_WORLD_FILES if ocean else ()), *title, *survival, *title_raid_vfx,
            *required_meshy_files(files, meshy_profile, meshy_debris_profile))


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def encode_json(data):
    return (json.dumps(data, indent=2, sort_keys=True, ensure_ascii=False) + "\n").encode("utf-8")


def check_path(root, path):
    require(path.resolve(strict=True).is_relative_to(root), f"Path escapes project: {path.relative_to(root)}")
    for item in (path, *path.parents):
        if item == root:
            break
        require(not item.is_symlink() and not getattr(item, "is_junction", lambda: False)(),
                f"Linked project input: {item.relative_to(root)}")


def files_in(root, directory, suffixes):
    path = root / directory
    require(path.is_dir(), f"Missing input directory: {directory}")
    check_path(root, path)
    for item in sorted(path.rglob("*")):
        check_path(root, item)
        if item.is_file() and item.suffix.lower() in suffixes:
            yield item.relative_to(root).as_posix()


def survival_release_enabled(game_config):
    versions = re.findall(r"(?im)^[ \t]*ProjectVersion[ \t]*=[ \t]*([^\s;]+)", game_config)
    if not versions:
        return False
    version = re.fullmatch(r"(\d+)\.(\d+)\.(\d+)(?:[-+][\w.+-]+)?", versions[-1])
    require(version is not None, f"Invalid public project version: {versions[-1]}")
    return tuple(map(int, version.groups())) >= (0, 6, 9)


def survival_runtime_profile(packages):
    for roster in SURVIVAL_RUNTIME_PROFILES:
        if set(packages) == set(roster):
            return roster
    raise ValueError("Public inputs contain an incomplete or unapproved Sector Survival roster.")


def survival_input_files(root):
    receipt_path = root / SURVIVAL_RECEIPT
    check_path(root, receipt_path)
    receipt = read_json(receipt_path)
    require(isinstance(receipt, dict) and receipt.get("schema") == "pax-survival-unreal-import-v1"
            and receipt.get("valid") is True, "Missing successful Sector Survival Unreal import.")

    for leaf, tag, schema in SURVIVAL_SOURCE_SCHEMAS:
        path = root / (SURVIVAL_SOURCE_ROOT + leaf)
        check_path(root, path)
        data = path.read_bytes()
        require(data and receipt.get(tag) == digest(data), f"Survival provenance changed after import: {leaf}")
        if schema:
            manifest = json.loads(data)
            require(isinstance(manifest, dict) and manifest.get("schema") == schema,
                    f"Unrecognized Survival source manifest: {leaf}")

    actual = set(files_in(root, SURVIVAL_ROOT, PACKAGE_SUFFIXES))
    roster = survival_runtime_profile(actual)
    catalog = read_json(root / (SURVIVAL_SOURCE_ROOT + "catalog.json"))
    if catalog.get("meshPolicy", {}).get("enemyAnimations"):
        require(roster == SURVIVAL_CURRENT_RUNTIME_FILES,
                "The animated enemy catalogue requires the current Sector Survival roster.")
    expected = set(roster)
    records = receipt.get("runtimePackages")
    require(isinstance(records, list) and len(records) == len(expected),
            "Incomplete Sector Survival import package receipt.")
    confirmed = set()
    for record in records:
        name = record.get("relativeFile") if isinstance(record, dict) else None
        require(isinstance(name, str) and name in expected and name not in confirmed,
                "Unexpected or duplicate path in Sector Survival import receipt.")
        data = (root / name).read_bytes()
        require(data and record.get("bytes") == len(data) and record.get("sha256") == digest(data),
                f"Survival package changed after import: {name}")
        confirmed.add(name)
    return (*SURVIVAL_SOURCE_FILES, *roster)


def cruisers_meshy_receipt_path(role, revision):
    require(role in {entry[0] for entry in CRUISERS_MESHY_ROLES}
            and isinstance(revision, str) and CRUISERS_MESHY_REVISION.fullmatch(revision),
            "Invalid Meshy cruisers and raid preparation revision or role.")
    return f"{CRUISERS_MESHY_SOURCE}prepared-{role}-{revision}/unreal-import-receipt.json"


def cruisers_meshy_kind(role, catalog):
    if catalog == "kinetik":
        return "module"
    if catalog == "title":
        return "raid"
    return "facility" if role == CRUISERS_MESHY_FACTORY_ROLE else "cruiser"


def required_meshy_files(files, profile=None, debris_profile=None):
    debris = {name for name in files if name.casefold().startswith((
        "content/pax/generated/meshy/visualoverhaul_20261128/",
        "assets/generated/meshy/20261128-faction-debris/", DEBRIS_SOURCE.casefold()))}
    if debris_profile is None:
        require(not debris, "Meshy debris requires its explicit release profile.")
        return _required_meshy_files_base(files, profile)
    require(debris_profile == DEBRIS_PROFILE, "Unrecognized Meshy debris release profile.")
    expected = set(DEBRIS_RUNTIME_FILES) | set(DEBRIS_SOURCE_FILES)
    require(debris == expected, "Meshy debris must contain exactly its thirty packages and six import receipts.")
    base = _required_meshy_files_base(set(files)-debris, profile)
    return (*base, *DEBRIS_RUNTIME_FILES)


def _required_meshy_files_base(files, profile=None):
    require(profile in (None, *PUBLIC_MESHY_PROFILES),
            "Unrecognized public Meshy profile.")
    prefixes = ("content/pax/generated/meshy/", COMMAND_MESHY_ROOT.casefold(), FACILITY_MESHY_ROOT.casefold(),
                TRAFFIC_MESHY_ROOT.casefold(), CRUISERS_MESHY_ROOT.casefold())
    actual = {name for name in files if name.casefold().startswith(prefixes)}
    command_sources = {name for name in files if name.casefold().startswith(COMMAND_MESHY_SOURCE.casefold())}
    facility_sources = {name for name in files if name.casefold().startswith(FACILITY_MESHY_SOURCE.casefold())}
    traffic_sources = {name for name in files if name.casefold().startswith(TRAFFIC_MESHY_SOURCE.casefold())}
    cruisers_sources = {name for name in files if name.casefold().startswith(CRUISERS_MESHY_SOURCE.casefold())}
    smart_sources = {name for name in files if name.casefold().startswith(SMART_FACTORY_MESHY_SOURCE.casefold())}
    cruisers = profile in CRUISERS_MESHY_PROFILES
    smart_factory = profile == CRUISERS_MESHY_SMART_FACTORY_PROFILE
    omit_factory = profile in (CRUISERS_MESHY_NO_FACTORY_PROFILE, CRUISERS_MESHY_SMART_FACTORY_PROFILE)
    if smart_factory:
        visual = smart_sources - set(SMART_FACTORY_MESHY_FIXED_SOURCE_FILES)
        require(len(visual) == 1 and all(name.startswith(SMART_FACTORY_MESHY_SOURCE + "review/")
                and name.endswith(".json") and ".." not in Path(name).parts and "\\" not in name and ":" not in name
                for name in visual) and set(SMART_FACTORY_MESHY_FIXED_SOURCE_FILES).issubset(smart_sources),
                "Meshy smart factory requires its exact source selection, native receipt, attribution and visual proof.")
    else:
        require(not smart_sources, "Meshy smart factory source requires its explicit opt-in profile.")
    if cruisers:
        fixed_sources = CRUISERS_MESHY_NO_FACTORY_FIXED_SOURCE_FILES if omit_factory else CRUISERS_MESHY_FIXED_SOURCE_FILES
        roles = CRUISERS_MESHY_NO_FACTORY_ROLES if omit_factory else CRUISERS_MESHY_ROLES
        receipts = cruisers_sources - set(fixed_sources)
        for role, _, _ in roles:
            prefix = f"{CRUISERS_MESHY_SOURCE}prepared-{role}-"
            tail = "/unreal-import-receipt.json"
            selected = {path for path in receipts if path.startswith(prefix) and path.endswith(tail)
                        and CRUISERS_MESHY_REVISION.fullmatch(path.removeprefix(prefix).removesuffix(tail))}
            require(len(selected) == 1, f"Meshy cruisers and raid requires one selected import receipt for {role}.")
            if omit_factory:
                require(selected == {cruisers_meshy_receipt_path(role, "r7")},
                        f"Meshy five-model profile requires the corrected R7 import for {role}.")
            receipts.difference_update(selected)
        required = (*fixed_sources, DEVICE_PROFILE_CONFIG, STUDIO_AUDIO_SOURCE, *STUDIO_AUDIO_WITH_TITLE_FILES)
        require(not receipts and set(required).issubset(files), "Meshy cruisers and raid source, texture policy or audio roster differs.")
    else:
        require(not cruisers_sources, "Meshy cruisers and raid source requires an explicit opt-in profile.")
    if profile:
        facilities = profile != COMMAND_MESHY_PROFILE
        traffic = profile == TRAFFIC_MESHY_PROFILE or cruisers
        cruisers_files = (CRUISERS_MESHY_NO_FACTORY_RUNTIME_FILES if omit_factory and not smart_factory
                          else CRUISERS_MESHY_RUNTIME_FILES)
        expected = (MESHY_RUNTIME_FILES + COMMAND_MESHY_RUNTIME_FILES
                    + (FACILITY_MESHY_RUNTIME_FILES if facilities else ())
                    + (TRAFFIC_MESHY_RUNTIME_FILES if traffic else ())
                    + (cruisers_files if cruisers else ()))
        require(command_sources == set(COMMAND_MESHY_SOURCE_FILES) and actual == set(expected)
                and facility_sources == (set(FACILITY_MESHY_SOURCE_FILES) if facilities else set())
                and traffic_sources == (set(TRAFFIC_MESHY_SOURCE_FILES) if traffic else set())
                and set(MESHY_SOURCE_FILES).issubset(files),
                "Public Meshy profiles require their exact package rosters and attribution.")
        return expected
    require(not command_sources and not facility_sources and not traffic_sources,
            "Meshy supplemental source evidence requires an explicit opt-in profile.")
    if not actual and MESHY_ATTRIBUTION not in files:
        return ()  # Historical public stages had no admitted Meshy bundle.
    require(actual == set(MESHY_RUNTIME_FILES) and set(MESHY_SOURCE_FILES).issubset(files),
            "Public inputs contain an incomplete or unapproved Meshy roster or attribution.")
    return MESHY_RUNTIME_FILES


def meshy_original_inputs(root, include_debris=False):
    """Verify existing text requests -> downloaded GLB -> prepared import sources.

    No account plan or per-model licence is inferred from a credit balance or an
    API response. The separate attribution documents the reviewed provider terms.
    """
    def document(name):
        path = root / name
        check_path(root, path)
        return read_json(path)

    old_root = "Assets/Generated/Meshy/20261127-system-assets/"
    new_root = "Assets/Generated/Meshy/20261127-visual-overhaul/"
    old = document(old_root + "requests.json")
    requests = document(new_root + "first-batch-requests.json")
    require(old.get("schema") == "pax.meshy-planned-requests.v1"
            and requests.get("schema") == "pax.meshy-visual-batch.v1", "Unrecognized original Meshy text requests.")
    old_rows = {row["name"]: row for row in old["assets"]}
    new_rows = {row["name"]: row for row in requests["assets"]}
    require(len(old_rows) == len(old["assets"]) == 2 and len(new_rows) == len(requests["assets"]) == 6,
            "Unexpected original Meshy request roster.")
    previews = {row["name"]: row for row in document(new_root + "first-batch-preview-tasks.json")}
    refinements = {row["name"]: row for row in document(new_root + "first-batch-pbr-tasks.json")}
    downloads = {row["name"]: row for row in document(new_root + "source/download-retry-verification.json")}
    require(set(new_rows) == set(previews) == set(refinements) == set(downloads), "Meshy task/download roster differs.")
    debris_rows = debris_downloads = None
    if include_debris:
        plan = document(DEBRIS_SOURCE + "generation-plan.json")
        delivery = document(DEBRIS_SOURCE + "source-delivery-verification.json")
        require(plan.get("schema") == 1 and plan.get("provider") == "Meshy"
                and delivery.get("schema") == "pax-meshy-debris-delivery-v1",
                "Unrecognized Meshy debris source records.")
        pipeline = plan["pipeline"]
        require(pipeline.get("geometryModel") == "meshy-t2.5" and pipeline.get("modelType") == "smart-topology"
                and pipeline.get("textureModel") == "meshy-7" and pipeline.get("pbr") is True,
                "Meshy debris requires its reviewed Smart Topology and PBR pipeline.")
        debris_rows = {row["role"]: row for row in plan["assets"]}
        debris_downloads = {row["role"]: row for row in delivery["assets"]}
        expected_roles = {group[0] for group in DEBRIS_GROUPS}
        require(len(plan["assets"]) == len(delivery["assets"]) == 6
                and set(debris_rows) == set(debris_downloads) == expected_roles,
                "Meshy debris source/task roster differs.")
    proof = {}
    groups = (*MESHY_GROUPS, *(DEBRIS_GROUPS if include_debris else ()))
    for role, namespace, stem, prepared in groups:
        if namespace == "SystemAssets_20261127":
            row = old_rows["SM_" + stem]
            geometry, texture = row["geometry"], row["texture"]
            require(set(geometry) == {"ai_model", "prompt", "target_polycount", "topology"}
                    and set(texture) == {"ai_model", "texture_resolution", "enable_pbr", "texture_prompt"},
                    "Meshy system input must remain original text without image/reference inputs.")
            geometry_task, texture_task = row["geometry_task_id"], row["texture_task_id"]
            delivery = document(old_root + role + "-receipt.json")
            if role == "gas-giant":
                require(delivery["task"]["task_type"] == "text-to-3d-refine"
                        and delivery["task"]["status"] == "SUCCEEDED"
                        and delivery["task"]["task_id"] == texture_task, "Gas giant native provider receipt differs.")
                downloaded = delivery["delivery"]
            else:
                require(delivery["geometry_task_id"] == geometry_task and delivery["texture_task_id"] == texture_task,
                        "Asteroid provider task identity differs.")
                downloaded = delivery
            glb = root / old_root / (role + ".glb")
        elif namespace == "VisualOverhaul_20261128":
            row = debris_rows[role]
            downloaded = debris_downloads[role]
            task = downloaded["provider_task"]
            geometry_task, texture_task = row["task_id"], row["texture_task_id"]
            require(all(COMMAND_MESHY_TASK_ID.fullmatch(str(value)) for value in (geometry_task, texture_task))
                    and row.get("task_type") == "text-to-3d-preview"
                    and row.get("preview_status") == row.get("texture_status") == "SUCCEEDED"
                    and row.get("ai_model") == "meshy-t2.5" and row.get("model_type") == "smart-topology"
                    and downloaded.get("fresh_provider_export_matches_source") is True
                    and downloaded.get("task_id") == task.get("task_id") == texture_task
                    and task.get("status") == "SUCCEEDED" and task.get("task_type") == "text-to-3d-refine"
                    and task.get("ai_model") == "meshy-t2.5" and task.get("texture_ai_model") == "meshy-7"
                    and task.get("model_type") == "smart-topology" and task.get("textured") is True
                    and task.get("prompt") == row.get("prompt")
                    and task.get("texture_prompt") == row.get("texture_prompt"),
                    f"Meshy debris provider chain differs: {role}")
            geometry = {"prompt": row["prompt"]}
            texture = {"texture_prompt": row["texture_prompt"], "enable_pbr": True}
            glb = root / DEBRIS_SOURCE / "textured-glb" / (role + ".glb")
            require(downloaded.get("source_relative") == glb.relative_to(root).as_posix()
                    and row.get("textured_glb_sha256") == downloaded.get("sha256"),
                    f"Meshy debris source selection differs: {role}")
        else:
            row = new_rows[role]
            geometry, texture = row["preview"], row["refine"]
            require(set(geometry) == {"request_id", "ai_model", "target_polycount", "prompt"}
                    and set(texture) == {"request_id", "ai_model", "texture_resolution", "enable_pbr", "texture_prompt"},
                    "Meshy overhaul input must remain original text without image/reference inputs.")
            preview, refinement = previews[role], refinements[role]
            require(preview.get("error") is None and refinement.get("error") is None
                    and preview["task"]["task_type"] == "text-to-3d-preview"
                    and refinement["task"]["task_type"] == "text-to-3d-refine", "Unrecognized Meshy generation mode.")
            geometry_task, texture_task = preview["task"]["task_id"], refinement["task"]["task_id"]
            downloaded = downloads[role]
            require(downloaded.get("task_id") == texture_task and not downloaded.get("error"), "Meshy download task differs.")
            glb = root / new_root / "source" / (role + ".glb")
        require(isinstance(geometry["prompt"], str) and geometry["prompt"].strip()
                and isinstance(texture["texture_prompt"], str) and texture["texture_prompt"].strip()
                and texture["enable_pbr"] is True, "Missing original Meshy text/PBR request.")
        check_path(root, glb)
        raw = glb.read_bytes()
        require(len(raw) >= 12 and struct.unpack("<4sII", raw[:12]) == (b"glTF", 2, len(raw))
                and len(raw) == downloaded["bytes"] and digest(raw) == downloaded["sha256"],
                f"Original Meshy source download changed: {role}")
        preparation = root / prepared / "preparation-receipt.json"
        check_path(root, preparation)
        ready = read_json(preparation)
        require(ready.get("schema") == "pax-meshy-system-preparation-v1" and ready.get("success") is True
                and ready.get("source_unchanged") is True and ready.get("asset_name") == "SM_" + stem
                and ready.get("source_glb_sha256") == digest(raw)
                and Path(ready["source_glb"]).resolve(strict=True) == glb.resolve(strict=True),
                f"Meshy preparation no longer binds the original GLB: {role}")
        for relative, sha in ready["files"].items():
            require(not Path(relative).is_absolute() and ".." not in Path(relative).parts and "\\" not in relative,
                    "Invalid prepared Meshy source path.")
            path = preparation.parent / relative
            check_path(root, path)
            require(digest(path.read_bytes()) == sha, f"Prepared Meshy source changed: {role}/{relative}")
        require(len(ready["lod_triangles"]) == 3 and all(isinstance(n, int) and n > 0 for n in ready["lod_triangles"]),
                "Incomplete Meshy source LOD evidence.")
        proof[role] = {"inputKind": "original-text-to-3d", "geometryTaskId": geometry_task, "textureTaskId": texture_task,
                       "geometryPromptSha256": digest(geometry["prompt"].encode("utf-8")),
                       "texturePromptSha256": digest(texture["texture_prompt"].encode("utf-8")),
                       "sourceGlbSha256": digest(raw), "preparationSha256": digest(preparation.read_bytes())}
        if namespace == "VisualOverhaul_20261128":
            receipt = prepared + "/unreal-import-receipt.json"
            path = root / receipt
            check_path(root, path)
            proof[role].update(assetUse="faction-combat-debris", nativeImportReceipt=receipt,
                               nativeImportSha256=digest(path.read_bytes()))
    return proof


def meshy_input_files(root, include_debris=False):
    if not (root / MESHY_ATTRIBUTION).exists():
        return (), None
    notice = root / MESHY_ATTRIBUTION
    check_path(root, notice)
    text = notice.read_text(encoding="utf-8-sig")
    groups = (*MESHY_GROUPS, *(DEBRIS_GROUPS if include_debris else ()))
    runtime = (*MESHY_RUNTIME_FILES, *(DEBRIS_RUNTIME_FILES if include_debris else ()))
    sources = (*MESHY_SOURCE_FILES, *(DEBRIS_SOURCE_FILES if include_debris else ()))
    require(all(part in text for part in ("Meshy", "SeBBos chaotiKKK Game Studio", "CC BY 4.0",
                "https://creativecommons.org/licenses/by/4.0/", "https://www.meshy.ai/terms-of-use",
                *("SM_" + group[2] for group in groups))), "Incomplete Meshy attribution.")
    proof = meshy_original_inputs(root, True) if include_debris else meshy_original_inputs(root)
    for group in groups:
        role, _, _, prepared = group
        receipt = root / prepared / "unreal-import-receipt.json"
        check_path(root, receipt)
        native = read_json(receipt)
        require(native.get("role") == role and native.get("source_glb_sha256") == proof[role]["sourceGlbSha256"]
                and native.get("preparation_sha256") == proof[role]["preparationSha256"],
                f"Meshy native import no longer binds its prepared source: {role}")
        expected = set(meshy_group_files(group))
        records = native.get("packages")
        require(isinstance(records, list) and len(records) == len(expected), "Incomplete Meshy import package receipt.")
        confirmed = set()
        for record in records:
            package = record.get("package", "")
            require(package.startswith("/Game/"), "Invalid Meshy runtime package path.")
            name = "Content/" + package.removeprefix("/Game/") + ".uasset"
            require(name in expected and name not in confirmed, "Unexpected or duplicate Meshy package receipt.")
            path = root / name
            check_path(root, path)
            data = path.read_bytes()
            require(data and digest(data) == record.get("sha256"), f"Meshy package changed after import: {name}")
            confirmed.add(name)
    for namespace in {group[1] for group in groups}:
        actual = set(files_in(root, f"Content/Pax/Generated/Meshy/{namespace}", PACKAGE_SUFFIXES))
        expected = {name for name in runtime if f"/Meshy/{namespace}/" in name}
        require(actual == expected, "Unexpected Meshy runtime package roster.")
    return (*sources, *runtime), proof


def command_meshy_input_files(root):
    return supplemental_meshy_input_files(root, COMMAND_MESHY_SOURCE, COMMAND_MESHY_ROOT,
                                         COMMAND_MESHY_ROLES, COMMAND_MESHY_LOD_LIMITS, "command")


def facility_meshy_input_files(root):
    return supplemental_meshy_input_files(root, FACILITY_MESHY_SOURCE, FACILITY_MESHY_ROOT,
                                         FACILITY_MESHY_ROLES, FACILITY_MESHY_LOD_LIMITS, "facility")


def supplemental_meshy_input_files(root, source, runtime, roles, lod_limits, kind):
    label = "Meshy command ship" if kind == "command" else "Meshy facility"

    def document(relative):
        path = root / source / relative
        check_path(root, path)
        return read_json(path)

    def roster(rows, key):
        by_role = {row[key]: row for row in rows}
        require(len(by_role) == len(rows) and set(by_role) == {role for role, _, _ in roles},
                f"{label} source receipts must identify each approved role exactly once.")
        return by_role

    requested = document("requests.json")
    downloaded = document("download-verification.json")
    require(requested.get("schema") == "pax.meshy-visual-batch.v1"
            and downloaded.get("schema") == "pax.meshy-download-batch.v1",
            f"Unrecognized {label} source receipt.")
    requests = roster(requested["assets"], "name")
    previews = roster(document("preview-tasks.json"), "name")
    refinements = roster(document("pbr-tasks.json"), "name")
    downloads = roster(downloaded["roles"], "role")

    notice = root / source / "ATTRIBUTION.txt"
    check_path(root, notice)
    credit = notice.read_text(encoding="utf-8-sig")
    require(all(text in credit for text in ("Meshy", "SeBBos chaotiKKK Game Studio",
                "https://creativecommons.org/licenses/by/4.0/", "https://www.meshy.ai/terms-of-use")),
            f"Incomplete {label} attribution.")
    proof = {}
    identities = set()
    credit_rows = []
    for role, stem, catalog_id in roles:
        request, preview, refine, delivery = requests[role], previews[role], refinements[role], downloads[role]
        geometry, texture = request["preview"], request["refine"]
        require(request["catalog_id"] == catalog_id
                and set(geometry) == {"request_id", "ai_model", "target_polycount", "prompt"}
                and set(texture) == {"request_id", "ai_model", "texture_resolution", "enable_pbr", "texture_prompt"}
                and isinstance(geometry["prompt"], str) and geometry["prompt"].strip()
                and isinstance(texture["texture_prompt"], str) and texture["texture_prompt"].strip()
                and texture["enable_pbr"] is True, f"Invalid original text/PBR request for {label}: {role}")
        first, last, result = preview["reply"], refine["reply"], delivery["result"]
        preview_id, texture_id = first["task_id"], last["task_id"]
        role_ids = (geometry["request_id"], texture["request_id"], preview_id, texture_id)
        require(all(isinstance(value, str) and COMMAND_MESHY_TASK_ID.fullmatch(value) for value in role_ids)
                and len(set(role_ids)) == len(role_ids) and not identities.intersection(role_ids)
                and preview["isError"] is False and refine["isError"] is False
                and preview["request_id"] == geometry["request_id"] and refine["request_id"] == texture["request_id"]
                and first["task_type"] == "text-to-3d-preview" and last["task_type"] == "text-to-3d-refine"
                and refine["preview_task_id"] == preview_id and delivery["taskId"] == result["task_id"] == texture_id
                and result["name"] == role and result["status"] == "SUCCEEDED" and result["textured"] is True
                and "glb" in result["formats"], f"{label} task chain differs: {role}")
        identities.update(role_ids)

        glb = root / source / "source" / f"{role}.glb"
        check_path(root, glb)
        raw = glb.read_bytes()
        glb_sha = digest(raw)
        require(len(raw) >= 12 and struct.unpack("<4sII", raw[:12]) == (b"glTF", 2, len(raw))
                and len(raw) == delivery["bytes"] and glb_sha == delivery["sha256"]
                and Path(delivery["path"]).resolve(strict=True) == glb,
                f"Original {label} GLB differs: {role}")
        prepared_dir = root / source / f"prepared-{role}"
        preparation = prepared_dir / "preparation-receipt.json"
        check_path(root, preparation)
        prepared = read_json(preparation)
        lods = prepared["lod_triangles"]
        prepared_files = prepared["files"]
        require(prepared["schema"] == "pax-meshy-system-preparation-v1" and prepared["kind"] == kind
                and prepared["success"] is True and prepared["source_unchanged"] is True
                and prepared["asset_name"] == "SM_" + stem and prepared["source_glb_sha256"] == glb_sha
                and Path(prepared["source_glb"]).resolve(strict=True) == glb
                and len(lods) == 3 and all(type(size) is int and 0 < size <= limit
                    for size, limit in zip(lods, lod_limits, strict=True))
                and lods[0] > lods[1] > lods[2]
                and all(f"FBX/SM_{stem}_LOD{level}.fbx" in prepared_files for level in range(3))
                and all(f"Textures/T_{stem}_{kind}.png" in prepared_files for kind in ("BaseColor", "Normal", "ORM")),
                f"Invalid {label} preparation or LOD evidence: {role}")
        for relative, sha in prepared_files.items():
            require(not Path(relative).is_absolute() and ".." not in Path(relative).parts and "\\" not in relative
                    and ":" not in relative, f"Invalid prepared {label} source path.")
            path = prepared_dir / relative
            check_path(root, path)
            require(digest(path.read_bytes()) == sha, f"Prepared {label} source changed: {role}/{relative}")

        native_path = prepared_dir / "unreal-import-receipt.json"
        check_path(root, native_path)
        preparation_sha = digest(preparation.read_bytes())
        native = read_json(native_path)
        native_lods = native["triangles"]
        require(native["role"] == role and native["source_glb_sha256"] == glb_sha
                and native["preparation_sha256"] == preparation_sha and len(native_lods) == len(lods)
                and all(type(size) is int and 0 < size <= limit for size, limit in zip(native_lods, lods, strict=True))
                and native_lods[0] > native_lods[1] > native_lods[2],
                f"{label} import receipt differs: {role}")
        if kind == "command":
            require(native["selection_collision"] == "one simple box" and native["team_tint"] == "BaseColor / TeamTintStrength",
                    f"{label} import receipt differs: {role}")
        else:
            require(native["instanced_static_meshes"] is True and native["texture_import_limit"] == 1024
                    and native["accent_tint"] == "AccentColor; 18 percent textured-surface multiplication",
                    f"{label} import receipt differs: {role}")
        expected = set(supplemental_meshy_group_files(runtime, stem))
        packages = native["packages"]
        require(len(packages) == len(expected), f"{label} import roster differs: {role}")
        for record in packages:
            package = record["package"]
            name = "Content/" + package.removeprefix("/Game/") + ".uasset"
            require(package.startswith("/Game/") and name in expected, f"Unexpected {label} package: {package}")
            expected.remove(name)
            path = root / name
            check_path(root, path)
            data = path.read_bytes()
            require(data and digest(data) == record["sha256"], f"{label} package changed after import: {name}")
        credit_rows.append((f"SM_{stem}", str(catalog_id), texture_id))
        proof[role] = {"inputKind": "original-text-to-3d", "catalogId": catalog_id,
                       "geometryTaskId": preview_id, "textureTaskId": texture_id,
                       "geometryPromptSha256": digest(geometry["prompt"].encode("utf-8")),
                       "texturePromptSha256": digest(texture["texture_prompt"].encode("utf-8")),
                       "sourceGlbSha256": glb_sha, "preparationSha256": preparation_sha,
                       "nativeImportSha256": digest(native_path.read_bytes())}

    runtime_files = tuple(name for _, stem, _ in roles for name in supplemental_meshy_group_files(runtime, stem))
    require(set(files_in(root, runtime, PACKAGE_SUFFIXES)) == set(runtime_files), f"Unexpected {label} runtime package roster.")
    declared = [tuple(line.split(" / ")) for line in credit.splitlines() if line.startswith("SM_")]
    if kind == "command":
        expected_credits = [(name, name.removeprefix("SM_MeshyCommand_"), catalog_id, task_id)
                            for name, catalog_id, task_id in credit_rows]
    else:
        require(all(len(parts) >= 3 for parts in declared), f"Invalid {label} attribution row.")
        declared = [(parts[0], *parts[-2:]) for parts in declared]
        expected_credits = credit_rows
    require(sorted(declared) == sorted(expected_credits), f"{label} task attribution differs from the approved roster.")
    native_sources = tuple(f"{source}prepared-{role}/unreal-import-receipt.json" for role, _, _ in roles)
    return (source + "ATTRIBUTION.txt", *native_sources, *runtime_files), proof


def traffic_meshy_validate_normal_repair(role, report, lods):
    require(len(report) == len(lods) == 3, f"Incomplete Meshy normal repair evidence: {role}")
    for lod, (row, triangles) in enumerate(zip(report, lods, strict=True)):
        require(row["lod"] == lod and row["triangles"] == triangles and row["positions_indices_uv_identical"] is True
                and row["old_invalid_referenced_corners"] == (ARK_MESHY_REPAIRED_CORNERS[role] if lod == 0 else 0)
                and row["new_invalid_referenced_corners"] == 0 and 0 <= row["max_valid_normal_drift_degrees"] <= 1,
                f"Unexpected Meshy normal repair result: {role}/LOD{lod}")


def traffic_meshy_check_repaired_ark(root, role, stem, baseline_dir, preparation, prepared, native_path, native, evidence):
    preparation_sha = digest(preparation.read_bytes())
    old_preparation = baseline_dir / "preparation-receipt.json"
    mirror = preparation.parent / native_path.name
    for path in (old_preparation, mirror):
        check_path(root, path)
    original = read_json(old_preparation)
    repair = native.get("geometry_repair", {})
    lod0 = f"FBX/SM_{stem}_LOD0.fbx"
    require(mirror.read_bytes() == native_path.read_bytes() and repair.get("lod") == 0
            and repair.get("preparation_path") == preparation.relative_to(root).as_posix()
            and repair.get("previous_preparation_sha256") == digest(old_preparation.read_bytes())
            and repair.get("original_fbx_sha256") == original["files"][lod0]
            and repair.get("repaired_fbx_sha256") == prepared["files"][lod0] != original["files"][lod0]
            and original["source_glb_sha256"] == prepared["source_glb_sha256"]
            and original["target_dimensions_metres"] == prepared["target_dimensions_metres"],
            f"Native Meshy R3 repair provenance differs: {role}")
    lower_lods = {f"FBX/SM_{stem}_LOD{lod}.fbx" for lod in (1, 2)}
    unchanged = lower_lods | {name for name in prepared["files"] if name.startswith(("Textures/", "SourceTextures/"))}
    require(unchanged == lower_lods | {name for name in original["files"] if name.startswith(("Textures/", "SourceTextures/"))},
            f"Meshy R3 repair library differs: {role}")
    for relative in unchanged | {lod0}:
        path = baseline_dir / relative
        check_path(root, path)
        require(digest(path.read_bytes()) == original["files"][relative]
                and (relative == lod0 or original["files"][relative] == prepared["files"][relative]),
                f"Meshy R3 repair changed an unrelated source: {role}/{relative}")
    report = [lod["invalid_corner_normal_repair"] for lod in prepared["lods"]]
    require([row["replaced_corners"] for row in report] == [ARK_MESHY_REPAIRED_CORNERS[role], 0, 0]
            and all(row["nonunit_corners_after"] == 0 and 0 <= row["max_unchanged_direction_degrees"] <= 1 for row in report)
            and repair.get("prepared_corner_normal_repair") == report[0]
            and evidence["receipt_sha256"] == preparation_sha
            and evidence["PBR_and_SourceTextures_byte_identical"] is True and evidence["lower_lods_byte_identical"] is True
            and evidence["source_glb_unchanged"] is True,
            f"Meshy R3 repair does not match the local and independent receipts: {role}")
    traffic_meshy_validate_normal_repair(role, evidence["lods"], prepared["lod_triangles"])


def traffic_meshy_input_files(root):
    def document(relative):
        path = root / TRAFFIC_MESHY_SOURCE / relative
        check_path(root, path)
        return read_json(path)

    def roster(rows, roles, key="id"):
        indexed = {row[key]: row for row in rows}
        require(len(indexed) == len(rows) and set(indexed) == roles, "Unexpected Meshy traffic evidence roster.")
        return indexed

    roles = {role for role, _, _ in TRAFFIC_MESHY_ROLES}
    plan = document("generation-plan.json")
    glb_check = document("glb-verification.json")
    normal_check = document("review/independent-normal-repair-validation.json")
    require(plan["schema"] == 1 and plan["geometry"] == "meshy-t2.5" and plan["texture"] == "meshy-7"
            and plan["textureResolution"] == "2k" and glb_check["schema"] == 1 and glb_check["pass"] is True
            and glb_check["stage"] == "downloaded-source" and normal_check["pass"] is True,
            "Unrecognized Meshy traffic preparation or source evidence.")
    jobs = roster(plan["jobs"], roles)
    previews = roster(document("preview-submissions.json"), roles)
    refinements = roster(document("refine-submissions.json"), roles)
    downloads = roster(document("downloads.json"), roles)
    verified = roster(glb_check["assets"], roles)
    repairs = roster(normal_check["repairs"], set(ARK_MESHY_REPAIRED_CORNERS), "role")
    notice = root / TRAFFIC_MESHY_ATTRIBUTION
    check_path(root, notice)
    credit = notice.read_text(encoding="utf-8-sig")
    require(all(text in credit for text in ("pax-meshy-traffic-and-arks-attribution-v1", "Meshy", "SeBBos chaotiKKK Game Studio",
                "https://creativecommons.org/licenses/by/4.0/", "https://www.meshy.ai/terms-of-use")),
            "Incomplete Meshy traffic attribution.")
    credit_rows = roster([dict(line.split(": ", 1) for line in block.splitlines() if ": " in line)
                          for block in re.split(r"\n(?=Role: )", credit)[1:]], roles, "Role")

    identities = set()
    proof = {}
    for role, stem, catalog_id in TRAFFIC_MESHY_ROLES:
        job, preview, refine, delivery, verified_glb = jobs[role], previews[role], refinements[role], downloads[role], verified[role]
        geometry, texture = preview["task"], refine["task"]
        ids = (job["previewRequest"], job["refineRequest"], geometry["task_id"], texture["task_id"])
        require(all(isinstance(value, str) and COMMAND_MESHY_TASK_ID.fullmatch(value) for value in ids)
                and len(set(ids)) == 4 and not identities.intersection(ids)
                and preview["error"] is None and refine["error"] is None
                and preview["requestId"] == ids[0] and refine["requestId"] == ids[1]
                and geometry["task_type"] == "text-to-3d-preview" and texture["task_type"] == "text-to-3d-refine"
                and isinstance(job["mesh"], str) and job["mesh"].strip()
                and isinstance(job["texture"], str) and job["texture"].strip(),
                f"Meshy traffic request and task identities differ: {role}")
        identities.update(ids)
        # These submission summaries identify role and request IDs. They do not archive provider-side preview linkage.
        glb_relative = f"source/{role}.glb"
        glb = root / TRAFFIC_MESHY_SOURCE / glb_relative
        check_path(root, glb)
        raw = glb.read_bytes()
        glb_sha = digest(raw)
        require(len(raw) >= 12 and struct.unpack("<4sII", raw[:12]) == (b"glTF", 2, len(raw))
                and delivery["file"] == verified_glb["file"] == glb_relative
                and delivery["taskId"] == verified_glb["taskId"] == ids[3]
                and delivery["bytes"] == verified_glb["bytes"] == len(raw)
                and delivery["sha256"] == verified_glb["sha256"] == glb_sha
                and verified_glb["validPbrChannels"] is True and verified_glb["embeddedTextureSizes"] == [[2048, 2048]] * 3,
                f"Meshy traffic GLB or PBR evidence differs: {role}")

        baseline = root / TRAFFIC_MESHY_SOURCE / f"prepared-{role}"
        revision = "r3" if role in repairs else "original"
        prepared_dir = baseline.with_name(baseline.name + "-r3") if revision == "r3" else baseline
        preparation = prepared_dir / "preparation-receipt.json"
        native_path = baseline / "unreal-import-receipt.json"
        for path in (preparation, native_path):
            check_path(root, path)
        prepared, native = read_json(preparation), read_json(native_path)
        preparation_sha = digest(preparation.read_bytes())
        native_sha = digest(native_path.read_bytes())
        lods = prepared["lod_triangles"]
        title = catalog_id is None
        limits = TRAFFIC_MESHY_LOD_LIMITS if title else ARK_MESHY_LOD_LIMITS
        prepared_textures = {f"Textures/T_{stem}_{kind}.png" for kind in ("BaseColor", "Normal", "ORM")}
        required_sources = prepared_textures | {f"FBX/SM_{stem}_LOD{lod}.fbx" for lod in range(3)}
        require(prepared["schema"] == "pax-meshy-system-preparation-v1" and prepared["success"] is True
                and prepared["source_unchanged"] is True and prepared["kind"] == ("traffic" if title else "ark")
                and prepared["asset_name"] == "SM_" + stem and prepared["source_glb_sha256"] == glb_sha
                and Path(prepared["source_glb"]).resolve(strict=True) == glb and prepared["texture_import_limit"] == 2048
                and len(lods) == 3 and all(type(count) is int and 0 < count <= limit for count, limit in zip(lods, limits, strict=True))
                and lods[0] > lods[1] > lods[2] and required_sources.issubset(prepared["files"]),
                f"Invalid Meshy traffic preparation: {role}")
        for relative, sha in prepared["files"].items():
            require(not Path(relative).is_absolute() and ".." not in Path(relative).parts and "\\" not in relative and ":" not in relative,
                    f"Invalid Meshy traffic source path: {role}")
            path = prepared_dir / relative
            check_path(root, path)
            data = path.read_bytes()
            require(digest(data) == sha, f"Prepared Meshy traffic source changed: {role}/{relative}")
            if relative in prepared_textures:
                require(len(data) >= 24 and data[:16] == b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR"
                        and struct.unpack(">II", data[16:24]) == (2048, 2048),
                        f"Meshy traffic texture is not a prepared 2048×2048 PNG: {role}/{relative}")
        require(native["role"] == role and native["source_glb_sha256"] == glb_sha
                and native["preparation_sha256"] == preparation_sha and native["triangles"] == lods
                and native["texture_import_limit"] == 2048, f"Meshy traffic import receipt differs: {role}")
        if revision == "r3":
            traffic_meshy_check_repaired_ark(root, role, stem, baseline, preparation, prepared, native_path, native, repairs[role])
        else:
            require("geometry_repair" not in native, f"Unexpected Meshy traffic mesh repair: {role}")
        if title:
            collar = native["docking_collar"]
            require(collar["name"] == "DockingCollar" and collar["outward_normal"] == prepared["docking_collar_normal"] == [-1., 0., 0.]
                    and collar["relative_location_cm"] == [100. * value for value in prepared["docking_collar_metres"]]
                    and len(collar["relative_location_cm"]) == 3, "Meshy shuttle docking socket evidence differs.")
        else:
            require(native["selection_collision"] == "one simple box" and native["team_tint"] == "BaseColor / TeamTintStrength",
                    f"Meshy ark assembly evidence differs: {role}")

        packages = set(supplemental_meshy_group_files(TRAFFIC_MESHY_ROOT, stem))
        require(len(native["packages"]) == len(packages), f"Meshy traffic package count differs: {role}")
        for entry in native["packages"]:
            package = entry["package"]
            path = "Content/" + package.removeprefix("/Game/") + ".uasset"
            require(package.startswith("/Game/") and path in packages, f"Unexpected Meshy traffic package: {package}")
            packages.remove(path)
            check_path(root, root / path)
            require(digest((root / path).read_bytes()) == entry["sha256"], f"Meshy traffic package changed after import: {path}")
        credit_expected = {"Model": "SM_" + stem, "Geometry prompt request ID": ids[0], "PBR prompt request ID": ids[1],
                           "Geometry preview task ID": ids[2], "PBR refine task ID": ids[3],
                           "Source GLB": glb_relative, "Source GLB SHA256": glb_sha,
                           "Preparation receipt": preparation.relative_to(root / TRAFFIC_MESHY_SOURCE).as_posix(),
                           "Preparation receipt SHA256": preparation_sha,
                           "Unreal import receipt": (prepared_dir / native_path.name).relative_to(root / TRAFFIC_MESHY_SOURCE).as_posix(),
                           "Unreal import receipt SHA256": native_sha,
                           "Unreal mesh package": f"/Game/Pax/Meshy/TrafficAndArks/SM_{stem}"}
        require(all(credit_rows[role].get(key) == value for key, value in credit_expected.items()),
                f"Meshy traffic attribution identities differ: {role}")
        proof[role] = {"inputKind": "original-text-to-3d", "catalogId": catalog_id,
                       "assetUse": "title-docking" if title else "colony-hull", "preparationRevision": revision,
                       "geometryTaskId": ids[2], "textureTaskId": ids[3],
                       "geometryPromptSha256": digest(job["mesh"].encode("utf-8")),
                       "texturePromptSha256": digest(job["texture"].encode("utf-8")),
                       "sourceGlbSha256": glb_sha, "preparationSha256": preparation_sha, "nativeImportSha256": native_sha}
    require(set(files_in(root, TRAFFIC_MESHY_ROOT, PACKAGE_SUFFIXES)) == set(TRAFFIC_MESHY_RUNTIME_FILES),
            "Unexpected Meshy traffic runtime package roster.")
    return (*TRAFFIC_MESHY_SOURCE_FILES, *TRAFFIC_MESHY_RUNTIME_FILES), proof


def cruisers_meshy_device_profiles(content):
    section = None
    limits = []
    for line in content.decode("utf-8-sig").splitlines():
        line = line.strip()
        if line.startswith("[") and line.endswith("]"):
            section = line[1:-1]
        if re.match(r"^[+.!\-]?TextureLODGroups\s*=.*\bGroup\s*=\s*TEXTUREGROUP_Project01\b", line, re.I):
            assignment = re.fullmatch(r"\+TextureLODGroups=\((.*)\)", line)
            require(assignment, "Meshy Project01 requires explicit device-profile additions.")
            pairs = [tuple(value.strip() for value in field.split("=", 1)) for field in assignment[1].split(",")]
            fields = dict(pairs)
            require(len(fields) == len(pairs) and section is not None, "Ambiguous Meshy Project01 policy.")
            limits.append((section, fields.get("MaxLODSize"), fields.get("LODBias"), fields.get("MinLODSize")))
    require(sorted(limits) == [("Android DeviceProfile", "2048", "0", "1"),
                              ("GlobalDefaults DeviceProfile", "4096", "0", "1")],
            "Meshy Project01 must keep 4096 on Windows and 2048 on Android.")


def verify_cruisers_prepared_geometry(directory, prepared, stem, limits, local, root, file_sha):
    lods = prepared["lods"]
    triangles = prepared["lod_triangles"]
    require(len(lods) == len(triangles) == 3 and triangles == [lod["triangles"] for lod in lods]
            and triangles[0] > triangles[1] > triangles[2] > 0
            and all(type(count) is int and count <= limit for count, limit in zip(triangles, limits, strict=True))
            and all(lod["material_slots"] == 1 and lod["uv_channels"] >= 1
                    and lod["topology"]["nontriangular_faces"] == lod["topology"]["zero_area_faces"] == 0
                    and lod["invalid_corner_normal_repair"]["nonunit_corners_after"] == 0
                    and 0 <= lod["invalid_corner_normal_repair"]["max_unchanged_direction_degrees"] <= 1
                    for lod in lods),
            f"Meshy prepared LODs, UVs or normal repairs differ: {stem}")
    textures = {f"Textures/{variant}T_{stem}_{semantic}.png": side
                for variant, side in (("", CRUISERS_MESHY_TEXTURE_SIDES[0]), ("mobile-2k/", CRUISERS_MESHY_TEXTURE_SIDES[1]))
                for semantic in CRUISERS_MESHY_TEXTURES}
    required = {*textures, *(f"FBX/SM_{stem}_LOD{lod}.fbx" for lod in range(3)), "source-texture-receipt.json"}
    require(required.issubset(prepared["files"])
            and prepared["files"]["source-texture-receipt.json"] == prepared["texture_receipt_sha256"],
            f"Meshy prepared file roster is incomplete: {stem}")
    for relative, sha in prepared["files"].items():
        require(isinstance(relative, str) and relative and "\\" not in relative and ":" not in relative
                and not Path(relative).is_absolute() and ".." not in Path(relative).parts,
                f"Unexpected Meshy preparation file path: {stem}")
        path = local((directory / relative).relative_to(root).as_posix())
        require(file_sha(path) == sha, f"Meshy preparation file changed: {stem}/{relative}")
        if relative in textures:
            side = textures[relative]
            with path.open("rb") as stream:
                header = stream.read(24)
            require(header == b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR" + struct.pack(">II", side, side),
                    f"Meshy prepared texture dimensions differ: {stem}/{relative}")


def verify_cruisers_native_import(native, role, kind, stem, mesh, limits, prepared, glb_sha, preparation_sha,
                                  contract_sha, importer_sha, legacy_importer_sha, local, file_sha):
    triangles = native["triangles"]
    material = f"/Game/Pax/Meshy/CruisersAndRaid/Materials/M_{stem}.M_{stem}"
    profile = prepared["profile"]
    require(native["schema"] == "pax-meshy-cruisers-and-raid-unreal-import-v1" and native["success"] is True
            and native["role"] == role and native["source_glb_sha256"] == glb_sha and native["preparation_sha256"] == preparation_sha
            and native["runtime_import_contract_sha256"] == contract_sha and native["runtime_object_path"] == mesh
            and native["import_script_sha256"] == importer_sha and native["legacy_importer_sha256"] == legacy_importer_sha
            and native["preparation_script_sha256"] == prepared["preparation_script_sha256"]
            and native.get("runtime_role_override_sha256") == prepared.get("runtime_role_override_sha256")
            and native["lod_limits"] == limits and len(triangles) == 3 and triangles[0] > triangles[1] > triangles[2] > 0
            and all(type(count) is int and count <= source for count, source in zip(triangles, prepared["lod_triangles"], strict=True))
            and native["material_object_path"] == material and native["material_compile_errors"] == []
            and native["selection_collision"] == ("one simple box" if kind == "cruiser" else "none")
            and native["hardpoints_ue_cm_rpy_scale"] == profile.get("hardpoints_ue_cm_rpy_scale", [])
            and native["core_ue_cm_rpy_scale"] == profile.get("core_ue_cm_rpy_scale")
            and native["mobile_cook_verified"] is False,
            f"Meshy native import does not prove the selected runtime model: {role}")
    if kind == "module":
        socket = native["muzzle_socket"]
        require(socket == {"name": "Muzzle", "relative_location_cm": prepared["measured_muzzle_ue_cm"], "forward": "+X"},
                "Meshy kinetic turret native muzzle socket differs from its preparation.")
    textures = native["textures"]
    require(set(textures) == set(CRUISERS_MESHY_TEXTURES), f"Meshy native texture roster differs: {role}")
    for kind, record in textures.items():
        name = f"T_{stem}_{kind}"
        desktop = CRUISERS_MESHY_TEXTURE_SIDES[0]
        require(record["object_path"] == f"/Game/Pax/Meshy/CruisersAndRaid/Textures/{name}.{name}"
                and record["dimensions"] == [desktop, desktop] and record["max_texture_size"] == desktop
                and record["lod_group"] == CRUISERS_MESHY_TEXTURE_GROUP and record["srgb"] is (kind == "BaseColor")
                and record["flip_green_channel"] is (kind == "Normal")
                and record["compression"] == CRUISERS_MESHY_COMPRESSION[kind],
                f"Meshy native PBR readback differs: {role}/{kind}")
    names = set(supplemental_meshy_group_files(CRUISERS_MESHY_ROOT, stem))
    require(len(native["packages"]) == len(names), f"Meshy native package count differs: {role}")
    for record in native["packages"]:
        name = "Content/" + record["package"].removeprefix("/Game/") + ".uasset"
        require(record["package"].startswith("/Game/") and name in names, f"Unexpected Meshy native package: {role}")
        names.remove(name)
        path = local(name)
        require(path.stat().st_size == record["bytes"] > 0 and file_sha(path) == record["sha256"],
                f"Meshy native package changed: {name}")


def cruisers_meshy_input_files(root, omit_factory=False):
    def local(relative):
        path = root / relative
        check_path(root, path)
        require(path.is_file(), f"Expected a regular Meshy input: {relative}")
        return path

    def document(relative):
        return read_json(local(CRUISERS_MESHY_SOURCE + relative))

    def file_sha(path):
        with path.open("rb") as stream:
            return hashlib.file_digest(stream, "sha256").hexdigest()

    def roster(rows, key, expected=None):
        indexed = {row[key]: row for row in rows}
        require(len(indexed) == len(rows) and indexed.keys() == (roles if expected is None else expected),
                "Unexpected Meshy cruisers and raid evidence roster.")
        return indexed

    roles = {role for role, _, _ in CRUISERS_MESHY_ROLES}
    admitted = CRUISERS_MESHY_NO_FACTORY_ROLES if omit_factory else CRUISERS_MESHY_ROLES
    fixed_sources = CRUISERS_MESHY_NO_FACTORY_FIXED_SOURCE_FILES if omit_factory else CRUISERS_MESHY_FIXED_SOURCE_FILES
    selection_file = CRUISERS_MESHY_NO_FACTORY_SELECTION if omit_factory else CRUISERS_MESHY_SELECTION
    selection_schema = CRUISERS_MESHY_NO_FACTORY_SELECTION_SCHEMA if omit_factory else CRUISERS_MESHY_SELECTION_SCHEMA
    selection = document(selection_file.removeprefix(CRUISERS_MESHY_SOURCE))
    contract = document("runtime-import-contract.json")
    config = document("preparation-config.json")
    config_sha = file_sha(local(CRUISERS_MESHY_SOURCE + "preparation-config.json"))
    contract_sha = file_sha(local(CRUISERS_MESHY_IMPORT_CONTRACT))
    require(set(selection) == {"schema", "runtimeImportContractSha256", "roles"}
            and selection["schema"] == selection_schema
            and selection["runtimeImportContractSha256"] == contract_sha,
            "Meshy release selector does not identify the runtime import contract.")
    require(contract["schema"] == "pax-meshy-cruisers-and-raid-runtime-import-v1"
            and contract["namespace"] == "/Game/Pax/Meshy/CruisersAndRaid"
            and contract["preparation_config_sha256"] == config_sha
            and contract["texture_group"] == CRUISERS_MESHY_TEXTURE_GROUP
            and (contract["desktop_authoring_maximum"], contract["android_cooked_maximum"]) == CRUISERS_MESHY_TEXTURE_SIDES,
            "Meshy cruisers and raid contract does not declare the platform texture policy.")
    cruisers_meshy_device_profiles(local(DEVICE_PROFILE_CONFIG).read_bytes())
    selected = roster(selection["roles"], "role", {role for role, _, _ in admitted})
    if omit_factory:
        require(all(row.get("revision") == "r7" for row in selected.values()),
                "Meshy five-model profile requires exactly the five corrected R7 imports.")
    contracts = roster(contract["roles"], "id")
    profiles = roster(config["roles"], "id")
    plan = document("generation-plan.json")
    require(plan["schema"] == 1 and (plan["previewModel"], plan["geometryResolution"], plan["textureModel"], plan["textureResolution"])
            == ("meshy-7.1", "4k", "meshy-7", "8k")
            and config["plan_sha256"] == file_sha(local(CRUISERS_MESHY_SOURCE + "generation-plan.json")),
            "Meshy cruisers and raid preparation does not identify the original generation plan.")
    jobs = roster(plan["roles"], "id")
    previews = roster(document("preview-tasks.json"), "id")
    refinements = roster(document("refine-tasks.json"), "role")
    sources = roster(document("source-verification.json"), "role")
    credit = local(CRUISERS_MESHY_ATTRIBUTION).read_text(encoding="utf-8-sig")
    require(all(value in credit for value in ("Meshy", "SeBBos chaotiKKK Game Studio",
                                             "https://creativecommons.org/licenses/by/4.0/")),
            "Incomplete Meshy cruisers and raid attribution.")
    importer = local(CRUISERS_MESHY_SOURCE + "import_assets.py")
    importer_sha = file_sha(importer)
    initial_importer_sha = "0b8f0d7a77a5b491050dfddd25109be9c5014dcc0d6a79afd4e4c7cbea2c581c"
    revisions = [ast.literal_eval(node.value) for node in ast.parse(importer.read_text(encoding="utf-8-sig")).body
                 if isinstance(node, ast.Assign) and any(isinstance(target, ast.Name) and target.id == "PREPARATION_CODE"
                                                        for target in node.targets)]
    require(len(revisions) == 1 and isinstance(revisions[0], dict)
            and contract["legacy_importer"] == "Tools/unreal/Import/import_meshy_system_asset.py",
            "Cannot identify the Meshy native importer preparation revisions.")
    legacy_importer_sha = verified_meshy_importer_sha(root, contract["legacy_importer_sha256"])
    override = override_sha = None
    if any(row.get("revision") == "r3" or (row.get("revision") == "r7" and role in CRUISERS_MESHY_R3_LIMITS)
           for role, row in selected.items()):
        override = document("runtime-role-overrides-r3.json")
        override_sha = file_sha(local(CRUISERS_MESHY_SOURCE + "runtime-role-overrides-r3.json"))
        require(override["schema"] == "pax-cruisers-and-raid-runtime-role-overrides-r3"
                and override["preparation_config_sha256"] == config_sha
                and override["runtime_import_contract_sha256"] == contract_sha
                and {role: row["lod_targets"] for role, row in override["roles"].items()} == CRUISERS_MESHY_R3_LIMITS,
                "Meshy R3 overrides do not match the bounded role changes.")
    cruiser_repair = None
    if any(row.get("revision") == "r4" for row in selected.values()):
        repair_name = "runtime-role-overrides-r4-cruisers.json"
        cruiser_repair_sha = file_sha(local(CRUISERS_MESHY_SOURCE + repair_name))
        cruiser_repair = document(repair_name)
        require(cruiser_repair["schema"] == "pax-cruisers-and-raid-runtime-role-overrides-r4-cruisers"
                and cruiser_repair["preparation_config_sha256"] == config_sha
                and cruiser_repair["runtime_import_contract_sha256"] == contract_sha
                and set(cruiser_repair["roles"]) == {"organic-symbiosis-cruiser", "crystalline-druse-cruiser"},
                "Meshy cruiser geometry repair does not match the configured roles.")
    axis_repair = None
    if any(row.get("revision") == "r7" for row in selected.values()):
        axes_name = "runtime-role-overrides-r7-axes.json"
        axes_sha = file_sha(local(CRUISERS_MESHY_SOURCE + axes_name))
        axis_repair = document(axes_name)
        require(axes_sha == "0bdc0584fa981099131d7fd23dd6b0a82d8397a76d0796249dac9dedeb9aada1"
                and axis_repair["schema"] == "pax-cruisers-and-raid-export-axes-r7"
                and axis_repair["preparation_config_sha256"] == config_sha
                and axis_repair["runtime_import_contract_sha256"] == contract_sha
                and set(axis_repair["roles"]) == roles - {"planetary-factory-hall"},
                "Meshy FBX axis correction does not match the configured roles.")
    factory_repair = None
    if any(row.get("revision") == "r9" for row in selected.values()):
        factory_name = "runtime-role-overrides-r9-factory.json"
        factory_sha = file_sha(local(CRUISERS_MESHY_SOURCE + factory_name))
        factory_repair = document(factory_name)
        require(factory_sha == "86c2b3bd3300c013df40a47606e0c188c5ea5251294a5b707c681399d2da3109"
                and factory_repair["schema"] == "pax-cruisers-and-raid-runtime-role-overrides-r9-factory"
                and factory_repair["preparation_config_sha256"] == config_sha
                and factory_repair["runtime_import_contract_sha256"] == contract_sha
                and set(factory_repair["roles"]) == {"planetary-factory-hall"},
                "Meshy factory detail profile does not identify the authorized role.")

    identities, receipt_paths, proof = set(), [], {}
    for role, stem, catalog in admitted:
        job, preview, refine, source = jobs[role], previews[role], refinements[role], sources[role]
        task, pbr = preview["receipt"], refine["receipt"]
        ids = (preview["requestId"], refine["requestId"], task["task_id"], pbr["task_id"])
        require(all(isinstance(value, str) and COMMAND_MESHY_TASK_ID.fullmatch(value) for value in ids)
                and len(set(ids)) == 4 and not identities.intersection(ids)
                and (job["previewRequestId"], job["refineRequestId"]) == ids[:2]
                and task["task_type"] == "text-to-3d-preview" and pbr["task_type"] == "text-to-3d-refine"
                and refine["previewId"] == ids[2] and job["catalog"] == catalog
                and all(isinstance(job[field], str) and job[field].strip() for field in ("prompt", "texture")),
                f"Meshy cruisers and raid generation identity differs: {role}")
        identities.update(ids)
        source_name = f"source/{role}.glb"
        glb = local(CRUISERS_MESHY_SOURCE + source_name)
        glb_sha, glb_size = file_sha(glb), glb.stat().st_size
        with glb.open("rb") as stream:
            header = stream.read(12)
        require(header == struct.pack("<4sII", b"glTF", 2, glb_size) and glb_size > 12
                and source["file"] == source_name and source["meshyTask"] == ids[3]
                and (source["sha256"], source["bytes"]) == (glb_sha, glb_size)
                and source["PBR"] == [{"baseColor": [8192, 8192], "normal": [4096, 4096], "metallicRoughness": [4096, 4096]}]
                and credit.splitlines().count(f"{role} | {ids[2]} | {ids[3]} | {source_name} | SHA-256 {glb_sha}") == 1,
                f"Meshy cruisers and raid GLB, texture verification or attribution differs: {role}")
        choice = selected[role]
        require(set(choice) == {"role", "revision", "preparationSha256", "nativeImportSha256"},
                f"Unexpected Meshy release selector fields: {role}")
        revision = choice["revision"]
        receipt_name = cruisers_meshy_receipt_path(role, revision)
        native_file = local(receipt_name)
        prepared_file = local(receipt_name.removesuffix("unreal-import-receipt.json") + "preparation-receipt.json")
        native_sha, preparation_sha = file_sha(native_file), file_sha(prepared_file)
        require((native_sha, preparation_sha) == (choice["nativeImportSha256"], choice["preparationSha256"]),
                f"Meshy selected preparation or import receipt changed: {role}")
        prepared, native = read_json(prepared_file), read_json(native_file)
        kind = cruisers_meshy_kind(role, catalog)
        mesh = f"/Game/Pax/Meshy/CruisersAndRaid/SM_{stem}.SM_{stem}"
        profile = profiles[role]
        limits = CRUISERS_MESHY_BASE_LIMITS[kind]
        require(contracts[role] == {"id": role, "name": f"SM_{stem}", "kind": kind, "runtime_object_path": mesh, "lod_targets": limits}
                and all(profile.get(key) == value for key, value in contracts[role].items()) and profile["catalog"] == catalog
                and profile["source_filename"] == f"{role}.glb",
                f"Meshy configured runtime role differs: {role}")
        if revision == "r3":
            repair = override["roles"].get(role)
            require(repair and repair["source_glb_sha256"] == glb_sha
                    and prepared.get("runtime_role_override_sha256") == override_sha
                    and prepared.get("parent_preparation_script_sha256") == override["parent_preparation_script_sha256"],
                    f"Meshy selected R3 preparation is not authorized for this role: {role}")
            limits = repair["lod_targets"]
            profile = {**profile, "lod_targets": limits}
        if revision == "r7":
            repair = axis_repair["roles"].get(role)
            require(repair is not None and repair["source_glb_sha256"] == glb_sha,
                    f"Meshy FBX axis correction differs from its original role: {role}")
            parent_revision = "r3" if role in CRUISERS_MESHY_R3_LIMITS else "r4"
            if parent_revision == "r3":
                limits = CRUISERS_MESHY_R3_LIMITS[role]
                profile = {**profile, "lod_targets": limits}
            parent_name = f"prepared-{role}-{parent_revision}/preparation-receipt.json"
            require(repair["parent_revision"] == parent_revision and repair["lod_targets"] == limits
                    and prepared.get("preparation_revision") == "r7-export-axes"
                    and prepared.get("parent_preparation_script_sha256") == revisions[0].get(parent_revision)
                    and prepared.get("axis_parent_receipt_sha256") == repair["parent_receipt_sha256"]
                    == file_sha(local(CRUISERS_MESHY_SOURCE + parent_name))
                    and prepared.get("runtime_role_override_sha256") == axes_sha,
                    f"Meshy corrected FBX geometry has incomplete parent evidence: {role}")
            exported = prepared["axis_export_evidence"]
            require([entry["lod"] for entry in exported] == [0, 1, 2]
                    and all(entry["same_local_geometry_arrays"] is True and entry["same_layer_mapping"] is True
                            and entry["blender_object_unchanged"] is True
                            and abs(abs(entry["corrected"]["models"][0]["rotation"][2]) - 180.) < .001
                            for entry in exported), f"Meshy FBX rotation is not the stock export convention: {role}")
        if revision == "r4":
            repair = cruiser_repair["roles"].get(role)
            require(repair and repair["source_glb_sha256"] == glb_sha and repair["lod_targets"] == limits
                    and prepared.get("runtime_role_override_sha256") == cruiser_repair_sha,
                    f"Meshy cruiser geometry repair differs from its original role: {role}")
        if revision in {"r4", "r5"}:
            require((revision != "r5" or role == "planetary-factory-hall")
                    and prepared.get("parent_preparation_script_sha256") == revisions[0].get("r3")
                    and all(lod["topology"].get("unused_vertices") == 0 for lod in prepared["lods"]),
                    f"Meshy geometry repair does not match the stock model limits: {role}")
        if revision == "r9":
            repair = factory_repair["roles"].get(role)
            require(repair is not None and repair["source_glb_sha256"] == glb_sha and repair["lod_targets"] == [8000, 1200, 400]
                    and prepared.get("runtime_role_override_sha256") == factory_sha
                    and prepared["cpu_lod_receipt_sha256"] == repair["cpu_lod_receipt_sha256"]
                    and prepared["parent_preparation_script_sha256"] == factory_repair["parent_preparation_script_sha256"]
                    and prepared["normal_repair_script_sha256"] == factory_repair["normal_repair_script_sha256"]
                    and prepared["far_lod_preparation_script_sha256"] == factory_repair["far_lod_preparation_script_sha256"]
                    and prepared["lod_triangles"] == [repair["r8_near_tris"], *repair["far_lod_tris"]]
                    and prepared["far_lod_normal_policy"] == repair["far_lod_normal_policy"] and prepared["fbx_use_space_transform"] is True
                    and prepared["r8_near_fbx_sha256"] == prepared["files"][f"FBX/SM_{stem}_LOD0.fbx"] == repair["r8_near_fbx_sha256"],
                    "Meshy factory near and distant LOD evidence differs from the inspected profile.")
            limits = repair["lod_targets"]
            profile = {**profile, "lod_targets": limits}
        require(prepared["schema"] == "pax-meshy-cruisers-and-raid-preparation-v1" and prepared["success"] is True
                and prepared["source_unchanged"] is True and prepared["role"] == role and prepared["profile"] == profile
                and prepared["asset_name"] == profile["name"] and prepared["kind"] == kind and prepared["runtime_object_path"] == mesh
                and prepared["source_glb_sha256"] == glb_sha and prepared["config_sha256"] == config_sha
                and prepared["runtime_import_contract_sha256"] == contract_sha and prepared["source_topology"]["triangles"] == source["triangles"]
                and revisions[0].get(revision) == prepared["preparation_script_sha256"]
                and SHA256.fullmatch(prepared["preparation_script_sha256"])
                and (prepared["texture_import_limit"], prepared["mobile_texture_limit"]) == CRUISERS_MESHY_TEXTURE_SIDES,
                f"Meshy selected Blender preparation is incomplete: {role}")
        verify_cruisers_prepared_geometry(prepared_file.parent, prepared, stem, limits, local, root, file_sha)
        expected_importer_sha = importer_sha
        if revision in {"r1", "r2", "r3"} and native["import_script_sha256"] == initial_importer_sha:
            require(file_sha(local(CRUISERS_MESHY_SOURCE + "import_assets_initial.py")) == initial_importer_sha,
                    "Meshy initial native importer changed after import.")
            expected_importer_sha = initial_importer_sha
        if revision == "r7" and native["import_script_sha256"] == "8b47e7cc20c7e1fc66c5124972e868da46fdabab78fddcee657e2b39117ea59a":
            expected_importer_sha = file_sha(local(CRUISERS_MESHY_SOURCE + "import_assets_axes_r7.py"))
            require(expected_importer_sha == native["import_script_sha256"],
                    "Meshy stock-axis native importer changed after import.")
        verify_cruisers_native_import(native, role, kind, stem, mesh, limits, prepared, glb_sha, preparation_sha,
                                      contract_sha, expected_importer_sha, legacy_importer_sha, local, file_sha)
        receipt_paths.append(receipt_name)
        proof[role] = {"inputKind": "original-text-to-3d", "catalogId": catalog, "assetUse": CRUISERS_MESHY_USE[kind],
                       "preparationRevision": revision, "runtimeImportContractSha256": contract_sha,
                       "geometryTaskId": ids[2], "textureTaskId": ids[3], "geometryPromptSha256": digest(job["prompt"].encode()),
                       "texturePromptSha256": digest(job["texture"].encode()), "sourceGlbSha256": glb_sha,
                       "preparationSha256": preparation_sha, "nativeImportSha256": native_sha}
    runtime = CRUISERS_MESHY_NO_FACTORY_RUNTIME_FILES if omit_factory else CRUISERS_MESHY_RUNTIME_FILES
    actual = set(files_in(root, CRUISERS_MESHY_ROOT, PACKAGE_SUFFIXES))
    if omit_factory:
        actual.difference_update(CRUISERS_MESHY_FACTORY_RUNTIME_FILES)
    require(actual == set(runtime),
            "Unexpected Meshy cruisers and raid runtime package roster.")
    return (*fixed_sources, *receipt_paths, *runtime), proof


def smart_factory_meshy_input_files(root):
    """Admit the new source only with its own native and fresh visual evidence.

    The original six-role batch and its rejected factory remain historical.
    Local trial flags are preserved; a separate hash-bound visual decision is
    required before this intake can be used by a public stage.
    """
    def local(relative):
        require(isinstance(relative, str) and relative and "\\" not in relative and ":" not in relative
                and not Path(relative).is_absolute() and ".." not in Path(relative).parts,
                "Unsafe Meshy smart factory evidence path.")
        path = root / relative
        check_path(root, path)
        require(path.is_file(), "Missing Meshy smart factory input: " + relative)
        return path

    def file_sha(path):
        with path.open("rb") as stream:
            return hashlib.file_digest(stream, "sha256").hexdigest()

    def document(relative):
        return read_json(local(SMART_FACTORY_MESHY_SOURCE + relative))

    selection = document("public-release-selection.json")
    require(set(selection) == {"schema", "preparationRevision", "preparationSha256", "nativeImportReceipt",
                              "nativeImportSha256", "visualProof", "visualProofSha256"}
            and selection["schema"] == "pax-meshy-smart-factory-public-selection-v1"
            and selection["preparationRevision"] == "r3"
            and selection["nativeImportReceipt"] == SMART_FACTORY_MESHY_NATIVE_RECEIPT,
            "Meshy smart factory selector must identify the new R3 native receipt.")
    prepared_file = local(SMART_FACTORY_MESHY_SOURCE + "prepared-r3/preparation-receipt.json")
    native_file = local(SMART_FACTORY_MESHY_NATIVE_RECEIPT)
    preparation_sha, native_sha = file_sha(prepared_file), file_sha(native_file)
    require((selection["preparationSha256"], selection["nativeImportSha256"]) == (preparation_sha, native_sha),
            "Meshy smart factory selected native/preparation evidence changed.")
    prepared, native = read_json(prepared_file), read_json(native_file)
    source = local(SMART_FACTORY_MESHY_SOURCE + "source/planetary-factory-hall.glb")
    source_sha, source_size = file_sha(source), source.stat().st_size
    with source.open("rb") as stream:
        header = stream.read(12)
    require(source_size > 12 and header == struct.pack("<4sII", b"glTF", 2, source_size)
            and source_sha == SMART_FACTORY_MESHY_SOURCE_SHA256,
            "Meshy smart factory must use the actual new local GLB.")
    preview, refinement = document("preview.json"), document("refine.json")
    require(preview.get("schema") == "pax-meshy-factory-smart-topology-preview-v1"
            and refinement.get("schema") == "pax-meshy-factory-smart-topology-refine-v1"
            and preview.get("role") == refinement.get("role") == CRUISERS_MESHY_FACTORY_ROLE,
            "Meshy smart factory provider records belong to another source role.")
    task, pbr = preview["receipt"], refinement["receipt"]
    identities = (preview["request"]["request_id"], refinement["request"]["request_id"], task["task_id"], pbr["task_id"])
    require(all(COMMAND_MESHY_TASK_ID.fullmatch(str(value)) for value in identities) and len(set(identities)) == 4
            and task["task_type"] == "text-to-3d-preview" and pbr["task_type"] == "text-to-3d-refine"
            and refinement["request"]["preview_task_id"] == identities[2]
            and all(isinstance(value, str) and value.strip() for value in
                    (preview["request"]["prompt"], refinement["request"]["texture_prompt"])),
            "Meshy smart factory prompt/task identity differs.")
    credit = local(SMART_FACTORY_MESHY_ATTRIBUTION).read_text(encoding="utf-8-sig")
    require(all(value in credit for value in ("Meshy", "SeBBos chaotiKKK Game Studio",
                    "https://creativecommons.org/licenses/by/4.0/"))
            and credit.splitlines().count(f"planetary-factory-hall | {identities[2]} | {identities[3]} | "
                    f"source/planetary-factory-hall.glb | SHA-256 {source_sha}") == 1,
            "Meshy smart factory attribution must identify its own task and source.")
    stem, caps = "MeshyFacility_FactoryHall", [8000, 1200, 400]
    mesh = f"/Game/Pax/Meshy/CruisersAndRaid/SM_{stem}.SM_{stem}"
    material = f"/Game/Pax/Meshy/CruisersAndRaid/Materials/M_{stem}.M_{stem}"
    preparer_sha = file_sha(local(SMART_FACTORY_MESHY_SOURCE + "prepare_factory_r3.py"))
    importer_sha = file_sha(local(SMART_FACTORY_MESHY_SOURCE + "import_factory.py"))
    helper_sha = verified_meshy_importer_sha(root, native.get("legacy_importer_sha256"))
    texture_file = local(SMART_FACTORY_MESHY_SOURCE + "prepared-r3/source-texture-receipt.json")
    texture_sha, texture = file_sha(texture_file), read_json(texture_file)
    require(prepared.get("schema") == "pax-meshy-smart-factory-preparation-v1" and prepared.get("success") is True
            and prepared.get("source_unchanged") is True and prepared.get("role") == CRUISERS_MESHY_FACTORY_ROLE
            and prepared.get("catalog") == 2039 and prepared.get("kind") == "facility"
            and prepared.get("asset_name") == "SM_" + stem and prepared.get("runtime_object_path") == mesh
            and prepared.get("source_glb_sha256") == source_sha and prepared.get("preparation_script_sha256") == preparer_sha
            and prepared.get("texture_receipt_sha256") == texture_sha and prepared.get("lod_targets") == caps
            and prepared.get("fbx_use_space_transform") is True
            and (prepared.get("texture_import_limit"), prepared.get("mobile_texture_limit")) == CRUISERS_MESHY_TEXTURE_SIDES
            and texture.get("schema") == "pax-meshy-high-detail-textures-v1" and texture.get("success") is True
            and texture.get("source_glb_sha256") == source_sha,
            "Meshy smart factory preparation/source/PBR contract differs.")
    require(prepared.get("target_dimensions_metres") == [6.570000171661377, 5.474999904632568, 2.2200000286102295]
            and prepared.get("target_center_metres") == [0., 0., 1.1100000143051147],
            "Meshy smart factory must retain the canonical ground envelope and pivot.")
    triangles, lods = prepared["lod_triangles"], prepared["lods"]
    require(len(triangles) == len(lods) == 3 and triangles[0] > triangles[1] > triangles[2] > 0
            and all(type(count) is int and count <= cap and lod["triangles"] == count
                    and lod["material_slots"] == 1 and lod["uv_channels"] >= 1
                    and all(lod["topology"].get(key) == 0 for key in ("nontriangular_faces", "zero_area_faces", "unused_vertices"))
                    for count, cap, lod in zip(triangles, caps, lods, strict=True)),
            "Meshy smart factory LOD/UV/topology budgets differ.")
    required = {"source-texture-receipt.json", *(f"FBX/SM_{stem}_LOD{lod}.fbx" for lod in range(3)),
                *(f"Textures/{folder}T_{stem}_{kind}.png" for folder in ("", "mobile-2k/") for kind in CRUISERS_MESHY_TEXTURES)}
    require(required.issubset(prepared["files"]) and prepared["files"]["source-texture-receipt.json"] == texture_sha,
            "Meshy smart factory prepared payload is incomplete.")
    for relative, expected_sha in prepared["files"].items():
        path = local(SMART_FACTORY_MESHY_SOURCE + "prepared-r3/" + relative)
        require(file_sha(path) == expected_sha, "Meshy smart factory prepared file changed: " + relative)
        if relative.startswith("Textures/") and relative.endswith(".png"):
            side = 2048 if relative.startswith("Textures/mobile-2k/") else 4096
            with path.open("rb") as stream:
                png_header = stream.read(24)
            require(png_header == b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR" + struct.pack(">II", side, side),
                    "Meshy smart factory texture dimensions changed.")
    require(native.get("schema") == "pax-meshy-smart-factory-unreal-import-v1" and native.get("success") is True
            and native.get("role") == CRUISERS_MESHY_FACTORY_ROLE and native.get("catalog") == 2039
            and native.get("source_glb_sha256") == source_sha and native.get("preparation_sha256") == preparation_sha
            and native.get("preparation_script_sha256") == preparer_sha and native.get("texture_receipt_sha256") == texture_sha
            and native.get("import_script_sha256") == importer_sha and native.get("legacy_importer_sha256") == helper_sha
            and native.get("runtime_object_path") == mesh and native.get("material_object_path") == material
            and native.get("triangles") == triangles and native.get("lod_limits") == caps
            and native.get("material_compile_errors") == [] and native.get("selection_collision") == "none"
            and native.get("instanced_static_meshes") is True and native.get("accent_parameter") == "AccentColor"
            and native.get("mobile_cook_verified") is False,
            "Meshy smart factory native receipt does not prove its own successful import.")
    for field, target in (("bounding_dimensions_cm", prepared["target_dimensions_metres"]),
                           ("bounding_origin_cm", prepared["target_center_metres"])):
        actual = native[field]
        require(len(actual) == len(target) == 3 and all(math.isclose(value, 100 * expected, abs_tol=.5, rel_tol=.0001)
                for value, expected in zip(actual, target, strict=True)), "Meshy smart factory native ground envelope changed.")
    textures = native["textures"]
    require(set(textures) == set(CRUISERS_MESHY_TEXTURES), "Meshy smart factory native PBR roster differs.")
    for kind, record in textures.items():
        leaf = f"T_{stem}_{kind}"
        require(record["object_path"] == f"/Game/Pax/Meshy/CruisersAndRaid/Textures/{leaf}.{leaf}"
                and record["dimensions"] == [4096, 4096] and record["max_texture_size"] == 4096
                and record["lod_group"] == CRUISERS_MESHY_TEXTURE_GROUP
                and record["srgb"] is (kind == "BaseColor") and record["flip_green_channel"] is (kind == "Normal")
                and record["compression"] == CRUISERS_MESHY_COMPRESSION[kind], "Meshy smart factory native texture policy differs.")
    names = set(CRUISERS_MESHY_FACTORY_RUNTIME_FILES)
    require(len(native["packages"]) == 5, "Meshy smart factory must own exactly five native packages.")
    for record in native["packages"]:
        name = "Content/" + record["package"].removeprefix("/Game/") + ".uasset"
        require(record["package"].startswith("/Game/") and name in names, "Unexpected Meshy smart factory native package.")
        names.remove(name)
        path = local(name)
        require(path.stat().st_size == record["bytes"] > 0 and file_sha(path) == record["sha256"],
                "Meshy smart factory package changed after native import: " + name)
    visual_relative = selection["visualProof"]
    require(isinstance(visual_relative, str) and visual_relative.startswith("review/") and visual_relative.endswith(".json"),
            "Meshy smart factory needs a local review visual proof.")
    visual_name = SMART_FACTORY_MESHY_SOURCE + visual_relative
    visual_file = local(visual_name)
    require(file_sha(visual_file) == selection["visualProofSha256"], "Meshy smart factory visual proof changed.")
    visual = read_json(visual_file)
    require(visual.get("schema") == "pax-meshy-smart-factory-visual-acceptance-v1"
            and (visual.get("sourceGlbSha256"), visual.get("preparationSha256"), visual.get("nativeImportSha256"))
                == (source_sha, preparation_sha, native_sha)
            and all(visual.get(key) is True for key in ("nearAccepted", "farAccepted", "nativeContextAccepted")),
            "Meshy smart factory needs fresh near/far/native-context visual acceptance of the selected files.")
    evidence = visual.get("evidence")
    require(isinstance(evidence, list) and 0 < len(evidence) <= 32, "Meshy smart factory visual evidence is missing or unbounded.")
    evidence_names, evidence_paths, images = set(), {}, 0
    for entry in evidence:
        relative = entry["file"]
        require(relative not in evidence_names and relative.startswith("review/"), "Repeated/non-review Meshy smart factory evidence.")
        evidence_names.add(relative)
        path = local(SMART_FACTORY_MESHY_SOURCE + relative)
        evidence_paths[relative] = path
        require(path.stat().st_size == entry["bytes"] > 0 and file_sha(path) == entry["sha256"],
                "Meshy smart factory actual visual evidence changed.")
        if path.suffix.casefold() == ".png":
            with path.open("rb") as stream:
                image_header = stream.read(24)
            require(len(image_header) == 24 and image_header.startswith(b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR")
                    and all(struct.unpack(">II", image_header[16:24])), "Meshy smart factory visual proof contains an invalid PNG header.")
            images += 1
    require(images > 0, "Meshy smart factory visual acceptance needs an actual native image.")
    views = visual.get("views")
    require(isinstance(views, dict) and set(views) == {"Near", "Far"},
            "Meshy smart factory needs separate Near and Far visual witnesses.")
    used_paths, completed_state = [], None
    for range_name, observed_lod in (("Near", 0), ("Far", 2)):
        view = views[range_name]
        require(isinstance(view, dict) and set(view) == {"litImage", "litReceipt", "lodImage", "lodReceipt", "observedLOD"}
                and type(view["observedLOD"]) is int and view["observedLOD"] == observed_lod,
                "Meshy smart factory requires independently observed LOD0/LOD2, not a requested/computed LOD.")
        camera = None
        for flavor, coloration in (("lit", False), ("lod", True)):
            for suffix, extension in (("Image", ".png"), ("Receipt", ".json")):
                reference = view[flavor + suffix]
                require(isinstance(reference, str) and reference in evidence_paths,
                        "Meshy smart factory view reference has no unique hashed evidence entry.")
                path = evidence_paths[reference]
                require(path.suffix.casefold() == extension and not any(path.samefile(previous) for previous in used_paths),
                        "Meshy smart factory views must reference eight distinct real image/receipt files.")
                used_paths.append(path)
            capture = read_json(evidence_paths[view[flavor + "Receipt"]])
            factory = capture.get("factory")
            require(capture.get("valid") is True and capture.get("factoryEvidenceAtScreenshot") is True
                    and capture.get("actualScreen") == "Planet" and isinstance(factory, dict)
                    and factory.get("range") == range_name and factory.get("definitionId") == 2039
                    and factory.get("mesh") == mesh and factory.get("triangles") == triangles
                    and type(factory.get("requestedLOD")) is int and factory["requestedLOD"] == observed_lod
                    and factory.get("showLODColoration") is coloration,
                    "Meshy smart factory view receipt does not prove its actual screenshot, role, range and view mode.")
            position, view_origin = factory.get("factoryWorld"), factory.get("cameraWorld")
            require(all(isinstance(vector, list) and len(vector) == 3
                        and all(type(value) in (int, float) and math.isfinite(value) for value in vector)
                        for vector in (position, view_origin))
                    and isinstance(factory.get("stateHash"), str) and factory["stateHash"].isdecimal()
                    and capture.get("stateHash") == factory["stateHash"]
                    and type(factory.get("completedTick")) is int and factory["completedTick"] > 0
                    and type(factory.get("planetId")) is int and factory["planetId"] > 0
                    and capture.get("selectedPlanetId") == factory["planetId"],
                    "Meshy smart factory capture lacks its actual completed state, planet or finite pose.")
            state = (factory["stateHash"], factory["completedTick"], factory["planetId"], tuple(position))
            if completed_state is None:
                completed_state = state
            require(state == completed_state and (camera is None or camera == tuple(view_origin)),
                    "Meshy smart factory witnesses must share the completed state/planet/pose and paired camera.")
            camera = tuple(view_origin)
    proof = {CRUISERS_MESHY_FACTORY_ROLE: {"inputKind": "original-text-to-3d", "catalogId": 2039,
        "assetUse": "planetary-factory", "preparationRevision": "r3", "geometryTaskId": identities[2],
        "textureTaskId": identities[3], "geometryPromptSha256": digest(preview["request"]["prompt"].encode()),
        "texturePromptSha256": digest(refinement["request"]["texture_prompt"].encode()), "sourceGlbSha256": source_sha,
        "preparationSha256": preparation_sha, "nativeImportSha256": native_sha,
        "nativeImportReceipt": SMART_FACTORY_MESHY_NATIVE_RECEIPT, "visualProof": visual_name,
        "visualProofSha256": selection["visualProofSha256"]}}
    return (*SMART_FACTORY_MESHY_FIXED_SOURCE_FILES, visual_name, *CRUISERS_MESHY_FACTORY_RUNTIME_FILES), proof


def inventory(root, include_debris=False):
    restricted = {}
    for folder in RESTRICTED_FOLDERS:
        for name in files_in(root, f"{IMPORT_ROOT}/{folder}", PACKAGE_SUFFIXES):
            restricted[name] = digest((root / name).read_bytes())
    require(Counter(Path(name).parent.name for name in restricted)
            == {"Meshes": 9, "Materials": 48, "Textures": 39, "UI": 1},
            "Restricted inventory changed. Identify added or missing imports before preparing another cook.")
    require(all(Path(name).stem.casefold().startswith(RESTRICTED_STEM_PREFIXES) for name in restricted),
            "An excluded Unreal package uses an uncataloged name.")

    allowed = list(LICENSE_FILES) + list(CONFIG_FILES) + ["PaxAeterna.uproject"]
    if (root / DEVICE_PROFILE_CONFIG).is_file():
        allowed.append(DEVICE_PROFILE_CONFIG)
    allowed.extend(files_in(root, "Source", {".cpp", ".h", ".inl", ".cs"}))
    game_config = root / "Config/DefaultGame.ini"
    check_path(root, game_config)
    survival_enabled = survival_release_enabled(game_config.read_text(encoding="utf-8-sig"))
    for folder in STOCK_CONTENT:
        allowed.extend(name for name in files_in(root, f"Content/Pax/{folder}", PACKAGE_SUFFIXES)
                       if survival_enabled or name != SURVIVAL_MAP)
    if survival_enabled:
        allowed.extend(survival_input_files(root))
    meshy_files, _ = meshy_input_files(root, True) if include_debris else meshy_input_files(root)
    allowed.extend(meshy_files)
    audio = {
        folder: list(files_in(root, f"{IMPORT_ROOT}/Audio/{folder}", PACKAGE_SUFFIXES))
        for folder in ("Interface", "SciFi")
    }
    require({folder: len(paths) for folder, paths in audio.items()} == {"Interface": 100, "SciFi": 73},
            "Imported audio roster differs from the two verified Kenney packages.")
    for paths in audio.values():
        allowed.extend(paths)

    runtime_audio = root / "Source/PaxGame/Private/PaxGameAudioSubsystem.cpp"
    audio_code = runtime_audio.read_text(encoding="utf-8-sig") if runtime_audio.is_file() else ""
    if "/Game/Pax/Audio/Studio/" in audio_code:
        title_cues = tuple(cue for cue in TITLE_COMBAT_CUES if f'TEXT("{cue}")' in audio_code)
        require(not title_cues or title_cues == TITLE_COMBAT_CUES, "Incomplete title-combat audio cue table.")
        expected_cues = STUDIO_AUDIO_CUES + title_cues
        expected_files = STUDIO_AUDIO_WITH_TITLE_FILES if title_cues else STUDIO_AUDIO_FILES
        studio_manifest = root / STUDIO_AUDIO_SOURCE
        check_path(root, studio_manifest)
        studio_source = read_json(studio_manifest)
        require(studio_source["schema"] == "pax-studio-audio-v1"
                and {clip["cue"] for clip in studio_source["clips"]} == set(expected_cues)
                and len(studio_source["clips"]) == len(expected_cues),
                "The authored studio audio source manifest is incomplete.")
        studio_assets = set(files_in(root, STUDIO_AUDIO_ROOT, PACKAGE_SUFFIXES))
        require(studio_assets == set(expected_files),
                "The studio audio runtime requires the complete verified SoundWave roster.")
        allowed.extend(expected_files)
        allowed.append(STUDIO_AUDIO_SOURCE)

    title_source = root / "Assets/Title/NASA20261125"
    if (root / "Content/Pax/TitleAssets/NASA20261125").is_dir():
        for leaf in ("manifest.json", "LICENSE.txt", "CREDITS.txt", "import-receipt.json"):
            path = title_source / leaf
            check_path(root, path)
            require(path.is_file(), f"Missing NASA title provenance: {leaf}")
            allowed.append(path.relative_to(root).as_posix())
        receipt = read_json(title_source / "import-receipt.json")
        require(receipt["schema"] == "pax-public-nasa-title-import-v1"
                and receipt["source_manifest_sha256"] == digest((title_source / "manifest.json").read_bytes()),
                "NASA title provenance changed after import.")
        records = receipt["runtime_packages"]
        runtime_paths = {record["relative_file"] for record in records}
        actual_paths = set(files_in(root, "Content/Pax/TitleAssets/NASA20261125", PACKAGE_SUFFIXES))
        require(len(records) == len(runtime_paths) and runtime_paths == actual_paths,
                "NASA title runtime roster differs from the import receipt.")
        for record in records:
            path = root / record["relative_file"]
            check_path(root, path)
            data = path.read_bytes()
            require(len(data) == record["size_bytes"] and digest(data) == record["sha256"],
                    f"NASA title package changed after import: {record['relative_file']}")

    ocean_manifest = root / OCEAN_WORLD_SOURCE
    if ocean_manifest.is_file():
        check_path(root, ocean_manifest)
        allowed.append(OCEAN_WORLD_SOURCE)
    required_fallbacks = required_fallback_files(allowed, meshy_debris_profile=DEBRIS_PROFILE if include_debris else None)

    # The catalog manifest identifies the current input snapshot without copying earlier versions.
    catalog_root = "Data/ResearchCatalog"
    catalog = read_json(root / catalog_root / "manifest.json")["files"]
    for relative, record in sorted(catalog.items()):
        require(not Path(relative).is_absolute() and ".." not in Path(relative).parts
                and Path(relative).parts[0] != "versions", "Unexpected catalog input path.")
        name = f"{catalog_root}/{relative}"
        check_path(root, root / name)
        raw = (root / name).read_bytes()
        require(len(raw) == record["bytes"] and digest(raw) == record["sha256"], f"Catalog input changed: {name}")
        allowed.append(name)
    allowed.extend((f"{catalog_root}/manifest.json", f"{catalog_root}/id-lock.json"))

    require(set(required_fallbacks).issubset(allowed), "A required public-render fallback is missing.")
    require(AUDIT_FILE in allowed, "The runtime asset audit input is missing.")
    require(len({name.casefold() for name in allowed}) == len(allowed), "Duplicate public input path.")
    return sorted(allowed), restricted


def restricted_package_reference(data):
    # Unreal package names can be serialized as either narrow strings or UTF-16LE strings.
    lower = data.lower()
    return any(reference in lower for reference in RESTRICTED_REFERENCES)


def public_project(content):
    project = json.loads(content.decode("utf-8-sig"))
    require(isinstance(project, dict), "Invalid public Unreal project descriptor.")
    plugins = project.get("Plugins", [])
    require(isinstance(plugins, list) and all(isinstance(plugin, dict)
            and isinstance(plugin.get("Name"), str) for plugin in plugins),
            "Invalid public Unreal project plugin references.")
    rodin = [plugin for plugin in plugins if plugin["Name"].casefold() == "rodin"]
    # The public allowlist deliberately contains no project Plugins directory.
    # Remove only the verified local editor bridge, preserving gameplay plugins.
    if rodin:
        require(len(rodin) == 1 and rodin[0].get("TargetAllowList") == ["Editor"],
                "Rodin must remain an explicit Editor-only dependency before public staging.")
    retained = [plugin for plugin in plugins if plugin not in rodin]
    file_servers = [plugin for plugin in retained if plugin["Name"].casefold() == "androidfileserver"]
    require(len(file_servers) <= 1, "Duplicate Android File Server plugin references.")
    changed = bool(rodin)
    if file_servers:
        if file_servers[0].get("Enabled") is not False:
            retained = [{**plugin, "Enabled": False} if plugin is file_servers[0] else plugin for plugin in retained]
            changed = True
    else:
        # UE enables this development plugin by default. Its settings constructor
        # generates and saves a token even when bEnablePlugin=False, mutating the
        # sealed source during cook. Do not load it in a standalone public build.
        retained.append({"Name": "AndroidFileServer", "Enabled": False})
        changed = True
    if not changed:
        return content
    project["Plugins"] = retained
    return encode_json(project)


def public_config(name, content):
    text = content.decode("utf-8-sig")
    if name == "Config/DefaultEngine.ini":
        section = re.compile(r"(?im)^(\[/Script/AndroidFileServerEditor\.AndroidFileServerRuntimeSettings\])"
                             r"(\r?\n[^[]*)")

        def disable_file_server(match):
            settings = match[2].splitlines()
            settings = [line for line in settings if not PRIVATE_CONFIG.match(line)
                        and not re.match(r"(?i)^\s*b(?:EnablePlugin|AllowNetworkConnection)\s*=", line)]
            return match[1] + "\nbEnablePlugin=False\nbAllowNetworkConnection=False\n" + "\n".join(settings) + "\n"

        text, sections = section.subn(disable_file_server, text)
        require(sections == 1, "Cannot identify the Android File Server settings to sanitize.")
        text, flags = re.subn(r"(?im)^bPackageDataInsideApk\s*=\s*(?:true|false)\b",
                              "bPackageDataInsideApk=True", text)
        require(flags == 1, "Cannot verify standalone APK packaging.")
    require(not PRIVATE_CONFIG.search(text), f"Private configuration setting in {name}.")
    return text.encode("utf-8")


def public_runtime_audit(content, allowed, meshy_profile=None):
    retained = []
    removed = []
    text = content.decode("utf-8-sig")
    parser_count = text.count('{TEXT("')
    entries = list(AUDIT_ENTRY.finditer(text))
    require(len(entries) == parser_count and len(entries) > 100, "Unexpected runtime audit format.")
    require(len({entry[1] for entry in entries}) == len(entries), "Duplicate runtime audit asset.")
    for entry in entries:
        package = entry[1].rsplit(".", 1)[0]
        if package.startswith(f"{IMPORT_MOUNT}/") and not package.startswith(f"{IMPORT_MOUNT}/Audio/"):
            removed.append(package)
            continue
        if package.startswith("/Game/"):
            local = f"Content/{package.removeprefix('/Game/')}"
            require(f"{local}.uasset" in allowed or f"{local}.umap" in allowed,
                    f"Runtime audit package missing from public inputs: {package}")
        retained.append(entry[0].strip())
    require(len(removed) == 97, "Public and local runtime audit rosters no longer match the import inventory.")
    cruisers = meshy_profile in CRUISERS_MESHY_PROFILES
    omit_factory = meshy_profile == CRUISERS_MESHY_NO_FACTORY_PROFILE
    supplemental = []
    if meshy_profile == TRAFFIC_MESHY_PROFILE or cruisers:
        supplemental.append((TRAFFIC_MESHY_RUNTIME_FILES, "2048", "traffic"))
    if cruisers:
        files = CRUISERS_MESHY_NO_FACTORY_RUNTIME_FILES if omit_factory else CRUISERS_MESHY_RUNTIME_FILES
        supplemental.append((files, "CruiserTextureSide", "cruisers and raid"))
    existing_paths = {entry[1] for entry in entries}
    for files, side, label in supplemental:
        require(set(files).issubset(allowed), f"Meshy {label} runtime audit roster is incomplete.")
        for path in files:
            package = "/Game/" + path.removeprefix("Content/").removesuffix(".uasset")
            leaf = package.rsplit("/", 1)[1]
            asset = f"{package}.{leaf}"
            require(asset not in existing_paths, f"Duplicate Meshy {label} runtime audit asset: {asset}")
            existing_paths.add(asset)
            spec = {"SM": "Mesh,3,0,0", "M": "Material,0,0,0", "T": f"Texture,0,{side},{side}"}[leaf.split("_", 1)[0]]
            retained.append(f'{{TEXT("{asset}"),EAuditKind::{spec}}},')
    manifest_hash = digest(("\n".join(retained) + "\n").encode("utf-8"))
    result = [
        "// Generated by Tools/ci/stage_public_project.py for the public cook.",
        f'static const TCHAR* ManifestSHA256=TEXT("{manifest_hash}");',
        *(("#define PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID_NO_FACTORY 1",) if omit_factory else ()),
        *(("#define PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID 1", "#if PLATFORM_ANDROID",
           f"static constexpr int32 CruiserTextureSide={CRUISERS_MESHY_TEXTURE_SIDES[1]};", "#else",
           f"static constexpr int32 CruiserTextureSide={CRUISERS_MESHY_TEXTURE_SIDES[0]};", "#endif")
          if cruisers else ()),
        "static const FExpectedAsset ExpectedAssets[]={",
        *(f"    {entry}" for entry in retained),
        "};",
    ]
    return ("\n".join(result) + "\n").encode("utf-8"), sorted(removed)


def prepare(source, destination, apply, include_command_ships=False, include_facilities=False,
            include_traffic_and_arks=False, include_cruisers_and_raid=False, omit_factory=False,
            include_smart_factory=False, include_faction_debris=False, include_campaign_vfx=False):
    require(not (include_smart_factory and omit_factory), "--include-smart-factory cannot be combined with --omit-factory.")
    require(not omit_factory or include_cruisers_and_raid, "--omit-factory requires --include-cruisers-and-raid.")
    require(source.is_dir() and (source / "PaxAeterna.uproject").is_file(), "Use the local PaxAeterna project as source.")
    require(not destination.exists(), "The destination must be a fresh directory.")
    require(not destination.is_relative_to(source) and not source.is_relative_to(destination),
            "Keep the public build directory outside the original project.")

    allowed, restricted = inventory(source, True) if include_faction_debris else inventory(source)
    include_cruisers_and_raid = include_cruisers_and_raid or include_smart_factory
    include_traffic_and_arks = include_traffic_and_arks or include_cruisers_and_raid
    include_facilities = include_facilities or include_traffic_and_arks
    include_command_ships = include_command_ships or include_facilities
    profile = (CRUISERS_MESHY_SMART_FACTORY_PROFILE if include_smart_factory else
               CRUISERS_MESHY_NO_FACTORY_PROFILE if omit_factory else CRUISERS_MESHY_PROFILE if include_cruisers_and_raid else
               TRAFFIC_MESHY_PROFILE if include_traffic_and_arks else FACILITY_MESHY_PROFILE if include_facilities
               else COMMAND_MESHY_PROFILE if include_command_ships else None)
    supplemental_proof = {}
    if include_command_ships:
        command_files, command_proof = command_meshy_input_files(source)
        allowed = sorted((*allowed, *command_files))
        supplemental_proof.update(command_proof)
    if include_facilities:
        facility_files, facility_proof = facility_meshy_input_files(source)
        allowed = sorted((*allowed, *facility_files))
        supplemental_proof.update(facility_proof)
    if include_traffic_and_arks:
        traffic_files, traffic_proof = traffic_meshy_input_files(source)
        allowed = sorted((*allowed, *traffic_files))
        supplemental_proof.update(traffic_proof)
    if include_cruisers_and_raid:
        cruisers_files, cruisers_proof = cruisers_meshy_input_files(source, omit_factory or include_smart_factory)
        allowed = sorted((*allowed, *cruisers_files))
        supplemental_proof.update(cruisers_proof)
    if include_smart_factory:
        factory_files, factory_proof = smart_factory_meshy_input_files(source)
        allowed = sorted((*allowed, *factory_files))
        supplemental_proof.update(factory_proof)
    title_scene_code = b""
    if TITLE_SCENE_SOURCE in allowed:
        title_scene = source / TITLE_SCENE_SOURCE
        check_path(source, title_scene)
        title_scene_code = title_scene.read_bytes()
    title_raid_vfx_profile = (
        TITLE_RAID_COMPACT_PROFILE if TITLE_RAID_COMPACT_REFERENCE.search(title_scene_code) else None)
    if include_campaign_vfx:
        require(title_raid_vfx_profile == TITLE_RAID_COMPACT_PROFILE,
                'The combined campaign VFX profile requires the authored compact title effect.')
        title_raid_vfx_profile = CAMPAIGN_AND_TITLE_VFX_PROFILE
    title_raid_vfx = title_raid_vfx_roster(profile, title_raid_vfx_profile)
    for name in title_raid_vfx:
        require((source / name).is_file(), "Missing required title raid VFX: " + name)
    allowed = sorted((*allowed, *title_raid_vfx))
    excluded_references = ((COMMAND_MESHY_REFERENCES if not include_command_ships else ())
                           + (FACILITY_MESHY_REFERENCES if not include_facilities else ())
                           + (TRAFFIC_MESHY_REFERENCES if not include_traffic_and_arks else ())
                           + (CRUISERS_MESHY_REFERENCES if not include_cruisers_and_raid else ())
                           + (CRUISERS_MESHY_FACTORY_REFERENCES if omit_factory else ()))
    strict_hashes = set(restricted.values())
    allowed_names = set(allowed)
    transformed = {}
    public_files = {}
    for name in allowed:
        path = source / name
        check_path(source, path)
        # Bind the profile to the same source bytes that enter the public manifest.
        raw = title_scene_code if name == TITLE_SCENE_SOURCE else path.read_bytes()
        if name.startswith("Content/"):
            require(digest(raw) not in strict_hashes and not restricted_package_reference(raw),
                    f"Unlicensed package reference or duplicate in {name}.")
            if excluded_references:
                lower = raw.lower()
                require(not any(reference in lower for reference in excluded_references),
                        f"Excluded Meshy supplemental reference in {name}.")
        if name in LICENSE_FILES:
            require(b"Creative Commons Zero, CC0" in raw, f"Missing CC0 license statement: {name}")
        if name in CONFIG_FILES or name == DEVICE_PROFILE_CONFIG:
            transformed[name] = public_config(name, raw)
        if name == "PaxAeterna.uproject":
            transformed[name] = public_project(raw)
        if name == AUDIT_FILE:
            transformed[name], removed = public_runtime_audit(raw, allowed_names, profile)
        prepared = transformed.get(name, raw)
        public_files[name] = {"bytes": len(prepared), "sha256": digest(prepared)}

    require(len(removed) == len(restricted), "Runtime audit and excluded files differ.")
    report = {
        "schema": 1,
        "profile": "pax-aeterna-public",
        "staged": apply,
        "files": public_files,
        "excludedUnlicensedFiles": restricted,
        "excludedRuntimePackages": removed,
        "requiredFallbackFiles": required_fallback_files(public_files, profile, title_raid_vfx_profile,
                                                        DEBRIS_PROFILE if include_faction_debris else None),
        "runtimeRenderVerified": False,
    }
    if title_raid_vfx_profile is not None:
        report["titleRaidVfxProfile"] = title_raid_vfx_profile
    if include_faction_debris:
        report["meshyDebrisProfile"] = DEBRIS_PROFILE
    if STUDIO_AUDIO_SOURCE in public_files:
        report["requiredStudioAudioFiles"] = tuple(name for name in STUDIO_AUDIO_WITH_TITLE_FILES if name in public_files)
    if MESHY_ATTRIBUTION in public_files:
        _, proof = meshy_input_files(source, True) if include_faction_debris else meshy_input_files(source)
        report["requiredMeshyFiles"] = required_meshy_files(public_files, profile, report.get("meshyDebrisProfile"))
        if include_command_ships:
            proof.update(supplemental_proof)
            report["meshyRuntimeProfile"] = profile
        report["meshyOriginalSourceProof"] = proof
    if apply:
        destination.mkdir(parents=False, exist_ok=False)
        for name, record in public_files.items():
            path = destination / name
            prepared = transformed.get(name)
            if prepared is None:
                prepared = (source / name).read_bytes()
            require(digest(prepared) == record["sha256"], f"Public input changed while staging: {name}")
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open("xb") as output:
                output.write(prepared)
        (destination / "PublicBuildInputs.json").write_bytes(encode_json(report))
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--destination", type=Path, required=True)
    parser.add_argument("--apply", action="store_true", help="Write the inspected files to the fresh destination.")
    parser.add_argument("--include-command-ships", action="store_true",
                        help="Admit the three additional Meshy command ships for a future release.")
    parser.add_argument("--include-facilities", action="store_true",
                        help="Admit the command ships and three Meshy facilities for a future release.")
    parser.add_argument("--include-traffic-and-arks", action="store_true",
                        help="Admit the ISS shuttle and three colony arks in addition to the facilities profile.")
    parser.add_argument("--include-cruisers-and-raid", action="store_true",
                        help="Admit the six cruisers and raid assets with all previously admitted Meshy packages.")
    parser.add_argument("--omit-factory", action="store_true",
                        help="Use the five corrected R7 assets and omit the factory from --include-cruisers-and-raid.")
    parser.add_argument("--include-smart-factory", action="store_true",
                        help="Admit the separately sourced, visually accepted smart factory beside the five corrected R7 roles.")
    parser.add_argument("--include-faction-debris", action="store_true",
                        help="Admit the six source-verified Smart Topology combat fragments beside the selected Meshy profile.")
    parser.add_argument('--include-campaign-vfx', action='store_true',
                        help='Include the complete project-authored campaign explosions, shields, impacts and engine effects.')
    args = parser.parse_args()
    try:
        source = args.source.resolve(strict=True)
        destination = args.destination.resolve()
        report = prepare(source, destination, args.apply, args.include_command_ships, args.include_facilities,
                         args.include_traffic_and_arks, args.include_cruisers_and_raid, args.omit_factory,
                         args.include_smart_factory, args.include_faction_debris, args.include_campaign_vfx)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Public staging failed: {error}\n")
    print(encode_json(report).decode("utf-8"), end="")


if __name__ == "__main__":
    main()

# WoW Forever client data adapter

Target: WoW Forever 1.60.1.71619, product `wowf`, CN zhCN.
This tool is a first-stage data check, **not a compatible worldserver**.

## Client preflight (read-only)

```powershell
python tools/forever-casc/preflight.py "C:\wow\World of Warcraft"
python -m unittest discover -s tools/forever-casc -p "test_*.py"
```

It verifies the active build, executable presence, local CASC build/CDN config hashes,
and archive/index presence. It does not report credentials or validate gameplay protocol.

## Opt-in CASC probe

Build only the independent tool, not AzerothCore:

```powershell
cmake -S tools/forever-casc -B build-forever-casc '-DCMAKE_POLICY_VERSION_MINIMUM=3.5'
cmake --build build-forever-casc --config Release
.\build-forever-casc\Release\forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477
```

The probe uses [CascLib](https://github.com/ladislav-zezula/CascLib) (MIT, Ladislav Zezula),
pinned to `52f2edcfad3bf8ba5d88154ae6a1b79348fbe779`, and opens only local
storage. FileDataID 1349477 identifies Map.db2 in the reference core.
It reports the actual CASC build, WDC5 metadata, readable record counts and Map.db2 references. Exit code 3 means
partial data (encrypted trailing sections); this is not a successful full-table read. No asset extraction,
server compatibility claim, client modification or authentication bypass is performed.

Reference: [ForeverCore 71542 acceptance](https://github.com/Karrz1/ForeverCore/commit/f065b0df797349ac82314c88b3902a3be3a6dd1e);
[DB2 metadata](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/DataStores/DB2Metadata.h).
Verified on the installed 71619 client: Map.db2 (FileDataID 1349477), 9925 bytes, WDC5 magic. See [P0 verification](../../docs/verification/P0-CASC.md). Map.db2 layout 0xD43AFAC3 and 75 of 81 records have been verified; see [P1 verification](../../docs/verification/P1-WDC5.md). Full-table and network compatibility remain unverified.

## Terrain sample

```powershell
.\build-forever-casc\Release\forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477 0 32 48 '-8949.95' '-132.493'
```

Verified terrain: WDT 775971, ADT 778027, 256 cells, 37120 height samples,
sample surface 83.5309, area 9. See [P1-M verification](../../docs/verification/P1-MAP.md).
This is raw terrain surface validation, not a worldserver map artifact.

Verified catalog sample IDs: 1353545 (AreaTable), 1305311 (ChrRaces), 1361031 (ChrClasses), 1371380 (LiquidType), 1132538 (LiquidMaterial). See [P1-C](../../docs/verification/P1-CATALOGS.md).

Verified experimental MAPS v9 output (do not install into a live server):
```powershell
.\build-forever-casc\Release\forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477 0 32 48 '-8949.95' '-132.493' '--map-output' 'build-forever-casc/verification/maps/0004832.map'
python tools/forever-casc/verify_map.py build-forever-casc/verification/maps/0004832.map 32 48 '-8949.95' '-132.493'
```
The output directory must already exist; the file must not exist. See [verification](../../docs/verification/P1-LIQUID-MAPS.md).

Use `--collision-probe` after world coordinates to inspect bounded M2/WMO samples referenced by obj0/obj1. See [P1-V](../../docs/verification/P1-VMAP.md).

For a verified M2 sample, `--m2-output build-forever-casc/verification/models/FILE007332FB.xxx` writes a new raw VMAP048 file. Inspect with `python tools/forever-casc/verify_vmap_model.py <file>`. This is not an assembled vmap.

Use `--placement-output build-forever-casc/verification/models/dir_bin` with the verified raw model in that directory. The native assembler generated and validated three final VMAP files for one real instance; see [P1-V3](../../docs/verification/P1-NATIVE-VMAP.md).

For an M2-only tile export, use `--m2-tile-output build-forever-casc/verification/m2-tile` with a new empty directory. Verify raw and assembled files with `python -B tools/forever-casc/verify_vmap_tile.py <raw> --native <vmaps>`. See [P1-V4](../../docs/verification/P1-M2-TILE.md). WMO and navigation remain out of scope.

Use `--wmo-inventory` after world coordinates for a read-only inventory of every referenced WMO base group. Verified 327/327 groups on the test tile, including 301 MPY2 groups; see [P1-V5](../../docs/verification/P1-WMO-INVENTORY.md). Inventory is not WMO collision export.

Use `--wmo-output build-forever-casc/verification/wmo-single` with a new empty directory for the two verified dry one-group samples. `python -B tools/forever-casc/verify_vmap_wmo.py <raw> --native <vmaps>` verifies exact mesh and WMO instance metadata. See [P1-V6](../../docs/verification/P1-WMO-RAW.md). Remaining complex WMO models are omitted.

Use `--wmo-liquid-output build-forever-casc/verification/wmo-liquid` for the verified wet single-group sample with a fresh empty directory. The same independent verifier checks native liquids exactly. See [P1-V7A](../../docs/verification/P1-WMO-LIQUID.md).

Use `--wmo-doodad-inventory` after coordinates to verify actual selected MODD references, set zero plus selected set, and all selected M2 collision data. See [P1-V7B](../../docs/verification/P1-WMO-DOODADS.md). No embedded models are exported yet.

Optional root build `-DFOREVER_CASC_TOOLS=ON` reuses native G3D, enabling `--wmo-embedded-output <empty-verification-directory>` for two verified embedded M2 instances. Standalone builds remain independent. See [P1-V7C](../../docs/verification/P1-WMO-EMBEDDED-TRANSFORM.md).

Use native `--wmo-combined-output <empty-verification-directory>` for the actual parent WMO plus its two embedded M2 placements. `python -B tools/forever-casc/verify_vmap_mixed.py <raw> <vmaps>` compares mixed placements and exact native model geometry. See [P1-V7D](../../docs/verification/P1-WMO-COMBINED.md).

Native `--wmo-multigroup-output <empty-verification-directory>` exports the actual ten-group WMO 110750 and its 64 collidable embedded M2 instances. The mixed verifier compares all group meshes. See [P1-V7E](../../docs/verification/P1-WMO-MULTIGROUP.md).

Native `--wmo-dry-root-output <empty-verification-directory> <111538|7556033>` exports either verified dry multi-group root and its embedded models. The observed 7556033 flag 0x10 path is a bounded reference-backed collision experiment; game semantics remain unverified. See [P1-V7F1](../../docs/verification/P1-WMO-MODERN-DRY.md).

Use `--wmo-complex-inventory` for the actual final complex root: group names/skip, split parent IDs, liquid material flags, and selected embedded model coverage. See [P1-V7F2A](../../docs/verification/P1-WMO-COMPLEX-INVENTORY.md). No complex model is exported by this read-only command.

Native `--wmo-complex-output <empty-verification-directory>` exports the last verified complex WMO with split-group inheritance, two real non-visual liquids, and all 3,785 collidable embedded placements. The mixed verifier confirms exact native meshes. See [P1-V7F2B](../../docs/verification/P1-WMO-COMPLEX-ASSEMBLY.md). Isolation IDs are not a complete-map registry.

`python -B tools/forever-casc/merge_vmap_tile.py` merges the eight verified raw sample sources for tile (32,48) using an isolated deterministic registry and byte-equal model deduplication. See [P1-V8](../../docs/verification/P1-COMPLETE-VMAP-TILE.md). This is not a map-wide registry or a full server deployment.

Read-only bulk map/WDT inventory (no exports):

```powershell
.\build-forever-casc\Release\forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477 --map-inventory
```

Target 71619: 75/81 readable Map rows, 69 readable WDTs, 3322 present/root tile references. Exit 3 denotes encrypted unavailable Map rows; exit 4 means a complete Map table with field/WDT failures. Codes and metadata do not imply validated ADT outputs. See [P1-BULK](../../docs/P1-BULK-DATA.md).

Optional resumable numeric manifest (new file only in ignored verification path):

```powershell
.\build-forever-casc\Release\forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477 --map-inventory --inventory-output build-forever-casc/verification/map-inventory-71619-v1.tsv
python tools/forever-casc/verify_map_inventory.py build-forever-casc/verification/map-inventory-71619-v1.tsv
```

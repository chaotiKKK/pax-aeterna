# Verbindlicher Anschluss der modularen Schiffsdarstellung

Abgestimmt mit `FPaxCampaignDesign`: `HullId`, separater verpflichtender `CoreId`,
geordnete `ModuleIds`. Renderer und Vorschau vergeben keine Forschungsrechte.
Alle folgenden neuen Dateien gehören dem Asset-/Visual-Worker; bestehende
AssetLibrary, Controller, GameMode und Session bleiben beim Haupt-Worker.

## Öffentliche C++-Schnittstellen

`PaxShipVisualCatalog.h` bietet `FPaxShipVisualCatalog::Resolve(HullId, CoreId,
ModuleIds, OutRecipe, OutError)`, `GetHull`, `GetModule` und `GetCore`.
`FPaxResolvedShipVisual` enthält `HullAssetPath`, `HullId`, `CoreId` und eine Liste
von Teilen mit `AssetPath`, `RelativeTransformCm`, `DesignSlotIndex`, `ModuleId`,
`HardpointName` und optionalem `MuzzleOffsetCm`. Kern hat Slotindex -1.

`UPaxShipVisualComponent` (`PaxShipVisualComponent.h`):

```cpp
bool SetDesign(int32 HullId, int32 CoreId, const TArray<int32>& ModuleIds,
               const FLinearColor& Accent);
void Clear();
void SetDisplayLength(float LengthCm); // skaliert die gesamte Baugruppe
void SetPreviewMode(bool bPreview);    // nur SceneCapture, isolierter Lichtkanal
bool GetMuzzleTransform(int32 DesignSlotIndex, FTransform& OutWorldTransform) const;
FBox GetLocalVisualBounds() const;
const FString& GetLastError() const;
int32 GetPartCount() const;
const TArray<TObjectPtr<UStaticMeshComponent>>& GetMeshes() const;
```

`APaxShipPreviewActor` (`PaxShipPreviewActor.h`):

```cpp
static APaxShipPreviewActor* SpawnFor(UWorld* World, AActor* Owner = nullptr);
bool SetDesign(int32 HullId, int32 CoreId, const TArray<int32>& ModuleIds,
               const FLinearColor& Accent);
void RotatePreview(float YawDelta, float PitchDelta = 0.0f);
void ZoomPreview(float Steps);
void SetPreviewActive(bool bActive);
UTextureRenderTarget2D* GetRenderTarget() const;
UPaxShipVisualComponent* GetVisual() const;
int32 GetCaptureCount() const;
```

Root kann die Komponente auch an seinen Kampfschiff-Actor hängen. Der Designer
erhält das RenderTarget; Rendern wird nur bei aktivierter Vorschau und Änderung
angefordert. Eigene Capture-Aktualisierung ist pausentauglich; globale Spielzeit,
Kamera, Belichtung und Forschungszustand bleiben unberührt. `SetDesign` behält bei
fehlenden Pflichtmeshes den letzten gültigen Aufbau und liefert Fehlertext.

## IDs, Meshes und Einheiten

| HullId | Mesh-Paket |
|---:|---|
| 1 | `/Game/Pax/Ships/ARK_01` |
| 2 | `/Game/Pax/Ships/Hulls/CRV_Lance_Hull_01` |
| 3 | `/Game/Pax/Ships/Hulls/CRL_Vigil_Hull_01` |
| 4 | `/Game/Pax/Ships/Hulls/LNS_Vigil_Hull_01` |
| 5 | `/Game/Pax/Ships/Hulls/FLG_Aegis_01` |

Module unter `/Game/Pax/Ships/Modules/`: 1 `MOD_Kinetic_01`, 2 `MOD_Ion_01`,
3 `MOD_Missile_01`, 4 `MOD_Shield_01`, 5 `MOD_Armour_01`,
7 `MOD_CommandArray_01`, 8 `MOD_Sensor_01`, 9 `MOD_Engine_01`.
Kerne: 6 `MOD_Core_Fusion_01`, 10 `MOD_Core_Advanced_01`,
11 `MOD_Core_Command_01`. Modul 7 ist nur auf Hull5 gültig.

Slot-Anzahl 0/2/4/6/8 entsprechend Hull1–5. Slot-Index ist die Reihenfolge in
`ModuleIds`; Kern wird separat platziert. Sämtliche Anbaupunkte sind Hull-lokal
in **UE-Zentimetern**, Bug +X, oben +Z, Skalierung positiv. Export-Manifest nennt
dieselben Punkte zusätzlich in Metern; Umrechnung erfolgt genau einmal.

Neuer Generator: `Tools/blender/build_modular_ships.py`. Er schreibt zusätzliche
FBX/Blender-Quellen und `out/modular-visual-recipes.json`, ohne die bestehenden
zehn Assets neu zu erzeugen. Alle Teile haben drei LODs, UV0 und Accent.R;
die gemeinsame 2k-PBR-Gruppe bleibt unverändert. Tatsächliche zusammengebaute
LOD2-Budgets werden nach Root-gesteuerter Erzeugung gemessen.

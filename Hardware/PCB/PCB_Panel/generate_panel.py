#!/usr/bin/env python3
"""
Script de panélisation automatique pour l'Index Stellaire via KiKit.
Disposition optimisée :
  - PCB_Mere en haut
  - PCB_Fils logé dans l'angle sous le bras droit de PCB_Mere
  - PCB_Pere à l'horizontale (rotation 90°) en bas
Caractéristiques :
  - Mouse bites (trous 0.6 mm, pas 1.0 mm, retrait 0.25 mm) aux normes JLCPCB
  - Rails techniques (Tooling Rails) 6 mm
  - Mires optiques (Fiducials) et trous de guidage (Tooling Holes)
  - Fichiers de production JLCPCB complets :
      * Gerbers + Drill (ZIP)
      * BOM consolidée (CSV)
      * CPL Pick & Place (CSV)
  - Résolution complète des modèles 3D pour la visualisation KiCad
"""

import os
import sys
import shutil
import csv
import glob
from pathlib import Path

# Ajouter les packages locaux KiKit au path si besoin
LOCAL_PKGS = os.path.abspath(os.path.join(os.path.dirname(__file__), "../../../.kikit_pkgs"))
if os.path.isdir(LOCAL_PKGS):
    sys.path.insert(0, LOCAL_PKGS)

import pcbnew
import kikit.panelize as kp
from kikit.units import mm, deg
from pcbnew import VECTOR2I
from kikit.panelize_ui_impl import dummyFramingSubstrate
from kikit.export import gerberImpl

def build_panel():
    base_dir = os.path.abspath(os.path.join(os.path.dirname(__file__), "../.."))
    mere_path = os.path.join(base_dir, "PCB/PCB_Mere/KiCad/PCB_Mere_V1.kicad_pcb")
    pere_path = os.path.join(base_dir, "PCB/PCB_Pere/KiCad_Pere/PCB_Pere_V1/PCB_Pere_V1.kicad_pcb")
    fils_path = os.path.join(base_dir, "PCB/PCB_Fils/PCB_Fils.kicad_pcb")

    out_dir = os.path.dirname(os.path.abspath(__file__))
    panel_pcb_path = os.path.join(out_dir, "Panel_Index_Stellaire.kicad_pcb")
    prod_dir = os.path.join(out_dir, "production")
    os.makedirs(prod_dir, exist_ok=True)

    # 0. Consolidation des modèles 3D pour que le visualiseur 3D KiCad affiche tous les composants
    shapes_dir = os.path.join(out_dir, "EasyEDA.3dshapes")
    os.makedirs(shapes_dir, exist_ok=True)
    src_3d_1 = os.path.join(base_dir, "PCB/Custom_library/EasyEDA_Mere/EasyEDA.3dshapes")
    src_3d_2 = os.path.join(base_dir, "PCB/PCB_Pere/Custom_Library_Pere/EasyEDA.3dshapes")
    for src in [src_3d_1, src_3d_2]:
        if os.path.isdir(src):
            for f in glob.glob(src + "/*"):
                shutil.copy2(f, shapes_dir)

    print("=== 1. Initialisation du panneau KiKit ===")
    panel = kp.Panel(panel_pcb_path)

    # Coordonnées optimisées :
    # - Mère centrée en haut
    # - Fils niché sous le bras droit de Mère (aucun élargissement du panneau !)
    # - Père pivoté à 90° (horizontal) en dessous
    pos_mere = VECTOR2I(0, -32 * mm)
    pos_fils = VECTOR2I(39 * mm, -1 * mm)
    pos_pere = VECTOR2I(-16 * mm, 45 * mm)

    print("=== 2. Ajout des 3 cartes avec préfixes uniques ===")
    panel.appendBoard(
        mere_path, pos_mere,
        origin=kp.Origin.Center,
        inheritDrc=False,
        refRenamer=lambda i, r: f"M_{r}",
        netRenamer=lambda i, n: f"M_{n}" if n else ""
    )
    panel.appendBoard(
        fils_path, pos_fils,
        origin=kp.Origin.Center,
        inheritDrc=False,
        refRenamer=lambda i, r: f"F_{r}",
        netRenamer=lambda i, n: f"F_{n}" if n else ""
    )
    panel.appendBoard(
        pere_path, pos_pere,
        rotationAngle=pcbnew.EDA_ANGLE(90, pcbnew.DEGREES_T),
        origin=kp.Origin.Center,
        inheritDrc=False,
        refRenamer=lambda i, r: f"P_{r}",
        netRenamer=lambda i, n: f"P_{n}" if n else ""
    )

    print("=== 3. Génération des partitions et des languettes sécables (Mouse Bites) ===")
    preset_frame = {
        'framing': {
            'type': 'tightframe',
            'width': 6 * mm,
            'slotwidth': 2 * mm,
            'hspace': 3 * mm,
            'vspace': 3 * mm,
            'mintotalwidth': 0,
            'mintotalheight': 0,
            'maxtotalwidth': None,
            'maxtotalheight': None,
            'fillet': 0,
            'chamferwidth': 0,
            'chamferheight': 0
        }
    }
    dummy = dummyFramingSubstrate(panel.substrates, preset_frame)
    panel.buildPartitionLineFromBB(boundarySubstrates=dummy)

    # 2 ponts par côté (min 3 mm d'espacement)
    panel.buildTabAnnotationsFixed(
        hcount=2, vcount=2,
        hwidth=4 * mm, vwidth=4 * mm,
        minDistance=3 * mm,
        ghostSubstrates=dummy
    )
    cuts = panel.buildTabsFromAnnotations(fillet=0.5 * mm)
    print(f"   -> {len(cuts)} découpes/languettes solidaires générées.")

    # Cadre rigide complet
    panel.makeTightFrame(widthH=6 * mm, widthV=6 * mm, slotwidth=2 * mm, hspace=3 * mm, vspace=3 * mm)
    panel.boardSubstrate.removeIslands()

    # Perforations Mouse Bites
    panel.makeMouseBites(cuts, diameter=0.6 * mm, spacing=1.0 * mm, offset=0.25 * mm)

    print("=== 4. Ajout des mires (Fiducials) et trous de guidage (Tooling Holes) ===")
    panel.addCornerTooling(holeCount=4, horizontalOffset=3 * mm, verticalOffset=3 * mm, diameter=2 * mm)
    panel.addCornerFiducials(fidCount=3, horizontalOffset=8 * mm, verticalOffset=3 * mm, copperDiameter=1 * mm, openingDiameter=2 * mm)

    # Remplissage propre de toutes les zones de cuivre du panneau
    filler = pcbnew.ZONE_FILLER(panel.board)
    filler.Fill(panel.board.Zones())

    panel.save()
    print(f"Panneau sauvegardé : {panel_pcb_path}")

    # Mise à jour du fichier de projet pour activer la résolution des modèles 3D
    pro_path = os.path.join(out_dir, "Panel_Index_Stellaire.kicad_pro")
    if os.path.exists(pro_path):
        with open(pro_path, "r", encoding="utf-8") as f:
            pro_content = f.read()
        if '"KICAD_3RD_PARTY"' not in pro_content:
            pro_content = pro_content.replace(
                '"text_variables": {},',
                '"text_variables": {},\n  "environment": {\n    "vars": {\n      "KICAD_3RD_PARTY": "${KIPRJMOD}"\n    }\n  },'
            )
            with open(pro_path, "w", encoding="utf-8") as f:
                f.write(pro_content)

    # Dimensions
    board = pcbnew.LoadBoard(panel_pcb_path)
    box = board.GetBoardEdgesBoundingBox()
    width_mm = box.GetWidth() / mm
    height_mm = box.GetHeight() / mm
    print(f"Dimensions totales optimisées du panneau : {width_mm:.2f} x {height_mm:.2f} mm")

    print("=== 5. Export des fichiers de fabrication pour JLCPCB ===")
    gerber_temp_dir = os.path.join(prod_dir, "gerber_temp")
    if os.path.exists(gerber_temp_dir):
        shutil.rmtree(gerber_temp_dir)
    os.makedirs(gerber_temp_dir, exist_ok=True)

    gerberImpl(panel_pcb_path, gerber_temp_dir)
    zip_path = os.path.join(prod_dir, "Panel_Index_Stellaire_gerbers")
    shutil.make_archive(zip_path, "zip", gerber_temp_dir)
    shutil.rmtree(gerber_temp_dir)
    print(f"   [OK] Archive Gerbers : {zip_path}.zip")

    # Génération BOM consolidée
    bom_file = os.path.join(prod_dir, "Panel_Index_Stellaire_bom.csv")
    bom_data = {}
    real_components = []
    fps = list(board.GetFootprints())
    for fp in fps:
        ref = fp.GetReference()
        if not ref.startswith(("M_", "P_", "F_")):
            continue
        if "***" in ref or "Logo" in ref or "MountingHole" in ref or "Fiducial" in ref:
            continue

        fields = fp.GetFieldsText()
        lcsc = fields.get("LCSC Part #", fields.get("LCSC Part", fields.get("LCSC", "")))
        val = fp.GetValue()
        fp_name = str(fp.GetFPID().GetUniStringLibId())
        pos = fp.GetPosition()
        rot = (fp.GetOrientation().AsDegrees()) % 360
        layer = "top" if fp.GetLayer() == pcbnew.F_Cu else "bottom"

        key = (val, fp_name, lcsc)
        bom_data.setdefault(key, []).append(ref)
        real_components.append((ref, pos.x / mm, -pos.y / mm, rot, layer))

    with open(bom_file, "w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow(["Designator", "Footprint", "Quantity", "Value", "LCSC Part #"])
        for (val, fp_name, lcsc), refs in sorted(bom_data.items(), key=lambda x: x[1][0]):
            writer.writerow([", ".join(sorted(refs)), fp_name, len(refs), val, lcsc])
    print(f"   [OK] BOM consolidée : {bom_file} ({len(bom_data)} lignes de composants)")

    # Placement CPL (Pick & Place)
    pos_file = os.path.join(prod_dir, "Panel_Index_Stellaire_positions.csv")
    with open(pos_file, "w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow(["Designator", "Mid X", "Mid Y", "Rotation", "Layer"])
        for ref, x, y, rot, layer in sorted(real_components, key=lambda x: x[0]):
            writer.writerow([ref, f"{x:.2f}", f"{y:.2f}", f"{rot:.1f}", layer])
    print(f"   [OK] Placement CPL : {pos_file} ({len(real_components)} composants positionnés)")

    print("\n Panélisation optimisée terminée avec succès !")

if __name__ == "__main__":
    build_panel()

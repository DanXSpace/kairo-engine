# Apartment assets

The models, photos and scans below are [Poly Haven CC0 assets](https://polyhaven.com/license). Their CC0 dedication is independent of Kairo's source code license. The game reads the packaged files locally. It does not call Poly Haven at runtime.

| File | Source | Artist and preparation |
|---|---|---|
| sofa.glb | [Sofa 03](https://polyhaven.com/a/sofa_03) | Fran Calvente. 2K maps, opacity packed into fringe alpha and rendered as a cutout. |
| plant.glb | [Potted Plant 02](https://polyhaven.com/a/potted_plant_02) | Rico Cilliers. 1K maps, leaf opacity packed into base color alpha. |
| dining_chair_02_1k.glb | [Dining Chair 02](https://polyhaven.com/a/dining_chair_02) | James Ray Cock. 1K maps. |
| coffee_table_round_01_1k.glb | [Coffee Table Round 01](https://polyhaven.com/a/coffee_table_round_01) | Ulan Cabanilla. 1K maps. |
| tea_set_01_1k.glb | [Tea Set 01](https://polyhaven.com/a/tea_set_01) | Rico Cilliers, James Ray Cock and Jurita Burger. 1K maps. |
| herringbone_parquet_*_2k.jpg | [Herringbone Parquet](https://polyhaven.com/a/herringbone_parquet) | Sergej Majboroda and Jenelle van Heerden. 3.4 m repeat, diffuse, OpenGL normals and packed AO/roughness/metalness. |
| shanghai.jpg | [Shanghai Bund](https://polyhaven.com/a/shanghai_bund) | Greg Zaal. Tonemapped panorama resized to 4096 × 2048 for the glazing. |
| interior.ibl | [Kiara Interior](https://polyhaven.com/a/kiara_interior) | Greg Zaal. Prefiltered from the 1K Radiance HDR panorama. |

The five glTF models were re-exported as static GLBs in Blender 5.3 with embedded images and MikkTSpace tangents. The room kit fits each model to the dimensions of the corresponding furniture. Blender and Python image processing are unnecessary at runtime.

To reproduce the lighting bake, download the 1K HDR source linked above to `build/kiara_interior_1k.hdr` and run this command with NumPy installed.

```sh
python3 tools/bake_ibl.py build/kiara_interior_1k.hdr assets/interior.ibl
```

The output contains eight GGX-filtered RGB16F mip levels starting at 128 × 128, a 32 × 32 cosine-weighted RGB16F diffuse cubemap and a 128 × 128 RG16F split-sum BRDF lookup table. Each mip uses GL face order (+X, −X, +Y, −Y, +Z, −Z). All channels are little-endian.

## Resident

`resident.glb` combines the [MPFB 2.0.18 base mesh, adult targets and game rig weights](https://github.com/makehumancommunity/mpfb2/tree/v2.0.18/src/mpfb/data) with the [MakeHuman CC0 system pack](https://static.makehumancommunity.org/assets/assetpacks.html). The source meshes and maps are CC0. See the [MPFB license](https://github.com/makehumancommunity/mpfb2/blob/v2.0.18/LICENSE.md) for the distinction between data and add-on code. The packaged file contains data only.

The adult male uses blended Asian and Caucasian young-adult targets, light skin, casualsuit06 with its AO map for the plain T-shirt, shoes05, short04, eyebrow001 and low-poly brown eyes. Clothing was fitted to the target, concealed faces removed and the arms and legs rebound to a relaxed stance. The two strongest influences per vertex are normalized after merging fingers into forearms and toes into feet. The game assigns separate shirt, denim, skin and hair tints. No animation clips or Blender runtime are required.

`neighbor.glb` uses the same CC0 sources with an adult female target blend, the corresponding Asian skin, female_casualsuit01, bob01, shoes05, eyebrow001 and brown eyes. Both meshes use a common bind height. The player's upper eyelids also use weights derived from MPFB's left and right eye-closure targets.

## Original fixtures

Kairo's `cooktop.glb`, `fridge.glb`, `basin.glb`, `tub.glb`, `wc.glb`, `bedding.glb` and `fountain.glb` were modeled for this project in Blender 5.3. The files contain static geometry and metallic/roughness material factors. The game supplies the water surfaces, textile shading, glazed backsplash and fixture placements.

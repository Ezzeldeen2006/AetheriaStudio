# Phase A Visual Overhaul & 3-Stage Soliton Tsunami Verification Script
# 1. Calm startup hero shot (must show ZERO mystery water on volcano, glowing caldera, palms, refracted lagoon!)
target 4 6 12 215 22 32
sun 46 27
view lit
wait 20
shot pa_01_hero_calm

# 2. Close-up of Coastal Village Plaza, 3 two-tier thatched Huts, Wooden Pier & refracted lagoon caustics
target 24 4 24 58 28 24
wait 5
shot pa_02_village_closeup

# 3. Close-up of Western Cliff Elemental Totem Shrine & MDI basalt boulders/palms
target -44 17 16 42 -36 22
wait 5
shot pa_03_totem_closeup

# 4. Trigger real 3-Stage Soliton Tsunami from South toward the archipelago bay!
target 4 6 24 195 16 26
tsunami south 9.5 145
# Stage 1: Ocean coastal drawback
wait 48
shot pa_04_tsunami_drawback

# Stage 2: Towering curved foam-crested Soliton wall rolling into the lagoon!
wait 105
shot pa_05_tsunami_crest

# Stage 3: Wave surging across the wooden pier & sandy bay beach!
wait 90
shot pa_06_tsunami_surge

# 5. 2x2 Quad View (Final Lit / Water Depth / GTAO / World Normals)
view quad
wait 5
shot pa_07_gtao_quad

# 6. Tab Live Inspector showing GPU pass timings, 512x512 sim telemetry, and zero GL errors
view lit
inspector on
wait 5
shot pa_08_inspector

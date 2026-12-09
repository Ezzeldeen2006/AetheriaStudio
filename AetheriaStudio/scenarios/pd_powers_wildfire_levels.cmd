# Phase D Verification: Wildfire, Sand Erosion, 4 Totem Powers, 64x64 BFS & Curated Levels
# 1. Load L04 (Ash & Bloom) and ignite a dramatic coastal grove wildfire!
level L04
target 20 8 18 110 24 28
power wildfire 24 18 20
wait 90
shot pd_01_wildfire_burning

# 2. Cast [E] Rainstorm Totem Power -> extinguishes flames & blooms lush green vegetation!
power rain 24 18 36
wait 45
shot pd_02_rainstorm_quench

# 3. Load L02 (The Obsidian Dam): erupt magma, then cast [Q] Petrify + [R] Uplift seawall!
level L02
target 4 8 14 165 22 28
erupt 9.0
spawn_lava 0 -6 12 4.2
step_sim 120
power petrify 4 8 28
power uplift 16 32 18
wait 25
shot pd_03_petrify_uplift

# 4. Load L06 (Night of Fire): moonlit eruption + wildfire showcase!
level L06
target 4 8 12 195 22 30
erupt 9.5
spawn_lava -2 -8 10 4.0
power wildfire 22 18 18
step_sim 150
wait 20
shot pd_04_L06_night_fire

# 5. BufferViewer check of live Vegetation / Fire / Wetness channel
view veg
wait 5
shot pd_05_veg_fire_buffer

# Phase C Automated Gameplay Test: "Breath of the World" Inhale/Exhale Sculpting & 3D Orb
target 2 8 18 165 20 28
sun 48 25
view lit

# 1. Start volcanic eruption so molten lava pours down toward the central valley
erupt 8.0
spawn_lava -2 -8 10 4.0
step_sim 120

# 2. Player inhales Ocean Water from the turquoise lagoon into the 3D Breath Orb!
brush_radius 13
inhale 0 44 65 water
wait 45
target 0 4 40 78 24 24
shot pc_01_inhale_water_orb

# 3. Wait for inhale completion, then fly over the advancing lava river & EXHALE water to quench it into Obsidian!
wait 25
exhale 4 4 65
wait 35
target 4 8 6 88 26 26
shot pc_02_exhale_quench_obsidian

# 4. Wait for exhale completion, scoop golden beach sand, and sculpt a raised sand causeway into the bay!
wait 40
erupt 0.0
inhale 26 38 75 sand
wait 80
exhale -4 34 80
wait 45
target 2 4 32 95 22 25
shot pc_03_sand_orb_causeway

# 5. Wide overview after sculpting showing raised obsidian dam + sculpted golden sand causeway!
wait 45
target 4 6 14 205 22 30
shot pc_04_after_sculpting

# Phase B Verification: Viscous Molten Lava, Obsidian Solidification & 32k GPU Particles
target 2 8 10 205 22 30
sun 52 16
view lit

# Trigger dramatic volcanic eruption down the carved gully toward the bay!
erupt 9.5
# Also seed a strong lava surge right at the upper breach so lava pours cleanly down into the lagoon
spawn_lava -4 -14 10 4.5
step_sim 120
wait 20
shot pb_01_eruption_day

# Advance until the molten river slams straight into the turquoise lagoon -> explosive steam + raised obsidian!
step_sim 220
wait 25
target 2 4 22 92 26 24
shot pb_02_obsidian_steam_closeup

# Dramatic nighttime archipelago lit by incandescent molten rivers, glowing obsidian cracks, hearth & Totem!
target 2 8 12 200 22 30
sun 52 -12
wait 15
shot pb_03_night_lava_glow

# Sim BufferViewer verification of Lava & Obsidian layers
view lava
wait 5
shot pb_04_sim_lava_buffer

view obsidian
wait 5
shot pb_05_sim_obsidian_buffer

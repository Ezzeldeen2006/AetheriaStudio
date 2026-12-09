# Rehearsed 60-Second Live Course Demo Script (Master Plan M10)
# Rehearses every single beat of the 60s presentation:
#   Beat 1 (0-10s):  Golden-hour Archipelago Hero + Live Spirit Trail + Village Hearth Smoke
#   Beat 2 (10-25s): F9 Golden-Hour Eruption + Volumetric Sun Godrays
#   Beat 3 (25-40s): Breath of the World Inhale Ocean -> Exhale onto Lava -> Obsidian Dam + Steam
#   Beat 4 (40-52s): Tab Live Graphics Inspector + BufferViewer + Stable GPU Pass Profiler
#   Beat 5 (52-60s): F10 Nighttime Magma Glow + Towering Southern Soliton Tsunami

# Beat 1: Golden-Hour Archipelago + Spirit Trail + Village Smoke + Time Speed Controls
level L01
menu off
hud on
target 44 12 36 175 22 24
sun 46 27
step_sim 40
wait 10
shot demo_01_hero_spirit_trail

# Beat 2: F9 Golden-Hour Volcanic Eruption & Godrays
demo 9
hud on
step_sim 90
wait 5
shot demo_02_f9_eruption_godrays

# Beat 3: Breath of the World — Inhale Ocean Water -> Exhale onto Lava Front -> Obsidian Wall!
brush_radius 20
inhale 39 63 55 water
wait 60
exhale 20 -8 60
wait 65
shot demo_03_breath_obsidian_quench

# Beat 4: Tab Live Graphics Inspector + GPU Profiler
hud off
inspector on
wait 6
shot demo_04_tab_inspector_live
inspector off

# Beat 5: F10 Night Lava Illumination + Towering Southern Soliton Tsunami
demo 10
hud on
step_sim 75
wait 5
shot demo_05_f10_night_lava_tsunami

# PRIMORDIA 3.0 Visual Showcase & Gameplay Verification Script
# Captures 8 verified 1280x720 screenshots covering 512m open continents,
# Spirit vortex gathering & lava pouring, 18m curling Tsunami, Jellify Water,
# masked Shamans raising new huts, L01 Guided Awakening & Ancient Passage!

# 1. Massive 768m Open-World Continent Vista + Closer From-Dust Camera + Seamless Ocean
level L01
menu off
hud on
target 44 12 36 175 22 24
sun 46 27
step_sim 90
wait 4
shot p3_01_open_world_continent

# 2. Spirit "The Breath" Continuous Ribbon & 3D Swirling Vortex Funnel Inhaling Golden Sand!
hud off
target 72 12 63 65 24 22
inhale 72 66 65
wait 30
shot p3_02_spirit_inhale_vortex

# 3. Spirit Pouring Glowing Molten Lava Stream Cooling into Solid Rock + Diegetic HUD!
hud on
erupt 12.0
step_sim 120
target 24 14 33 95 22 24
inhale -6 -39 55
wait 55
exhale 24 30 50
wait 20
shot p3_03_spirit_pour_lava_rock
erupt 0

# 4. Towering 18m Breaking Curling Tsunami Wall Matching Deep Ocean Blue!
hud on
target 15 10 92 225 26 20
tsunami south 18.0 260
step_sim 235
wait 2
shot p3_04_towering_tsunami_wall

# 5. [4] Jellify Water Freezing the Crashing Tsunami into Translucent Solid Aquamarine Gel!
power still 0 0 768
step_sim 8
wait 2
shot p3_05_jellify_water_freeze

# 6. Close-Up of Sculpted Thatched Village Huts, Plaza Drums & Carved-Mask Tribal Villagers!
level L01
hud off
target 76 13.0 50 56 -28 28
step_sim 40
wait 25
shot p3_06_masked_shamans_village_growth

# 7. Level 1 Guided Awakening + Diegetic Cursor Probe & Clean HUD
level L01
hud on
menu off
target 44 12 36 175 22 24
sun 46 27
step_sim 20
wait 4
shot p3_07_guided_tutorial_l01

# 8. Grand Canyon 3-Tier Waterfalls & Ancient Passage at Golden Sunset!
level L05
hud on
target 21 18 -18 220 16 24
sun 62 15
step_sim 120
wait 6
shot p3_08_ancient_passage_sunset

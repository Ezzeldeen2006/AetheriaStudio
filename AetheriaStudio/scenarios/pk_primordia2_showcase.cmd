# PRIMORDIA 2.0 Comprehensive Visual Showcase & Archetype QA Script
# Captures 8 verified 1280x720 screenshots across UI, Villagers, Sky Clouds/Stars, & all 6 Archetypes

# 1. Redesigned TrueType Title Screen over live populated island + volumetric clouds
level L01
target 4 8 12 205 22 22
sun 46 27
menu on
campaign off
hud on
step_sim 40
wait 4
shot p2_01_title_screen

# 2. Visual 12-Island Archipelago Campaign Map with archetype pills & gold vector stars
campaign on
wait 2
shot p2_02_campaign_map
campaign off

# 3. Close-up of Living Tribal Villagers, Torch-Bearing Shamans Awakening Totem Sky-Beam & Outrigger Canoe!
menu off
hud off
target 14 7 22 68 18 22
sun 46 27
step_sim 60
wait 150
shot p2_03_villagers_shaman_closeup

# 4. Atoll Lagoon Archetype with Full Custom Vector HUD, Radial Breath, 5 Medallions & Live Minimap
level L03
hud on
target 0 4 12 190 18 30
sun 36 30
step_sim 50
wait 8
shot p2_04_atoll_lagoon_hud

# 5. Twin Calderas Dual-Volcano Sunset Eruption + Cumulus Clouds + [5] Meteor Blast Crater!
level L04
hud on
target 0 10 4 195 12 20
sun 64 10
erupt 8.5
step_sim 120
power meteor 0 12 22
step_sim 15
wait 4
shot p2_05_twin_calderas_eruption

# 6. Canyon Waterfalls Archetype with Stone Spring Shrine Cascades!
level L05
hud on
target 4 10 8 185 16 26
sun 28 32
erupt 0
step_sim 140
wait 6
shot p2_06_canyon_waterfalls

# 7. Moonlit Starfield & Milky Way Sky + Twin Magma Rivers + Totem Light Pillars (L06 Night of Twin Fires)!
level L06
hud on
target 0 12 6 205 18 15
erupt 9.5
step_sim 120
wait 90
shot p2_07_night_starfield_citadel

# 8. God Sandbox Mode Toybox + Shattered Archipelago!
sandbox on shattered
target 0 6 8 205 20 30
sun 48 26
erupt 0
step_sim 40
wait 6
shot p2_08_sandbox_god_mode

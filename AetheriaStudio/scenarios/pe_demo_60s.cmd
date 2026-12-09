# Phase E Grand Finale Verification: Main Menu, Full In-Game HUD, Volumetric Godrays, & F9/F10/F11 Presets
# 1. Capture polished Main Menu & 8-Level Archipelago Select over sunlit archipelago
target 4 6 12 215 26 30
sun 48 24
menu on
wait 15
shot pe_01_main_menu

# 2. Enter L01 Play Mode with Full In-Game HUD + Projected World-Space Markers + Active Water Breath Orb!
menu off
hud on
level L01
target 4 6 16 185 22 30
inhale 0 42 50 water
wait 35
shot pe_02_ingame_hud_breath

# 3. Demo Preset [F9]: Golden-Hour Volcanic Eruption + Volumetric Sun Shafts (Godrays)!
wait 20
hud off
demo 9
step_sim 150
wait 20
shot pe_03_F9_golden_eruption_godrays

# 4. Demo Preset [F10]: Nighttime Magma Rivers + Towering Soliton Tsunami + HUD Alert!
hud on
demo 10
step_sim 170
wait 25
shot pe_04_F10_night_lava_tsunami

# 5. Demo Preset [F11]: Twilight Eruption + Palm Grove Wildfire + [E] Rainstorm Waterfalls!
hud off
demo 11
step_sim 110
power rain 24 18 36
wait 35
shot pe_05_F11_cataclysm_wildfire_rain

# 6. Full Tab Live Graphics Inspector showing all 13 GPU passes & zero GL errors
inspector on
wait 10
shot pe_06_tab_inspector_full

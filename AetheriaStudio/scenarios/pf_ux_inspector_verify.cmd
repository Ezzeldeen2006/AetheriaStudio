# Playtest Polish & UX/Inspector Visual Verification Script
# Captures:
#   1. Main Menu with Quick Controls strip & How-to-Play [H] button
#   2. Full How-to-Play & Controls Modal
#   3. L01 In-Game HUD with live QUICK GUIDE tutorial card & [1-4] Totem Powers
#   4. Active Tsunami with Directional Compass Alert (SOUTH COAST)
#   5. Clean Tab Inspector with stable 2-column GPU Pass Timings & Sim Telemetry

level L01
target 4 6 12 215 22 32
sun 46 27
wait 6

# 1. Main Menu
menu on
hud on
help off
inspector off
wait 2
shot pf_01_main_menu_controls

# 2. How to Play & Controls Modal
help on
wait 2
shot pf_02_help_modal
help off

# 3. L01 In-Game HUD + Live Tutorial Card + [1-4] Power Bar + [RMB Drag] Orbit hint
menu off
hud on
wait 4
shot pf_03_L01_hud_tutorial

# 4. Active Southern Soliton Tsunami with explicit SOUTH COAST compass banner
tsunami south 9.5 145
step_sim 45
wait 2
shot pf_04_tsunami_compass

# 5. Tab Inspector (redesigned 2-column GPU profiler & Sim Telemetry tables)
hud off
inspector on
wait 6
shot pf_05_tab_inspector_clean

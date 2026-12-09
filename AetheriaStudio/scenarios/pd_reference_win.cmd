# Reference Solution Proof for L01 (First Breath)
# Proves L01 is 100% winnable when defended (whereas AFK loses at t=34s!)
# Strategy: Petrify incoming lava into Obsidian, quench wildfire with Rainstorm before Jellify,
# and freeze the Southern Soliton Tsunami with [4] Jellify Water!

level L01
hud on
menu off
target 44 12 36 175 22 24
sun 46 27

# Raise a defensive basalt ridge on the volcano flank (leaving coastal drainage open!)
wait 60
power uplift 24 -8 36
shot pf_ref_01_spirit_trail_hud

# Wait into Caldera Eruption (t=12s..28s -> ticks 720..1680)
# First Petrify at t=16s (tick 960)
wait 900
power petrify 18 -18 72
power petrify 52 24 72

# Second Petrify at t=23s (tick 1380)
wait 420
power petrify 18 -18 72
power petrify 64 38 72

# Third Petrify + single Rainstorm right after eruption ends (t=30s -> tick 1800)
wait 420
power petrify 18 -18 72
power petrify 68 42 72
power rain 78 54 60

# Freeze the Southern Soliton Tsunami at t=40s (tick 2400) with [4] Jellify Water
wait 600
power still 0 0 768

# Survive remaining timeline to Victory (t=70s -> tick 4200)!
wait 1860
shot pf_ref_02_victory

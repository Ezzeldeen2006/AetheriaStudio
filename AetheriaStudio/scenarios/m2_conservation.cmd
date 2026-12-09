# PRIMORDIA M2 Automated Invariant Test: 10,000-Tick Closed-Basin Volume Conservation
# Drops a large water mound onto the volcanic island with closed domain boundaries,
# advances 10,000 fixed GPU compute ticks (40,000 virtual-pipe substeps!),
# and verifies volume drift < 0.1% and zero NaN cells in report.json.

water_mode closed
spring off
reset_water empty
spawn_water -12 -10 22 4.5
step_sim 1
target 4 5 8 195 24 34
view water
shot 01_initial_drop

step_sim 9999
shot 02_after_10000_ticks_depth
view final
shot 03_after_10000_ticks_3d

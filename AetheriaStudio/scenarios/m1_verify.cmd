# PRIMORDIA M0 + M1 Automated Verification Script
# Verifies hero island view, dynamic sun CSM shadow shift, 2x2 Quad G-Buffer view,
# CSM cascade boundaries, and Tab-key Blender-grade Inspector layout.

wait 6
target 0 6 4 175 38 33
sun 42 28
view final
inspector off
wait 3
shot 01_hero_island

sun -65 14
wait 3
shot 02_low_sun_shadows

sun 42 28
view csm
wait 2
shot 03_csm_cascades

view quad
wait 2
shot 04_quad_gbuffer

view final
inspector on
wait 4
shot 05_tab_inspector

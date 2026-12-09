# PRIMORDIA M2 Scenic & BufferViewer Verification Scenario
# Verifies redesigned archipelago with flat village & totem plateaus, carved river flowing
# downhill from highland spring, tsunami surge, Sim BufferViewer layers, and fixed Tab Inspector.

water_mode ocean
spring on
set spring.rate 5.5
target 4 5 8 195 24 34
sun 46 27
view final
inspector off

# Let highland spring carve a sparkling flowing river down the valley into the lagoon
step_sim 240
wait 4
shot 01_archipelago_river

# Close-up of the leveled coastal village terrace & sandy beach (verify open flat ground!)
target 28 4 22 66 18 28
wait 3
shot 02_village_terrace_closeup

# Trigger a dramatic southern tsunami rolling right into the turquoise lagoon bay
target 4 5 8 195 24 34
tsunami south 5.5 90
step_sim 165
wait 3
shot 03_tsunami_surge

# Sim BufferViewer: 2x2 Quad (Lit / Water Depth / Normals / Velocity) & Pipe Flux
view quad
wait 2
shot 04_quad_with_fluid_buffers

view flux
wait 2
shot 05_sim_pipe_flux

# Tab-key Blender-grade Inspector with live Fluid Telemetry & BufferViewer
view final
inspector on
wait 4
shot 06_tab_inspector_m2

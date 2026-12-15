cmake_minimum_required(VERSION 3.16)
project(SpriteGenerator VERSION 1.0 LANGUAGES CXX)

# C++ port of the Godot sprite generator. Sources live in cpp/ (that folder
# has a .gdignore so the Godot editor leaves it alone).

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Target ISA. "native" tunes for the build machine; "x86-64-v4" makes a
# portable AVX-512 binary; "x86-64" / "x86-64-v3" build the scalar noise path.
set(SPRITEGEN_ARCH "native" CACHE STRING "Value passed to -march (empty: compiler default)")
option(SPRITEGEN_USE_ZLIB "Compress PNGs with zlib when found" ON)
option(SPRITEGEN_BUILD_TESTS "Build tests" ON)
option(SPRITEGEN_SANITIZE "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
if(SPRITEGEN_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

find_package(Threads REQUIRED)
if(SPRITEGEN_USE_ZLIB)
  find_package(ZLIB)
endif()

add_library(spritegen STATIC
  cpp/src/animation.cpp
  cpp/src/appendage.cpp
  cpp/src/bodyplan.cpp
  cpp/src/clips.cpp
  cpp/src/detmath.cpp
  cpp/src/export.cpp
  cpp/src/eyes.cpp
  cpp/src/features.cpp
  cpp/src/generator.cpp
  cpp/src/hd.cpp
  cpp/src/gif.cpp
  cpp/src/image.cpp
  cpp/src/model.cpp
  cpp/src/names.cpp
  cpp/src/noise.cpp
  cpp/src/palette.cpp
  cpp/src/pipeline.cpp
  cpp/src/png.cpp
  cpp/src/raster_util.cpp
  cpp/src/render.cpp
  cpp/src/rig.cpp
  cpp/src/rig_humanoid.cpp
  cpp/src/rig_quadruped.cpp
  cpp/src/rig_serpent.cpp
  cpp/src/rig_bird.cpp
  cpp/src/rig_spider.cpp
  cpp/src/rig_plant.cpp
  cpp/src/rig_freeform.cpp
  cpp/src/shading.cpp
  cpp/src/skin.cpp
  cpp/src/sheet.cpp
  cpp/src/upscale.cpp
)
target_include_directories(spritegen PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/cpp/include)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(spritegen PUBLIC -Wall -Wextra
    # Bit-exact results with the Godot original: never fuse a*b+c into FMA.
    -ffp-contract=off)
  if(SPRITEGEN_ARCH)
    target_compile_options(spritegen PUBLIC -march=${SPRITEGEN_ARCH})
  endif()
  # Avoid 256-bit-only tuning so the auto-vectorized CA loops use zmm registers too.
  include(CheckCXXCompilerFlag)
  check_cxx_compiler_flag(-mprefer-vector-width=512 SPRITEGEN_HAS_PVW)
  if(SPRITEGEN_HAS_PVW)
    target_compile_options(spritegen PUBLIC -mprefer-vector-width=512)
  endif()
elseif(MSVC)
  target_compile_options(spritegen PUBLIC /fp:precise /arch:AVX512)
endif()

if(ZLIB_FOUND)
  target_link_libraries(spritegen PRIVATE ZLIB::ZLIB)
  target_compile_definitions(spritegen PRIVATE SPRITEGEN_HAVE_ZLIB=1)
else()
  target_compile_definitions(spritegen PRIVATE SPRITEGEN_HAVE_ZLIB=0)
endif()

add_executable(spritegen-cli cpp/tools/main.cpp cpp/tools/cli_options.cpp)
set_target_properties(spritegen-cli PROPERTIES OUTPUT_NAME spritegen)
target_link_libraries(spritegen-cli PRIVATE spritegen Threads::Threads)

# Tile sets: connectable pixel-art tiles (uses the image, encoder, colour and
# random-stream code of the sprite library; the sprite generator is untouched).
add_library(spritetiles STATIC
  cpp/src/tiles/archetypes.cpp
  cpp/src/tiles/archetypes_builtin.cpp
  cpp/src/tiles/archetypes_generated.cpp
  cpp/src/tiles/archetypes_loose.cpp
  cpp/src/tiles/archetypes_sample.cpp
  cpp/src/tiles/automata.cpp
  cpp/src/tiles/buildings.cpp
  cpp/src/tiles/buildings_house.cpp
  cpp/src/tiles/buildings_station.cpp
  cpp/src/tiles/buildings_walls.cpp
  cpp/src/tiles/buildings_works.cpp
  cpp/src/tiles/core.cpp
  cpp/src/tiles/details.cpp
  cpp/src/tiles/details_side.cpp
  cpp/src/tiles/details_top.cpp
  cpp/src/tiles/details_trees.cpp
  # plants as records (see flora.hpp)
  cpp/src/tiles/flora.cpp
  cpp/src/tiles/flora_builtin.cpp
  cpp/src/tiles/flora_draw.cpp
  cpp/src/tiles/flora_generated.cpp
  cpp/src/tiles/flora_grow.cpp
  cpp/src/tiles/flora_marks.cpp
  cpp/src/tiles/flora_sample.cpp
  cpp/src/tiles/flora_solids.cpp
  cpp/src/tiles/draw.cpp
  cpp/src/tiles/engine.cpp
  cpp/src/tiles/lab.cpp
  cpp/src/tiles/lab_studies.cpp
  cpp/src/tiles/legibility.cpp
  cpp/src/tiles/layout.cpp
  cpp/src/tiles/lines.cpp
  cpp/src/tiles/lines_flat.cpp
  cpp/src/tiles/lines_poles.cpp
  cpp/src/tiles/lines_standing.cpp
  cpp/src/tiles/materials.cpp
  cpp/src/tiles/materials_more.cpp
  cpp/src/tiles/materials_side.cpp
  cpp/src/tiles/materials_top.cpp
  cpp/src/tiles/materials_woods.cpp
  cpp/src/tiles/materials_built.cpp
  cpp/src/tiles/materials_winter.cpp
  cpp/src/tiles/materials_metal.cpp
  cpp/src/tiles/materials_scifi.cpp
  cpp/src/tiles/objects.cpp
  cpp/src/tiles/objects_everyday.cpp
  cpp/src/tiles/objects_machine.cpp
  cpp/src/tiles/objects_station.cpp
  cpp/src/tiles/objects_steam.cpp
  cpp/src/tiles/paint.cpp
  cpp/src/tiles/palettes.cpp
  cpp/src/tiles/preview.cpp
  cpp/src/tiles/scenes.cpp
  cpp/src/tiles/sheets.cpp
  cpp/src/tiles/sheets_files.cpp
  cpp/src/tiles/solids.cpp
  cpp/src/tiles/staged.cpp
  cpp/src/tiles/style.cpp
  cpp/src/tiles/terrain.cpp
)
target_link_libraries(spritetiles PUBLIC spritegen)
# Things as records, and crafts (see craft.hpp).
target_sources(spritetiles PRIVATE
  cpp/src/tiles/craft.cpp
  cpp/src/tiles/craft_builtin.cpp
  cpp/src/tiles/craft_generated.cpp
  cpp/src/tiles/craft_maps.cpp
  cpp/src/tiles/craft_sample.cpp
  cpp/src/tiles/objects_things.cpp
  cpp/src/tiles/objects_things_parts.cpp
)

add_executable(tilegen cpp/tools/tilegen_main.cpp cpp/tools/tilegen_export.cpp cpp/tools/tilegen_lines.cpp cpp/tools/tilegen_objects.cpp
               cpp/tools/tilegen_archetypes.cpp)
target_sources(tilegen PRIVATE cpp/tools/tilegen_flora.cpp)  # plants as records
target_link_libraries(tilegen PRIVATE spritetiles)
# Things as records, and crafts: `tilegen craft`.
target_sources(tilegen PRIVATE cpp/tools/tilegen_craft.cpp)

if(SPRITEGEN_BUILD_TESTS)
  enable_testing()
  # One test binary; one CTest entry per suite (`spritegen_tests --list`).
  add_executable(spritegen_tests
    cpp/tests/test_main.cpp
    cpp/tests/test_core.cpp
    cpp/tests/test_golden.cpp
    cpp/tests/test_math.cpp
    cpp/tests/test_model.cpp
    cpp/tests/test_encoders.cpp
    cpp/tests/test_upscale.cpp
    cpp/tests/test_anim.cpp
    cpp/tests/test_shading.cpp
    cpp/tests/test_eyes.cpp
    cpp/tests/test_anatomy.cpp
    cpp/tests/test_hd.cpp
    cpp/tests/test_clips.cpp
    cpp/tests/test_rig.cpp
    cpp/tests/test_tiles.cpp
    cpp/tests/test_automata.cpp
    cpp/tests/test_tiles_paint.cpp
    cpp/tests/test_tiles_staged.cpp
    cpp/tests/test_tiles_terrain.cpp
    cpp/tests/test_tiles_side.cpp
    cpp/tests/test_tiles_depth.cpp
    cpp/tests/test_tiles_more.cpp
    cpp/tests/test_tiles_details.cpp
    cpp/tests/test_tiles_woods.cpp
    cpp/tests/test_tiles_built.cpp
    cpp/tests/test_tiles_machine.cpp
    cpp/tests/test_tiles_buildings.cpp
    cpp/tests/test_tiles_palettes.cpp
    cpp/tests/test_tiles_sheets.cpp
    cpp/tests/test_tiles_sizes.cpp
    cpp/tests/test_tiles_sizes_side.cpp
    cpp/tests/test_tiles_sizes_buildings.cpp
    cpp/tests/test_tiles_style.cpp
    cpp/tests/test_tiles_lines.cpp
    cpp/tests/test_tiles_lines_maps.cpp
    cpp/tests/test_tiles_solids.cpp
    cpp/tests/test_tiles_objects.cpp
    cpp/tests/test_tiles_machines.cpp
    cpp/tests/test_tiles_station.cpp
    cpp/tests/test_tiles_houses.cpp
    cpp/tests/test_tiles_houses_dress.cpp
    cpp/tests/test_tiles_volumes.cpp
    cpp/tests/test_tiles_archetypes.cpp
    cpp/tests/test_tiles_archetypes_custom.cpp
    cpp/tests/test_tiles_archetypes_rules.cpp
    cpp/tests/test_tiles_archetypes_generated.cpp
    cpp/tests/test_tiles_archetypes_loose.cpp
    cpp/tests/test_tiles_golden.cpp
    cpp/tests/test_tiles_craft.cpp
  )
  target_link_libraries(spritegen_tests PRIVATE spritegen spritetiles Threads::Threads)
  foreach(suite core golden classic_invariants detmath feature_rng model_identity model_relations genhooks model_reuse
                gif apng upscale anim_bob anim_clock anim_float exporter
                palette edt enhanced golden_enhanced
                eyes anim_idle golden_creature
                bodyplan anim_wiggle golden_anatomy appendages
                hd golden_hd
                clips clip_export golden_clips
                rig_fk rig_build rig_anim golden_rig rig_hd rig_texture golden_rig_hd rig_variety
                tiles_seams tiles_determinism tiles_fills
                automata_1d automata_2d automata_growth automata_ornament automata_wireworld
                tiles_paint tiles_antialias tiles_layout tiles_draw tiles_materials tiles_lab
                staged_fields staged_stones staged_spots
                terrain_seams terrain_tiles terrain_fit terrain_pieces
                side_seams side_alpha side_faces side_fit side_nooks
                depth_water depth_raised depth_shadows
                more_materials more_terrain
                details_things details_scatter details_side details_biomes weather_materials weather_terrain
                woods_materials woods_terrain woods_maze cave_scene
                built_floors built_roofs built_walls built_terrain winter_grounds
                machine_floors machine_sheets machine_scifi machine_terrain
                buildings_choices buildings_draw buildings_motion buildings_weather buildings_kinds buildings_walled buildings_bake
                palettes_list palettes_inks palettes_terrain
                sheets_sets sheets_text sheets_bake
                sizes_staging sizes_seams sizes_phases sizes_things sizes_maps sizes_side sizes_buildings buildings_perspective
                style_choice style_maps
                lines_shapes lines_reach lines_seams lines_fittings lines_text lines_bake lines_poles lines_scenes lines_patterns
                solids solids_stack objects_kinds objects_view objects_loop objects_maps objects_symmetry objects_motifs
                houses_plans houses_symmetry houses_roofs houses_variety houses_dusk houses_maps houses_view houses_fronts houses_dormers
                volumes_plans volumes_draw volumes_symmetry volumes_lights volumes_view volumes_maps
                archetypes_format archetypes_mix archetypes_custom archetypes_rules archetypes_generated archetypes_loose
                craft_records craft_whole craft_limits craft_generated craft_maps
                golden_tiles)
    add_test(NAME ${suite} COMMAND spritegen_tests ${suite})
  endforeach()
  # plants as records (see flora.hpp)
  target_sources(spritegen_tests PRIVATE cpp/tests/test_tiles_flora.cpp cpp/tests/test_tiles_flora_kinds.cpp cpp/tests/test_tiles_flora_maps.cpp
                 cpp/tests/test_tiles_flora_generated.cpp cpp/tests/test_tiles_flora_parts.cpp)
  foreach(suite flora_records flora_whole flora_kinds flora_maps flora_stand flora_generated flora_parts)
    add_test(NAME ${suite} COMMAND spritegen_tests ${suite})
  endforeach()
  # things as records, the second part: the kit one by one, the hand-made kinds in crafts, the leanings (see craft.hpp)
  target_sources(spritegen_tests PRIVATE cpp/tests/test_tiles_craft_parts.cpp)
  foreach(suite craft_parts craft_kinds craft_leanings)
    add_test(NAME ${suite} COMMAND spritegen_tests ${suite})
  endforeach()

  add_executable(godot_parity cpp/tests/godot_parity.cpp)
  target_link_libraries(godot_parity PRIVATE spritegen)
  # Reference dumps produced by the original GDScript (cpp/tests/godot/reference.gd).
  set(_ref ${CMAKE_CURRENT_SOURCE_DIR}/cpp/tests/godot)
  if(EXISTS ${_ref}/reference_sprites.txt)
    add_test(NAME godot_sprites COMMAND godot_parity sprites ${_ref}/reference_sprites.txt)
  endif()
  if(EXISTS ${_ref}/reference_noise.txt)
    add_test(NAME godot_noise COMMAND godot_parity noise ${_ref}/reference_noise.txt)
  endif()
endif()

# Architectures as records (see cpp/include/spritegen/tiles/architecture.hpp): the library's sources, the tool's, and
# the checks.
target_sources(spritetiles PRIVATE
  cpp/src/tiles/architecture.cpp
  cpp/src/tiles/architecture_builtin.cpp
  cpp/src/tiles/architecture_generated.cpp
  cpp/src/tiles/architecture_maps.cpp
  cpp/src/tiles/architecture_rules.cpp
)
target_sources(tilegen PRIVATE cpp/tools/tilegen_architecture.cpp)
if(SPRITEGEN_BUILD_TESTS)
  target_sources(spritegen_tests PRIVATE
    cpp/tests/test_tiles_architecture.cpp
    cpp/tests/test_tiles_architecture_houses.cpp
  )
  foreach(suite architecture_records architecture_classic architecture_maps architecture_houses architecture_apart architecture_generated)
    add_test(NAME ${suite} COMMAND spritegen_tests ${suite})
  endforeach()
endif()

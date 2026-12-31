cmake_minimum_required(VERSION 3.24)
project(firstlight_host C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
  add_compile_options(/W3)
endif()

# G7 (TEMP, revert at close): a sanitizer-built flboot to catch the
# post-logo corruption class (torn stack/heap pointers smashing ios_base
# internals, mutex storage, and ef handles) at the WRITING instruction,
# with stacks. ASAN instruments heap allocations' redzones and stack
# frame redzones; the guest's VirtualAlloc address space is untouched
# (raw OS pages, no shadow) so guest-only writes stay uninstrumented.
option(FL_ASAN "build flboot+fl_tests with AddressSanitizer" OFF)
if(FL_ASAN)
  add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
  # clang 23 ships only the dynamic runtime; the thunk lib drags the DLL.
  add_link_options(-fsanitize=address
    "-Wl,/LIBPATH:C:/Program Files/LLVM/lib/clang/23/lib/windows"
    clang_rt.asan_dynamic_runtime_thunk-x86_64.lib clang_rt.asan_dynamic-x86_64.lib)
endif()

# ADR-003: game-facing stubs need the SysV ABI (FL_SYSV_ABI). Only clang
# implements it on Windows. Phase 1 stubs are zero-arg so MSVC builds work;
# Phase 2+ requires clang-cl.
if(MSVC AND NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  message(WARNING
    "MSVC detected: FL_SYSV_ABI is a no-op. Fine for Phase 1; "
    "Phase 2+ (game-facing stubs) requires clang-cl. See docs/decisions.md ADR-003.")
endif()

add_library(fl_host STATIC
  src/base/version.cpp
  src/elf/elf_image.cpp
  src/elf/self_image.cpp
  src/elf/dynlib_import.cpp
  src/elf/container_id.cpp
  src/mem/address_space.cpp
  src/nids/import_registry.cpp
  src/nids/trap_map.cpp
  src/nids/nid_derive.cpp
  src/nids/nid_names_data.cpp
  src/nids/nid_db.cpp
  src/nids/worklist.cpp
  src/loader/process_image.cpp
  src/loader/bootstrap.cpp
  src/loader/self_bringup.cpp
  src/loader/tls_template.cpp
  src/loader/sce_relocs.cpp
  src/hle/libkernel_time.cpp
  src/hle/libkernel_sync.cpp
  src/hle/libkernel_equeue.cpp
  src/hle/guest_sync.cpp
  src/hle/libkernel_pthread.cpp
  src/hle/libkernel_memory.cpp
  src/hle/libc_string.cpp
  src/hle/libc_stdio.cpp
  src/hle/libnetctl.cpp
  src/hle/libaudio_out.cpp
  src/hle/libnet.cpp
  src/hle/libgnm_draw.cpp
  src/hle/libgnm_regs.cpp
 src/hle/libgnm_regstate.cpp
  src/hle/libgnm_shblob.cpp
  src/shaders/gcn_decode.cpp
  src/shaders/gcn_inst.cpp
  src/shaders/gcn_names.cpp
  src/shaders/spirv_writer.cpp
  src/shaders/gcn_spirv_ctx.cpp
  src/shaders/gcn_spirv_cube.cpp
  src/shaders/gcn_spirv_values.cpp
  src/shaders/gcn_spirv_cvt.cpp
  src/shaders/gcn_spirv_flow.cpp
  src/shaders/shader_cache.cpp
  src/shaders/gcn_spirv_ps.cpp
  src/shaders/gcn_spirv_ps_buffer.cpp
  src/shaders/gcn_spirv_vs.cpp
  src/hle/libgnm_pm4_census.cpp
  src/hle/libgnm_queue.cpp
  src/hle/libgnm_state.cpp
  src/hle/libgnm_submit.cpp
  src/hle/libvideodec.cpp
  src/hle/libc_stdlib.cpp
  src/hle/libc_time_math.cpp
  src/hle/printf_engine.cpp
  src/hle/service_error_stubs.cpp
  src/hle/service_error_data.cpp
  src/hle/libkernel_services.cpp
  src/hle/alloc_guard.cpp
  src/hle/mspace.cpp
  src/hle/libc_mspace.cpp
  src/hle/libc_internal_math.cpp
  src/nids/tp_shim.cpp
  src/hle/libpad.cpp
  src/hle/pad_state.cpp
  src/hle/libvideo_out.cpp
  src/hle/video_out_state.cpp
  src/hle/libposix.cpp
  src/hle/fios2_mount.cpp
  src/hle/psarc.cpp
  src/hle/fios2_core.cpp
  src/hle/archive_ops.cpp
  src/hle/fios2_completion.cpp
  src/hle/fios2_handles.cpp
  src/hle/libfios2.cpp
  src/hle/libc_ctype.cpp
  src/hle/video_out_configure.cpp
  src/hle/libgnm_boot.cpp
  src/mem/direct_memory.cpp
  src/hle/sync_objects.cpp
  src/hle/equeue.cpp
  src/host/tp.cpp
  src/host/tp_heal.cpp
  src/host/crash_guard.cpp
  src/host/present.cpp
  src/host/present_gdi.cpp
  src/host/present_vulkan.cpp
  src/pkg/blob_source.cpp
  src/pkg/pkg_file.cpp
  src/pkg/param_sfo.cpp
  src/pkg/ekpfs.cpp
  src/pfs/pfs_image.cpp
  src/pfs/pfs_dirent.cpp
  src/pfs/pfs_dinode.cpp
  src/pfs/pfs_fmap.cpp
  src/pfs/inflate_raw.cpp
  src/pfs/pfsc_reader.cpp
  src/pfs/pfs_volume.cpp
  src/pfs/game_tree.cpp
  src/pfs/pfs_walk.cpp
  src/pfs/pfs_extract.cpp
  third_party/puff/puff.c
  src/crypto/sha256.cpp
  src/crypto/sha1.cpp
  src/crypto/aes_block_bcrypt.cpp
  src/crypto/xts_engine.cpp
  src/crypto/rsa_private.cpp
  src/crypto/fake_keyset_data.cpp
  src/crypto/cbc_aes128.cpp
  src/media/yuv_to_bgra.cpp
  src/media/splash_player.cpp
  src/gpu/pm4_decode.cpp
  src/gpu/pm4_recorder.cpp
  src/gpu/draw_executor.cpp
  src/gpu/compute_packet_trace.cpp
  src/gpu/compute_dispatch.cpp
  src/gpu/ui_compute_execute.cpp
  src/gpu/ui_compute_guest.cpp
  src/gpu/ui_indexed.cpp
  src/gpu/ui_glyph.cpp
  src/gpu/title_mrt1.cpp
  src/gpu/title_depth.cpp
  src/gpu/title_scene_material.cpp
  src/gpu/title_actor_material.cpp
  src/gpu/title_scene_lighting.cpp
  src/gpu/title_scene_mesh.cpp
  src/gpu/title_hdr_geometry.cpp
  src/gpu/title_actor_lighting.cpp
  src/gpu/title_scene_composite.cpp
  src/gpu/vulkan_draw_scene.cpp
  src/gpu/vulkan_draw_scene_feedback.cpp
  src/gpu/ui_quad_prepare.cpp
  src/gpu/ui_quad_submit.cpp
  src/shaders/gcn_compute.cpp
  src/shaders/gcn_compute_memory.cpp
  src/shaders/gcn_compute_vector.cpp
  src/gpu/chain_route.cpp
  src/gpu/gnm_image_descriptor.cpp
  src/gpu/vulkan_draw.cpp
  src/gpu/vulkan_draw_init.cpp
  src/gpu/vulkan_draw_canary.cpp
  src/gpu/vulkan_draw_canary_menu11.cpp
  src/gpu/vulkan_draw_res.cpp
  src/gpu/vulkan_draw_chain_res.cpp
  src/gpu/vulkan_draw_chain_ui.cpp
  src/gpu/vulkan_draw_pipe.cpp
  src/gpu/vulkan_draw_chain.cpp
  src/gpu/vulkan_draw_chain_atlas.cpp
  src/gpu/vulkan_draw_chain_produce.cpp
  src/gpu/vulkan_draw_chain_menu11.cpp
  src/gpu/vulkan_loader.cpp
  src/gpu/vulkan_swapchain.cpp
  src/gpu/vulkan_swapchain_teardown.cpp
  src/gpu/vulkan_staging.cpp
  src/gpu/vulkan_present.cpp
  src/gpu/present_scale.cpp
  src/hle/libgnm_stream_record.cpp
  src/hle/libgnm_chain_exec.cpp
  src/hle/title_scene_trace.cpp
)
# Optional video backend: vendored LGPL ffmpeg (docs/third-party.md).  The
# pure parts of fl::media build and test without it; when present, the
# ffmpeg-backed decoder and its tests are compiled too.
set(FL_FFMPEG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor/ffmpeg")
if(EXISTS "${FL_FFMPEG_DIR}/include/libavcodec/avcodec.h")
  target_sources(fl_host PRIVATE src/media/ffmpeg_decoder.cpp)
  target_include_directories(fl_host SYSTEM PUBLIC "${FL_FFMPEG_DIR}/include")
  target_link_libraries(fl_host PUBLIC
    "${FL_FFMPEG_DIR}/lib/avcodec.lib"
    "${FL_FFMPEG_DIR}/lib/avutil.lib")
  target_compile_definitions(fl_host PUBLIC FL_HAVE_FFMPEG=1)
  file(GLOB FL_FFMPEG_DLLS "${FL_FFMPEG_DIR}/bin/*.dll")
else()
  set(FL_FFMPEG_DLLS "")
endif()
target_include_directories(fl_host PUBLIC src)
target_include_directories(fl_host PRIVATE tools/flboot)
target_include_directories(fl_host SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
target_include_directories(fl_host PRIVATE third_party/puff)
target_include_directories(fl_host PUBLIC third_party/shad_printf)

if(WIN32)
  target_link_libraries(fl_host PUBLIC bcrypt)
endif()

enable_testing()

add_executable(fl_tests
  tests/main.cpp
  tests/smoke_test.cpp
  tests/elf_image_test.cpp
  tests/self_image_test.cpp
  tests/dynlib_import_test.cpp
  tests/container_id_test.cpp
  tests/address_space_test.cpp
  tests/import_registry_test.cpp
  tests/trap_map_test.cpp
  tests/libkernel_time_test.cpp
  tests/libkernel_sync_test.cpp
  tests/libkernel_equeue_test.cpp
  tests/libkernel_pthread_test.cpp
  tests/libkernel_memory_test.cpp
  tests/libc_test.cpp
  tests/service_stubs_test.cpp
  tests/pad_video_test.cpp
  tests/alloc_guard_test.cpp
  tests/mspace_test.cpp
  tests/libc_math_test.cpp
  tests/host_tp_test.cpp
  tests/crash_guard_test.cpp
  tests/safe_read_test.cpp
  tests/sse4a_test.cpp
  tools/flboot/sse4a.cpp
  tests/title_solver_ratio_test.cpp
  tools/flboot/title_solver_ratio.cpp
  tests/tls_template_test.cpp
  tests/tp_heal_test.cpp
  tests/tp_shim_test.cpp
  tests/nid_derive_test.cpp
  tests/nid_db_test.cpp
  tests/worklist_test.cpp
  tests/loader_integration_test.cpp
  tests/bootstrap_test.cpp
  tests/self_bringup_test.cpp
  tests/sce_relocs_test.cpp
  tests/hle_stub_framework_test.cpp
  tests/pkg_file_test.cpp
  tests/param_sfo_test.cpp
  tests/sha256_test.cpp
  tests/sha1_test.cpp
  tests/hmac_sha256_test.cpp
  tests/aes_xts_test.cpp
  tests/rsa_private_test.cpp
  tests/ekpfs_test.cpp
  tests/pfs_image_test.cpp
  tests/game_tree_test.cpp
  tests/pfs_dirent_test.cpp
  tests/pfs_dinode_test.cpp
  tests/pfs_fmap_test.cpp
  tests/inflate_raw_test.cpp
  tests/pfsc_reader_test.cpp
  tests/pfs_volume_test.cpp
  tests/pfs_walk_test.cpp
  tests/pfs_extract_test.cpp
  tests/fios2_mount_test.cpp
  tests/psarc_test.cpp
  tests/archive_ops_test.cpp
  tests/native_op_ownership_test.cpp
  tests/fios2_core_test.cpp
  tests/fios2_completion_test.cpp
  tests/fios2_callback_test.cpp
  tests/libc_ctype_test.cpp
  tests/libkernel_services_test.cpp
  tests/libnetctl_test.cpp
  tests/libaudio_out_test.cpp
  tests/libnet_test.cpp
  tests/libgnm_draw_test.cpp
  tests/libgnm_regs_test.cpp
  tests/libgnm_regwrite_test.cpp
  tests/libgnm_waitctrl_test.cpp
  tests/libgnm_shblob_test.cpp
  tests/libgnm_shblob_ps_test.cpp
 tests/libgnm_regstate_test.cpp
 tests/libgnm_regstate_describe_test.cpp
 tests/libgnm_shblob_stages_test.cpp
  tests/libgnm_relmem_test.cpp
  tests/libgnm_pm4_census_test.cpp
  tests/libgnm_queue_test.cpp
  tests/libgnm_state_test.cpp
  tests/libgnm_submit_test.cpp
  tests/libvideodec_test.cpp
  tests/gpu_pm4_decode_test.cpp
  tests/draw_executor_test.cpp
  tests/gcn_compute_test.cpp
  tests/chain_route_test.cpp
  tests/menu11_resources_test.cpp
  tests/gnm_image_descriptor_test.cpp
  tests/vulkan_draw_pipe_test.cpp
  tests/vulkan_draw_matrix_test.cpp
  tests/vulkan_draw_res_test.cpp
  tests/gcn_decode_test.cpp
  tests/gcn_inst_test.cpp
  tests/gcn_names_test.cpp
  tests/spirv_writer_test.cpp
  tests/gcn_spirv_test.cpp
  tests/gcn_spirv_cvt_test.cpp
  tests/scene_census_test.cpp
  tests/shader_cache_test.cpp
  tests/vulkan_loader_test.cpp
  tests/present_scale_test.cpp
  tests/present_producer_test.cpp
  tests/present_metrics_test.cpp
  tests/boot_splash_test.cpp
  # The splash-gate decision is unit-tested; the player itself drags in
  # the vendored ffmpeg through fl_host (already linked).
  tools/flboot/boot_splash.cpp
  tests/video_out_configure_test.cpp
  tests/libgnm_boot_test.cpp
  tests/media_yuv_test.cpp
  tests/media_splash_test.cpp
  tests/media_ffmpeg_test.cpp
)
target_link_libraries(fl_tests PRIVATE fl_host)
target_include_directories(fl_tests PRIVATE tests tools/flboot)
add_executable(flinspect
  tools/flinspect/main.cpp
)
target_link_libraries(flinspect PRIVATE fl_host)

add_executable(flpkg
  tools/flpkg/main.cpp
  tools/flpkg/cmd_pfs.cpp
  tools/flpkg/cmd_extract.cpp
  tools/flpkg/cmd_ls.cpp
)
target_link_libraries(flpkg PRIVATE fl_host)

add_executable(flboot
  tools/flboot/main.cpp
  tools/flboot/title_solver_ratio.cpp
  tools/flboot/crash_diag.cpp
  tools/flboot/sse4a.cpp
  tools/flboot/thread_dump.cpp
  tools/flboot/boot_splash.cpp
  tools/flboot/scene_probe.cpp
  tools/flboot/op_delivery.cpp
)
target_link_libraries(flboot PRIVATE fl_host dbghelp)

# The guest runs on the host thread stack (loader::InvokeEntry transfers
# with the live rsp; there is no dedicated guest stack). The engine
# recurses in 0x878-byte frames - the default 1 MiB PE stack reserve
# overflowed mid-boot (session 29, E48: faulting guest epilogues, then a
# stdio blow-up downstream). 16 MiB reserve, 64 KiB commit on demand.
target_link_options(fl_tests PRIVATE "/STACK:0x1000000,0x10000")
target_link_options(flboot PRIVATE "/STACK:0x1000000,0x10000")

add_test(NAME unit_tests COMMAND fl_tests)
add_test(NAME flpkg_fixture_list COMMAND flpkg list ${CMAKE_SOURCE_DIR}/tests/fixtures/fixture_pkg.bin)
set_tests_properties(flpkg_fixture_list PROPERTIES PASS_REGULAR_EXPRESSION "UP0000-FLTEST000")
add_test(NAME flpkg_fixture_sfo COMMAND flpkg sfo ${CMAKE_SOURCE_DIR}/tests/fixtures/fixture_pkg.bin)
set_tests_properties(flpkg_fixture_sfo PROPERTIES PASS_REGULAR_EXPRESSION "CUSA00575")
add_test(NAME flinspect_fixture_entry COMMAND flinspect ${CMAKE_SOURCE_DIR}/tests/fixtures/fixture_min.bin)
set_tests_properties(flinspect_fixture_entry PROPERTIES PASS_REGULAR_EXPRESSION "entry=0x100c0")
add_test(NAME flinspect_fixture_imports COMMAND flinspect ${CMAKE_SOURCE_DIR}/tests/fixtures/fixture_min.bin --imports)
set_tests_properties(flinspect_fixture_imports PROPERTIES PASS_REGULAR_EXPRESSION "imports:  3")

# The vendored ffmpeg DLLs must live next to every binary that links them.
if(FL_FFMPEG_DLLS)
  foreach(tgt fl_tests flboot flinspect flpkg)
    add_custom_command(TARGET ${tgt} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${FL_FFMPEG_DLLS} $<TARGET_FILE_DIR:${tgt}>)
  endforeach()
endif()

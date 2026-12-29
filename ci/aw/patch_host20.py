"""ci/build_s2.sh: Asterwake 2.0's host built for Linux. Its linux/host/CMakeLists.txt was not changed for 2.0, so what android/host/CMakeLists.txt does for the new sources is put in here:
the calls of a 32-bit game's code into the host (arm32_entry.S, arm32_thunks.h), the handlers of the gates placed without a profile in the shared host, and the definitions Asterwake's own
builds have. Run after build_s2.sh's shared host edit.
  patch_host20.py <engine root>"""
import sys
p = sys.argv[1] + '/linux/host/CMakeLists.txt'
s = open(p).read()
if 'arm32_thunks.h' in s: print('Asterwake 2.0 on Linux (already)'); sys.exit(0)
A = '${HOST}/android/'
gates = ' '.join(A + f for f in ('sead_wide.c', 'dkb_wide.c', 'oot_wide.c', 'mtf_wide.c', 'mtf_size.c', 'mtf_glyph.c', 'pkp_aspect.c', 'pkp_ui43.c'))
ed = [
 ('set(ASM_IN ${HOST}/entry.S ${GFX}/', 'set(ASM_IN ${HOST}/entry.S ${HOST}/arm32_entry.S ${GFX}/'),
 ('file(GLOB HOST_C CONFIGURE_DEPENDS ${HOST}/*.c)\n',
  'file(GLOB HOST_C CONFIGURE_DEPENDS ${HOST}/*.c)\n'
  '# PNL: the calls of a 32-bit game\'s code into the host, as android/host/CMakeLists.txt makes them\n'
  'file(GLOB_RECURSE ARM32_IN CONFIGURE_DEPENDS ${HOST}/*.c ${GFX}/*.c)\n'
  'add_custom_command(OUTPUT ${GEN}/arm32/arm32_thunks.h COMMAND ${Python3_EXECUTABLE} ${ROOT}/dm/tools/arm32_thunks.py ${GEN}/arm32/arm32_thunks.h\n'
  '  DEPENDS ${ROOT}/dm/tools/arm32_thunks.py ${ROOT}/dm/tools/arm32_exceptions.py ${ROOT}/dm/tools/gen_arm32_bridges.py ${ARM32_IN})\n'
  'set_source_files_properties(${HOST}/arm32_bridge.c PROPERTIES OBJECT_DEPENDS ${GEN}/arm32/arm32_thunks.h INCLUDE_DIRECTORIES ${GEN}/arm32)\n'),
 (A + 'input_map.c ${AND}/generic/generic_profile.c)', A + 'input_map.c\n    ' + gates + ' ${AND}/generic/generic_profile.c)'),
 ('target_compile_options(nxhost PRIVATE -O1 -g ',
  'target_compile_definitions(nxhost PRIVATE DM_VK_GEOM_TRIAL=1 DM_VK_SPARSE_GEOMETRY=1 DM_RELEASE_DIAGNOSTICS_TRIAL=1 DM_VK_HC_CHUNK_SEC=120 DM_VK_HC_RETRY=1)   # PNL: as Asterwake\'s own builds\n'
  'target_compile_options(nxhost PRIVATE -O1 -g '),
]
for a, b in ed:
    assert s.count(a) == 1, "Asterwake's linux/host/CMakeLists.txt changed: " + a[:70]
    s = s.replace(a, b)
open(p, 'w').write(s)
print('Asterwake 2.0 on Linux: 32-bit entry and thunks, the shared host\'s gate handlers, its build definitions')
